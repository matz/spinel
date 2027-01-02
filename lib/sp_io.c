/* sp_io.c -- File / IO handle ops in libspinel_rt.a.
 *
 * The allocation-free handle ops (open / pipe / fdopen / write / close /
 * closed? / puts / print / flush / eof?); the string-returning readers
 * (gets / read / read_n / path) stay inline in spinel_rt.h.
 *
 * Self-contained: includes sp_io.h (the sp_File layout) + sp_gc.h
 * (sp_mark_string), not spinel_rt.h. */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE   /* pipe2 */
#endif
/* CRuby's ext/socket requests the RFC 3542 IPv6 options before the
   first Darwin socket header. The legacy RFC 2292 API is incompatible. */
#if defined(__APPLE__) && !defined(__APPLE_USE_RFC_2292) && !defined(__APPLE_USE_RFC_3542)
#define __APPLE_USE_RFC_3542
#endif
#include "sp_io.h"
#include "sp_net.h"
#include "sp_str.h"  /* sp_const_name_p */
#include "sp_exc.h"  /* byte-counted exception messages */
#include "sp_exc_ctx.h"  /* reserve room for terminal restoration */
#include "sp_gc.h"   /* sp_mark_string */
#include "sp_sched.h" /* SP_SAFEPOINT_POLL, between sendfile calls */
#include "sp_string.h" /* sp_String, for readpartial into a buffer */
#include <stdlib.h>
#include <stddef.h>   /* offsetof, for the static-stream layout assertion */
#include <string.h>
#include <ctype.h>   /* isgraph for a UNIX path in an Errno message */
#include <unistd.h>   /* pipe, isatty */
#include <sys/stat.h> /* stat() for the File predicates */
#include <sys/ioctl.h> /* TIOCGWINSZ for #winsize */
#if !defined(__wasi__) && !defined(_WIN32)
#include <termios.h>   /* io/console's IO#raw / IO#noecho / IO#cooked */
#elif defined(_WIN32)
#include <io.h>        /* _get_osfhandle for io/console */
#endif
#include <sys/socket.h> /* the Socket:: constants */
#ifdef __linux__
#include <sys/sendfile.h>
#elif defined(__FreeBSD__)
#include <sys/uio.h>   /* sendfile */
#endif
#include <netinet/in.h>
#include <arpa/inet.h>   /* inet_pton: Addrinfo.tcp of a numeric address */
#include <netinet/tcp.h>
/* (not every libc has these: Windows, WASI and a bare newlib have neither,
   and their constants are left out of the table where so) */
#if !defined(_WIN32) && !defined(__wasi__) && (!defined(__has_include) || __has_include(<netinet/udp.h>))
#include <netinet/udp.h>   /* UDP_CORK */
#endif
#if !defined(_WIN32) && !defined(__wasi__) && (!defined(__has_include) || __has_include(<net/if.h>))
#include <net/if.h>   /* the IFF_ flags and IFNAMSIZ of Socket's constants */
#endif
#ifdef __APPLE__
/* TCPS_CLOSED / TCPS_LISTEN for the socket read probe. macOS's SDK has
   netinet/tcp_fsm.h and iOS's does not; the two states are XNU's on both. */
#if defined(__has_include)
#  if __has_include(<netinet/tcp_fsm.h>)
#    include <netinet/tcp_fsm.h>
#  endif
#endif
#ifndef TCPS_CLOSED
#  define TCPS_CLOSED 0
#endif
#ifndef TCPS_LISTEN
#  define TCPS_LISTEN 1
#endif
#endif
#if defined(__FreeBSD__) || defined(__NetBSD__)
#include <netinet/tcp_fsm.h>   /* TCPS_CLOSED / TCPS_LISTEN for the socket read probe */
#endif
#include <sys/un.h>
#include <netdb.h>  /* gai_strerror for Socket::ResolutionError */
#include <sys/time.h> /* utimes() for File.utime */
#include <errno.h>
#include <limits.h>  /* INT_MAX for the socket int arguments */
#ifndef PIPE_BUF
#define PIPE_BUF 512   /* POSIX's least (_POSIX_PIPE_BUF), for a target whose headers name none (MinGW) */
#endif
#include <fcntl.h>   /* fcntl flags for #close_on_exec?, #fcntl */
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__FreeBSD__) && !defined(__OpenBSD__) && !defined(__NetBSD__)
#include <stdio_ext.h> /* __fpurge, for the stream a #reopen moves */
#endif
#include <poll.h>    /* POLLIN for the socket read park */
#ifdef SP_THREADS
#include <sched.h>   /* sched_yield, for a use that waits out a #reopen */
#endif
#include <time.h>
#if defined(__NetBSD__)
/* NetBSD's fileno macro reads its argument twice: fileno(sp_io_use(f))
   would take two uses */
#undef fileno
#endif

/* Per-call "do not block" for send(2). Linux honours it; Darwin and the BSDs
   accept the flag and sleep anyway once the send buffer is full, which is why
   sp_sock_room below exists. Where the flag is missing entirely it is 0 and
   the room cap carries the socket on its own. */
#ifdef MSG_DONTWAIT
#define SP_MSG_DONTWAIT MSG_DONTWAIT
#else
#define SP_MSG_DONTWAIT 0
#endif

/* Bytes the send buffer can take right now, or -1 when the kernel will not
   say. Capping a send at this is what keeps a blocking socket's write out of
   the kernel's sleep: poll(POLLOUT) answers "there is room", not "there is
   room for all of n", so a 64 KB write into a nearly full buffer blocks even
   though the descriptor was reported writable. */
static long sp_sock_room(int fd) {
  int capacity = 0, queued = 0;
  socklen_t len = sizeof capacity;
  if (getsockopt(fd, SOL_SOCKET, SO_SNDBUF, &capacity, &len) != 0 || capacity <= 0) return -1;
#if defined(SO_NWRITE)          /* Darwin: bytes not yet handed to the peer */
  len = sizeof queued;
  if (getsockopt(fd, SOL_SOCKET, SO_NWRITE, &queued, &len) != 0) return -1;
#elif (defined(__NetBSD__) || defined(__FreeBSD__)) && defined(FIONSPACE)   /* the free space itself */
  int space = 0;
  if (ioctl(fd, FIONSPACE, &space) != 0) return -1;
  if (space <= 0) {
    /* writable with no room: shut down for writing, or in error. The park
       returns at once for such a socket, and send is what raises. */
    struct pollfd wp; wp.fd = fd; wp.events = POLLOUT; wp.revents = 0;
    if (poll(&wp, 1, 0) > 0) return -1;
  }
  queued = capacity - space;
#elif defined(TIOCOUTQ)         /* Linux (SIOCOUTQ): same question, via ioctl */
  if (ioctl(fd, TIOCOUTQ, &queued) != 0) return -1;
#else
  return -1;
#endif
  long room = (long)capacity - (long)queued;
  return room > 0 ? room : 0;
}

/* Provided by the generated TU / libspinel_rt.a. */
extern void *sp_gc_alloc(size_t sz, void (*fin)(void *), void (*scn)(void *));
extern SP_NORETURN void sp_raise_cls(const char *cls, const char *msg);
extern const char *sp_errno_class_name(int e);   /* lib/sp_exc.c: the Errno:: class for a C errno */
extern const char *sp_sprintf(const char *fmt, ...);

typedef struct sp_io_timeout {
  sp_RbVal value;
  double seconds;
} sp_io_timeout;

static void sp_io_timeout_scan(void *p) {
  sp_mark_rbval(((sp_io_timeout *)p)->value);
}

/* The three standard streams are static handles (sp_StaticFile), no GC
   object, so no scan reads them: what one points at is marked here, from
   the time a timeout or a reopen gives it a heap object or String
   (sp_io_static_stream_rooted installs the hook then). A path or a mode
   that is still the literal of the handle carries the tag of SPL, which
   sp_mark_string reads as no heap String. */
static void sp_io_mark_static_stream(sp_File *f) {
  sp_gc_mark(SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE));
  sp_mark_string(f->path);
  sp_mark_string(f->mode);
}

static sp_File *sp_io_console_f;   /* IO.console's File (sp_io_console), or NULL */
static void sp_io_mark_static_streams(void) {
  sp_io_mark_static_stream(sp_io_stdout());
  sp_io_mark_static_stream(sp_io_stderr());
  sp_io_mark_static_stream(sp_io_stdin());
  sp_File *con = SP_ATOMIC_LOAD(&sp_io_console_f, __ATOMIC_ACQUIRE);
  if (con) sp_gc_mark(con);
}

/* ...called before a store into a handle that may be static (the lead byte
   of sp_StaticFile). */
static void sp_io_static_stream_rooted(sp_File *f) {
  if (((const unsigned char *)f)[-1] == 0xff)
    SP_ATOMIC_STORE(&sp_gc_mark_static_streams_hook, sp_io_mark_static_streams, __ATOMIC_RELEASE);
}

sp_RbVal sp_File_timeout(sp_File *f) {
  if (f && f->mode && (strcmp(f->mode, "stat") == 0 || strcmp(f->mode, "lstat") == 0))
    sp_raise_cls("NoMethodError", "undefined method 'timeout' for an instance of File::Stat");
  sp_io_timeout *timeout = f ? SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE) : NULL;
  return timeout ? timeout->value : sp_box_nil();
}

double sp_io_timeout_seconds(sp_File *f) {
  sp_io_timeout *timeout = f ? SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE) : NULL;
  if (!timeout) return -1.0;
  if (timeout->value.tag == SP_TAG_BOOL)
    sp_raise_cls("TypeError", "can't convert FalseClass into time interval");
  return timeout->seconds;
}

sp_File *sp_io_set_timeout(sp_File *f, sp_RbVal value, double seconds) {
  SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(value);
  if (!f) sp_raise_cls("IOError", "uninitialized stream");
  sp_io_timeout *timeout = NULL;
  SP_GC_ROOT(timeout);
  if (value.tag != SP_TAG_NIL) {
    timeout = (sp_io_timeout *)sp_gc_alloc(sizeof(*timeout), NULL, sp_io_timeout_scan);
    timeout->value = value;
    timeout->seconds = seconds;
  }
  sp_gc_wb(f);
  sp_io_static_stream_rooted(f);
  SP_ATOMIC_STORE(&f->timeout, timeout, __ATOMIC_RELEASE);
  return f;
}

static double sp_io_monotonic(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static double sp_io_deadline(sp_File *f) {
  double seconds = sp_io_timeout_seconds(f);
  return seconds < 0.0 ? -1.0 : sp_io_monotonic() + seconds;
}

/* The finalizer honors autoclose: an IO whose fd the program disowned
   (io.autoclose = false after wrapping the fd itself) flushes and abandons
   the FILE rather than closing the caller's descriptor -- the FILE structure
   leaks, which is the price of libc having no fdclose(3); the for_fd
   autoclose:false path wraps a dup(2) instead and never pays it (#4208). */
static void sp_io_wbuf_list_del_locked(sp_File *f);
static void sp_io_wbuf_drain_raw(FILE *fp, const char *wb, size_t wlen, int nonblock_only);
static sp_File *sp_io_wbuf_exit_cur = NULL;

static void sp_File_fin(void *p) {
  sp_File *f = (sp_File *)p;
  free(f->rbuf); f->rbuf = NULL;   /* still there only on a handle never closed (sp_io_rbuf_release) */
  if (SP_ATOMIC_LOAD(&f->wbuf_listed, __ATOMIC_ACQUIRE))
    sp_io_wbuf_list_del_locked(f);
  while (SP_UNLIKELY(SP_ATOMIC_LOAD(&sp_io_wbuf_exit_cur, __ATOMIC_ACQUIRE) == f)) {
#ifdef SP_THREADS
    sched_yield();
#endif
  }
  if (f->wbuf) {
    char *wb = f->wbuf;
    size_t wlen = f->wlen;
    f->wbuf = NULL; f->wlen = 0;
    if (wlen && f->fp && !f->closed)
      sp_io_wbuf_drain_raw(f->fp, wb, wlen, 1);
    free(wb);
  }
  if (!f->fp || f->closed) return;   /* closed: the FILE is the shared sentinel */
  if (f->no_autoclose && !f->fno_plus1) { fflush(f->fp); f->fp = NULL; return; }
  fclose(f->fp); f->fp = NULL;
}
static void sp_File_scan(void *p) { sp_File *f = (sp_File *)p; if (f->path) sp_mark_string(f->path); if (f->mode) sp_mark_string(f->mode); sp_io_timeout *timeout = SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE); if (timeout) sp_gc_mark(timeout); }

/* The two-argument form is the permission form with CRuby's default bits:
   the same mode scan (which refuses "rx"), O_CLOEXEC, and the errno-named
   error, rather than fopen's looser mode and a flat ENOENT. */
sp_File *sp_File_open(const char *path, const char *mode) { sp_file_path_nil(path);
  return sp_File_open_perm(path, mode ? mode : "r", sp_oint_nil());
}

#if !defined(__linux__) && !defined(_WIN32)
static int sp_io_set_cloexec(int fd) {
  int fl = fcntl(fd, F_GETFD);
  if (fl < 0) return -1;
  return (fl & FD_CLOEXEC) ? 0 : fcntl(fd, F_SETFD, fl | FD_CLOEXEC);
}
#endif

/* Without pipe2 (macOS, the BSDs) a pipe's close-on-exec flag is set
   after pipe(), and a child another worker forked in between kept the ends
   past its exec: a `system` whose child it was waited on that child's
   error pipe until the other child exited (#4528's test hung on macOS).
   The threaded build holds one lock around the pipe and its flags, and
   around a fork that execs (sp_fork_exec_lock), so no fork falls in
   between. The child does not unlock: it execs or exits. */
#if !defined(__linux__) && !defined(_WIN32) && defined(SP_THREADS)
#include <pthread.h>
static pthread_mutex_t sp_cloexec_mu = PTHREAD_MUTEX_INITIALIZER;
void sp_fork_exec_lock(void) { sp_mutex_rt_lock(&sp_cloexec_mu); }
void sp_fork_exec_unlock(void) { sp_mutex_rt_unlock(&sp_cloexec_mu); }
#else
void sp_fork_exec_lock(void) {}
void sp_fork_exec_unlock(void) {}
#endif

/* Returns 0 on success, -1 on error with errno set. Both ends are
   close-on-exec, as CRuby's are; without pipe2, under sp_fork_exec_lock. */
int sp_io_make_pipe(int fds[2]) {
#if defined(__linux__)
  return pipe2(fds, O_CLOEXEC);
#elif defined(_WIN32)
  return pipe(fds);
#else
  sp_fork_exec_lock();
  if (pipe(fds) != 0) { sp_fork_exec_unlock(); return -1; }
  if (sp_io_set_cloexec(fds[0]) != 0 || sp_io_set_cloexec(fds[1]) != 0) {
    int e = errno;
    close(fds[0]);
    close(fds[1]);
    sp_fork_exec_unlock();
    errno = e;
    return -1;
  }
  sp_fork_exec_unlock();
  return 0;
#endif
}

/* A descriptor the runtime opens for itself, moved to sp_fd_floor or above, so
   that the program keeps the low numbers: a worker opens its own at its first
   wait, and one on a number the program had just closed made IO.for_fd of that
   number raise ArgumentError (Errno::EBADF in CRuby). It keeps its number where
   the descriptor limit is lower. */
int sp_fd_floor = 100;
int sp_fd_up(int fd) {
#ifdef F_DUPFD_CLOEXEC
  int up = sp_fd_floor && fd >= 0 ? fcntl(fd, F_DUPFD_CLOEXEC, sp_fd_floor) : -1;
  if (up >= 0) { close(fd); return up; }
#endif
  return fd;
}

/* The pipe IO.pipe makes, or CRuby's error for one the system refuses
   (Errno::EMFILE at the descriptor limit): the generated code and sp_io_pipe
   read the descriptors only after this returns. */
void sp_io_pipe_or_raise(int fds[2]) {
  if (sp_io_make_pipe(fds) != 0) {
    int e = errno;
    sp_raise_cls(sp_errno_class_name(e), strerror(e));
  }
}

/* IO.pipe end: wrap a raw pipe fd in a GC-managed sp_File so the
   sp_File_* I/O ops work on it. Same finalizer/scan as sp_File_open. */
/* owns_fd: the descriptor is this handle's to release when fdopen fails --
   true for one open(2) or pipe(2) just made, false for IO.for_fd, whose fd
   belongs to the program (closing its stdout on a bad mode lost the output). */
static sp_File *sp_io_fdopen_try(int fd, const char *mode, int owns_fd) {SP_GC_ROOT_STR(mode);
  sp_File *f = (sp_File *)sp_gc_alloc(sizeof(sp_File), sp_File_fin, sp_File_scan);
  f->fp = fdopen(fd, mode ? mode : "r");
  if (!f->fp) {
    if (owns_fd) close(fd);
    return NULL;
  }
  f->path = NULL;
  f->mode = mode;
  f->lineno = 0;
  return f;
}
sp_File *sp_io_fdopen_ex(int fd, const char *mode, int owns_fd) {
  sp_File *f = sp_io_fdopen_try(fd, mode, owns_fd);
  if (!f) sp_raise_cls("IOError", "fdopen failed");
  return f;
}
sp_File *sp_io_fdopen(int fd, const char *mode) { return sp_io_fdopen_ex(fd, mode, 1); }

/* When the -1 a socket helper of lib/sp_net.c answered was a lookup that
   failed, CRuby's Socket::ResolutionError: `what` and the resolver's text,
   as CRuby words it. Otherwise it returns, and the caller raises the Errno
   the socket call left. */
static void sp_sock_raise_if_unresolved(const char *what) {
  extern int sp_net_take_resolution_error(void);
  extern SP_NORETURN void sp_raise_resolution_error(int code, const char *msg);
  int rc = sp_net_take_resolution_error();
  if (rc != 0) sp_raise_resolution_error(rc, sp_sprintf("%s: %s", what, gai_strerror(rc)));
}

/* BasicSocket.do_not_reverse_lookup: true unless the program changes it; a
   socket takes it when it is made, and keeps its own copy after that */
sp_bool sp_sock_dnrl_default = 1;

/* Counts external descriptor handoffs (spawn, fork, SCM_RIGHTS) that may
   have shared a descriptor's open file description with another process.
   Starts at 1 so 0 marks handles whose open file may already be shared. */
static unsigned int sp_io_child_fds_gen = 1u;
/* Counts every event (child spawn, fcntl F_SETFL clear, ioctl FIONBIO,
   fluxpinel exec) that may have cleared O_NONBLOCK on a descriptor. A handle
   that cached its O_NONBLOCK flag under an older count asks again. */
static unsigned int sp_io_nb_clear_gen;

/* O_NONBLOCK belongs to the open file, which the handles on a dup of a
   descriptor share: each F_GETFL, F_SETFL, read(2), F_SETFL sequence (the
   macOS FIFO probe, sp_io_nb_begin to sp_io_nb_end) holds the writer lock
   (sp_io_nb_lock), so a read(2) that set the flag sees it until it returns;
   so does sp_sock_accept's set of the flag and its first accept(2), and
   sp_process_give_blocking's clear of the flag on a spawn's descriptors (sp_process.c).
   Connected stream sockets with own_buf keep O_NONBLOCK set, so write_nonblock
   on platforms without send(MSG_DONTWAIT) takes one per-worker cacheline-padded
   stripe (sp_io_nb_rdlock), while writers take all stripes in ascending order
   (sp_io_nb_lock: 1 stripe on Linux where send(MSG_DONTWAIT) handles socket
   write_nonblock directly, 32 stripes on macOS and the BSDs). Lock-ordering
   invariant: a thread holding a reader stripe via sp_io_nb_rdlock must never
   call sp_io_nb_lock. */
#ifdef SP_THREADS
#if defined(__linux__) && defined(MSG_DONTWAIT)
#define SP_IO_NB_STRIPES 1
#else
#define SP_IO_NB_STRIPES 32
#endif
typedef union {
  pthread_mutex_t mu;
  char pad[128];
} sp_io_nb_stripe;
static sp_io_nb_stripe sp_io_nb_stripes[SP_IO_NB_STRIPES] = {
#if SP_IO_NB_STRIPES == 1
  { .mu = PTHREAD_MUTEX_INITIALIZER },
#else
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
  { .mu = PTHREAD_MUTEX_INITIALIZER }, { .mu = PTHREAD_MUTEX_INITIALIZER },
#endif
};
#if SP_IO_NB_STRIPES > 1
static unsigned int sp_io_nb_next_stripe = 0;
static SP_TLS int sp_io_nb_my_stripe = -1;
#endif
static inline int sp_io_nb_rdlock(void) {
#if SP_IO_NB_STRIPES == 1
  sp_mutex_rt_lock(&sp_io_nb_stripes[0].mu);
  return 0;
#else
  int s = sp_io_nb_my_stripe;
  if (s < 0) {
    s = (int)(SP_ATOMIC_FETCH_ADD(&sp_io_nb_next_stripe, 1u, __ATOMIC_RELAXED) % SP_IO_NB_STRIPES);
    sp_io_nb_my_stripe = s;
  }
  sp_mutex_rt_lock(&sp_io_nb_stripes[s].mu);
  return s;
#endif
}
static inline void sp_io_nb_rdunlock(int s) {
  sp_mutex_rt_unlock(&sp_io_nb_stripes[s].mu);
}
#endif
void sp_io_nb_lock(void) {
#ifdef SP_THREADS
  for (int i = 0; i < SP_IO_NB_STRIPES; i++) sp_mutex_rt_lock(&sp_io_nb_stripes[i].mu);
#endif
}
void sp_io_nb_unlock(void) {
#ifdef SP_THREADS
  for (int i = SP_IO_NB_STRIPES - 1; i >= 0; i--) sp_mutex_rt_unlock(&sp_io_nb_stripes[i].mu);
#endif
}

/* Pack (sp_io_nb_clear_gen, nonblock state) into one atomic word so readers
   and writers observe a single coherent (generation, state) pair. */
#define SP_WNB_STATE_MASK 3u
#define SP_WNB_GEN_MASK   0x3fffffffu
#define SP_WNB_PACK(gen, st) ((((unsigned int)(gen) & SP_WNB_GEN_MASK) << 2) | ((unsigned int)(st) & SP_WNB_STATE_MASK))
#define SP_WNB_STATE(v)   ((unsigned int)(v) & SP_WNB_STATE_MASK)
#define SP_WNB_GEN(v)     (((unsigned int)(v) >> 2) & SP_WNB_GEN_MASK)
static inline int sp_io_wnb_is_nb(const sp_File *f) {
  return SP_WNB_STATE(SP_ATOMIC_LOAD(&f->wnb_gen, __ATOMIC_ACQUIRE)) == 1u;
}

/* True while this process created the handle's open file description and
   no spawn, fork, or SCM_RIGHTS send has occurred since. When false,
   another process may clear O_NONBLOCK asynchronously without bumping
   sp_io_nb_clear_gen, so the wnb_gen cache must not be trusted. */
static inline int sp_io_fd_exclusive(const sp_File *f) {
  unsigned int wg = f->wown_gen;
  return wg != 0u && wg == SP_ATOMIC_LOAD(&sp_io_child_fds_gen, __ATOMIC_ACQUIRE);
}

/* A handle with own_buf: whether its descriptor is O_NONBLOCK. Caller holds a
   reader stripe (sp_io_nb_rdlock), so neither a concurrent writer (sp_process_give_blocking,
   fcntl F_SETFL, ioctl FIONBIO) nor a transient sp_io_nb_begin/end toggle can
   change O_NONBLOCK or sp_io_nb_clear_gen during the probe. */
static int sp_io_own_nb_locked(sp_File *f, int fd) {
  if (!sp_io_fd_exclusive(f)) {
    int fl = fcntl(fd, F_GETFL);
    return fl >= 0 && (fl & O_NONBLOCK) != 0;
  }
  unsigned int gen = SP_ATOMIC_LOAD(&sp_io_nb_clear_gen, __ATOMIC_ACQUIRE) & SP_WNB_GEN_MASK;
  unsigned int v = SP_ATOMIC_LOAD(&f->wnb_gen, __ATOMIC_ACQUIRE);
  unsigned int st = SP_WNB_STATE(v);
  if (st == 1u && SP_WNB_GEN(v) == gen) return 1;
  if (st == 2u) return 0;
  int fl = fcntl(fd, F_GETFL);
  unsigned int nst = (fl >= 0 && (fl & O_NONBLOCK)) ? 1u : 2u;
  unsigned int nv = SP_WNB_PACK(gen, nst);
  SP_ATOMIC_CAS(&f->wnb_gen, &v, nv, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
  return nst == 1u;
}

/* Unlocked entry point for callers that do not hold a stripe: fast-path hits
   read the packed atomic cache without locking, and misses take a stripe so
   probing and publishing are synchronized with flag writers. */
static int sp_io_own_nb(sp_File *f, int fd) {
  if (sp_io_fd_exclusive(f)) {
    unsigned int gen = SP_ATOMIC_LOAD(&sp_io_nb_clear_gen, __ATOMIC_ACQUIRE) & SP_WNB_GEN_MASK;
    unsigned int v = SP_ATOMIC_LOAD(&f->wnb_gen, __ATOMIC_ACQUIRE);
    unsigned int st = SP_WNB_STATE(v);
    if (st == 1u && SP_WNB_GEN(v) == gen) return 1;
    if (st == 2u) return 0;
  }
#ifdef SP_THREADS
  int stripe = sp_io_nb_rdlock();
#endif
  int nb = sp_io_own_nb_locked(f, fd);
#ifdef SP_THREADS
  sp_io_nb_rdunlock(stripe);
#endif
  return nb;
}

/* SPINEL_SOCK_STDIO=1 keeps every socket and pipe on the stdio read side. */
static int sp_io_stdio_forced(void) {
  static int stdio = -1;
  if (stdio < 0) { const char *e = getenv("SPINEL_SOCK_STDIO"); stdio = e && *e && *e != '0'; }
  return stdio;
}

/* A connected stream socket, TCP or Unix, reads through its own buffer on a
   non-blocking descriptor; a listening socket and a datagram socket keep the
   stdio read side. */
static int sp_io_sock_takes_own_buf(int fd) {
  if (sp_io_stdio_forced()) return 0;
  int type = 0; socklen_t tl = sizeof type;
  if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &tl) != 0 || type != SOCK_STREAM) return 0;
  struct sockaddr_storage ss; socklen_t sl = sizeof ss;
  if (getsockname(fd, (struct sockaddr *)&ss, &sl) != 0) return 0;
  if (ss.ss_family != AF_INET && ss.ss_family != AF_INET6 && ss.ss_family != AF_UNIX) return 0;
  sl = sizeof ss;
  return getpeername(fd, (struct sockaddr *)&ss, &sl) == 0;
}

/* A handle made over a descriptor someone else holds (IO.for_fd, IO.new):
   when it is a connected stream socket, the handle reads and writes as the
   socket's own handle does. Its descriptor may share a non-blocking open
   file with that handle, where stdio would read EAGAIN as the end of file
   and drop a write that cannot finish. The flag is left as it is: the
   descriptor may be a child's too. A pipe's read end reads as IO.pipe's
   does when its descriptor is non-blocking already, IO.pipe's own reader
   among them; a blocking one keeps stdio, as before. */
void sp_io_take_own_buf(sp_File *f) {
  int fd = fileno(f->fp);
  if (sp_io_sock_takes_own_buf(fd)) {
    f->own_buf = SP_OWN_SOCK;
    f->wstream = 1;
    (void)sp_io_own_nb(f, fd);
    return;
  }
  struct stat st;
  int fl;
  if (sp_io_stdio_forced() || fstat(fd, &st) != 0 || !S_ISFIFO(st.st_mode)) return;
  if ((fl = fcntl(fd, F_GETFL)) < 0 || (fl & O_ACCMODE) != O_RDONLY || !(fl & O_NONBLOCK)) return;
  f->own_buf = SP_OWN_PIPE;
  (void)sp_io_own_nb(f, fd);
}

/* IO.pipe's read end is O_NONBLOCK, as CRuby's is, and reads through a
   buffer of its own: a read(n) that finds part of n parks for the rest in
   the runtime instead of sleeping in read(2) inside fread, where a
   collection another thread started waited on this worker while the writer
   that would finish the read stood at the safepoint. The write end is a
   separate open file and keeps its own flag (sp_sock_write). */
/* The write end of IO.pipe: sync in CRuby, so a write reaches the
   descriptor at once and a reader (or an IO.select on it) sees it without a
   flush (#4263). Its open file is the program's own (wown). */
sp_File *sp_io_pipe_writer(int fd) {
  sp_File *f = sp_io_fdopen(fd, SPL("w"));
  if (f) {
    f->sync_on = 1; setvbuf(f->fp, NULL, _IONBF, 0); f->wown = 1;
    f->wown_gen = SP_ATOMIC_LOAD(&sp_io_child_fds_gen, __ATOMIC_ACQUIRE);   /* made before any child had it */
    SP_ATOMIC_STORE(&f->wnb_gen, 0, __ATOMIC_RELAXED);
  }
  return f;
}
sp_File *sp_io_pipe_reader(int fd) {
  sp_File *f = sp_io_fdopen(fd, SPL("r"));
  if (!f || sp_io_stdio_forced()) return f;
  unsigned int cgen = SP_ATOMIC_LOAD(&sp_io_child_fds_gen, __ATOMIC_ACQUIRE);
  unsigned int gen = SP_ATOMIC_LOAD(&sp_io_nb_clear_gen, __ATOMIC_ACQUIRE);
  int fl = fcntl(fd, F_GETFL);
  if (fl < 0 || (!(fl & O_NONBLOCK) && fcntl(fd, F_SETFL, fl | O_NONBLOCK) != 0)) return f;
  f->own_buf = SP_OWN_PIPE;
  f->wown_gen = cgen;
  SP_ATOMIC_STORE(&f->wnb_gen, SP_WNB_PACK(gen, 1), __ATOMIC_RELEASE);
  return f;
}

/* Wrap a socket fd (#2922). The FILE* serves the buffered READ side (gets and
   friends need lookahead); every write bypasses stdio straight to write(2) --
   see sp_sock_write below -- so a response is on the wire immediately, like
   CRuby sockets' sync = true default. `kind` lands in ->mode for #class.
   The caller raises for a -1 before the call. NULL when fdopen fails,
   with the descriptor closed when owns_fd is set (false for a for_fd
   descriptor, as for sp_io_fdopen_ex); the caller raises. */
static sp_File *sp_io_fdopen_sock_try(int fd, const char *kind, int owns_fd) {SP_GC_ROOT_STR(kind);
  /* The scheduler-aware accept/connect helpers may hand us a non-blocking
     fd; the stdio read side must BLOCK (fgets treats EAGAIN as EOF), so
     clear O_NONBLOCK. Green threads still yield: every read entry point
     parks on sp_io_wait_readable below before touching the stream. A
     handle with its own buffer has no stdio read side and keeps
     O_NONBLOCK: its reads park on EAGAIN (sp_io_rbuf_fill). */
  int own = sp_io_sock_takes_own_buf(fd);
  sp_File *f = (sp_File *)sp_gc_alloc(sizeof(sp_File), sp_File_fin, sp_File_scan);
  f->fp = fdopen(fd, "r+");
  if (!f->fp) {
    if (owns_fd) close(fd);
    return NULL;
  }
  unsigned int cgen = owns_fd ? SP_ATOMIC_LOAD(&sp_io_child_fds_gen, __ATOMIC_ACQUIRE) : 0u;
  unsigned int gen = SP_ATOMIC_LOAD(&sp_io_nb_clear_gen, __ATOMIC_ACQUIRE);
  int nb_ok = 0;
  {
    int fl = fcntl(fd, F_GETFL);
    if (fl >= 0) {
      if (own) nb_ok = (fl & O_NONBLOCK) || fcntl(fd, F_SETFL, fl | O_NONBLOCK) == 0;
      else fcntl(fd, F_SETFL, fl & ~O_NONBLOCK);
    }
  }
  f->path = NULL;
  f->mode = kind;
  f->lineno = 0;
  f->is_sock = 1; f->rev_lookup = !sp_sock_dnrl_default;
  if (own) {
    f->own_buf = SP_OWN_SOCK; f->wstream = 1;
    f->wown_gen = cgen;
    SP_ATOMIC_STORE(&f->wnb_gen, SP_WNB_PACK(gen, nb_ok ? 1 : 2), __ATOMIC_RELEASE);
  }
  return f;
}
sp_File *sp_io_fdopen_sock(int fd, const char *kind) {
  sp_File *f = sp_io_fdopen_sock_try(fd, kind, 1);
  if (!f) sp_raise_cls("IOError", "fdopen failed");
  return f;
}

/* Park the calling green thread until the handle has readable data, so a
   blocking fgets/fread does not pin its worker while the peer is idle. A
   no-op when stdio already buffered data (waiting then would stall on the
   WIRE while the answer sits in the buffer), and in the single-threaded
   build.

   WHICH handles: the ones whose read can block indefinitely. This was the
   socket path and asked `is_sock`, so a PIPE went straight into fread and
   blocked its OS worker in the kernel -- and the thread that would write to
   that pipe is often a green thread on the very same worker, so it had
   nowhere to run: two threads passing a byte back and forth never completed
   on SPINEL_WORKERS=1 (#4307). A character device (a tty, /dev/urandom) is
   the same shape. A regular file is always ready and pays only the one
   fstat, once per handle. */
/* A thread reading or writing a handle's descriptor while another thread
   closes it (#4546's shape: a connection's two pumps, either of which may
   close both ends). The close used to fclose at once, and a reader that had
   loaded the FILE just before it then read the freed FILE's buffer pointers,
   or called read(2) on a descriptor number the next accept or open had
   already been given. So the reads and writes that go to the descriptor
   take a use of the handle around it (sp_io_use .. sp_io_unuse); the close
   marks the handle, and the FILE is released by whichever of the closer
   and those users leaves last. A use spans no park but accept's, which the
   close cancels: a parked thread is woken by the close (sp_sched_ev_forget)
   and re-tests the closed flag. */
#define SP_IO_CLOSING 0x80000000u
#define SP_IO_RETIRED 0x40000000u   /* with CLOSING: the FILE is released */
#define SP_IO_REOPENING 0x20000000u /* with both: a #reopen is giving it a new one */
/* (alone, on an open handle: a #reopen is changing its stream's mode) */
/* A use parked in an accept (sp_sock_accept) is counted here too, beside its
   use: it reads the descriptor's number alone, never the stream, so a
   #reopen need not wait for it, as CRuby's does not: the accept then fails
   on what the number holds. The count stops short of its field's top, so
   it never carries into the flags: an accept past it parks as a plain use,
   which a #reopen waits for. */
#define SP_IO_PARKED_ONE 0x80000u
#define SP_IO_PARKED_MASK 0x1ff80000u
#define SP_IO_USE_MASK 0x7ffffu
/* The uses word, once no #reopen is changing the mode of the open handle's
   stream (sp_File_reopen holds it for the freopen, which may free the
   stream): a use or a close waits that out, and takes whichever stream it
   leaves. The wait reaches no safepoint, as the reopen reaches none while it
   holds the handle. Without the threaded runtime no other thread runs
   meanwhile. */
static unsigned int sp_io_uses_settled(sp_File *f) {
  unsigned int u = SP_ATOMIC_LOAD(&f->uses, __ATOMIC_RELAXED);
#ifdef SP_THREADS
  while ((u & (SP_IO_REOPENING | SP_IO_CLOSING)) == SP_IO_REOPENING) {
    sched_yield();
    u = SP_ATOMIC_LOAD(&f->uses, __ATOMIC_RELAXED);
  }
#endif
  return u;
}
/* The stream, with a use taken; NULL when a close has begun. */
static FILE *sp_io_try_use(sp_File *f) {
  /* (each value tried is settled and checked: one the CAS hands back may
     carry a reopen's hold or a close begun meanwhile) */
  for (unsigned int u = sp_io_uses_settled(f);;) {
    if (u & SP_IO_CLOSING) return NULL;
    if (u & SP_IO_REOPENING) { u = sp_io_uses_settled(f); continue; }
    if (SP_ATOMIC_CAS(&f->uses, &u, u + 1, 1, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) break;
  }
  return SP_ATOMIC_LOAD(&f->fp, __ATOMIC_RELAXED);
}
/* The same, raising CRuby's IOError for a close from another thread. */
static FILE *sp_io_use(sp_File *f) {
  FILE *fp = sp_io_try_use(f);
  if (!fp) sp_raise_cls("IOError", "stream closed in another thread");
  return fp;
}
static void sp_io_rbuf_release(sp_File *f);
static void sp_io_wbuf_release(sp_File *f);
static char *sp_io_wbuf_take(sp_File *f, size_t *len_out);
/* Release the FILE of a closed handle: from here on the handle carries the
   /dev/null sentinel (see sp_File.closed). */
static int sp_io_retire(sp_File *f) {
  FILE *fp = SP_ATOMIC_LOAD(&f->fp, __ATOMIC_RELAXED);
  sp_io_rbuf_release(f);
  size_t wlen = 0;
  char *wb = sp_io_wbuf_take(f, &wlen);
  /* a handle whose stream a failed freopen took already carries the
     sentinel (sp_File_reopen), released last by an accept parked on it:
     there is nothing left to release */
  if (fp == sp_io_closed_sentinel()) { free(wb); return 0; }
  if (wb && wlen) sp_io_wbuf_drain_raw(fp, wb, wlen, 1);
  free(wb);
  SP_ATOMIC_STORE(&f->fp, sp_io_closed_sentinel(), __ATOMIC_RELAXED);
  /* autoclose=false on an IO that wraps the fd itself: flush and abandon
     the FILE (see sp_File_fin); a for_fd wrapper holds a dup, so its
     fclose never reaches the caller's descriptor (#4208) */
  if (f->no_autoclose && !f->fno_plus1) { fflush(fp); return 0; }
  return fclose(fp) == 0 ? 0 : -1;
}
/* Drop a use. The last one out of a closed handle releases the FILE and
   answers fclose's result; errno is the caller's to keep. */
static int sp_io_retired(sp_File *f) {
  int r = sp_io_retire(f);
  /* only now may #reopen give the handle a new stream (sp_File_reopen) */
  SP_ATOMIC_STORE(&f->uses, SP_IO_CLOSING | SP_IO_RETIRED, __ATOMIC_RELEASE);
  return r;
}
static int sp_io_unuse(sp_File *f) {
  return SP_ATOMIC_SUB_FETCH(&f->uses, 1, __ATOMIC_ACQ_REL) == SP_IO_CLOSING ? sp_io_retired(f) : 0;
}

/* A use of the handle's stream for a caller outside this file (a spawn's flush,
   sp_process.c): the stream, or NULL for a handle whose close has begun.
   sp_io_release drops it, and releases the FILE if a close came meanwhile. */
FILE *sp_io_hold(sp_File *f) { return f ? sp_io_try_use(f) : NULL; }
void sp_io_release(sp_File *f) { sp_io_unuse(f); }
#ifdef SP_THREADS
/* (declared in sp_io.h, with what the runtime without threads has for them) */
FILE *sp_io_enter(sp_File *f) {
  unsigned int u = SP_ATOMIC_LOAD(&f->uses, __ATOMIC_RELAXED);
  if (SP_UNLIKELY(u & (SP_IO_CLOSING | SP_IO_REOPENING)) ||
      SP_UNLIKELY(!SP_ATOMIC_CAS(&f->uses, &u, u + 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))) return sp_io_use(f);
  return SP_ATOMIC_LOAD(&f->fp, __ATOMIC_RELAXED);
}
void sp_io_leave(sp_File *f) {
  /* (sp_io_unuse, with errno looked up for the release of the FILE alone) */
  if (SP_UNLIKELY(SP_ATOMIC_SUB_FETCH(&f->uses, 1, __ATOMIC_ACQ_REL) == SP_IO_CLOSING)) {
    int e = errno;
    sp_io_retired(f);
    errno = e;
  }
}
#endif

int sp_io_readiness_fd(sp_File *f, int *buffered) {
  FILE *fp = sp_io_use(f);
  int fd = fileno(fp);
  if (buffered) *buffered = sp_io_pending(f) > 0;
  sp_io_unuse(f);
  return fd;
}

/* Can this handle's I/O block indefinitely? Asked once per handle, from an
   fstat on first use: a FIFO, a socket and a character device can; a regular
   file is always ready. A handle closed before it was ever asked answers yes,
   so the caller goes on to the park or the use that raises. */
static int sp_io_parkable(sp_File *f) {
  unsigned char k = SP_ATOMIC_LOAD(&f->park, __ATOMIC_RELAXED);
  if (!k) {
    FILE *fp = sp_io_try_use(f);
    if (!fp) return 1;
    struct stat st;
    int pfd = fileno(fp);
    k = (f->is_sock ||
         (pfd >= 0 && fstat(pfd, &st) == 0 &&
          (S_ISFIFO(st.st_mode) || S_ISSOCK(st.st_mode) || S_ISCHR(st.st_mode)))) ? 2 : 1;
    sp_io_unuse(f);
    SP_ATOMIC_STORE(&f->park, k, __ATOMIC_RELAXED);
  }
  return k == 2;
}

/* Does a read(2) of this handle run under the stream's lock? A regular file
   that holds bytes: one of size 0 can be regular by its mode and still wait,
   as /proc/kmsg does. */
static int sp_io_read_locks(sp_File *f) {
  if (sp_io_parkable(f)) return 0;
  struct stat st;
  FILE *fp = sp_io_use(f);
  int holds = fstat(fileno(fp), &st) == 0 && st.st_size > 0;
  sp_io_unuse(f);
  return holds;
}

#define SP_IO_TIMED_OUT "Blocking operation timed out!"
#define SP_SOCK_TIMED_OUT "Timed out waiting for IO to become readable!"
static void sp_io_wait_deadline_as(sp_File *f, short events, double deadline, const char *timed_out) {
  SP_GC_ROOT(f);
  int fd = fileno(sp_io_use(f));
  sp_io_unuse(f);
  for (;;) {
    struct pollfd p = { .fd = fd, .events = events, .revents = 0 };
    int ready = SP_SIG_BLOCKING(poll(&p, 1, 0));
    if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED))
      sp_raise_cls("IOError", "stream closed in another thread");
    if (ready > 0) return;
    if (ready < 0 && errno != EINTR && errno != EAGAIN)
      sp_file_raise_errno("poll", "");
    double remaining = deadline < 0.0 ? -1.0 : deadline - sp_io_monotonic();
    if (deadline >= 0.0 && remaining <= 0.0)
      sp_raise_cls("IO::TimeoutError", timed_out);
#ifdef SP_THREADS
    extern int sp_sched_wait_io_timeout_unless(int, short, double, const unsigned char *);
    ready = sp_sched_wait_io_timeout_unless(fd, events, remaining, &f->closed);
    if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED))
      sp_raise_cls("IOError", "stream closed in another thread");
    if (!ready && deadline >= 0.0)
      sp_raise_cls("IO::TimeoutError", timed_out);
#else
    extern void sp_Thread_pass(void);
    p.revents = 0;
    (void)SP_SIG_BLOCKING(poll(&p, 1, 1));
    sp_Thread_pass();
#endif
  }
}
static void sp_io_wait_deadline(sp_File *f, short events, double deadline) {
  sp_io_wait_deadline_as(f, events, deadline, SP_IO_TIMED_OUT);
}

static void sp_io_write_wait(sp_File *f, double deadline) {
  if (deadline < 0.0) sp_io_wait_writable(f);
  else sp_io_wait_deadline(f, POLLOUT, deadline);
}

/* Park until the descriptor can take bytes. A write into a full pipe or socket
   buffer sits in the kernel holding the OS worker, and the READER that would
   drain it is often a green thread on that same worker -- so it never runs and
   the two deadlock, the write-side twin of the read park. Only for the handles
   whose peer is that reader: a socket, and the write end of an IO.pipe (which
   spinel marks sync and leaves unbuffered). A file and the standard streams
   keep their plain path, and their write cost with it. */
void sp_io_wait_writable(sp_File *f) {SP_GC_ROOT(f);
  if (!f || !SP_ATOMIC_LOAD(&f->fp, __ATOMIC_RELAXED) || !sp_io_parkable(f)) return;
  int wfd = fileno(sp_io_use(f));
  sp_io_unuse(f);
  if (wfd < 0) return;
  { struct pollfd wp; wp.fd = wfd; wp.events = POLLOUT; wp.revents = 0;
    if (SP_SIG_BLOCKING(poll(&wp, 1, 0)) > 0) return; }   /* room already: no park */
#ifdef SP_THREADS
  {
    extern int sp_sched_wait_io_unless(int fd, short events, const unsigned char *cancel);
    sp_sched_wait_io_unless(wfd, POLLOUT, &f->closed);
    if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) sp_raise_cls("IOError", "stream closed in another thread");   /* see sp_io_wait_readable */
  }
#else
  {
    extern void sp_Thread_pass(void);
    struct pollfd p;
    p.fd = wfd; p.events = POLLOUT;
    for (;;) {
      p.revents = 0;
      int r = SP_SIG_BLOCKING(poll(&p, 1, 1));
      if (r > 0 || (r < 0 && errno != EINTR && errno != EAGAIN)) return;
      sp_Thread_pass();
    }
  }
#endif
}

/* The park on a bare descriptor. `closed` is the owning handle's closed flag
   when there is one: a close from another thread between the poll below and
   the park's registration is then seen under the scheduler lock, instead of
   the registration going in after the close dropped it (a read with no
   deadline waited forever, one macOS run in three of the #4546 test). */
static void sp_io_park_fd_readable(int fd, const unsigned char *closed) {
  if (fd < 0) return;
  /* Already readable: answer from one poll rather than a park. The park is a
     monitor round trip -- register the waiter, write the self-pipe to break
     the monitor out of ITS poll, wait to be requeued and rescheduled -- and
     paying that when the bytes are already there is most of the cost in the
     shape that reads right after an IO.select says the fd is ready. */
  { struct pollfd rp; rp.fd = fd; rp.events = POLLIN; rp.revents = 0;
    if (SP_SIG_BLOCKING(poll(&rp, 1, 0)) > 0) return; }
#ifdef SP_THREADS
  {
    extern int sp_sched_wait_io_unless(int fd, short events, const unsigned char *cancel);
    sp_sched_wait_io_unless(fd, POLLIN, closed);
  }
#else
  (void)closed;
  /* Cooperative build: a blocking read here would stall EVERY green thread
     (the peer that will produce our data included). Poll with a short
     timeout and hand the scheduler to the other threads until readable. */
  {
    extern void sp_Thread_pass(void);
    extern int sp_sched_other_threads_live(void);
    struct pollfd p;
    p.fd = fd;
    p.events = POLLIN;
    for (;;) {
      p.revents = 0;
      /* (with no other thread to hand over to, wait in the poll itself) */
      int r = SP_SIG_BLOCKING(poll(&p, 1, sp_sched_other_threads_live() ? 1 : -1));
      if (r > 0 || (r < 0 && errno != EINTR && errno != EAGAIN)) return;
      sp_Thread_pass();
    }
  }
#endif
}

#ifdef __APPLE__
/* On macOS, once the reader of a named FIFO (a pipe's st_dev is 0) has
   taken the bytes, poll(2) and kqueue return no event at the writer's
   close, and select(2) returns the descriptor readable only until a read(2)
   on a handle of the FIFO has returned 0. The read park of a named FIFO
   calls sp_io_fifo_state between waits of 1 ms, doubling up to 100 ms.
   The FIFO open's park (sp_io_wait_fd_readable) waits for a writer's byte
   and stays as it is. */
static int sp_io_named_fifo(int fd) {
  struct stat st;
  return fd >= 0 && fstat(fd, &st) == 0 && S_ISFIFO(st.st_mode) && st.st_dev != 0;
}

/* ioctl(FIONREAD) on a named FIFO with no byte buffered, then a read(2) of
   a byte with O_NONBLOCK set when FIONREAD counts 0: 1 when FIONREAD counts
   bytes, or for an error the caller's read raises; 0 when the read(2)
   returns 0, after the writers have closed (a blocking read(2) returns 0
   at once too); -1 for EAGAIN, a writer such as one between two writes. A
   byte that came in between FIONREAD and the read(2) is put back with
   ungetc. The probe, from the pending check to the clearerr, holds the
   stream's lock (flockfile), so two workers probing one handle put their
   bytes back in the order they took them. Under threads, the F_SETFL,
   read(2), F_SETFL sequence also holds the writer lock (sp_io_nb_lock,
   acquiring all stripes of sp_io_nb_stripes in ascending order), taken after
   the stream's lock: O_NONBLOCK belongs to the open file, which two handles on
   a dup of the descriptor share, and the second worker would read F_GETFL's
   O_NONBLOCK from the first, skip its own F_SETFL, and then sit in a
   blocking read(2) once the first had cleared the flag. */
static int sp_io_fifo_state(sp_File *f) {
  FILE *fp = sp_io_use(f);
  int fd = fileno(fp), n = 0, ans = 1;
  /* the stream's lock first, then sp_io_nb_lock: sp_io_nb_lock is never held
     while waiting for a stream that another thread holds in a read(2) */
  flockfile(fp);
  if (sp_io_pending(f) == 0 && (ioctl(fd, FIONREAD, &n) != 0 || n <= 0)) {
    char ch;
    ssize_t r;
    sp_io_nb_lock();
    int fl = fcntl(fd, F_GETFL);
    if (fl >= 0 && !(fl & O_NONBLOCK)) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    do { r = read(fd, &ch, 1); } while (r < 0 && errno == EINTR);
    int e = errno;
    if (fl >= 0 && !(fl & O_NONBLOCK)) fcntl(fd, F_SETFL, fl);
    sp_io_nb_unlock();
    if (r == 1) {
      ungetc((unsigned char)ch, fp);
      SP_ATOMIC_STORE(&f->ahead, sp_io_held(f), __ATOMIC_RELAXED);   /* (the program has read nothing) */
    }
    else if (r == 0) ans = 0;
    else if (e == EAGAIN || e == EWOULDBLOCK) ans = -1;
  }
  if (ans == 1) clearerr(fp);   /* a stream at its end reads a later writer's bytes */
  funlockfile(fp);
  sp_io_unuse(f);
  return ans;
}

/* The read park of a named FIFO: 1 for bytes (or the handle closed), 0 at
   the end */
static int sp_io_park_named_fifo(sp_File *f, int fd) {
  for (int ms = 1;; ms = ms < 64 ? ms * 2 : 100) {
    if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) return 1;
    int a = sp_io_fifo_state(f);
    if (a >= 0) return a;
#ifdef SP_THREADS
    extern int sp_sched_wait_io_timeout_unless(int, short, double, const unsigned char *);
    sp_sched_wait_io_timeout_unless(fd, POLLIN, ms / 1000.0, &f->closed);
#else
    extern void sp_Thread_pass(void);
    extern int sp_sched_other_threads_live(void);
    struct pollfd p = { .fd = fd, .events = POLLIN, .revents = 0 };
    if (SP_SIG_BLOCKING(poll(&p, 1, sp_sched_other_threads_live() ? 1 : ms)) <= 0) sp_Thread_pass();
#endif
  }
}
#endif

/* The read buffer of a handle with own_buf set: rbuf[rpos, rlen) are the
   bytes read from the descriptor and not yet taken. It starts at
   SP_IO_RBUF_MIN bytes, grows only for an ungetc in front of a full one, and
   shrinks back once it empties above SP_IO_RBUF_KEEP. */
#ifndef SP_IO_RBUF_MIN
#define SP_IO_RBUF_MIN  16384
#endif
#ifndef SP_IO_RBUF_KEEP
#define SP_IO_RBUF_KEEP 65536
#endif

/* Two threads can read one handle at once, on two OS workers, as stdio let
   them: it locked the FILE for each call. rbuf's fields and bytes change only
   under rlock, a spin lock held across a memcpy, a realloc or one read(2) of
   a descriptor that is readable -- never across a park, a String allocation
   or a raise -- so its holder lets go in a few instructions and a waiter
   never spins past a collection's safepoint. Between two holds another
   reader may take bytes, so a line two threads read at once can be split
   between them, but no byte is lost or read twice. */
#ifdef SP_THREADS
static inline void sp_io_rlock(sp_File *f) {
  unsigned char z = 0;
  while (!SP_ATOMIC_CAS(&f->rlock, &z, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) { z = 0; SP_CPU_RELAX(); }
}
static inline void sp_io_runlock(sp_File *f) { SP_ATOMIC_STORE(&f->rlock, 0, __ATOMIC_RELEASE); }
static inline void sp_io_wlock(sp_File *f) {
  unsigned char z = 0;
  while (!SP_ATOMIC_CAS(&f->wlock, &z, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) { z = 0; SP_CPU_RELAX(); }
}
static inline void sp_io_wunlock(sp_File *f) { SP_ATOMIC_STORE(&f->wlock, 0, __ATOMIC_RELEASE); }
#else
static inline void sp_io_rlock(sp_File *f) { (void)f; }
static inline void sp_io_runlock(sp_File *f) { (void)f; }
static inline void sp_io_wlock(sp_File *f) { (void)f; }
static inline void sp_io_wunlock(sp_File *f) { (void)f; }
#endif

static sp_File *sp_io_wbuf_head = NULL;
static unsigned char sp_io_wbuf_list_lock = 0;
static int sp_io_wbuf_exit_armed = 0;
static sp_File *sp_io_wflush_head = NULL;
static unsigned char sp_io_wflush_list_lock = 0;
static FILE *sp_io_closed_sentinel_fp = NULL;
static unsigned int sp_io_wactive_fork_gen = 0;

static inline unsigned int sp_io_wactive_enter(sp_File *f) {
  unsigned int gen = SP_ATOMIC_LOAD(&sp_io_wactive_fork_gen, __ATOMIC_RELAXED);
  unsigned long long v = SP_ATOMIC_LOAD(&f->wactive, __ATOMIC_RELAXED);
  for (;;) {
    unsigned long long nv = ((unsigned int)(v >> 32) == gen)
      ? (v + 1ULL)
      : (((unsigned long long)gen << 32) | 1ULL);
    if (SP_ATOMIC_CAS(&f->wactive, &v, nv, 1, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED))
      return gen;
  }
}
static inline void sp_io_wactive_leave(sp_File *f, unsigned int gen) {
  unsigned long long v = SP_ATOMIC_LOAD(&f->wactive, __ATOMIC_RELAXED);
  for (;;) {
    if ((unsigned int)(v >> 32) != gen || (v & 0xffffffffULL) == 0ULL) return;
    if (SP_ATOMIC_CAS(&f->wactive, &v, v - 1ULL, 1, __ATOMIC_RELEASE, __ATOMIC_RELAXED))
      return;
  }
}
static inline unsigned int sp_io_wactive_count(const sp_File *f) {
  unsigned long long v = SP_ATOMIC_LOAD(&f->wactive, __ATOMIC_SEQ_CST);
  unsigned int gen = SP_ATOMIC_LOAD(&sp_io_wactive_fork_gen, __ATOMIC_RELAXED);
  return (unsigned int)(v >> 32) == gen ? (unsigned int)(v & 0xffffffffULL) : 0u;
}
static void sp_io_wactive_wait_run(void *p) {
  sp_File *f = (sp_File *)p;
  SP_GC_ROOT(f);
  int tries = 0;
  while (sp_io_wactive_count(f) != 0) {
#ifdef SP_THREADS
    extern void sp_Thread_pass(void);
    extern void sp_sched_sleep(double seconds);
    if (tries < 1) sp_Thread_pass();
    else sp_sched_sleep(tries < 16 ? 0.00005 * tries : 0.002);
#else
    extern void sp_Thread_pass(void);
    sp_Thread_pass();
    if (tries >= 1) (void)SP_SIG_BLOCKING(poll(NULL, 0, 1));
#endif
    if (tries < 16) tries++;
  }
}

static void sp_io_wbuf_list_acquire(void) {
  unsigned char zero = 0;
  while (!SP_ATOMIC_CAS(&sp_io_wbuf_list_lock, &zero, 1, 1, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
    zero = 0;
#ifdef SP_THREADS
    sched_yield();
#endif
  }
}
static void sp_io_wbuf_list_release(void) {
  SP_ATOMIC_STORE(&sp_io_wbuf_list_lock, 0, __ATOMIC_RELEASE);
}
static void sp_io_wflush_list_acquire(void) {
  unsigned char zero = 0;
  while (!SP_ATOMIC_CAS(&sp_io_wflush_list_lock, &zero, 1, 1, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
    zero = 0;
#ifdef SP_THREADS
    sched_yield();
#endif
  }
}
static void sp_io_wflush_list_release(void) {
  SP_ATOMIC_STORE(&sp_io_wflush_list_lock, 0, __ATOMIC_RELEASE);
}
static void sp_io_wbuf_drain_raw(FILE *fp, const char *wb, size_t wlen, int nonblock_only) {
  FILE *sentinel = SP_ATOMIC_LOAD(&sp_io_closed_sentinel_fp, __ATOMIC_ACQUIRE);
  if (!fp || !wb || !wlen || (sentinel && fp == sentinel)) return;
  int fd = fileno(fp);
  if (fd < 0) return;
  int direct = !nonblock_only;
  int is_sock = 0;
#ifdef __APPLE__
  int is_named_fifo = 0;
#endif
  if (nonblock_only) {
    struct stat st;
    int have_stat = fstat(fd, &st) == 0;
    int fl = fcntl(fd, F_GETFL);
    if ((have_stat && S_ISREG(st.st_mode)) || (fl >= 0 && (fl & O_NONBLOCK))) {
      direct = 1;
    } else if (have_stat) {
      is_sock = S_ISSOCK(st.st_mode);
#ifdef __APPLE__
      is_named_fifo = S_ISFIFO(st.st_mode) && st.st_dev != 0;
#endif
    }
  }
  size_t off = 0;
  while (off < wlen) {
    ssize_t put;
    if (direct) {
      put = write(fd, wb + off, wlen - off);
    } else {
      struct pollfd pfd;
      pfd.fd = fd;
      pfd.events = POLLOUT;
      pfd.revents = 0;
      int pr;
      do { pr = poll(&pfd, 1, 0); } while (pr < 0 && errno == EINTR);
      if (pr <= 0 || (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) || !(pfd.revents & POLLOUT))
        break;
      size_t chunk = wlen - off;
      if (is_sock) {
#if !defined(__linux__)
        long room = sp_sock_room(fd);
        if (room == 0) break;
        if (room > 0 && (size_t)room < chunk) chunk = (size_t)room;
#endif
        if (chunk > PIPE_BUF) chunk = PIPE_BUF;
        put = send(fd, wb + off, chunk, SP_MSG_DONTWAIT);
      } else {
#ifdef __APPLE__
        size_t cap = is_named_fifo ? 1 : (size_t)PIPE_BUF;
#else
        size_t cap = (size_t)PIPE_BUF;
#endif
        if (chunk > cap) chunk = cap;
        put = write(fd, wb + off, chunk);
      }
    }
    if (put > 0) { off += (size_t)put; continue; }
    if (put < 0 && errno == EINTR) continue;
    break;
  }
}
static void sp_io_wbuf_flush_at_exit(void) {
  for (;;) {
    sp_io_wbuf_list_acquire();
    sp_File *f = sp_io_wbuf_head;
    if (f) {
      SP_ATOMIC_STORE(&sp_io_wbuf_exit_cur, f, __ATOMIC_SEQ_CST);
      sp_io_wbuf_head = f->wbuf_next;
      if (sp_io_wbuf_head) sp_io_wbuf_head->wbuf_prev = NULL;
      f->wbuf_prev = f->wbuf_next = NULL;
      SP_ATOMIC_STORE(&f->wbuf_listed, 0, __ATOMIC_RELEASE);
    }
    sp_io_wbuf_list_release();
    if (!f) break;
    sp_io_wlock(f);
    char *wb = f->wbuf;
    size_t wlen = f->wlen;
    f->wbuf = NULL;
    SP_ATOMIC_STORE(&f->wlen, 0, __ATOMIC_RELEASE);
    sp_io_wunlock(f);
    if (wb && wlen && !SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) {
      FILE *fp = sp_io_try_use(f);
      if (fp) {
        sp_io_wbuf_drain_raw(fp, wb, wlen, 0);
        sp_io_unuse(f);
      }
    }
    SP_ATOMIC_STORE(&sp_io_wbuf_exit_cur, NULL, __ATOMIC_RELEASE);
    free(wb);
  }
}
static int sp_io_wbuf_list_add_locked(sp_File *f) {
  int arm = 0;
  sp_io_wbuf_list_acquire();
  if (!SP_ATOMIC_LOAD(&f->wbuf_listed, __ATOMIC_RELAXED)) {
    f->wbuf_prev = NULL;
    f->wbuf_next = sp_io_wbuf_head;
    if (sp_io_wbuf_head) sp_io_wbuf_head->wbuf_prev = f;
    sp_io_wbuf_head = f;
    SP_ATOMIC_STORE(&f->wbuf_listed, 1, __ATOMIC_RELEASE);
    if (!sp_io_wbuf_exit_armed) {
      sp_io_wbuf_exit_armed = 1;
      arm = 1;
    }
  }
  sp_io_wbuf_list_release();
  return arm;
}
static void sp_io_wbuf_list_del_locked(sp_File *f) {
  sp_io_wbuf_list_acquire();
  if (SP_ATOMIC_LOAD(&f->wbuf_listed, __ATOMIC_RELAXED)) {
    if (f->wbuf_prev) f->wbuf_prev->wbuf_next = f->wbuf_next;
    else sp_io_wbuf_head = f->wbuf_next;
    if (f->wbuf_next) f->wbuf_next->wbuf_prev = f->wbuf_prev;
    f->wbuf_prev = f->wbuf_next = NULL;
    SP_ATOMIC_STORE(&f->wbuf_listed, 0, __ATOMIC_RELEASE);
  }
  sp_io_wbuf_list_release();
}

static inline unsigned long long sp_io_cur_owner(void) {
  return sp_fiber_current_uid() + 1ULL;
}
static inline int sp_io_wbuf_has_work(const sp_File *f) {
  return SP_UNLIKELY(SP_ATOMIC_LOAD(&f->wlen, __ATOMIC_ACQUIRE) > 0 ||
                     SP_ATOMIC_LOAD(&f->wflush_owner, __ATOMIC_ACQUIRE) != 0);
}
static inline int sp_io_wbuf_close_needs_flush(const sp_File *f) {
  return SP_UNLIKELY(SP_ATOMIC_LOAD(&f->wlen, __ATOMIC_ACQUIRE) > 0 ||
                     SP_ATOMIC_LOAD(&f->wflushing, __ATOMIC_ACQUIRE) != 0);
}
static void sp_io_wflush_release(sp_File *f);
static int sp_io_wflush_acquire(sp_File *f) {
  SP_GC_ROOT(f);
  unsigned long long me = sp_io_cur_owner();
  double deadline = -1.0;
  int have_deadline = 0;
  int tries = 0;
  for (;;) {
    unsigned long long zero = 0;
    if (SP_ATOMIC_CAS(&f->wflush_owner, &zero, me, 0, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE)) {
      sp_io_wflush_list_acquire();
      if (!f->wflush_listed) {
        f->wflush_prev = NULL;
        f->wflush_next = sp_io_wflush_head;
        if (sp_io_wflush_head) sp_io_wflush_head->wflush_prev = f;
        sp_io_wflush_head = f;
        f->wflush_listed = 1;
      }
      sp_io_wflush_list_release();
      if (SP_UNLIKELY(sp_io_wactive_count(f) != 0)) {
        sp_exc_guard_state st;
        if (sp_exc_call_guarded(sp_io_wactive_wait_run, f, &st)) {
          sp_io_wflush_release(f);
          sp_exc_replay(&st);
        }
      }
      return 1;
    }
    if (zero == me) return 0;   /* re-entrant flush on the same fiber (e.g. signal trap) */
    if (!have_deadline) {
      deadline = sp_io_deadline(f);
      have_deadline = 1;
    }
    if (deadline >= 0.0 && sp_io_monotonic() >= deadline)
      sp_raise_cls("IO::TimeoutError", "Blocking operation timed out!");
    if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED))
      sp_raise_cls("IOError", "stream closed in another thread");
#ifdef SP_THREADS
    extern void sp_Thread_pass(void);
    extern void sp_sched_sleep(double seconds);
    if (tries < 1) sp_Thread_pass();
    else sp_sched_sleep(tries < 16 ? 0.00005 * tries : 0.002);
#else
    extern void sp_Thread_pass(void);
    sp_Thread_pass();
    if (tries >= 1) (void)SP_SIG_BLOCKING(poll(NULL, 0, 1));
#endif
    if (tries < 16) tries++;
  }
}
static void sp_io_wflush_release(sp_File *f) {
  sp_io_wflush_list_acquire();
  if (f->wflush_listed) {
    if (f->wflush_prev) f->wflush_prev->wflush_next = f->wflush_next;
    else sp_io_wflush_head = f->wflush_next;
    if (f->wflush_next) f->wflush_next->wflush_prev = f->wflush_prev;
    f->wflush_prev = f->wflush_next = NULL;
    f->wflush_listed = 0;
  }
  SP_ATOMIC_STORE(&f->wflush_owner, 0, __ATOMIC_RELEASE);
  sp_io_wflush_list_release();
}
/* In a fork child, threads other than the forking thread do not survive, so
   any wflush_owner or wactive count held by an abandoned thread must be
   cleared before child writes, flushes or closes run on that handle. Output
   that an abandoned parent flusher had already detached onto its own stack
   remains owned by the parent flusher alone; the child leaves f->wbuf and
   the FILE buffer without that copy so the shared descriptor does not
   receive duplicate bytes. */
void sp_io_fork_child(void) {
  unsigned long long me = sp_io_cur_owner();
  sp_io_wbuf_list_lock = 0;
  sp_io_wflush_list_lock = 0;
  SP_ATOMIC_STORE(&sp_io_wbuf_exit_cur, NULL, __ATOMIC_RELEASE);
  SP_ATOMIC_FETCH_ADD(&sp_io_wactive_fork_gen, 1, __ATOMIC_RELEASE);
  sp_File *keep = NULL;
  sp_File *f = sp_io_wflush_head;
  sp_io_wflush_head = NULL;
  while (f) {
    sp_File *nx = f->wflush_next;
    f->wflush_prev = f->wflush_next = NULL;
    f->wflush_listed = 0;
    if (SP_ATOMIC_LOAD(&f->wflush_owner, __ATOMIC_RELAXED) == me) {
      f->wflush_next = keep;
      if (keep) keep->wflush_prev = f;
      keep = f;
      f->wflush_listed = 1;
    } else {
      SP_ATOMIC_STORE(&f->wflushing, 0, __ATOMIC_RELEASE);
      SP_ATOMIC_STORE(&f->wwhole, 0, __ATOMIC_RELEASE);
      SP_ATOMIC_STORE(&f->wflush_owner, 0, __ATOMIC_RELEASE);
    }
    f = nx;
  }
  sp_io_wflush_head = keep;
}

static void sp_io_wbuf_release(sp_File *f) {
  sp_io_wlock(f);
  if (f->wbuf_listed) sp_io_wbuf_list_del_locked(f);
  char *wb = f->wbuf;
  f->wbuf = NULL;
  SP_ATOMIC_STORE(&f->wlen, 0, __ATOMIC_RELEASE);
  sp_io_wunlock(f);
  free(wb);
}
static char *sp_io_wbuf_take(sp_File *f, size_t *len_out) {
  sp_io_wlock(f);
  char *wb = f->wbuf;
  size_t len = f->wlen;
  if (wb || f->wbuf_listed) {
    sp_io_wbuf_list_del_locked(f);
    f->wbuf = NULL;
    SP_ATOMIC_STORE(&f->wlen, 0, __ATOMIC_RELEASE);
  }
  sp_io_wunlock(f);
  *len_out = len;
  return wb;
}
static void sp_io_wbuf_prepend(sp_File *f, const char *s, size_t n) {
  if (!n) return;
  sp_io_wlock(f);
  size_t old = f->wlen;
  if (n > SIZE_MAX - old) {
    sp_io_wunlock(f);
    sp_oom_die();
  }
  char *nb = (char *)malloc(n + old);
  if (!nb) {
    sp_io_wunlock(f);
    sp_oom_die();
  }
  memcpy(nb, s, n);
  if (old) {
    memcpy(nb + n, f->wbuf, old);
    free(f->wbuf);
  }
  f->wbuf = nb;
  SP_ATOMIC_STORE(&f->wlen, n + old, __ATOMIC_RELEASE);
  int arm = sp_io_wbuf_list_add_locked(f);
  sp_io_wunlock(f);
  if (arm) atexit(sp_io_wbuf_flush_at_exit);
}
#if !SP_IO_STDIO_WBUF_READABLE
static int sp_io_parkable(sp_File *f);
static int sp_io_write_parks(sp_File *f);
static int sp_io_mode_allows(sp_File *f, int writing);
/* Append n bytes to f->wbuf while no flush/reopen or close is active.
   Returns 1 on append, 0 to retry (busy or mode changed), -1 if closed. */
static int sp_io_wbuf_append_if_idle(sp_File *f, const char *s, size_t n, size_t *total_out) {
  unsigned long long me = sp_io_cur_owner();
  FILE *fp = sp_io_try_use(f);
  if (!fp) return -1;
  if (SP_UNLIKELY(f->own_buf || fp == stdout || fp == stderr ||
                  sp_io_write_parks(f) || !sp_io_parkable(f))) {
    sp_io_unuse(f);
    return 0;
  }
  sp_io_wlock(f);
  if (SP_UNLIKELY(SP_ATOMIC_LOAD(&f->closed, __ATOMIC_ACQUIRE) ||
                  SP_ATOMIC_LOAD(&f->wclosing, __ATOMIC_ACQUIRE) ||
                  (SP_ATOMIC_LOAD(&f->uses, __ATOMIC_ACQUIRE) & SP_IO_CLOSING))) {
    sp_io_wunlock(f);
    sp_io_unuse(f);
    return -1;
  }
  unsigned long long owner = SP_ATOMIC_LOAD(&f->wflush_owner, __ATOMIC_ACQUIRE);
  if (owner != 0 && owner != me) {
    sp_io_wunlock(f);
    sp_io_unuse(f);
    return 0;
  }
  if (SP_UNLIKELY(f->own_buf || SP_ATOMIC_LOAD(&f->sync_on, __ATOMIC_ACQUIRE) ||
                  f->wown || f->is_sock || !sp_io_mode_allows(f, 1) ||   /* (reopened for reading) */
                  SP_ATOMIC_LOAD(&f->park, __ATOMIC_ACQUIRE) != 2)) {
    sp_io_wunlock(f);
    sp_io_unuse(f);
    return 0;
  }
  if (!n) {
    *total_out = f->wlen;
    sp_io_wunlock(f);
    sp_io_unuse(f);
    return 1;
  }
  size_t old = f->wlen;
  if (n > SIZE_MAX - old) {
    sp_io_wunlock(f);
    sp_io_unuse(f);
    sp_oom_die();
  }
  char *nb = (char *)realloc(f->wbuf, old + n);
  if (!nb) {
    sp_io_wunlock(f);
    sp_io_unuse(f);
    sp_oom_die();
  }
  memcpy(nb + old, s, n);
  f->wbuf = nb;
  size_t total = old + n;
  SP_ATOMIC_STORE(&f->wlen, total, __ATOMIC_RELEASE);
  int arm = sp_io_wbuf_list_add_locked(f);
  sp_io_wunlock(f);
  sp_io_unuse(f);
  if (arm) atexit(sp_io_wbuf_flush_at_exit);
  *total_out = total;
  return 1;
}
#endif

/* Free rbuf with the handle's stream: the collector does not count it, so
   left to the finalizer the buffers of closed handles pile up between
   collections. Under rlock, and with nothing held: a reader takes rbuf
   without a use (sp_io_use), but only when rpos and rlen say it has bytes. */
static void sp_io_rbuf_release(sp_File *f) {
  sp_io_rlock(f);
  char *rb = f->rbuf;
  f->rbuf = NULL;
  f->rpos = f->rlen = f->rcap = 0;
  sp_io_runlock(f);
  free(rb);
}

/* Room for one more byte in front of the bytes held, for an ungetc on a full
   rbuf: under rlock. On failure the lock is let go before the raise. */
static void sp_io_rbuf_grow(sp_File *f) {
  size_t nc = f->rcap ? f->rcap * 2 : SP_IO_RBUF_MIN;
  char *nb = (char *)realloc(f->rbuf, nc);
  if (!nb) { sp_io_runlock(f); sp_raise_cls("NoMemoryError", "failed to allocate memory"); }
  f->rbuf = nb;
  f->rcap = nc;
}

/* Park until the descriptor is readable. The park is the readable park of
   every other reader, without its zero-timeout poll first: this one comes
   after a read(2) that already answered EAGAIN. */
static void sp_io_rbuf_park(sp_File *f, int fd) {
#ifdef SP_THREADS
  extern int sp_sched_wait_io_unless(int fd, short events, const unsigned char *cancel);
  sp_sched_wait_io_unless(fd, POLLIN, &f->closed);
#else
  sp_io_park_fd_readable(fd, &f->closed);
#endif
  /* woken by a close from another thread: as sp_io_wait_readable */
  if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) sp_raise_cls("IOError", "stream closed in another thread");
}

static void sp_io_rbuf_fill_wait(sp_File *f, int fd, int timed) {
  if (timed && SP_UNLIKELY(SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE)))
    sp_io_wait_deadline(f, POLLIN, sp_io_deadline(f));
  else sp_io_rbuf_park(f, fd);
}

static int sp_io_tty_poll_vtime(int fd);
static int sp_io_tty_background(int fd);
/* One read of a handle with own_buf, which answers EAGAIN rather than
   sleep. A socket's recv(2) says MSG_DONTWAIT itself rather than trust the
   descriptor's O_NONBLOCK, which a spawn on another thread can clear at any
   moment (the open file is shared, sp_io_own_nb). A pipe has no such flag
   for one call: its read(2) does not sleep while the descriptor is
   O_NONBLOCK, and once a spawn has given the pipe to a child and cleared
   the flag, it reads only after poll says it can. A pipe the parent reads
   while it gives it to a child can still sleep, if the spawn lands between
   the question and the read(2) or the child takes the bytes between the
   poll and the read: the pipe then has two readers, and stdio's read slept
   the same way. */
static ssize_t sp_io_own_read(sp_File *f, int fd, void *buf, size_t n) {
  if (f->own_buf == SP_OWN_SOCK) return recv(fd, buf, n, SP_MSG_DONTWAIT);
  /* (a terminal whose read waits for no byte, or read from the background, answers by itself, where a poll
     would wait for a byte: sp_io_wait_readable_probe) */
  int answers = f->own_buf == SP_OWN_TTY && (sp_io_tty_poll_vtime(fd) >= 0 || sp_io_tty_background(fd));
  if (!answers && !sp_io_own_nb(f, fd)) {
    struct pollfd p = { .fd = fd, .events = POLLIN, .revents = 0 };
    int ready = poll(&p, 1, 0);
    if (ready == 0) { errno = EAGAIN; return -1; }
    if (ready < 0) return -1;
  }
  return read(fd, buf, n);
}

SP_NORETURN static void sp_sock_raise_errno(const char *syscall);
/* sock_call names the system call of a socket read (#recv), NULL for a read */
SP_NORETURN static void sp_io_raise_read_errno(const char *sock_call) {
  if (sock_call) sp_sock_raise_errno(sock_call);
  sp_file_raise_errno("read", "");
}

/* Bytes in rbuf: 1, or 0 at the end of the stream. When rbuf is empty, one
   read (sp_io_own_read) fills it; one that answers EAGAIN parks and tries
   again. The handle is held across the read only, never across the park.
   If another reader's fill brought bytes meanwhile, those are the answer.

   A read that found nothing makes the next fill on an empty rbuf park before
   it reads (park_first): a peer that was just answered is not sending its
   next request yet, and the read(2) would only answer EAGAIN. A read that
   finds bytes without parking, or fills all the free space after a park
   (more were waiting: a stream), turns it off; and the sixteenth fill in a
   row reads first anyway, so no peer stays parked-first for good.

   limit caps the bytes one read takes, for a readpartial of n: a filled
   buffer means more were waiting only when the read had the whole space. */
static int sp_io_rbuf_fill_timed(sp_File *f, const char *sock_call, size_t limit, int timed) {SP_GC_ROOT(f);
  int parked = 0;   /* this fill has parked */
  for (;;) {
    FILE *fp = sp_io_use(f);
    int fd = fileno(fp);
    if (!parked && f->park_first && !sp_io_pending(f)) {
      if (++f->park_first_run < 16) {
        sp_io_unuse(f);
        sp_io_rbuf_fill_wait(f, fd, timed);
        parked = 1;
        continue;
      }
      f->park_first_run = 0;
    }
    sp_io_rlock(f);
    if (f->rpos < f->rlen) { sp_io_runlock(f); sp_io_unuse(f); return 1; }
    f->rpos = f->rlen = 0;
    if (!f->rbuf || f->rcap > SP_IO_RBUF_KEEP) {   /* the first fill, or shrink back */
      char *rb = (char *)realloc(f->rbuf, SP_IO_RBUF_MIN);
      if (rb) { f->rbuf = rb; f->rcap = SP_IO_RBUF_MIN; }
      else if (!f->rbuf) {
        sp_io_runlock(f); sp_io_unuse(f);
        sp_raise_cls("NoMemoryError", "failed to allocate memory");
      }
    }
    size_t space = f->rcap;
    if (limit && limit < space) space = limit;
    ssize_t r = sp_io_own_read(f, fd, f->rbuf, space);
    int e = errno;
    if (r > 0) f->rlen = (size_t)r;
    sp_io_runlock(f);
    sp_io_unuse(f);
    if (r > 0) {
      if (!parked || ((size_t)r == space && space == f->rcap)) { f->park_first = 0; f->park_first_run = 0; }
      return 1;
    }
    if (r == 0) return 0;
    if (e == EINTR) continue;
    if (e != EAGAIN && e != EWOULDBLOCK) { errno = e; sp_io_raise_read_errno(sock_call); }
    f->park_first = 1;
    sp_io_rbuf_fill_wait(f, fd, timed);
    parked = 1;
  }
}
static int sp_io_rbuf_fill_as(sp_File *f, const char *sock_call, size_t limit) {
  return sp_io_rbuf_fill_timed(f, sock_call, limit, !sock_call && !limit);   /* readpartial waits past IO#timeout. */
}
int sp_io_rbuf_fill(sp_File *f) { return sp_io_rbuf_fill_as(f, NULL, 0); }
/* A fill for a reader of at most n bytes, which leaves none it does not take. */
int sp_io_rbuf_fill_upto(sp_File *f, size_t n) { return sp_io_rbuf_fill_timed(f, NULL, n, 1); }

/* Up to n of the bytes rbuf holds, never a read. */
size_t sp_io_rbuf_take(sp_File *f, void *buf, size_t n) {
  sp_io_rlock(f);
  size_t avail = f->rlen - f->rpos, take = avail < n ? avail : n;
  if (take) { memcpy(buf, f->rbuf + f->rpos, take); f->rpos += take; }
  sp_io_runlock(f);
  return take;
}

/* As getc. */
int sp_io_rbuf_getc(sp_File *f) {
  for (;;) {
    unsigned char c;
    if (sp_io_rbuf_take(f, &c, 1)) return c;
    if (!sp_io_rbuf_fill(f)) return EOF;
  }
}

/* As ungetc: c goes in front of the bytes not yet taken; EOF does nothing. */
void sp_io_rbuf_ungetc(sp_File *f, int c) {
  if (c == EOF) return;
  sp_io_rlock(f);
  if (f->rpos > 0) f->rbuf[--f->rpos] = (char)c;
  else {
    if (f->rlen == f->rcap) sp_io_rbuf_grow(f);
    memmove(f->rbuf + 1, f->rbuf, f->rlen);
    f->rbuf[0] = (char)c;
    f->rlen++;
  }
  sp_io_runlock(f);
}

/* As fread: n bytes, fewer only at the end of the stream. */
size_t sp_io_rbuf_read(sp_File *f, void *buf, size_t n) {
  size_t got = 0;
  while (got < n) {
    got += sp_io_rbuf_take(f, (char *)buf + got, n - got);
    if (got < n && !sp_io_rbuf_fill(f)) break;
  }
  return got;
}

/* As getline: the line with its "\n", however long, NUL-terminated in *buf
   (grown as getline grows it); the last line of the stream without one; -1
   at the end of the stream with nothing read. A line rbuf holds whole goes
   straight to *buf. A longer one is gathered in memory the collector owns,
   and reaches *buf only after the last fill: a fill can raise, or a
   Thread#raise or #kill can land in its park, and neither would come back
   to free what *buf held. Each turn moves what rbuf holds, up to a "\n",
   so a line longer than rbuf never grows it. */
ssize_t sp_io_rbuf_getline(sp_File *f, char **buf, size_t *cap) {
  SP_GC_ROOT(f);
  char *acc = NULL;   /* the line so far, across fills */
  SP_GC_ROOT_STR(acc);
  size_t len = 0, acap = 0;
  for (;;) {
    sp_io_rlock(f);
    size_t avail = f->rlen - f->rpos;
    char *nl = avail ? (char *)memchr(f->rbuf + f->rpos, '\n', avail) : NULL;
    size_t take = nl ? (size_t)(nl - (f->rbuf + f->rpos)) + 1 : avail;
    if (!len && nl) {   /* the whole line is in rbuf */
      if (*cap < take + 1) {
        char *nb = (char *)realloc(*buf, take + 1);
        if (!nb) { sp_io_runlock(f); return -1; }
        *buf = nb;
        *cap = take + 1;
      }
      memcpy(*buf, f->rbuf + f->rpos, take);
      f->rpos += take;
      sp_io_runlock(f);
      (*buf)[take] = 0;
      return (ssize_t)take;
    }
    if (take && len + take + 1 > acap) {   /* room first, with rlock let go: the allocation may collect */
      sp_io_runlock(f);
      size_t nc = acap * 2 > len + take + 1 ? acap * 2 : len + take + 1;
      if (nc < 256) nc = 256;
      char *na = sp_str_alloc(nc);
      if (len) memcpy(na, acc, len);
      acc = na;
      acap = nc;
      continue;
    }
    if (take) { memcpy(acc + len, f->rbuf + f->rpos, take); f->rpos += take; len += take; }
    sp_io_runlock(f);
    if (nl || !sp_io_rbuf_fill(f)) break;
  }
  if (!len) return -1;
  if (*cap < len + 1) {
    char *nb = (char *)realloc(*buf, len + 1);
    if (!nb) return -1;
    *buf = nb;
    *cap = len + 1;
  }
  memcpy(*buf, acc, len);
  (*buf)[len] = 0;
  return (ssize_t)len;
}

/* As sp_io_rbuf_getline for any single-byte delimiter, returning a GC-allocated
   String directly (with optional chomp). A short record already in rbuf is
   copied via a stack buffer so no malloc/free occurs; a longer record grows in
   GC memory so parks and Thread#raise/#kill cannot leak C heap memory. */
char *sp_io_rbuf_getdelim_str(sp_File *f, int delim, int chomp) {
  SP_GC_ROOT(f);
  char *acc = NULL;
  SP_GC_ROOT_STR(acc);
  size_t len = 0, acap = 0;
  for (;;) {
    sp_io_rlock(f);
    size_t avail = f->rlen - f->rpos;
    char *nl = avail ? (char *)memchr(f->rbuf + f->rpos, delim, avail) : NULL;
    size_t take = nl ? (size_t)(nl - (f->rbuf + f->rpos)) + 1 : avail;
    if (!len && nl && take <= 512) {
      char sb[512];
      memcpy(sb, f->rbuf + f->rpos, take);
      f->rpos += take;
      sp_io_runlock(f);
      size_t n = take;
      if (chomp && n && (unsigned char)sb[n - 1] == (unsigned char)delim) {
        n--;
        if (delim == '\n' && n && sb[n - 1] == '\r') n--;
      }
      char *r = sp_str_alloc(n);
      if (n) memcpy(r, sb, n);
      return r;
    }
    if (take && len + take + 1 > acap) {
      sp_io_runlock(f);
      size_t nc = acap * 2 > len + take + 1 ? acap * 2 : len + take + 1;
      if (nc < 256) nc = 256;
      char *na = sp_str_alloc(nc);
      if (len) memcpy(na, acc, len);
      acc = na;
      acap = nc;
      continue;
    }
    if (take) { memcpy(acc + len, f->rbuf + f->rpos, take); f->rpos += take; len += take; }
    sp_io_runlock(f);
    if (nl || !sp_io_rbuf_fill(f)) break;
  }
  if (!len) return NULL;
  size_t n = len;
  if (chomp && n && (unsigned char)acc[n - 1] == (unsigned char)delim) {
    n--;
    if (delim == '\n' && n && acc[n - 1] == '\r') n--;
  }
  char *r = sp_str_alloc(n);
  if (n) memcpy(r, acc, n);
  return r;
}

/* Does buf[0..len) followed by base[0..end_off) end with a valid match of
   sep[0..sl), respecting the UTF-8 continuation-byte guard when !bin? */
static inline int sp_io_sep_match_at(const char *buf, size_t len, const char *base, size_t end_off,
                                     const char *sep, size_t sl, int bin) {
  size_t total = len + end_off;
  if (total < sl) return 0;
  if (end_off >= sl) {
    unsigned char first = (unsigned char)base[end_off - sl];
    if (!bin && (first & 0xC0) == 0x80 && total > sl) return 0;
    return memcmp(base + end_off - sl, sep, sl) == 0;
  }
  size_t from_buf = sl - end_off;
  unsigned char first = (unsigned char)buf[len - from_buf];
  if (!bin && (first & 0xC0) == 0x80 && total > sl) return 0;
  return memcmp(buf + len - from_buf, sep, from_buf) == 0 &&
         memcmp(base, sep + from_buf, end_off) == 0;
}

/* Multi-byte separator reader for own_buf streams, returning a GC-allocated
   String directly (with optional chomp). Scans each rbuf chunk with memchr on
   the separator's last byte under one rlock per chunk; uses a 512B stack
   buffer spilling to a GC-rooted buffer so parks and Thread#raise/#kill never
   leak C heap memory. */
char *sp_io_rbuf_getsep_str(sp_File *f, const char *sep, size_t sl, int bin, int chomp, int *ended_out) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_STR(sep);
  const size_t max_len = (size_t)SP_STR_SIZE_MASK - sizeof(sp_str_hdr) - 2;
  char sb[512];
  char *acc = NULL;
  SP_GC_ROOT_STR(acc);
  char *buf = sb;
  size_t len = 0, acap = sizeof(sb);
  unsigned char last = (unsigned char)sep[sl - 1];
  int ended = 0;
  for (;;) {
    sp_io_rlock(f);
    size_t avail = f->rlen - f->rpos;
    if (avail == 0) {
      sp_io_runlock(f);
      if (!sp_io_rbuf_fill(f)) break;
      continue;
    }
    const char *base = f->rbuf + f->rpos;
    size_t take = avail;
    int found = 0;
    for (size_t scan = 0; scan < avail; ) {
      const char *hit = (const char *)memchr(base + scan, last, avail - scan);
      if (!hit) break;
      size_t end_off = (size_t)(hit - base) + 1;
      if (sp_io_sep_match_at(buf, len, base, end_off, sep, sl, bin)) {
        take = end_off;
        found = 1;
        break;
      }
      scan = end_off;
    }
    if (take > acap - len) {
      sp_io_runlock(f);
      if (take > max_len - len) sp_raise_cls("NoMemoryError", "failed to allocate memory");
      size_t need = len + take;
      size_t nc = acap <= max_len / 2 ? acap * 2 : max_len;
      while (nc < need) nc = nc <= max_len / 2 ? nc * 2 : max_len;
      char *na = sp_str_alloc(nc);
      if (len) memcpy(na, buf, len);
      acc = na;
      buf = na;
      acap = nc;
      continue;
    }
    memcpy(buf + len, base, take);
    f->rpos += take;
    len += take;
    sp_io_runlock(f);
    if (found) { ended = 1; break; }
    if (!sp_io_rbuf_fill(f)) break;
  }
  if (ended_out) *ended_out = ended;
  if (!len) return NULL;
  size_t n = len;
  if (chomp && ended && n >= sl) n -= sl;
  if (buf == acc && n >= acap / 2) {
    acc[n] = 0;
    sp_str_set_len(acc, n);
    return acc;
  }
  char *r = sp_str_alloc(n);
  if (n) memcpy(r, buf, n);
  return r;
}

/* Consume up to max_take bytes from an own_buf stream into buf + len under one
   rlock, stopping as soon as sep[0..sl) completes (when sl > 0). Returns 0 if
   rbuf is currently empty so the caller can refill via sp_io_rbuf_fill. */
size_t sp_io_rbuf_take_until(sp_File *f, char *buf, size_t len, size_t max_take,
                             const char *sep, size_t sl, int bin, int *ended_out) {
  if (ended_out) *ended_out = 0;
  sp_io_rlock(f);
  size_t avail = f->rlen - f->rpos;
  if (avail == 0) {
    sp_io_runlock(f);
    return 0;
  }
  size_t bound = avail < max_take ? avail : max_take;
  const char *base = f->rbuf + f->rpos;
  size_t take = bound;
  int found = 0;
  if (sl == 1) {
    unsigned char delim = (unsigned char)sep[0];
    int check_cont = !bin && (delim & 0xC0) == 0x80;
    for (size_t scan = 0; scan < bound; ) {
      const char *hit = (const char *)memchr(base + scan, delim, bound - scan);
      if (!hit) break;
      size_t end_off = (size_t)(hit - base) + 1;
      if (!check_cont || len + end_off == 1) {
        take = end_off;
        found = 1;
        break;
      }
      scan = end_off;
    }
  } else if (sl > 1) {
    unsigned char last = (unsigned char)sep[sl - 1];
    for (size_t scan = 0; scan < bound; ) {
      const char *hit = (const char *)memchr(base + scan, last, bound - scan);
      if (!hit) break;
      size_t end_off = (size_t)(hit - base) + 1;
      if (sp_io_sep_match_at(buf, len, base, end_off, sep, sl, bin)) {
        take = end_off;
        found = 1;
        break;
      }
      scan = end_off;
    }
  }
  memcpy(buf + len, base, take);
  f->rpos += take;
  sp_io_runlock(f);
  if (ended_out) *ended_out = found;
  return take;
}

/* As fgets: up to size - 1 bytes, through a "\n", NUL-terminated; NULL at
   the end of the stream with nothing read. */
char *sp_io_rbuf_fgets(sp_File *f, char *buf, int size) {
  if (size <= 0) return NULL;
  int i = 0;
  while (i < size - 1) {
    int c = sp_io_getc(f);
    if (c == EOF) break;
    buf[i++] = (char)c;
    if (c == '\n') break;
  }
  if (i == 0) return NULL;
  buf[i] = 0;
  return buf;
}

/* recv and recvfrom can wait for readability before the first attempt
   or after a nonblocking read. Buffered data is consumed first. */
static void sp_sock_recv_wait(sp_File *f, int fd) {
  if (SP_UNLIKELY(SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE)))
    sp_io_wait_deadline_as(f, POLLIN, sp_io_deadline(f), SP_SOCK_TIMED_OUT);
  else if (fd < 0) sp_io_wait_readable(f);
  else sp_io_rbuf_park(f, fd);
}

/* Bytes straight into buf, past rbuf, parking on EAGAIN: until n bytes
   (all) or the first that arrive, fewer only at the end of the stream. Each
   turn takes what rbuf holds first, under rlock with the read, so bytes
   another reader's fill brought while this read parked are this read's
   next ones, not left behind in rbuf. buf is a String the caller holds
   rooted across the call, since the reads can park. */
static size_t sp_io_rbuf_direct(sp_File *f, char *buf, size_t n, int all, const char *sock_call) {SP_GC_ROOT(f);
  size_t got = 0;
  int parked = 0;   /* as in sp_io_rbuf_fill, for park_first */
  while (got < n) {
    FILE *fp = sp_io_use(f);
    int fd = fileno(fp);
    sp_io_rlock(f);
    size_t held = f->rlen - f->rpos;
    ssize_t r;
    if (held) {
      r = (ssize_t)(held < n - got ? held : n - got);
      memcpy(buf + got, f->rbuf + f->rpos, (size_t)r);
      f->rpos += (size_t)r;
    }
    else r = sp_io_own_read(f, fd, buf + got, n - got);
    int e = errno;
    sp_io_runlock(f);
    sp_io_unuse(f);
    if (r > 0) {
      if (!held && (!parked || (size_t)r == n - got)) { f->park_first = 0; f->park_first_run = 0; }
      got += (size_t)r;
      if (!all) break;
      continue;
    }
    if (r == 0) break;
    if (e == EINTR) continue;
    if (e != EAGAIN && e != EWOULDBLOCK) { errno = e; sp_io_raise_read_errno(sock_call); }
    f->park_first = 1;
    if (sock_call) sp_sock_recv_wait(f, fd);
    else sp_io_rbuf_park(f, fd);
    parked = 1;
  }
  return got;
}

/* IO#read(n) on a handle with own_buf: the bytes rbuf holds, then straight
   into buf for the rest, so a large read neither grows rbuf nor copies its
   bytes twice. n bytes, fewer only at the end of the stream. */
size_t sp_io_rbuf_read_into(sp_File *f, char *buf, size_t n) {
  return sp_io_rbuf_direct(f, buf, n, 1, NULL);
}

/* The descriptor form, for a pipe the runtime holds without a handle (a
   backtick's child): the same park, on the bare fd. */
void sp_io_wait_fd_readable(int fd) { sp_io_park_fd_readable(fd, NULL); }

/* Does a read of this socket answer without waiting: bytes or the end of
   the stream, or ENOTCONN from a stream socket that was never connected or
   is listening? Darwin's and the BSDs' poll never report such a socket
   readable, so the park waited forever where the read raises at once
   (Linux's reports it hung up). A TCP socket whose connect is in progress
   has no peer either and waits. The probe asks the socket's state, which
   takes nothing from it: a peek takes a pending error on Linux. */
static int sp_sock_read_answers_now(int fd) {
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__)
  struct pollfd rp; rp.fd = fd; rp.events = POLLIN; rp.revents = 0;
  if (SP_SIG_BLOCKING(poll(&rp, 1, 0)) > 0) return 1;
#if defined(__APPLE__)
  struct tcp_connection_info ti; socklen_t til = sizeof ti;
  if (getsockopt(fd, IPPROTO_TCP, TCP_CONNECTION_INFO, &ti, &til) == 0)
#else
  struct tcp_info ti; socklen_t til = sizeof ti;
  if (getsockopt(fd, IPPROTO_TCP, TCP_INFO, &ti, &til) == 0)
#endif
    return ti.tcpi_state == TCPS_CLOSED || ti.tcpi_state == TCPS_LISTEN;
  /* a Unix stream socket connects at once: no peer is no connection */
  int type = 0; socklen_t tl = sizeof type;
  if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &tl) != 0 || type != SOCK_STREAM) return 0;
  struct sockaddr_storage ss; socklen_t sl = sizeof ss;
  return getpeername(fd, (struct sockaddr *)&ss, &sl) != 0 && errno == ENOTCONN;
#elif defined(__OpenBSD__)
  /* OpenBSD has no TCP_INFO. Its peek answers ENOTCONN for a socket neither
     connected nor connecting, and leaves a pending error where it is
     (Linux's takes it) */
  char c;
  ssize_t pk = SP_SIG_BLOCKING(recv(fd, &c, 1, MSG_PEEK | MSG_DONTWAIT));
  if (pk == 0) return 1;   /* end of stream: the read returns at once */
  if (pk > 0) return 0;    /* queued bytes: poll applies SO_RCVLOWAT */
  return errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR;
#else
  (void)fd;
  return 0;
#endif
}

/* `probe`: a socket is asked whether its read answers now before the park.
   A listening socket has no peer, so accept parks without it. */
/* A terminal in a non-canonical mode whose read waits for no byte (VMIN 0:
   io/console's raw(min: 0, time: t), Reline draining what is typed) answers
   at once, with nothing or after VTIME, as CRuby's read does: no park, which
   waited for a byte that may never come. */
/* ...its VTIME, in tenths of a second: 0 for a read that answers at once, n
   for one that waits up to n tenths; -1 for a handle that is no such
   terminal. */
static int sp_io_tty_poll_vtime(int fd) {
#if defined(__wasi__) || defined(_WIN32)
  (void)fd; return -1;
#else
  struct termios t;
  if (!isatty(fd) || tcgetattr(fd, &t) != 0 || (t.c_lflag & ICANON) || t.c_cc[VMIN] != 0) return -1;
  return (int)t.c_cc[VTIME];
#endif
}
/* Whether this process reads the terminal from the background: not in its
   foreground process group. Such a read is the kernel's job control (EIO,
   or a stop by SIGTTIN), which a poll never sees, so the read itself must
   run. */
static int sp_io_tty_background(int fd) {
#if defined(__wasi__) || defined(_WIN32)
  (void)fd; return 0;
#else
  pid_t g = tcgetpgrp(fd);
  return g > 0 && g != getpgrp();
#endif
}
static int sp_io_wait_readable_probe(sp_File *f, int probe) {SP_GC_ROOT(f);
  if (!f || !SP_ATOMIC_LOAD(&f->fp, __ATOMIC_RELAXED)) return 1;
  /* a handle with own_buf parks in its reads (sp_io_rbuf_fill); a terminal's wait of VTIME is found here */
  if (f->own_buf && f->own_buf != SP_OWN_TTY) return 1;
  if (!sp_io_parkable(f)) return 1;
  FILE *fp = sp_io_use(f);
  size_t buffered = sp_io_pending(f);
  int fd = fileno(fp);
  sp_io_unuse(f);
  if (buffered > 0) return 1;
#ifdef __APPLE__
  /* (sp_io_fifo_state returns 0 for a read(2) of 0; a blocking read(2)
     here would wait on a writer that opens in between and sends nothing) */
  if (!f->is_sock && sp_io_named_fifo(fd)) {
    int a = sp_io_park_named_fifo(f, fd);
    if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) sp_raise_cls("IOError", "stream closed in another thread");
    return a;
  }
#endif
  if (probe && f->is_sock && sp_sock_read_answers_now(fd)) return 1;
  { int vt = sp_io_tty_poll_vtime(fd);
    /* a background process reads at once: the kernel answers the read with
       EIO or stops the process, as it would have without the wait */
    if (vt >= 0 && sp_io_tty_background(fd)) return 1;
    if (vt == 0) return 1;
    /* a read that waits up to VTIME for a byte: the wait is the scheduler's
       (a timed park), so the other threads run meanwhile, and a wait that
       found no byte is the read's answer (0): the caller does not read,
       which would have had the terminal wait VTIME a second time */
    if (vt > 0) return sp_io_wait_events(f, vt / 10.0, 0) != 0; }
  sp_io_park_fd_readable(fd, &f->closed);
  /* woken by a close from another thread: the handle is gone, and a read
     would touch a descriptor that is closed or already someone else's */
  if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) sp_raise_cls("IOError", "stream closed in another thread");
  return 1;
}
int sp_io_wait_readable(sp_File *f) { return sp_io_wait_readable_probe(f, 1); }

void sp_io_nb_flags_cleared(void) {
  SP_ATOMIC_FETCH_ADD(&sp_io_nb_clear_gen, 1u, __ATOMIC_RELEASE);
}

void sp_io_child_fds_given(void) {
  unsigned int prev = SP_ATOMIC_FETCH_ADD(&sp_io_child_fds_gen, 1u, __ATOMIC_RELEASE);
  if (prev + 1u == 0u) SP_ATOMIC_FETCH_ADD(&sp_io_child_fds_gen, 1u, __ATOMIC_RELEASE);
  SP_ATOMIC_FETCH_ADD(&sp_io_nb_clear_gen, 1u, __ATOMIC_RELEASE);
}

/* Whether a pipe's write end is O_NONBLOCK, setting it on a write end the
   program made. O_NONBLOCK belongs to the open file, which an inherited
   descriptor shares with others (stdout under 2>&1, the shell's terminal),
   whose stdio would then drop bytes on EAGAIN: such a descriptor keeps its
   flags, and its writes poll for room and take at most PIPE_BUF at a time.
   Asked again after each park: a #reopen meanwhile clears the state. */
static int sp_io_pipe_write_nb(sp_File *f, int fd) {
  if (!sp_io_fd_exclusive(f)) return sp_io_own_nb(f, fd);
  unsigned int clear_gen = SP_ATOMIC_LOAD(&sp_io_nb_clear_gen, __ATOMIC_ACQUIRE) & SP_WNB_GEN_MASK;
  unsigned int v = SP_ATOMIC_LOAD(&f->wnb_gen, __ATOMIC_ACQUIRE);
  unsigned int st = SP_WNB_STATE(v);
  if (st == 1u && SP_WNB_GEN(v) == clear_gen) return 1;
  if (st == 2u) return 0;
  if (!st) {
    /* (not once a child may have been given it since it was made: the
       child takes it blocking, and the flag would be set under it) */
    int own = f->wown && sp_io_fd_exclusive(f);
    if (own) sp_io_nb_lock();
#ifdef SP_THREADS
    int stripe = own ? -1 : sp_io_nb_rdlock();
#endif
    clear_gen = SP_ATOMIC_LOAD(&sp_io_nb_clear_gen, __ATOMIC_ACQUIRE) & SP_WNB_GEN_MASK;
    v = SP_ATOMIC_LOAD(&f->wnb_gen, __ATOMIC_ACQUIRE);
    st = SP_WNB_STATE(v);
    if (!st) {
      int ok_own = own && sp_io_fd_exclusive(f);
      int fl = fcntl(fd, F_GETFL);
      unsigned int nst = (fl >= 0 && (fl & O_NONBLOCK ? 1 : ok_own && fcntl(fd, F_SETFL, fl | O_NONBLOCK) == 0)) ? 1u : 2u;
      if (ok_own || nst == 2u)
        SP_ATOMIC_CAS(&f->wnb_gen, &v, SP_WNB_PACK(clear_gen, nst), 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
      st = nst;
    }
    if (own) sp_io_nb_unlock();
#ifdef SP_THREADS
    else sp_io_nb_rdunlock(stripe);
#endif
    return st == 1u;
  }
  /* A child or flag clear may have cleared O_NONBLOCK since it was set.
     The flag is not set again: a child can still be writing to the pipe. */
  return sp_io_own_nb(f, fd);
}

/* The socket write path: straight to the descriptor, looping over short
   writes. The stdio stream is never written through, so there is nothing to
   flush and no read/write switching hazard on the shared FILE*. */
/* op: the operation the error names, "write" for IO#write and the puts
   family, CRuby's "rb_io_syswrite" for IO#syswrite, whose EPIPE on STDOUT is
   reported, where IO#write's ends the program by SIGPIPE (sp_exc_signal_of
   reads the "write - <STDOUT>" tail) */
/* Cache SO_TYPE once on the handle: 1 SOCK_STREAM, 2 SOCK_DGRAM, 3 other
   (e.g. SOCK_SEQPACKET, where Linux write(2) sets MSG_EOR while send(2)
   without MSG_EOR does not). */
static unsigned char sp_sock_wstream(sp_File *f, int fd) {
  unsigned char ws = f->wstream;
  if (!ws) {
    int sotype = 0; socklen_t solen = sizeof sotype;
    if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &sotype, &solen) == 0)
      ws = sotype == SOCK_STREAM ? 1 : sotype == SOCK_DGRAM ? 2 : 3;
    else
      ws = 3;
    f->wstream = ws;
  }
  return ws;
}

#ifdef SP_IO_SENDFILE
/* What sp_sendfile_call leaves to do: nothing (the buffered loop takes
   the rest), call again, wait for room and call again, or raise errno. */
enum { SP_SF_STOP, SP_SF_MORE, SP_SF_WAIT, SP_SF_FAIL };

#ifndef __APPLE__
/* one call sends at most this much, so a safepoint comes between calls */
#define SP_SF_CHUNK ((sp_int)4 << 20)

/* these say sendfile does not take the pair; another error is the copy's,
   and writing again would raise a second SIGPIPE for one failure */
static int sp_sendfile_failed(int e) {
  return e != EINTR && e != EINVAL && e != ENOSYS && e != EOPNOTSUPP;
}
#endif

static sp_int sp_sendfile_call(int in, int out, sp_int offset, sp_int length, int *next) {
  *next = SP_SF_STOP;
#if defined(__APPLE__)
  /* Darwin can report bytes sent together with EAGAIN. */
  off_t sent = length;
  if (sendfile(in, out, (off_t)offset, &sent, NULL, 0) < 0) {
    if (errno == EAGAIN) { if (sent) *next = SP_SF_WAIT; }
    else if (errno != EINTR) sent = 0;
  }
  return (sp_int)sent;
#elif defined(__FreeBSD__)
  /* A length of 0 would mean "to the end of the file": the caller never
     passes one. `sent` counts the bytes that left, on a failure too. */
  off_t sent = 0;
  if (length > SP_SF_CHUNK) length = SP_SF_CHUNK;
  if (sendfile(in, out, (off_t)offset, (size_t)length, NULL, &sent, 0) == 0) {
    if (sent) *next = SP_SF_MORE;
  }
  else if (errno == EAGAIN || errno == EBUSY) *next = SP_SF_WAIT;
  else if (sp_sendfile_failed(errno)) {
    *next = SP_SF_FAIL;
    /* sendfile sends no SIGPIPE here, where a send does */
    if (errno == EPIPE) raise(SIGPIPE);
  }
  return (sp_int)sent;
#else
  off_t at = (off_t)offset;
  if ((sp_int)at != offset) return 0;
  if (length > SP_SF_CHUNK) length = SP_SF_CHUNK;
  ssize_t sent = sendfile(out, in, &at, (size_t)length);
  if (sent > 0) *next = SP_SF_MORE;   /* 0 is the end of the file */
  else if (sent < 0 && errno == EAGAIN) *next = SP_SF_WAIT;
  else if (sent < 0 && sp_sendfile_failed(errno)) *next = SP_SF_FAIL;
  return sent > 0 ? (sp_int)sent : 0;
#endif
}

/* Both handles and the flag lock are dropped before the caller waits for
   the next writable event. */
static sp_int sp_sendfile_once(sp_File *src, sp_File *dst, sp_int offset, sp_int length, int *next, int *err) {
  FILE *in = sp_io_use(src);
  FILE *out = sp_io_try_use(dst);
  sp_int sent = 0;
  *next = SP_SF_STOP;
  if (out) {
    int fd = fileno(out);
#ifdef SP_THREADS
    int stripe = sp_io_nb_rdlock();
#endif
    if (sp_io_own_nb_locked(dst, fd) && sp_sock_wstream(dst, fd) == 1) {
      sent = sp_sendfile_call(fileno(in), fd, offset, length, next);
      *err = errno;
    }
#ifdef SP_THREADS
    sp_io_nb_rdunlock(stripe);
#endif
    sp_io_unuse(dst);
  }
  sp_io_unuse(src);
  return sent;
}

sp_int sp_io_sendfile(sp_File *src, sp_File *dst, sp_int offset, sp_int length) {
  SP_GC_ROOT(src); SP_GC_ROOT(dst);
  if (dst->own_buf != SP_OWN_SOCK) return 0;
  /* only a regular file with bytes at the offset: the rest is the buffered
     loop's, which raises nothing where it has nothing to write */
  struct stat st;
  int reg = fstat(fileno(sp_io_use(src)), &st) == 0 && S_ISREG(st.st_mode);
  sp_io_unuse(src);
  if (!reg || offset >= st.st_size) return 0;
#ifdef __FreeBSD__
  /* a UNIX socket is the buffered loop's: sendfile answers ENOTCONN here once
     the reader has closed, with no SIGPIPE, and can poll writable while it
     takes nothing */
  FILE *out = sp_io_try_use(dst);
  if (!out) return 0;
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  int local = getsockname(fileno(out), (struct sockaddr *)&ss, &sl) != 0 || ss.ss_family == AF_UNIX;
  sp_io_unuse(dst);
  if (local) return 0;
#endif
  /* as sp_sock_write_op: a bad IO#timeout raises before a byte goes out,
     and the deadline is renewed only by progress */
  double deadline = sp_io_deadline(dst);
  sp_int total = 0;
  while (total < length) {
    int next, err = 0;
    sp_int sent = sp_sendfile_once(src, dst, offset + total, length - total, &next, &err);
    total += sent;
    if (next == SP_SF_FAIL) {
      /* the SIGPIPE trap runs before the raise, whatever the errno */
      extern void sp_sig_after_wait(void);
      sp_sig_after_wait();
      errno = err;
      sp_file_raise_errno("sendfile", "socket");
    }
    if (next == SP_SF_STOP || total == length) break;
    if (sent) deadline = sp_io_deadline(dst);
    if (next == SP_SF_WAIT) sp_io_write_wait(dst, deadline);
#ifdef SP_THREADS
    else if (SP_SAFEPOINT_POLL()) sp_safepoint();
#endif
  }
  return total;
}
#endif

static sp_int sp_sock_write_tracked(sp_File *f, const char *s, size_t n, const char *op, size_t *sent_out) {
  double deadline = n ? sp_io_deadline(f) : -1.0;
  /* the descriptor under a use (sp_io_use), let go only across the parks */
  int fd = fileno(sp_io_use(f));
  size_t off = 0;
  /* A pipe's WRITE end is write-only -- nothing reads through its stream -- so
     it can be O_NONBLOCK, and then a write that would block says so instead of
     blocking. That is the cheap shape: no probe on the way in, and the park
     only on the attempt that actually could not proceed. A socket shares its
     descriptor with the stdio READ side, where fgets treats EAGAIN as EOF
     (see sp_io_fdopen_sock), so it cannot carry O_NONBLOCK -- it takes
     MSG_DONTWAIT per send(2) instead, which says the same thing for this one
     call and leaves the descriptor's flags, and the read side, untouched.
     The probe alone was not enough: it answers "there is room", not "there is
     room for all of n", so a 64 KB write into a nearly full buffer still slept
     in the kernel with the collector waiting on this worker (the #4528 shape,
     on the write side). A socket that reads through its own buffer has no
     stdio read side, and its descriptor is O_NONBLOCK like the pipe's, until
     a spawn gives it to a child (sp_io_own_nb), which can happen while this
     write is parked: the flag is asked again after each park. An IO.for_fd
     of such a socket writes as the socket does. */
  int sock = f->is_sock || f->own_buf == SP_OWN_SOCK;
  int nb = f->own_buf == SP_OWN_SOCK && sp_io_own_nb(f, fd);
  if (!sock) nb = sp_io_pipe_write_nb(f, fd);
  while (off < n) {
    ssize_t put;
    size_t want = n - off;
    if (!nb) {   /* frees the worker while the buffer is full */
      sp_io_unuse(f);
      sp_io_write_wait(f, deadline);
      fd = fileno(sp_io_use(f));
      if (f->own_buf == SP_OWN_SOCK) nb = sp_io_own_nb(f, fd);
      else if (!sock) nb = sp_io_pipe_write_nb(f, fd);
    }
    if (sock) {
      /* A datagram or seqpacket send is one message: shortening it would
         deliver two where the caller wrote one, and would hide the EMSGSIZE
         the kernel owes an over-long payload. Only a byte stream is capped. */
      (void)sp_sock_wstream(f, fd);
      /* Linux honours MSG_DONTWAIT: the send returns what fit, or EAGAIN,
         and the park below takes it from there, so the two extra syscalls
         of the room query are not paid on the hot path there. Darwin and
         the BSDs sleep despite the flag, and the query is what keeps them
         out of the kernel. */
#if defined(__linux__)
      long room = -1;
#else
      long room = f->wstream == 1 && !nb ? sp_sock_room(fd) : -1;
#endif
      /* No room: go back to the park above, which is where waiting belongs.
         It cannot spin -- POLLOUT is raised only once the free space reaches
         SO_SNDLOWAT (2048 by default), so a buffer this full does not report
         the descriptor writable and the park really parks. */
      if (room == 0) continue;
      if (room > 0 && (size_t)room < want) want = (size_t)room;
      put = send(fd, s + off, want, SP_MSG_DONTWAIT);
    }
    else {
      /* A blocking pipe that polled writable has room for PIPE_BUF bytes,
         and more than that can sleep in the kernel holding the worker
         while the reader waits for it. Another writer on an inherited pipe
         can take that room between the poll and the write, and the write
         then sleeps in the kernel until a reader drains the pipe: the price
         of leaving the flags of a descriptor the program did not make. */
      if (!nb && want > PIPE_BUF) want = PIPE_BUF;
      put = write(fd, s + off, want);
    }
    if (put < 0) {
      if (errno == EINTR) continue;
      /* (a blocking pipe's write can fail with EAGAIN too: another handle
         on the open file set O_NONBLOCK after this one read the flag) */
      if (errno == EAGAIN || errno == EWOULDBLOCK) {
        sp_io_unuse(f);
        sp_io_write_wait(f, deadline);
        fd = fileno(sp_io_use(f));
        if (f->own_buf == SP_OWN_SOCK) nb = sp_io_own_nb(f, fd);
        else if (!sock) nb = sp_io_pipe_write_nb(f, fd);
        continue;
      }
      int e = errno;
      /* (a handle with a path is named by it, as the stdio path names its:
         a STDOUT written raw is "<STDOUT>", the mark sp_exc_signal_of reads;
         read before the use is let go, after which a reopen on another
         thread may replace the path) */
      const char *name = f->path && f->path[0] ? f->path : (sock ? "socket" : "pipe");
      SP_GC_ROOT_STR(name);
      sp_io_unuse(f);
      errno = e;
      sp_file_raise_errno(op, name);
    }
    off += (size_t)put;
    if (sent_out) *sent_out = off;
    if (put > 0 && off < n) deadline = sp_io_deadline(f);
  }
  sp_io_unuse(f);
  return (sp_int)n;
}
static sp_int sp_sock_write_op(sp_File *f, const char *s, size_t n, const char *op) { return sp_sock_write_tracked(f, s, n, op, NULL); }
static sp_int sp_sock_write(sp_File *f, const char *s, size_t n) { return sp_sock_write_op(f, s, n, "write"); }

/* Direct write to a regular file's descriptor, bypassing the stdio
   buffer. IO#syswrite is unbuffered: the bytes must reach the file
   before the next call returns, so there is nothing to flush and no
   read/write switching hazard on the shared FILE*. A handle whose writes
   park (sp_io_write_parks) keeps sp_sock_write, which already writes
   straight to the descriptor. */
/* A read(2) has moved the descriptor: stdio forgets the offset that a seek
   left it, and asks the descriptor for the next ftello. */
static int sp_io_mode_allows(sp_File *f, int writing);
static void sp_io_offset_moved(FILE *fp) {
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__)
  fp->_flags &= ~0x1000;   /* __SOFF */
#elif defined(__GLIBC__)
  fp->_offset = -1;   /* _IO_pos_BAD */
#else
  (void)fp;
#endif
}
/* Drops what stdio holds to read, with its offset and its end-of-file flag: the
   offset of the stream is that of the descriptor then. */
static void sp_io_read_drop(FILE *fp) {
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
  fpurge(fp);
#else
  __fpurge(fp);   /* (Windows: win32/sp_win32.c) */
#endif
  sp_io_offset_moved(fp);
  sp_io_clear_stale(fp);
}
/* Empties what stdio holds to read, and sets the descriptor to the offset of
   the stream, as CRuby does before a write. Else BSD stdio writes where the
   read of the buffer ended, and glibc crashes on a write while it reads what
   ungetc put back. A pipe has no offset, and keeps its bytes. With more put
   back than was read, the descriptor stays where it is. */
void sp_io_read_settle(sp_File *f) {
  /* (a use, as another thread can close the handle; the call that follows raises then) */
  if (f->own_buf || !sp_io_mode_allows(f, 0) || !sp_io_try_use(f)) return;
  if (sp_io_pending(f) || sp_io_in_backup(f->fp)) {
    /* (under the stream's lock, asked again: dropped in the middle of another thread's syswrite, the
       offset that one sets the stream to was EINVAL) */
    FILE *fp = f->fp;
    flockfile(fp);
    if (sp_io_pending(f) || sp_io_in_backup(fp)) {
      off_t held = (off_t)(sp_io_pending(f) + sp_io_behind_backup(fp));
      if (lseek(fileno(fp), -held, SEEK_CUR) >= 0 || errno == EINVAL) sp_io_read_drop(fp);
    }
    funlockfile(fp);
  }
  sp_io_unuse(f);
}
static int sp_io_seek_used(sp_File *f, off_t off, int whence);
/* A seek of the stream: CRuby drops its buffer there, where stdio can keep it
   and leave a sysread after the seek short. Answers -1 with errno. */
int sp_io_seek(sp_File *f, off_t off, int whence) {
  sp_io_write_settle(f);
  FILE *fp = sp_io_use(f);
  flockfile(fp);
  int r = sp_io_seek_used(f, off, whence), e = errno;
  funlockfile(fp);
  sp_io_unuse(f);
  errno = e;
  return r;
}
static int sp_io_seek_used(sp_File *f, off_t off, int whence) {
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__GLIBC__)
  int fd = f->own_buf ? -1 : fileno(f->fp);
  if (fd >= 0) {
    if (whence == SEEK_CUR) sp_io_read_settle(f);   /* (counts from the offset of the stream) */
    if (lseek(fd, off, whence) < 0) return -1;
    sp_io_read_drop(f->fp);
    return 0;
  }
#endif
  if (fseeko(f->fp, off, whence) != 0) return -1;
  sp_io_read_settle(f);
  return 0;
}
static SP_NORETURN void sp_io_raise_write(sp_File *f, int e);
/* What waits to be written goes out before a read or a seek of the file. */
void sp_io_write_settle(sp_File *f) {
  const char *base;
  int e = 0;
  /* (a stream that only reads has no output, and most reads end here) */
  if (f->own_buf || !sp_io_mode_allows(f, 1) || !sp_io_try_use(f)) return;
#if defined(__GLIBC__)
  /* glibc stays in its mode for writing after a flush, and an ungetc in that
     mode breaks its buffers: a seek to where it is ends the mode */
  const int putting = (f->fp->_flags & 0x800) != 0;   /* _IO_CURRENTLY_PUTTING */
#else
  const int putting = 0;
#endif
  const int output = sp_io_output(f->fp, &base) > 0;
  FILE *fp = f->fp;
  if ((output || putting) && !sp_io_parkable(f)) {   /* a pipe has no offset, and its flush can wait */
    flockfile(fp);
    if (output && fflush(f->fp) != 0) {
      e = errno;
      clearerr(f->fp);
      if (e == EBADF) e = 0;
    }
    if (!e) {
      sp_io_offset_moved(f->fp);
      if (putting) fseeko(f->fp, 0, SEEK_CUR);
    }
    funlockfile(fp);
  }
  sp_io_unuse(f);
  if (e) sp_io_raise_write(f, e);
}
static sp_int sp_io_write_raw(sp_File *f, const char *s, size_t n) {
  FILE *fp = sp_io_enter(f);
  int fd = fileno(fp);
  size_t off = 0;
  flockfile(fp);   /* (the descriptor's offset and the stream's move together) */
  /* Flush whatever stdio still holds: a previous buffered write would
     otherwise land after this direct write and reorder the bytes. A
     flush failure is the same error path as a write failure. */
  int bad = fflush(fp) != 0;
  while (!bad && off < n) {
    ssize_t put = write(fd, s + off, n - off);
    if (put >= 0) off += (size_t)put;
    else bad = errno != EINTR;
  }
  /* Sync the FILE* position with the descriptor: the raw write loop moved
     the descriptor past where stdio thinks it is, and a zero-length write
     is still a valid sync point. Without this, a subsequent ftello,
     buffered read, or buffered write on the same stream would use the
     stale stdio offset. The stream is set to the descriptor's own offset:
     a relative seek (SEEK_CUR) counts from stdio's cached offset, which the
     raw write did not move, and moved the descriptor back to it, so the
     next syswrite overwrote this one. A descriptor with no offset (a pipe,
     a terminal) has none to share, where the relative seek raised ESPIPE. */
  off_t pos = bad ? -1 : lseek(fd, 0, SEEK_CUR);
  if (pos >= 0 && fseeko(fp, pos, SEEK_SET) != 0) bad = 1;
  int e = errno;
  funlockfile(fp);
  errno = e;
  sp_io_leave(f);
  if (bad) sp_file_raise_errno("write", "file");
  sp_io_read_settle(f);
  return (sp_int)n;
}

/* Shared write core: `n` is the operand byte length (strlen for the
   bare-literal-safe entry, sp_str_byte_len for the binary one). */
SP_NORETURN SP_COLD void sp_io_raise_closed(void) {
  sp_raise_cls("IOError", "closed stream");
}

/* Whether the handle's mode takes this direction. The access part ends
   before an encoding suffix; a "+" in it takes both. A socket carries a
   kind label instead of an fopen mode and takes both; a handle with no
   mode reads. */
static int sp_io_mode_allows(sp_File *f, int writing) {
  if (f->is_sock) return !(f->shut & (writing ? 2 : 1));
  const char *m = f->mode && f->mode[0] ? f->mode : "r";
  for (const char *p = m; *p && *p != ':'; p++)
    if (*p == '+') return 1;
  return writing ? (m[0] == 'w' || m[0] == 'a') : m[0] == 'r';
}
/* "can't modify frozen IO: #<IO:<STDOUT>>", raised before the closed check
   as CRuby's is */
static SP_NOINLINE SP_COLD void sp_io_raise_frozen(sp_File *f) {
  const char *msg = sp_sprintf("can't modify frozen %s: %s", sp_io_kind_name(f), sp_File_inspect(f));
  SP_GC_ROOT_STR(msg);
  sp_exc_stage_recv(sp_box_obj(f, SP_BUILTIN_IO));
  sp_raise_cls("FrozenError", msg);
}
static inline void sp_io_check_frozen(sp_File *f) {
  if (SP_UNLIKELY(f && f->frozen)) sp_io_raise_frozen(f);
}
void sp_io_check_writable(sp_File *f) {
  sp_io_check_frozen(f);
  SP_IO_OPEN(f);
  if (!sp_io_mode_allows(f, 1))
    sp_raise_cls("IOError", (&("\xff" "not opened for writing")[1]));
  sp_io_read_settle(f);
}
/* The descriptor, for a call made on it outside this file (File#stat,
   #chmod, #chown, #size): a use of the handle is taken, so a close on
   another thread cannot release the descriptor -- and the next open be
   given its number -- before the call is made. sp_io_fd_unuse drops the
   use and keeps the call's errno. */
int sp_io_fd_use(sp_File *f) {
  SP_IO_OPEN(f);
  sp_stack_ask(0);
  return fileno(sp_io_use(f));
}
void sp_io_fd_unuse(sp_File *f) {
  int e = errno;
  sp_io_unuse(f);
  errno = e;
}
int sp_io_fd_park_use(sp_File *f, int *parked) {
  SP_IO_OPEN(f);
  int fd = fileno(sp_io_use(f));
  *parked = 0;
  for (unsigned int u = SP_ATOMIC_LOAD(&f->uses, __ATOMIC_RELAXED);
       (u & SP_IO_PARKED_MASK) != SP_IO_PARKED_MASK;)
    if (SP_ATOMIC_CAS(&f->uses, &u, u + SP_IO_PARKED_ONE, 1, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
      *parked = 1;
      break;
    }
  return fd;
}
void sp_io_fd_park_unuse(sp_File *f, int parked) {
  int e = errno;
  if (parked) SP_ATOMIC_SUB_FETCH(&f->uses, SP_IO_PARKED_ONE, __ATOMIC_ACQ_REL);
  sp_io_unuse(f);
  errno = e;
}
/* File#size: the buffered output written first, as CRuby flushes before it
   asks; output that cannot be written raises as a write does. Only a
   writable stream is checked: BSD stdio's fflush on a read-only stream
   fails with EBADF, whatever the descriptor's own mode. */
void sp_io_flush_for_size(sp_File *f) {
  SP_IO_OPEN(f);
  FILE *fp = sp_io_use(f);
  int bad = fflush(fp) != 0 && sp_io_mode_allows(f, 1);
  int e = bad ? (errno ? errno : EIO) : 0;
  sp_io_unuse(f);
  if (bad) {
    errno = e;
    sp_file_raise_errno("rb_sys_fail_on_write", f->path ? f->path : "");
  }
}
void sp_io_check_readable(sp_File *f) {
  SP_IO_OPEN(f);
  if (!sp_io_mode_allows(f, 0))
    sp_raise_cls("IOError", (&("\xff" "not opened for reading")[1]));
  sp_io_write_settle(f);
}

/* Do this handle's writes wait in the scheduler while the descriptor is
   full? A socket's do, and so do a pipe's, a FIFO's or a terminal's when
   stdio holds nothing between calls: a sync handle (an IO.pipe write end,
   or STDERR from the start), which stdio leaves unbuffered. STDERR's do
   after `sync = false` as well, and so do those of a handle on the open
   file of an IO.pipe write end (wown: the end itself, a dup of it, a
   stream reopened onto it): another handle on that open file can set
   O_NONBLOCK on it later. So does a handle whose descriptor is O_NONBLOCK
   (cached in the atomic wnb_gen field, read via sp_io_wnb_is_nb), which
   `sync = false` leaves set: stdio would drop bytes on EAGAIN. IO#write,
   IO#puts, IO#print, IO#putc and Kernel#warn all write through
   sp_File_write_len, which asks this. */
static inline int sp_io_nb_now_fd(const sp_File *f, int fd) {
  if (sp_io_fd_exclusive(f)) return sp_io_wnb_is_nb(f);
  int fl = fd >= 0 ? fcntl(fd, F_GETFL) : -1;
  return fl >= 0 && (fl & O_NONBLOCK) != 0;
}

static int sp_io_nb_now(sp_File *f) {
  if (sp_io_fd_exclusive(f)) return sp_io_wnb_is_nb(f);
  FILE *fp = sp_io_try_use(f);
  if (!fp) return 0;
  int nb = sp_io_nb_now_fd(f, fileno(fp));
  sp_io_unuse(f);
  return nb;
}

static int sp_io_write_parks(sp_File *f) {
  if (f->is_sock || f->own_buf == SP_OWN_SOCK) return 1;
  return sp_io_parkable(f) && (f->sync_on || f->fp == stderr || f->wown || sp_io_nb_now(f));
}
/* A stdio write or flush of handle f that stopped: for a reason other than
   a full O_NONBLOCK pipe (EPIPE, the reader of the pipe is gone; ENOSPC) it
   raises that Errno, as CRuby's write does, with the stream's error flag
   cleared so a later write tries again, as CRuby's does. errno is read
   first: the formatting of the message can touch it. */
static void sp_io_write_stopped(sp_File *f) {SP_GC_ROOT(f);
  int e = errno;
  FILE *fp = sp_io_try_use(f);
  if (fp) { clearerr(fp); sp_io_unuse(f); }   /* whatever stopped it, the flag goes before any retry */
  if (!e || e == EAGAIN || e == EWOULDBLOCK || e == EINTR) return;
  errno = e;
  sp_file_raise_errno("write", f->path && f->path[0] ? f->path : "pipe");
}
#if !SP_IO_STDIO_WBUF_READABLE
/* A write past f->wbuf, for a large write or a terminal: flush ownership is held for the whole of it, so another
   thread's write does not come between its chunks. done stays 0 where a reopen changed the kind of descriptor. */
typedef struct { sp_File *f; const char *s; size_t n; sp_int put; int done; } sp_io_write_whole_ctx;
static void sp_io_write_whole_run(void *p) {
  sp_io_write_whole_ctx *c = (sp_io_write_whole_ctx *)p;
  sp_io_flush_pending(c->f);
  if (!sp_io_write_parks(c->f) && !sp_io_parkable(c->f)) return;
  SP_ATOMIC_STORE(&c->f->wwhole, 1, __ATOMIC_RELEASE);
  c->put = sp_sock_write(c->f, c->s, c->n);
  c->done = 1;
}
static int sp_io_write_whole(sp_File *f, const char *s, size_t n, sp_int *put) {SP_GC_ROOT(f);SP_GC_ROOT_STR(s);
  sp_io_write_whole_ctx c = { f, s, n, 0, 0 };
  int owned = sp_io_wflush_acquire(f);
  sp_exc_guard_state st;
  int raised = sp_exc_call_guarded(sp_io_write_whole_run, &c, &st);
  if (owned) SP_ATOMIC_STORE(&f->wwhole, 0, __ATOMIC_RELEASE);
  if (owned) sp_io_wflush_release(f);
  if (raised) sp_exc_replay(&st);
  *put = c.put;
  return c.done;
}
#endif
static sp_int sp_File_write_len(sp_File *f, const char *s, size_t n) {SP_GC_ROOT(f);SP_GC_ROOT_STR(s);
  /* the raw loop is what fwrite would do on an unbuffered stream, and it can
     park between attempts. Flush stdio output buffered before the handle
     switched to the parking path (for example when O_NONBLOCK is set on a
     shared descriptor after an earlier buffered write). Other handles use
     stdio, serialized against concurrent flushes and reopens via wactive. */
  unsigned int wgen = 0;
  for (;;) {
    /* Wait for any in-flight flush or reopen before inspecting descriptor
       mode, sync or parkability, which reopen may change. */
    if (SP_UNLIKELY(SP_ATOMIC_LOAD(&f->wflush_owner, __ATOMIC_ACQUIRE) != 0))
      sp_io_flush_pending(f);
    if (SP_UNLIKELY(SP_ATOMIC_LOAD(&f->wclosing, __ATOMIC_ACQUIRE)))
      sp_raise_cls("IOError", "stream closed in another thread");
    if (sp_io_write_parks(f)) {
      if (!f->own_buf || sp_io_wbuf_has_work(f))
        sp_io_flush_pending(f);
      return sp_sock_write(f, s, n);
    }
#if !SP_IO_STDIO_WBUF_READABLE
    /* On an opaque-FILE libc (musl), fflush discards buffered bytes on EAGAIN.
       Keep buffered writes to parkable handles outside FILE in f->wbuf so a
       parked flush preserves unsent bytes when the descriptor becomes
       non-blocking or fills. */
    if (!f->own_buf && SP_ATOMIC_LOAD(&f->fp, __ATOMIC_ACQUIRE) != stdout && sp_io_parkable(f)) {
      FILE *fp = sp_io_use(f);
      int tty = isatty(fileno(fp));
      sp_io_unuse(f);
      size_t cur = SP_ATOMIC_LOAD(&f->wlen, __ATOMIC_ACQUIRE);
      if (tty || n >= 8192 || (cur > 0 && cur >= 8192 - n)) {
        if (tty || n >= 8192) {
          sp_int put;
          if (sp_io_write_whole(f, s, n, &put)) return put;
          continue;
        }
        if (cur > 0 || sp_io_wbuf_has_work(f)) sp_io_flush_pending(f);
        if (sp_io_write_parks(f) || f->own_buf ||
            SP_ATOMIC_LOAD(&f->fp, __ATOMIC_ACQUIRE) == stdout || !sp_io_parkable(f))
          continue;
      }
      size_t wlen = 0;
      int app = sp_io_wbuf_append_if_idle(f, s, n, &wlen);
      if (app < 0) sp_raise_cls("IOError", "stream closed in another thread");
      if (app == 0) {
        if (!sp_io_mode_allows(f, 1)) sp_raise_cls("IOError", (&("\xff" "not opened for writing")[1]));
        continue;
      }
      if (wlen >= 8192) sp_io_flush_pending(f);
      return (sp_int)n;
    }
#endif
    if (SP_UNLIKELY(SP_ATOMIC_LOAD(&f->wlen, __ATOMIC_ACQUIRE) > 0)) {
      sp_io_flush_pending(f);
      continue;
    }
    wgen = sp_io_wactive_enter(f);
    if (SP_UNLIKELY(SP_ATOMIC_LOAD(&f->wclosing, __ATOMIC_SEQ_CST))) {
      sp_io_wactive_leave(f, wgen);
      sp_raise_cls("IOError", "stream closed in another thread");
    }
    unsigned long long owner = SP_ATOMIC_LOAD(&f->wflush_owner, __ATOMIC_SEQ_CST);
    unsigned long long me = owner ? sp_io_cur_owner() : 0;
    if (SP_UNLIKELY((owner != 0 && owner != me) ||
                    SP_ATOMIC_LOAD(&f->wlen, __ATOMIC_ACQUIRE) > 0 ||
                    sp_io_write_parks(f))) {
      sp_io_wactive_leave(f, wgen);
      continue;
    }
#if !SP_IO_STDIO_WBUF_READABLE
    if (SP_UNLIKELY(!f->own_buf && f->fp != stdout && sp_io_parkable(f))) {
      sp_io_wactive_leave(f, wgen);
      continue;
    }
#endif
    break;
  }
  FILE *fp = sp_io_try_use(f);
  if (!fp) {
    sp_io_wactive_leave(f, wgen);
    sp_raise_cls("IOError", "stream closed in another thread");
  }
  size_t put = fwrite(s, 1, n, fp);
  sp_io_unuse(f);
  sp_io_wactive_leave(f, wgen);
  if (SP_UNLIKELY(put < n)) sp_io_write_stopped(f);
  return (sp_int)put;
}
/* Kernel#warn's line on $stderr's handle: the same write as IO#write, whose
   IOError a closed or read-only stream gives. CRuby writes to the process's
   own stderr with stdio, whether or not STDERR is closed. */
void sp_File_write_bytes(sp_File *f, const char *s, size_t n) {SP_GC_ROOT(f);SP_GC_ROOT_STR(s);
  if (f == sp_io_stderr() &&
      (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_ACQUIRE) || SP_ATOMIC_LOAD(&f->wclosing, __ATOMIC_ACQUIRE))) {
    if (n && s) (void)fwrite(s, 1, n, stderr);
    return;
  }
  if (n && f != sp_io_stderr()) sp_io_check_writable(f);
  sp_File_write_len(f, s, n);
}

sp_int sp_File_write(sp_File *f, const char *s) {SP_GC_ROOT(f);SP_GC_ROOT_STR(s);
  /* an empty write is 0 on a closed handle too, as in CRuby */
  if (!s || !s[0]) return 0;
  sp_io_check_writable(f);
  return sp_File_write_len(f, s, strlen(s));
}

/* Binary-safe write: sizes the operand with the header length, so an embedded
   NUL reaches the descriptor instead of truncating the write (IO#read and
   File.read already return such bytes; only the write side dropped them).
   Reads s[-1], so it is for CODEGEN-emitted String values only -- the same
   value class String#<< / #replace already size this way. Runtime-internal
   callers and codegen's synthesized "" / "\n" literals are bare C literals
   with no marker byte and must use the plain entry above. */
sp_int sp_File_write_bin(sp_File *f, const char *s) {SP_GC_ROOT(f);SP_GC_ROOT_STR(s);
  if (!s) return 0;
  size_t n = sp_str_byte_len(s);
  if (n == 0) return 0;
  sp_io_check_writable(f);
  return sp_File_write_len(f, s, n);
}

/* Keep the file alive while the argument's to_s runs. A String returned
   by to_s carries its full byte count, including any embedded NUL. */
sp_int sp_File_write_poly(sp_File *f, sp_RbVal v) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_RBVAL(v);
  size_t n;
  const char *text = sp_poly_to_s_bytes(v, &n);
  if (!n) return 0;
  sp_io_check_writable(f);
  return sp_File_write_len(f, text, n);
}

/* IO#syswrite receives the byte count along with the pointer. A regular file writes
   straight to the descriptor (sp_io_write_raw), bypassing the stdio
   buffer: syswrite is unbuffered, so the bytes are on disk before the
   call returns and a read back through the same or another handle sees
   them without a flush. */
sp_int sp_File_syswrite(sp_File *f, const char *s, size_t n) {SP_GC_ROOT(f);SP_GC_ROOT_STR(s);
  sp_io_check_frozen(f);
  SP_IO_OPEN(f);
  sp_io_check_writable(f);
  if (!s) return 0;
  /* (its error is syswrite's, as CRuby names it: an EPIPE of STDOUT here is
     reported, not the silent SIGPIPE exit of IO#write's) */
  if (sp_io_wbuf_has_work(f))
    sp_io_flush_pending(f);
  if (sp_io_write_parks(f)) return sp_sock_write_op(f, s, n, "rb_io_syswrite");
  return sp_io_write_raw(f, s, n);
}

sp_int sp_File_syswrite_poly(sp_File *f, sp_RbVal v) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_RBVAL(v);
  size_t n;
  const char *text = sp_poly_to_s_bytes(v, &n);
  return sp_File_syswrite(f, text, n);
}

sp_bool sp_File_tty_p(sp_File *f) {
  int r = isatty(sp_io_fd_use(f));
  sp_io_fd_unuse(f);
  return r ? 1 : 0;
}

sp_int sp_File_fileno(sp_File *f) {
  SP_IO_OPEN(f);
  if (f->fno_plus1) return (sp_int)(f->fno_plus1 - 1);
  int fd = sp_io_fd_use(f);
  sp_io_fd_unuse(f);
  return (sp_int)fd;
}

/* IO#winsize -> [rows, cols]. Queries the terminal; an open non-tty
   (pipe/file) has no size and raises the ioctl's Errno (ENOTTY), as CRuby's
   io/console does. A closed handle is the macro's IOError, as everywhere. */
sp_IntArray *sp_File_winsize(sp_File *f) {
  struct winsize ws;
  int r = ioctl(sp_io_fd_use(f), TIOCGWINSZ, &ws);
  sp_io_fd_unuse(f);
  if (r != 0) {
    int e = errno;
    sp_raise_cls(sp_errno_class_name(e), strerror(e));
  }
  sp_IntArray *a = sp_IntArray_new();
  sp_IntArray_push(a, (sp_int)ws.ws_row);
  sp_IntArray_push(a, (sp_int)ws.ws_col);
  return a;
}

/* io/console's IO#raw { }, IO#noecho { }, IO#cooked { } and their bang forms.
   Spinel desugars the block forms into
   `s = io.__sp_tty_mode(kind); begin ... ensure io.__sp_tty_restore(s) end`,
   and Fluxpinel calls the same runtime entries directly.
   The terminal's settings are saved and the mode set as CRuby's console.c
   sets it (set_rawmode: cfmakeraw, then ECHOE and ECHOK off; set_noecho:
   ECHO, ECHOE, ECHOK and ECHONL off; set_cookedmode: canonical line discipline
   and echo back on), applied with TCSANOW on POSIX and SetConsoleMode on
   Windows. A handle that is not a terminal raises ENOTTY, as CRuby's does.
   Answers the slot the saved settings sit in, for the restore; nested modes
   take a slot each. */
#if defined(__wasi__)
/* No termios or console mode: no handle is a terminal whose mode can be set. */
sp_int sp_File_tty_mode(sp_File *f, sp_int kind) {
  (void)kind;
  SP_IO_OPEN(f);
  sp_raise_cls(sp_errno_class_name(ENOTTY), strerror(ENOTTY));
  return 0;
}
sp_int sp_File_tty_mode_opts(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime) { (void)intr; (void)vmin; (void)vtime; return sp_File_tty_mode(f, kind); }
sp_int sp_File_tty_mode_ds(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime_ds) { (void)intr; (void)vmin; (void)vtime_ds; return sp_File_tty_mode(f, kind); }
sp_int sp_File_tty_set(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime) { return sp_File_tty_mode_opts(f, kind, intr, vmin, vtime); }
sp_int sp_File_tty_set_ds(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime_ds) { return sp_File_tty_mode_ds(f, kind, intr, vmin, vtime_ds); }
sp_int sp_File_tty_restore(sp_File *f, sp_int slot) { (void)f; (void)slot; return 0; }
#else
#ifdef _WIN32
/* The console of Windows has no termios: set the mode of the console handle.
   Only the calls this section makes are declared, as <windows.h> would bring
   its own sockets next to the shim's. */
__declspec(dllimport) int __stdcall GetConsoleMode(void *h, unsigned long *mode);
__declspec(dllimport) int __stdcall SetConsoleMode(void *h, unsigned long mode);
#define SP_CON_PROCESSED_INPUT 0x0001
#define SP_CON_LINE_INPUT      0x0002
#define SP_CON_ECHO_INPUT      0x0004
#define SP_CON_VT_INPUT        0x0200
typedef unsigned long sp_tty_state;
static int sp_tty_get(int fd, sp_tty_state *st) {
  void *h = (void *)_get_osfhandle(fd);
  if (h == (void *)-1 || !GetConsoleMode(h, st)) { errno = ENOTTY; return -1; }
  return 0;
}
static int sp_tty_put(int fd, const sp_tty_state *st) {
  void *h = (void *)_get_osfhandle(fd);
  if (h == (void *)-1 || !SetConsoleMode(h, *st)) { errno = ENOTTY; return -1; }
  return 0;
}
/* min: and time: have no Windows console mode; intr: keeps Ctrl-C as a signal. */
static void sp_tty_apply(sp_tty_state *t, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime_ds) {
  (void)vmin; (void)vtime_ds;
  if (kind == 1) {
    *t &= ~(unsigned long)(SP_CON_LINE_INPUT | SP_CON_ECHO_INPUT);
    /* set, not kept: an outer raw (or a raw!) has cleared it */
    if (intr == 1) *t |= SP_CON_PROCESSED_INPUT;
    else *t &= ~(unsigned long)SP_CON_PROCESSED_INPUT;
    *t |= SP_CON_VT_INPUT;
  } else if (kind == 3) {
    *t |= (unsigned long)(SP_CON_PROCESSED_INPUT | SP_CON_LINE_INPUT | SP_CON_ECHO_INPUT);
    *t &= ~(unsigned long)SP_CON_VT_INPUT;
  } else {
    *t &= ~(unsigned long)SP_CON_ECHO_INPUT;
  }
}
#else
typedef struct termios sp_tty_state;
static int sp_tty_get(int fd, sp_tty_state *st) { return tcgetattr(fd, st); }
static int sp_tty_put(int fd, const sp_tty_state *st) { return tcsetattr(fd, TCSANOW, st); }
/* The mode on the settings read from the terminal: raw (kind 1) is
   cfmakeraw's, keeping the interrupt keys with intr, and min and time set
   the read's VMIN and VTIME (vtime_ds in tenths of a second); noecho (2)
   drops the echo flags alone; cooked (3) turns the line discipline back on,
   as CRuby's set_cookedmode. */
static void sp_tty_apply(sp_tty_state *t, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime_ds) {
  if (kind == 1) {
    cfmakeraw(t);
    t->c_lflag &= ~(tcflag_t)(ECHOE | ECHOK);
    if (intr == 1) { t->c_iflag |= BRKINT; t->c_lflag |= ISIG; t->c_oflag |= OPOST; }
    /* io/console saturates both settings at an unsigned byte. */
    if (vmin >= 0) t->c_cc[VMIN] = (cc_t)(vmin > UCHAR_MAX ? UCHAR_MAX : vmin);
    if (vtime_ds >= 0) t->c_cc[VTIME] = (cc_t)(vtime_ds > UCHAR_MAX ? UCHAR_MAX : vtime_ds);
  } else if (kind == 3) {
    t->c_iflag |= (tcflag_t)(BRKINT | ISTRIP | ICRNL | IXON);
    t->c_oflag |= (tcflag_t)OPOST;
    t->c_lflag |= (tcflag_t)(ECHO | ECHOE | ECHOK | ECHONL | ICANON | ISIG | IEXTEN);
  } else {
    t->c_lflag &= ~(tcflag_t)(ECHO | ECHOE | ECHOK | ECHONL);
  }
}
#endif
/* Overflow-safe seconds -> tenths conversion for AOT sp_File_tty_mode_opts /
   sp_File_tty_set (which pass an integer seconds value, or -1 when unset). */
static sp_int sp_tty_sec_to_ds(sp_int vtime) {
  if (vtime < (sp_int)(INT_MIN / 10) || vtime > (sp_int)(INT_MAX / 10))
    sp_raise_cls("RangeError", sp_sprintf("integer %lld too big to convert to `int'", (long long)vtime));
  return vtime < 0 ? -1 : vtime * 10;
}
/* Each block owns one snapshot. Keep the integer handle used by the
   desugared ensure, including for blocks that finish out of order. Only
   publication and removal are serialized, never a terminal operation. */
typedef struct sp_tty_saved {
  sp_tty_state state;
  int fd;
  sp_int slot;
  struct sp_tty_saved *next;
} sp_tty_saved;
static sp_tty_saved *sp_tty_active;
#ifdef SP_THREADS
static pthread_mutex_t sp_tty_mu = PTHREAD_MUTEX_INITIALIZER;
#endif
sp_int sp_File_tty_mode(sp_File *f, sp_int kind) { return sp_File_tty_mode_ds(f, kind, -1, -1, -1); }
/* ... with raw's keywords: intr 1 keeps the interrupt keys live (ISIG,
   BRKINT and OPOST stay, as CRuby's set_rawmode with intr: true), min and
   time set the read's VMIN and VTIME; -1 leaves each as the mode has it. */
static sp_int sp_tty_change(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime_ds, int save) {
  int fd = sp_io_fd_use(f);
  sp_tty_state t;
  if (sp_tty_get(fd, &t) != 0) {
    int e = errno;
    sp_io_fd_unuse(f);
    sp_raise_cls(sp_errno_class_name(e), strerror(e));
  }
  sp_tty_saved *saved = NULL;
  if (save) {
    saved = malloc(sizeof *saved);
    if (!saved) {
      sp_io_fd_unuse(f);
      sp_oom_die();
    }
    saved->state = t;
    saved->fd = fd;
  }
  sp_tty_apply(&t, kind, intr, vmin, vtime_ds);
  int r = sp_tty_put(fd, &t);
  int e = errno;
  sp_io_fd_unuse(f);
  if (r != 0) {
    free(saved);
    sp_raise_cls(sp_errno_class_name(e), strerror(e));
  }
  if (!saved) return 0;
#ifdef SP_THREADS
  sp_mutex_rt_lock(&sp_tty_mu);
#endif
  /* The first gap in the ordered list is a free handle. */
  sp_int slot = 0;
  sp_tty_saved **link = &sp_tty_active;
  while (*link && (*link)->slot == slot) {
    slot++;
    link = &(*link)->next;
  }
  saved->slot = slot;
  saved->next = *link;
  *link = saved;
#ifdef SP_THREADS
  sp_mutex_rt_unlock(&sp_tty_mu);
#endif
  return slot;
}
sp_int sp_File_tty_mode_ds(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime_ds) {
  /* Both engines arm the restore handler after this call. Check before
     changing the terminal or publishing a snapshot that could be lost. */
  sp_exc_check_room();
  return sp_tty_change(f, kind, intr, vmin, vtime_ds, 1);
}
sp_int sp_File_tty_mode_opts(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime) {
  if (vmin < (sp_int)INT_MIN || vmin > (sp_int)INT_MAX)
    sp_raise_cls("RangeError", sp_sprintf("integer %lld too big to convert to `int'", (long long)vmin));
  return sp_File_tty_mode_ds(f, kind, intr, vmin, sp_tty_sec_to_ds(vtime));
}
/* raw! / cooked!: the mode set for good, without saving a snapshot. */
sp_int sp_File_tty_set_ds(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime_ds) {
  return sp_tty_change(f, kind, intr, vmin, vtime_ds, 0);
}
sp_int sp_File_tty_set(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime) {
  if (vmin < (sp_int)INT_MIN || vmin > (sp_int)INT_MAX)
    sp_raise_cls("RangeError", sp_sprintf("integer %lld too big to convert to `int'", (long long)vmin));
  return sp_File_tty_set_ds(f, kind, intr, vmin, sp_tty_sec_to_ds(vtime));
}
/* The settings slot `slot` saved, back on the terminal they came from,
   provided the handle is still open on the same descriptor. */
sp_int sp_File_tty_restore(sp_File *f, sp_int slot) {
#ifdef SP_THREADS
  sp_mutex_rt_lock(&sp_tty_mu);
#endif
  sp_tty_saved **link = &sp_tty_active;
  while (*link && (*link)->slot != slot) link = &(*link)->next;
  sp_tty_saved *saved = *link;
  if (saved) *link = saved->next;
#ifdef SP_THREADS
  sp_mutex_rt_unlock(&sp_tty_mu);
#endif
  if (!saved) return 0;
  /* Retire the snapshot before checking the stream. Like io/console, a
     block that closed its IO raises IOError here, even for autoclose: false.
     Never restore through the old descriptor alone: it may be reused. */
  sp_tty_state state = saved->state;
  int original = saved->fd;
  free(saved);
  int fd = sp_io_fd_use(f);
  if (fd == original) sp_tty_put(fd, &state);
  sp_io_fd_unuse(f);
  return 0;
}
#endif

/* io/console's IO#echo?, IO#echo= and IO#iflush, #oflush and #ioflush, on a
   descriptor (packages/io/io/console.rb binds them): echo? asks for ECHO or
   ECHONL, echo= sets or clears ECHO, ECHOE, ECHOK and ECHONL, as CRuby's
   console.c (echo_p, set_echo), and the flushes are tcflush's (which: 0 the
   input, 1 the output, 2 both). A descriptor that is no terminal raises
   tcgetattr's Errno (ENOTTY), as CRuby's does. */
#if defined(__wasi__) || defined(_WIN32)
sp_int sp_io_console_echo_p(sp_int fd) { (void)fd; sp_raise_cls(sp_errno_class_name(ENOTTY), strerror(ENOTTY)); return 0; }
sp_int sp_io_console_echo_set(sp_int fd, sp_int on) { (void)on; return sp_io_console_echo_p(fd); }
sp_int sp_io_console_flush(sp_int fd, sp_int which) { (void)which; return sp_io_console_echo_p(fd); }
#else
static void sp_io_console_fail(void) { int e = errno; sp_raise_cls(sp_errno_class_name(e), strerror(e)); }
sp_int sp_io_console_echo_p(sp_int fd) {
  struct termios t;
  if (tcgetattr((int)fd, &t) != 0) sp_io_console_fail();
  return (t.c_lflag & (ECHO | ECHONL)) != 0;
}
sp_int sp_io_console_echo_set(sp_int fd, sp_int on) {
  struct termios t;
  if (tcgetattr((int)fd, &t) != 0) sp_io_console_fail();
  if (on) t.c_lflag |= (tcflag_t)(ECHO | ECHOE | ECHOK | ECHONL);
  else t.c_lflag &= ~(tcflag_t)(ECHO | ECHOE | ECHOK | ECHONL);
  if (tcsetattr((int)fd, TCSANOW, &t) != 0) sp_io_console_fail();
  return 0;
}
sp_int sp_io_console_flush(sp_int fd, sp_int which) {
  if (tcflush((int)fd, which == 0 ? TCIFLUSH : which == 1 ? TCOFLUSH : TCIOFLUSH) != 0) sp_io_console_fail();
  return 0;
}
#endif

/* IO#winsize= [rows, cols] or [rows, cols, xpixel, ypixel], as CRuby's
   io/console: any other length is ArgumentError, and a handle that is not a
   terminal raises the ioctl's Errno (ENOTTY) rather than answering quietly,
   since a size that was not set is not something to carry on from. Answers
   its argument, which is what an assignment yields. A pty master is the case
   that needs it: the program sizes the terminal its child sees. */
sp_IntArray *sp_File_set_winsize(sp_File *f, sp_IntArray *size) {
  SP_IO_OPEN(f);
  sp_int n = size ? size->len : 0;
  if (n != 2 && n != 4) {
    char msg[96];
    snprintf(msg, sizeof msg, "wrong number of arguments (given %lld, expected 2 or 4)", (long long)n);
    sp_raise_cls("ArgumentError", msg);
  }
  const sp_int *v = size->data + size->start;
  struct winsize ws;
  memset(&ws, 0, sizeof ws);
  ws.ws_row = (unsigned short)v[0];
  ws.ws_col = (unsigned short)v[1];
  if (n == 4) {
    ws.ws_xpixel = (unsigned short)v[2];
    ws.ws_ypixel = (unsigned short)v[3];
  }
#ifdef TIOCSWINSZ
  int r = ioctl(sp_io_fd_use(f), TIOCSWINSZ, &ws);
  sp_io_fd_unuse(f);
  if (r != 0) {
    int e = errno;
    sp_raise_cls(sp_errno_class_name(e), strerror(e));
  }
#else
  /* a platform with no terminal-size ioctl (wasm32-wasi) */
  (void)ws;
  sp_raise_cls("NotImplementedError", "winsize= is not implemented on this platform");
#endif
  return size;
}

/* The standard streams are singletons in static storage, not GC allocations.
   Reads of $stdout / $stderr compile straight to these calls and only ever
   dereference the result, so nothing scanned ever held one -- until
   `$stderr = $stdout` stored it into a real global slot, which the generated
   globals hook marks. sp_gc_mark decides what a pointer is from the byte
   before it, finds whatever .bss happens to sit there, fabricates a header at
   obj - sizeof(sp_gc_hdr) and calls the scan pointer read out of it (#3410).

   Give them the tag the collector already reads as "static storage, leave it
   alone", the same one a rodata string literal carries, in the last byte of a
   whole header (sp_static_gc_hdr): the mark returns at the byte, and freeze
   and frozen? have a header of the stream's own. */
typedef struct { sp_static_gc_hdr g; sp_File f; } sp_StaticFile;
_Static_assert(offsetof(sp_StaticFile, f) == sizeof(sp_gc_hdr), "the header must sit immediately before the sp_File");

sp_File *sp_io_stdout(void) {
  static sp_StaticFile s = { SP_STATIC_GC_HDR_INIT, { NULL, SPL("<STDOUT>"), SPL("w") } };
  if (!s.f.fp) s.f.fp = stdout;
  return &s.f;
}

/* Set while STDOUT's descriptor is O_NONBLOCK, or its open file is the
   program's own IO.pipe end, which a write sets so: a bare print, puts or p
   then leaves stdio out (sp_io_stdout_put_raw). A regular file stays in
   stdio: its write(2) is whole with O_NONBLOCK set, and IO#seek and IO#pos
   read the stream's offset. Set where the handle's write state changes. */
int sp_io_stdout_raw;
/* Set while the STDOUT handle is closed (sp_File_close): a bare print, puts
   or p then raises IOError, as a write through the handle does, instead of
   writing to the stream the handle no longer stands for. */
int sp_io_stdout_closed;
static void sp_io_stdout_raw_note(sp_File *f) {
  struct stat st;
  if (f->fp != stdout) return;
  int raw = (f->wown || sp_io_wnb_is_nb(f)) && !(fstat(fileno(stdout), &st) == 0 && S_ISREG(st.st_mode));
#ifdef SP_NO_NONBLOCK_STDOUT
  /* a build for a console that stays the console (docs/baremetal-exceptions.md)
     has no cooperative write for bare puts / print / p: STDOUT made
     non-blocking, or reopened onto a pipe of the program's own, is refused
     here rather than left to block the worker a reader fiber runs on */
  if (raw) sp_raise_cls("NotImplementedError", "STDOUT is non-blocking or a pipe of the program's own, "
                        "which a build with SP_NO_NONBLOCK_STDOUT does not write to");
#endif
  sp_io_stdout_raw = raw;
}

/* STDOUT's descriptor may be O_NONBLOCK: at start (sp_main_stack_run),
   after IO#fcntl with F_SETFL on a handle that shares its open file, and
   after an fwrite that stopped with EAGAIN (sp_io_stdout_rest). The one
   place that reads the flag for STDOUT: the stream is unbuffered from here
   on, because glibc drops what stdio holds when a flush of a full pipe
   fails with EAGAIN, and STDOUT's writes wait for room. The callers have
   flushed what stdio held. */
void sp_io_stdout_nb_note(void) {
#ifdef SP_THREADS
  int stripe = sp_io_nb_rdlock();
#endif
  unsigned int gen = SP_ATOMIC_LOAD(&sp_io_nb_clear_gen, __ATOMIC_ACQUIRE);
  int fl = fcntl(fileno(stdout), F_GETFL);
  int nb = fl >= 0 && (fl & O_NONBLOCK);
  sp_File *f = sp_io_stdout();
  if (nb) SP_ATOMIC_STORE(&f->wnb_gen, SP_WNB_PACK(gen, 1), __ATOMIC_RELEASE);
#ifdef SP_THREADS
  sp_io_nb_rdunlock(stripe);
#endif
  if (!nb) return;
  setvbuf(stdout, NULL, _IONBF, 0);
  sp_io_stdout_raw_note(f);
}

/* a bare puts or print that writes to the C stdout, in a program that
   freezes an IO */
void sp_io_stdout_check_frozen(void) { sp_io_check_frozen(sp_io_stdout()); }

/* A bare print, puts or p of the n bytes of s, then a newline when nl is
   set, while sp_io_stdout_raw is set: one sp_sock_write on STDOUT's handle,
   which waits for room in a full pipe as IO#write does on STDOUT. stdio
   would lose bytes on EAGAIN, and its stream is unbuffered here, so the
   bytes follow what printf wrote. The bytes are copied first: a String
   buffer can move while the thread is parked. */
void sp_io_stdout_put_raw(const char *s, size_t n, int nl) {
  sp_File *f = sp_io_stdout();
  size_t k = n + (nl ? 1 : 0);
  char line[512];
  if (!k) return;
  if (k <= sizeof line) {
    if (n) memcpy(line, s, n);
    if (nl) line[n] = '\n';
    sp_sock_write(f, line, k);
  }
  else {
    SP_GC_ROOT_STR(s);
    char *copy = sp_str_alloc(k); SP_GC_ROOT_STR(copy);
    memcpy(copy, s, n);
    if (nl) copy[n] = '\n';
    sp_sock_write(f, copy, k);
  }
  /* a spawn gave the descriptor to a child, blocking (sp_io_pipe_write_nb):
     stdio's writes are whole again */
  if (!sp_io_wnb_is_nb(f) && !f->wown) sp_io_stdout_raw = 0;
}

/* fflush(stdout) on an O_NONBLOCK descriptor, waiting for room after each
   EAGAIN. Apple's stdio has the unwritten bytes after EAGAIN; glibc has
   dropped them, and its second fflush returns 0. 0 once stdio is empty. */
static int sp_io_stdout_drain(sp_File *f) {
  for (;;) {
    clearerr(stdout);
    if (fflush(stdout) == 0) return 0;
    if (errno != EAGAIN && errno != EWOULDBLOCK) return -1;
    sp_io_write_wait(f, -1.0);
  }
}

/* A bare print, puts or p whose fwrite stopped with EAGAIN after put bytes
   of s and its newline: STDOUT's descriptor became O_NONBLOCK outside the
   runtime (another process on the open file, a C extension), and the pipe
   was full. The bytes in stdio's buffer go first, then the rest of this
   call, and later calls leave stdio out. This one call is inexact: glibc
   has dropped the bytes its buffer had at the failed flush, and BSD stdio
   leaves out of put the bytes it copied before that flush, which are
   written twice. Another error (EPIPE: the pipe's reader is gone) raises
   its Errno, as CRuby's does (sp_io_write_stopped). */
void sp_io_stdout_rest(const char *s, size_t n, int nl, size_t put, int err) {SP_GC_ROOT_STR(s);
  if (err != EAGAIN && err != EWOULDBLOCK) { errno = err; sp_io_write_stopped(sp_io_stdout()); return; }
  sp_File *f = sp_io_stdout();
  size_t off = put < n ? put : n;
  size_t k = n - off + (nl && put <= n ? 1 : 0);
  char *rest = sp_str_alloc(k); SP_GC_ROOT_STR(rest);
  if (n - off) memcpy(rest, s + off, n - off);
  if (k > n - off) rest[n - off] = '\n';
  if (sp_io_stdout_drain(f) != 0) return;
  sp_io_stdout_nb_note();
  sp_io_stdout_put_raw(rest, k, 0);
}

sp_File *sp_io_stderr(void) {
  static sp_StaticFile s = { SP_STATIC_GC_HDR_INIT, { NULL, SPL("<STDERR>"), SPL("w") } };
  if (!s.f.fp) { s.f.fp = stderr; s.f.sync_on = 1; }   /* sync, as in CRuby; stdio starts stderr unbuffered */
  return &s.f;
}

sp_File *sp_io_stdin(void) {
  static sp_StaticFile s = { SP_STATIC_GC_HDR_INIT, { NULL, SPL("<STDIN>"), SPL("r") } };
  if (!s.f.fp) s.f.fp = stdin;
  return &s.f;
}

/* ARGF's stream as a handle, for its reads that take a separator, a limit or
   chomp: (sp_argf_gets_limit). Another stream (NULL once one ends) starts it
   afresh. */
sp_File *sp_io_argf(FILE *fp) {
  static sp_StaticFile s = { SP_STATIC_GC_HDR_INIT, { NULL, SPL("ARGF"), SPL("r") } };
  if (s.f.fp != fp) {
    sp_File z = { fp, SPL("ARGF"), SPL("r") };
    s.f = z;
  }
  return &s.f;
}

/* IO.console (io/console): the controlling terminal, a File on /dev/tty
   opened for reading and writing on the first ask and kept for the program's
   life, as CRuby keeps it; nil where the process has none (the open fails).
   The kept File is marked with the standard streams. One a program closed
   stays closed for whoever holds it, and the next ask opens a new one. Two
   threads asking at once publish one File: the one that loses closes its
   own and answers the other's. */
sp_File *sp_io_console(void) {
  sp_File *f = SP_ATOMIC_LOAD(&sp_io_console_f, __ATOMIC_ACQUIRE);
  SP_GC_ROOT(f);
  while (!f || SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) {   /* (a close on another thread writes it so) */
    int fd = open("/dev/tty", O_RDWR | O_CLOEXEC);
    if (fd < 0) return NULL;
    sp_File *made = sp_io_fdopen(fd, SPL("r+"));   /* (a marked literal: the File keeps it as its mode, sp_File_scan) */
    SP_GC_ROOT(made);
    made->path = SPL("/dev/tty");
    made->is_file = 1;
    sp_File_set_sync(made, 1);
    SP_ATOMIC_STORE(&sp_gc_mark_static_streams_hook, sp_io_mark_static_streams, __ATOMIC_RELEASE);
    if (SP_ATOMIC_CAS(&sp_io_console_f, &f, made, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return made;
    /* (f is now the File another thread published; made was never seen by
       anyone: its FILE is closed here and the finalizer finds none) */
    fclose(made->fp);
    made->fp = NULL;
  }
  return f;
}

sp_bool sp_io_frozen(sp_File *f) { return f ? (sp_bool)f->frozen : TRUE; }
sp_File *sp_io_freeze(sp_File *f) { if (f) f->frozen = 1; return f; }

/* Declared in sp_sched.h, which sp_io.c does not include (it is deliberately
   self-contained); the single-threaded build gets the no-op definition. */
void sp_sched_ev_forget(int fd);

/* The part of a close that may not stop halfway (sp_sched_finish): from the
   closed flag to the release of the stream */
typedef struct { sp_File *f; int r; } sp_io_closing;
static void sp_io_close_finish(void *p) {
  sp_io_closing *c = (sp_io_closing *)p;
  SP_ATOMIC_STORE(&c->f->closed, 1, __ATOMIC_RELAXED);
  sp_sched_ev_forget(fileno(SP_ATOMIC_LOAD(&c->f->fp, __ATOMIC_RELAXED)));
  /* a thread still inside a read or write releases the FILE when it leaves */
  c->r = sp_io_unuse(c->f);
}
static void sp_io_close_std_finish(void *p) {
  sp_File *f = (sp_File *)p;
  FILE *fp = SP_ATOMIC_LOAD(&f->fp, __ATOMIC_RELAXED);
  if (fp == stdout) sp_io_stdout_closed = 1;
  SP_ATOMIC_STORE(&f->closed, 1, __ATOMIC_RELEASE);
  sp_sched_ev_forget(fileno(fp));
}

/* The close itself, once the handle is known not to be a standard stream. */
static int sp_io_close_handle(sp_File *f) {
  if (f->popen_pid > 0) SP_STACK_ASK(2048);   /* (it waits for the child) */
  SP_STACK_TOUCH();
  /* made now, so the release below never has to open it */
  (void)sp_io_closed_sentinel();
  /* Two threads closing one handle at once both passed the caller's check
     and both fclosed the FILE: a double free (two pumps of a connection
     closing it from their ensures, #8205's test). The one that sets the
     closing bit owns the close; the other finds it already taken. The owner
     takes a use of its own, so a user leaving meanwhile cannot release the
     FILE under it. */
  for (unsigned int u = sp_io_uses_settled(f);;) {
    if (u & SP_IO_CLOSING) return 0;
    if (u & SP_IO_REOPENING) { u = sp_io_uses_settled(f); continue; }
    if (SP_ATOMIC_CAS(&f->uses, &u, (u + 1) | SP_IO_CLOSING, 1, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) break;
  }
  sp_io_closing c = { f, 0 };
  sp_sched_finish(sp_io_close_finish, &c);
  int r = c.r;
  /* the child of an IO.popen with no block is reaped by the close that
     owns it, which sets $? as CRuby's IO#close does */
  if (f->popen_pid > 0) {
    extern int sp_sched_wait_child_flags(int pid, int *status, int flags);
    extern void sp_sig_after_wait(void);
    extern int sp_last_status, sp_last_pid;
    int pid = f->popen_pid, st = 0;
    f->popen_pid = 0;
    if (sp_sched_wait_child_flags(pid, &st, 0) == pid) { sp_last_status = st; sp_last_pid = pid; }
    sp_sig_after_wait();
  }
  return r;
}

sp_File *sp_io_popen_attach(sp_File *f, sp_int pid) {
  if (f) f->popen_pid = (int)pid;
  return f;
}
/* IO#pid: the popen child's, nil for any other handle (and once closed) */
sp_RbVal sp_io_popen_pid(sp_File *f) {
  if (f && SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) sp_raise_cls("IOError", "closed stream");
  return f && f->popen_pid > 0 ? sp_box_int(f->popen_pid) : sp_box_nil();
}
/* A mode that both reads and writes ("r+") has one handle for the child's
   stdin and stdout: a connected stream pair, whose #close_write shuts the
   writing side down so the child sees EOF, as CRuby's second pipe's close
   does. The program's end presents as an IO. */
void sp_io_popen_duplex_pair(int fds[2]) {
  sp_sock_socketpair(AF_UNIX, SOCK_STREAM, 0, fds);
}
sp_File *sp_io_popen_duplex_end(int fds[2], int i) {
  sp_File *f = sp_io_fdopen_sock_try(fds[i], SPL("popen"), 1);
  if (!f) {
    if (i == 0) close(fds[1]);
    sp_raise_cls("IOError", "fdopen failed");
  }
  return f;
}

static void sp_io_flush_pending_run(void *p) { sp_io_flush_pending((sp_File *)p); }

/* Mark the handle as closing for writes under f->wlock before deciding
   whether close must drain through the parking flush path. Pairs with
   sp_io_wbuf_append_if_idle (under f->wlock) and sp_File_write_len's stdio
   path (seq-cst wclosing/wactive) so each write either finishes before
   wclosing is set and is drained here, or sees wclosing and raises IOError
   without appending. */
static int sp_io_close_begin_wbuf(sp_File *f, FILE *fp) {
  sp_io_wlock(f);
  SP_ATOMIC_STORE(&f->wclosing, 1, __ATOMIC_SEQ_CST);
  int need = f->wlen > 0 ||
             SP_ATOMIC_LOAD(&f->wflushing, __ATOMIC_ACQUIRE) != 0 ||
             sp_io_wactive_count(f) != 0;
  sp_io_wunlock(f);
  if (!need && !f->own_buf && fp != stdout && fp != stderr && fp != stdin &&
      sp_io_mode_allows(f, 1) && sp_io_parkable(f)) {
    FILE *ufp = sp_io_try_use(f);
    if (ufp) {
      const char *base;
      if (sp_io_output(ufp, &base) > 0) need = 1;
      sp_io_unuse(f);
    }
  }
  return need;
}

sp_int sp_File_close(sp_File *f) {
  SP_GC_ROOT(f);
  /* The shared stdin/stdout/stderr handles (sp_io_stdout and the others)
     close as CRuby's do: the handle reads as closed and every operation on
     it raises IOError (a shell's `echo x >&-` relies on the write failing),
     while the libc stream is never fclosed and the descriptor stays open,
     as CRuby keeps 0, 1 and 2: the runtime's own messages keep their
     stream, and a reopen gives the handle a stream again (sp_File_reopen
     takes the open handle's way for it, the FILE and the uses word being
     kept). Kernel#puts and its kin write to stdout directly, so they read
     sp_io_stdout_closed. */
  /* Take the descriptor out of the scheduler's readiness set BEFORE it stops
     being ours. The registration is persistent, so this is the one place a
     handle's fd dies where we can be exact; everything else that could strand
     one -- a raw close behind our back, exec, a dup we did not make -- is left
     to the self-healing arm, which re-adds on ENOENT (#4306). */
  /* The handle reads as closed BEFORE the parked readers are woken and the
     descriptor is closed, and what it carries once the FILE is released is
     the /dev/null sentinel, not the freed FILE: a reader readied by the
     forget retries on another worker and raises on the flag; one that loads
     the stream later reads EOF from the sentinel instead of dereferencing
     NULL. One inside a descriptor read holds a use, so the FILE and the
     number stay its own until it leaves (#4546). */
  FILE *fp = f ? SP_ATOMIC_LOAD(&f->fp, __ATOMIC_RELAXED) : NULL;
  if (fp && !SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED) &&
      sp_io_close_begin_wbuf(f, fp)) {
    sp_exc_guard_state flush_st;
    int flush_raised = sp_exc_call_guarded(sp_io_flush_pending_run, f, &flush_st);
    const char *fmsg = flush_raised ? flush_st.msg : NULL;
    void *fobj = flush_raised ? flush_st.obj : NULL;
    void *fcause = flush_raised ? flush_st.cause : NULL;
    sp_RbVal fuw = flush_raised ? flush_st.uw_value : sp_box_nil();
    SP_GC_ROOT_STR(fmsg); SP_GC_ROOT(fobj); SP_GC_ROOT(fcause); SP_GC_ROOT_RBVAL(fuw);
    int r = 0;
    fp = SP_ATOMIC_LOAD(&f->fp, __ATOMIC_RELAXED);
    if (fp && !SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED) && fp != stdout && fp != stderr && fp != stdin) {
      if (flush_raised) sp_io_wbuf_release(f);
      r = sp_io_close_handle(f);
    } else if (fp && !SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) {
      fflush(fp);
      sp_io_wbuf_release(f);
      SP_STACK_TOUCH();
      sp_sched_finish(sp_io_close_std_finish, f);
    }
    if (flush_raised) sp_exc_replay(&flush_st);
    return r;
  }
  if (fp && !SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED) && fp != stdout && fp != stderr && fp != stdin)
    return sp_io_close_handle(f);
  if (fp && !SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) {
    fflush(fp);
    /* the bare-output flag first, then the handle reads as closed (a release
       the reopen's acquire pairs with: a reopen that finds the handle closed
       clears both, after both were set), then the parked readers are woken,
       to find it closed, as sp_io_close_handle orders them */
    SP_STACK_TOUCH();
    sp_sched_finish(sp_io_close_std_finish, f);
    size_t wlen = 0;
    char *wb = sp_io_wbuf_take(f, &wlen);
    if (wb && wlen) sp_io_wbuf_drain_raw(fp, wb, wlen, 1);
    free(wb);
  }
  return 0;
}

sp_bool sp_File_closed_p(sp_File *f) {
  return !f || !SP_ATOMIC_LOAD(&f->fp, __ATOMIC_RELAXED) || SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED);
}
FILE *sp_io_closed_sentinel(void) {
  /* acquire: a thread that finds the stream another one opened reads it whole */
  if (!SP_ATOMIC_LOAD(&sp_io_closed_sentinel_fp, __ATOMIC_ACQUIRE)) {
    FILE *s = fopen("/dev/null", "r+");
    if (!s) s = fopen("/dev/null", "r");
#ifndef _WIN32
    /* No descriptor is free, or the system is WASI, which has no /dev/null
       (nor any path the host did not grant): an in-memory stream positioned
       at its end reads EOF the same way ("r" makes the whole buffer
       readable, so it starts at the end). A write racing a close fails here
       rather than being discarded. */
    if (!s) { static char none[1]; if ((s = fmemopen(none, sizeof none, "r"))) fseek(s, 0, SEEK_END); }
#endif
    if (!s) sp_raise_cls("IOError", "cannot open /dev/null");
#if !defined(_WIN32) && !defined(__wasi__)
    if (fileno(s) >= 0) fcntl(fileno(s), F_SETFD, fcntl(fileno(s), F_GETFD) | FD_CLOEXEC);
#endif
    if (!SP_ATOMIC_CAS(&sp_io_closed_sentinel_fp, &(FILE *){NULL}, s, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) fclose(s);
  }
  return SP_ATOMIC_LOAD(&sp_io_closed_sentinel_fp, __ATOMIC_ACQUIRE);
}

/* The Ruby class a handle presents as, for the NoMethodError texts and #inspect.
   The kind label a socket carries in ->mode is what tells the socket classes
   apart; a path-backed handle, and one that File.new made of a descriptor, is
   a File and everything else is an IO. */
const char *sp_io_kind_name(sp_File *f) {
  /* a NULL handle IS nil (the readiness family answers nil on timeout), so it
     names NilClass -- both for #class and for the NoMethodError texts */
  if (!f) return SPL("NilClass");
  if (f->is_sock && f->mode) {
    if (strcmp(f->mode, "tcpserver") == 0) return SPL("TCPServer");
    if (strcmp(f->mode, "tcp") == 0) return SPL("TCPSocket");
    if (strcmp(f->mode, "udp") == 0) return SPL("UDPSocket");
    if (strcmp(f->mode, "unix") == 0) return SPL("UNIXSocket");
    if (strcmp(f->mode, "unixserver") == 0) return SPL("UNIXServer");
    if (strcmp(f->mode, "socket") == 0) return SPL("Socket");
  }
  if (f->is_file || (f->path && f->path[0] && f->path[0] != '<')) return SPL("File");
  return SPL("IO");
}

/* The builtin superclass chain for a handle's class, mirroring the one the
   generated TU carries for class VALUES (sp_builtin_superclass). A handle
   answers #is_a? from its kind, which is a runtime property, so the walk lives
   here rather than in the emitted switch. io_super_name (src/analyze_util.c)
   is the compiler's copy; keep the two the same. */
static const char *sp_io_super_of(const char *k) {
  if (strcmp(k, "TCPServer") == 0)   return SPL("TCPSocket");
  if (strcmp(k, "TCPSocket") == 0)   return SPL("IPSocket");
  if (strcmp(k, "UDPSocket") == 0)   return SPL("IPSocket");
  if (strcmp(k, "IPSocket") == 0)    return SPL("BasicSocket");
  if (strcmp(k, "UNIXServer") == 0)  return SPL("UNIXSocket");
  if (strcmp(k, "UNIXSocket") == 0)  return SPL("BasicSocket");
  if (strcmp(k, "Socket") == 0)      return SPL("BasicSocket");
  if (strcmp(k, "BasicSocket") == 0) return SPL("IO");
  if (strcmp(k, "File") == 0)        return SPL("IO");
  if (strcmp(k, "IO") == 0)          return SPL("Object");
  if (strcmp(k, "Object") == 0)      return SPL("BasicObject");
  return NULL;
}
sp_bool sp_io_is_a(sp_File *f, const char *cls) {SP_GC_ROOT(f);
  if (!cls) return 0;
  if (strcmp(cls, "Kernel") == 0) return 1;   /* Object includes Kernel */
  if (!f) return strcmp(cls, "NilClass") == 0 || strcmp(cls, "Object") == 0 || strcmp(cls, "BasicObject") == 0;
  /* IO includes Enumerable (File and the sockets through it); a NULL
     handle is nil, and a stat answer a File::Stat, neither of them one */
  int stat = f && f->mode && (strcmp(f->mode, "stat") == 0 || strcmp(f->mode, "lstat") == 0);
  if (strcmp(cls, "Enumerable") == 0 || strcmp(cls, "File::Constants") == 0) return f && !stat;   /* (and File::Constants, as Enumerable) */
  /* a stat's handle is a File::Stat, which is a Comparable and no IO */
  if (stat)
    return strcmp(cls, "File::Stat") == 0 || strcmp(cls, "Comparable") == 0 ||
           strcmp(cls, "Object") == 0 || strcmp(cls, "BasicObject") == 0;
  for (const char *k = sp_io_kind_name(f); k; k = sp_io_super_of(k))
    if (strcmp(k, cls) == 0) return 1;
  return 0;
}
int sp_io_pick_class(sp_File *f, const char *const *names, const int *idx) {SP_GC_ROOT(f);
  if (!f) return SP_IO_PICK_MISS;
  if (f->mode && (strcmp(f->mode, "stat") == 0 || strcmp(f->mode, "lstat") == 0)) return SP_IO_PICK_MISS;
  /* Removing a builtin reveals any ancestor but cannot fall back
     to the very builtin that was removed. */
  int fallback = SP_IO_PICK_MISS;
  for (const char *k = sp_io_kind_name(f); k; k = sp_io_super_of(k))
    for (int i = 0; names[i]; i++) {
      if (strcmp(k, names[i]) != 0) continue;
      if (idx[i] == SP_IO_PICK_REMOVED) fallback = SP_IO_PICK_UNDEF;
      else if (idx[i] != SP_IO_PICK_INHERIT) return idx[i];
    }
  return fallback;
}
sp_bool sp_io_instance_of(sp_File *f, const char *cls) {SP_GC_ROOT(f);
  if (cls && f && f->mode && (strcmp(f->mode, "stat") == 0 || strcmp(f->mode, "lstat") == 0))
    return strcmp(cls, "File::Stat") == 0;
  return cls && strcmp(sp_io_kind_name(f), cls) == 0;
}

/* Socket:: numeric constants. Their values differ between Linux and the BSDs
   (SO_REUSEADDR is 2 on Linux, 0x0004 on macOS), so they are resolved here --
   where the system headers are in scope -- rather than baked into the emitted
   C as literals. Some systems define EAI_BADFLAGS as -1, so a numeric
   result alone cannot tell a Ruby constant from a missing name. */
typedef struct { const char *name; sp_int value; } SpSockConst;
static const SpSockConst sp_sock_constants[] = {
    { "SOL_SOCKET", SOL_SOCKET }, { "IPPROTO_TCP", IPPROTO_TCP },
    { "IPPROTO_IP", IPPROTO_IP }, { "IPPROTO_UDP", IPPROTO_UDP },
    { "SO_REUSEADDR", SO_REUSEADDR }, { "SO_KEEPALIVE", SO_KEEPALIVE },
    { "SO_BROADCAST", SO_BROADCAST }, { "SO_RCVBUF", SO_RCVBUF },
    { "SO_SNDBUF", SO_SNDBUF }, { "SO_ERROR", SO_ERROR },
    { "SO_LINGER", SO_LINGER }, { "SO_TYPE", SO_TYPE },
#ifdef SO_REUSEPORT
    { "SO_REUSEPORT", SO_REUSEPORT },
#endif
    { "TCP_NODELAY", TCP_NODELAY },
    /* keepalive tuning and the timeout/credential options a client needs to
       configure a long-lived connection (#3541). Each is guarded: the names
       differ across platforms (macOS spells the idle timer TCP_KEEPALIVE). */
#ifdef TCP_KEEPIDLE
    { "TCP_KEEPIDLE", TCP_KEEPIDLE },
#endif
#ifdef TCP_KEEPALIVE
    { "TCP_KEEPALIVE", TCP_KEEPALIVE },
#endif
#ifdef TCP_KEEPINTVL
    { "TCP_KEEPINTVL", TCP_KEEPINTVL },
#endif
#ifdef TCP_KEEPCNT
    { "TCP_KEEPCNT", TCP_KEEPCNT },
#endif
#ifdef TCP_MAXSEG
    { "TCP_MAXSEG", TCP_MAXSEG },
#endif
#ifdef TCP_CONNECTION_INFO
    { "TCP_CONNECTION_INFO", TCP_CONNECTION_INFO },
#endif
#ifdef TCP_CONGESTION
    { "TCP_CONGESTION", TCP_CONGESTION },
#endif
#ifdef TCP_COOKIE_TRANSACTIONS
    { "TCP_COOKIE_TRANSACTIONS", TCP_COOKIE_TRANSACTIONS },
#endif
#ifdef TCP_QUEUE_SEQ
    { "TCP_QUEUE_SEQ", TCP_QUEUE_SEQ },
#endif
#ifdef TCP_REPAIR
    { "TCP_REPAIR", TCP_REPAIR },
#endif
#ifdef TCP_REPAIR_OPTIONS
    { "TCP_REPAIR_OPTIONS", TCP_REPAIR_OPTIONS },
#endif
#ifdef TCP_REPAIR_QUEUE
    { "TCP_REPAIR_QUEUE", TCP_REPAIR_QUEUE },
#endif
#ifdef TCP_THIN_DUPACK
    { "TCP_THIN_DUPACK", TCP_THIN_DUPACK },
#endif
#ifdef TCP_THIN_LINEAR_TIMEOUTS
    { "TCP_THIN_LINEAR_TIMEOUTS", TCP_THIN_LINEAR_TIMEOUTS },
#endif
#ifdef TCP_TIMESTAMP
    { "TCP_TIMESTAMP", TCP_TIMESTAMP },
#endif
#ifdef TCP_USER_TIMEOUT
    { "TCP_USER_TIMEOUT", TCP_USER_TIMEOUT },
#endif
#ifdef SO_RCVTIMEO
    { "SO_RCVTIMEO", SO_RCVTIMEO },
#endif
#ifdef SO_SNDTIMEO
    { "SO_SNDTIMEO", SO_SNDTIMEO },
#endif
#ifdef SO_RCVLOWAT
    { "SO_RCVLOWAT", SO_RCVLOWAT },
#endif
#ifdef SO_SNDLOWAT
    { "SO_SNDLOWAT", SO_SNDLOWAT },
#endif
#ifdef SO_OOBINLINE
    { "SO_OOBINLINE", SO_OOBINLINE },
#endif
#ifdef SO_DONTROUTE
    { "SO_DONTROUTE", SO_DONTROUTE },
#endif
#ifdef SO_ACCEPTCONN
    { "SO_ACCEPTCONN", SO_ACCEPTCONN },
#endif
#ifdef SO_SNDBUFFORCE
    { "SO_SNDBUFFORCE", SO_SNDBUFFORCE },
#endif
#ifdef SO_RCVBUFFORCE
    { "SO_RCVBUFFORCE", SO_RCVBUFFORCE },
#endif
#ifdef SO_SECURITY_AUTHENTICATION
    { "SO_SECURITY_AUTHENTICATION", SO_SECURITY_AUTHENTICATION },
#endif
#ifdef SO_SECURITY_ENCRYPTION_TRANSPORT
    { "SO_SECURITY_ENCRYPTION_TRANSPORT", SO_SECURITY_ENCRYPTION_TRANSPORT },
#endif
#ifdef SO_SECURITY_ENCRYPTION_NETWORK
    { "SO_SECURITY_ENCRYPTION_NETWORK", SO_SECURITY_ENCRYPTION_NETWORK },
#endif
#ifdef SO_GET_FILTER
    { "SO_GET_FILTER", SO_GET_FILTER },
#endif
#ifdef SO_PEERSEC
    { "SO_PEERSEC", SO_PEERSEC },
#endif
#ifdef SO_PASSSEC
    { "SO_PASSSEC", SO_PASSSEC },
#endif
#ifdef SO_MARK
    { "SO_MARK", SO_MARK },
#endif
#ifdef SO_TIMESTAMPING
    { "SO_TIMESTAMPING", SO_TIMESTAMPING },
#endif
#ifdef SO_PROTOCOL
    { "SO_PROTOCOL", SO_PROTOCOL },
#endif
#ifdef SO_DOMAIN
    { "SO_DOMAIN", SO_DOMAIN },
#endif
#ifdef SO_RXQ_OVFL
    { "SO_RXQ_OVFL", SO_RXQ_OVFL },
#endif
#ifdef SO_WIFI_STATUS
    { "SO_WIFI_STATUS", SO_WIFI_STATUS },
#endif
#ifdef SO_PEEK_OFF
    { "SO_PEEK_OFF", SO_PEEK_OFF },
#endif
#ifdef SO_NOFCS
    { "SO_NOFCS", SO_NOFCS },
#endif
#ifdef SO_LOCK_FILTER
    { "SO_LOCK_FILTER", SO_LOCK_FILTER },
#endif
#ifdef SO_SELECT_ERR_QUEUE
    { "SO_SELECT_ERR_QUEUE", SO_SELECT_ERR_QUEUE },
#endif
#ifdef SO_BUSY_POLL
    { "SO_BUSY_POLL", SO_BUSY_POLL },
#endif
#ifdef SO_MAX_PACING_RATE
    { "SO_MAX_PACING_RATE", SO_MAX_PACING_RATE },
#endif
#ifdef SO_BPF_EXTENSIONS
    { "SO_BPF_EXTENSIONS", SO_BPF_EXTENSIONS },
#endif
#ifdef SO_SETFIB
    { "SO_SETFIB", SO_SETFIB },
#endif
#ifdef SO_RTABLE
    { "SO_RTABLE", SO_RTABLE },
#endif
#ifdef SO_INCOMING_CPU
    { "SO_INCOMING_CPU", SO_INCOMING_CPU },
#endif
#ifdef SO_INCOMING_NAPI_ID
    { "SO_INCOMING_NAPI_ID", SO_INCOMING_NAPI_ID },
#endif
#ifdef SO_CONNECT_TIME
    { "SO_CONNECT_TIME", SO_CONNECT_TIME },
#endif
#ifdef IPPROTO_IPV6
    { "IPPROTO_IPV6", IPPROTO_IPV6 },
#endif
#ifdef IPV6_V6ONLY
    { "IPV6_V6ONLY", IPV6_V6ONLY },
#endif
#ifdef IPV6_MTU_DISCOVER
    { "IPV6_MTU_DISCOVER", IPV6_MTU_DISCOVER },
#endif
#ifdef IP_TTL
    { "IP_TTL", IP_TTL },
#endif
#ifdef IP_TOS
    { "IP_TOS", IP_TOS },
#endif
#ifdef IP_HDRINCL
    { "IP_HDRINCL", IP_HDRINCL },
#endif
#ifdef IP_XFRM_POLICY
    { "IP_XFRM_POLICY", IP_XFRM_POLICY },
#endif
#ifdef IP_TRANSPARENT
    { "IP_TRANSPARENT", IP_TRANSPARENT },
#endif
#ifdef IP_MULTICAST_IF
    { "IP_MULTICAST_IF", IP_MULTICAST_IF },
#endif
#ifdef IP_MULTICAST_TTL
    { "IP_MULTICAST_TTL", IP_MULTICAST_TTL },
#endif
#ifdef IP_MULTICAST_LOOP
    { "IP_MULTICAST_LOOP", IP_MULTICAST_LOOP },
#endif
#ifdef IP_ADD_MEMBERSHIP
    { "IP_ADD_MEMBERSHIP", IP_ADD_MEMBERSHIP },
#endif
#ifdef IP_DROP_MEMBERSHIP
    { "IP_DROP_MEMBERSHIP", IP_DROP_MEMBERSHIP },
#endif
#ifdef IPV6_UNICAST_HOPS
    { "IPV6_UNICAST_HOPS", IPV6_UNICAST_HOPS },
#endif
#ifdef IPV6_MULTICAST_IF
    { "IPV6_MULTICAST_IF", IPV6_MULTICAST_IF },
#endif
#ifdef IPV6_MULTICAST_HOPS
    { "IPV6_MULTICAST_HOPS", IPV6_MULTICAST_HOPS },
#endif
#ifdef IPV6_MULTICAST_LOOP
    { "IPV6_MULTICAST_LOOP", IPV6_MULTICAST_LOOP },
#endif
#ifdef IPV6_JOIN_GROUP
    { "IPV6_JOIN_GROUP", IPV6_JOIN_GROUP },
#endif
#ifdef IPV6_LEAVE_GROUP
    { "IPV6_LEAVE_GROUP", IPV6_LEAVE_GROUP },
#endif
#ifdef SO_TIMESTAMP
    { "SO_TIMESTAMP", SO_TIMESTAMP },
#endif
#ifdef SO_NOSIGPIPE
    { "SO_NOSIGPIPE", SO_NOSIGPIPE },
#endif
#ifdef TCP_FASTOPEN
    { "TCP_FASTOPEN", TCP_FASTOPEN },
#endif
#ifdef TCP_NOPUSH
    { "TCP_NOPUSH", TCP_NOPUSH },
#endif
#ifdef TCP_CORK
    { "TCP_CORK", TCP_CORK },
#endif
#ifdef IPPROTO_ICMP
    { "IPPROTO_ICMP", IPPROTO_ICMP },
#else
    { "IPPROTO_ICMP", 1 },
#endif
#ifdef IPPROTO_ICMPV6
    { "IPPROTO_ICMPV6", IPPROTO_ICMPV6 },
#endif
#ifdef IPPROTO_RAW
    { "IPPROTO_RAW", IPPROTO_RAW },
#else
    { "IPPROTO_RAW", 255 },
#endif
#ifdef IPPROTO_BIP
    { "IPPROTO_BIP", IPPROTO_BIP },
#endif
#ifdef SOCK_RAW
    { "SOCK_RAW", SOCK_RAW },
#endif
#ifdef SOCK_SEQPACKET
    { "SOCK_SEQPACKET", SOCK_SEQPACKET },
#endif
#ifdef SOCK_RDM
    { "SOCK_RDM", SOCK_RDM },
#endif
#ifdef AF_UNSPEC
    { "AF_UNSPEC", AF_UNSPEC }, { "PF_UNSPEC", PF_UNSPEC },
#endif
#ifdef MSG_PEEK
    { "MSG_PEEK", MSG_PEEK },
#endif
#ifdef SOMAXCONN
    { "SOMAXCONN", SOMAXCONN },
#else
    { "SOMAXCONN", 5 },
#endif
#ifdef MSG_WAITALL
    { "MSG_WAITALL", MSG_WAITALL },
#endif
#ifdef MSG_DONTROUTE
    { "MSG_DONTROUTE", MSG_DONTROUTE },
#endif
#ifdef MSG_OOB
    { "MSG_OOB", MSG_OOB },
#endif
#ifdef MSG_FIN
    { "MSG_FIN", MSG_FIN },
#endif
#ifdef MSG_SYN
    { "MSG_SYN", MSG_SYN },
#endif
#ifdef MSG_RST
    { "MSG_RST", MSG_RST },
#endif
#ifdef MSG_FASTOPEN
    { "MSG_FASTOPEN", MSG_FASTOPEN },
#endif
    { "AF_INET", AF_INET }, { "AF_INET6", AF_INET6 }, { "AF_UNIX", AF_UNIX },
    { "PF_INET", PF_INET }, { "PF_INET6", PF_INET6 }, { "PF_UNIX", PF_UNIX },
    { "SOCK_STREAM", SOCK_STREAM }, { "SOCK_DGRAM", SOCK_DGRAM },
    { "SHUT_RD", SHUT_RD }, { "SHUT_WR", SHUT_WR }, { "SHUT_RDWR", SHUT_RDWR },
#ifdef SOCK_PACKET
    { "SOCK_PACKET", SOCK_PACKET },
#endif
#ifdef SOCK_NONBLOCK
    { "SOCK_NONBLOCK", SOCK_NONBLOCK },
#endif
#ifdef SOCK_CLOEXEC
    { "SOCK_CLOEXEC", SOCK_CLOEXEC },
#endif
#ifdef AF_AX25
    { "AF_AX25", AF_AX25 },
#endif
#ifdef PF_AX25
    { "PF_AX25", PF_AX25 },
#endif
#ifdef AF_IPX
    { "AF_IPX", AF_IPX },
#endif
#ifdef PF_IPX
    { "PF_IPX", PF_IPX },
#endif
#ifdef AF_APPLETALK
    { "AF_APPLETALK", AF_APPLETALK },
#endif
#ifdef PF_APPLETALK
    { "PF_APPLETALK", PF_APPLETALK },
#endif
#ifdef AF_LOCAL
    { "AF_LOCAL", AF_LOCAL },
#endif
#ifdef PF_LOCAL
    { "PF_LOCAL", PF_LOCAL },
#endif
#ifdef AF_IMPLINK
    { "AF_IMPLINK", AF_IMPLINK },
#endif
#ifdef PF_IMPLINK
    { "PF_IMPLINK", PF_IMPLINK },
#endif
#ifdef AF_PUP
    { "AF_PUP", AF_PUP },
#endif
#ifdef PF_PUP
    { "PF_PUP", PF_PUP },
#endif
#ifdef AF_CHAOS
    { "AF_CHAOS", AF_CHAOS },
#endif
#ifdef PF_CHAOS
    { "PF_CHAOS", PF_CHAOS },
#endif
#ifdef AF_NS
    { "AF_NS", AF_NS },
#endif
#ifdef PF_NS
    { "PF_NS", PF_NS },
#endif
#ifdef AF_ISO
    { "AF_ISO", AF_ISO },
#endif
#ifdef PF_ISO
    { "PF_ISO", PF_ISO },
#endif
#ifdef AF_OSI
    { "AF_OSI", AF_OSI },
#endif
#ifdef PF_OSI
    { "PF_OSI", PF_OSI },
#endif
#ifdef AF_ECMA
    { "AF_ECMA", AF_ECMA },
#endif
#ifdef PF_ECMA
    { "PF_ECMA", PF_ECMA },
#endif
#ifdef AF_DATAKIT
    { "AF_DATAKIT", AF_DATAKIT },
#endif
#ifdef PF_DATAKIT
    { "PF_DATAKIT", PF_DATAKIT },
#endif
#ifdef AF_CCITT
    { "AF_CCITT", AF_CCITT },
#endif
#ifdef PF_CCITT
    { "PF_CCITT", PF_CCITT },
#endif
#ifdef AF_SNA
    { "AF_SNA", AF_SNA },
#endif
#ifdef PF_SNA
    { "PF_SNA", PF_SNA },
#endif
#ifdef AF_DEC
    { "AF_DEC", AF_DEC },
#endif
#ifdef PF_DEC
    { "PF_DEC", PF_DEC },
#endif
#ifdef AF_DECnet
    { "AF_DECnet", AF_DECnet },
#endif
#ifdef PF_DECnet
    { "PF_DECnet", PF_DECnet },
#endif
#ifdef AF_DLI
    { "AF_DLI", AF_DLI },
#endif
#ifdef PF_DLI
    { "PF_DLI", PF_DLI },
#endif
#ifdef AF_LAT
    { "AF_LAT", AF_LAT },
#endif
#ifdef PF_LAT
    { "PF_LAT", PF_LAT },
#endif
#ifdef AF_HYLINK
    { "AF_HYLINK", AF_HYLINK },
#endif
#ifdef PF_HYLINK
    { "PF_HYLINK", PF_HYLINK },
#endif
#ifdef AF_ROUTE
    { "AF_ROUTE", AF_ROUTE },
#endif
#ifdef PF_ROUTE
    { "PF_ROUTE", PF_ROUTE },
#endif
#ifdef AF_LINK
    { "AF_LINK", AF_LINK },
#endif
#ifdef PF_LINK
    { "PF_LINK", PF_LINK },
#endif
#ifdef AF_COIP
    { "AF_COIP", AF_COIP },
#endif
#ifdef PF_COIP
    { "PF_COIP", PF_COIP },
#endif
#ifdef AF_CNT
    { "AF_CNT", AF_CNT },
#endif
#ifdef PF_CNT
    { "PF_CNT", PF_CNT },
#endif
#ifdef AF_SIP
    { "AF_SIP", AF_SIP },
#endif
#ifdef PF_SIP
    { "PF_SIP", PF_SIP },
#endif
#ifdef AF_NDRV
    { "AF_NDRV", AF_NDRV },
#endif
#ifdef PF_NDRV
    { "PF_NDRV", PF_NDRV },
#endif
#ifdef AF_ISDN
    { "AF_ISDN", AF_ISDN },
#endif
#ifdef PF_ISDN
    { "PF_ISDN", PF_ISDN },
#endif
#ifdef AF_NATM
    { "AF_NATM", AF_NATM },
#endif
#ifdef PF_NATM
    { "PF_NATM", PF_NATM },
#endif
#ifdef AF_SYSTEM
    { "AF_SYSTEM", AF_SYSTEM },
#endif
#ifdef PF_SYSTEM
    { "PF_SYSTEM", PF_SYSTEM },
#endif
#ifdef AF_NETBIOS
    { "AF_NETBIOS", AF_NETBIOS },
#endif
#ifdef PF_NETBIOS
    { "PF_NETBIOS", PF_NETBIOS },
#endif
#ifdef AF_PPP
    { "AF_PPP", AF_PPP },
#endif
#ifdef PF_PPP
    { "PF_PPP", PF_PPP },
#endif
#ifdef AF_ATM
    { "AF_ATM", AF_ATM },
#endif
#ifdef PF_ATM
    { "PF_ATM", PF_ATM },
#endif
#ifdef AF_NETGRAPH
    { "AF_NETGRAPH", AF_NETGRAPH },
#endif
#ifdef PF_NETGRAPH
    { "PF_NETGRAPH", PF_NETGRAPH },
#endif
#ifdef AF_MAX
    { "AF_MAX", AF_MAX },
#endif
#ifdef PF_MAX
    { "PF_MAX", PF_MAX },
#endif
#ifdef AF_PACKET
    { "AF_PACKET", AF_PACKET },
#endif
#ifdef PF_PACKET
    { "PF_PACKET", PF_PACKET },
#endif
#ifdef AF_E164
    { "AF_E164", AF_E164 },
#endif
#ifdef PF_XTP
    { "PF_XTP", PF_XTP },
#endif
#ifdef PF_RTIP
    { "PF_RTIP", PF_RTIP },
#endif
#ifdef PF_PIP
    { "PF_PIP", PF_PIP },
#endif
#ifdef AF_KEY
    { "AF_KEY", AF_KEY },
#endif
#ifdef PF_KEY
    { "PF_KEY", PF_KEY },
#endif
#ifdef AF_NETLINK
    { "AF_NETLINK", AF_NETLINK },
#endif
#ifdef PF_NETLINK
    { "PF_NETLINK", PF_NETLINK },
#endif
#ifdef AF_RDS
    { "AF_RDS", AF_RDS },
#endif
#ifdef PF_RDS
    { "PF_RDS", PF_RDS },
#endif
#ifdef AF_PPPOX
    { "AF_PPPOX", AF_PPPOX },
#endif
#ifdef PF_PPPOX
    { "PF_PPPOX", PF_PPPOX },
#endif
#ifdef AF_LLC
    { "AF_LLC", AF_LLC },
#endif
#ifdef PF_LLC
    { "PF_LLC", PF_LLC },
#endif
#ifdef AF_IB
    { "AF_IB", AF_IB },
#endif
#ifdef PF_IB
    { "PF_IB", PF_IB },
#endif
#ifdef AF_MPLS
    { "AF_MPLS", AF_MPLS },
#endif
#ifdef PF_MPLS
    { "PF_MPLS", PF_MPLS },
#endif
#ifdef AF_CAN
    { "AF_CAN", AF_CAN },
#endif
#ifdef PF_CAN
    { "PF_CAN", PF_CAN },
#endif
#ifdef AF_TIPC
    { "AF_TIPC", AF_TIPC },
#endif
#ifdef PF_TIPC
    { "PF_TIPC", PF_TIPC },
#endif
#ifdef AF_BLUETOOTH
    { "AF_BLUETOOTH", AF_BLUETOOTH },
#endif
#ifdef PF_BLUETOOTH
    { "PF_BLUETOOTH", PF_BLUETOOTH },
#endif
#ifdef AF_ALG
    { "AF_ALG", AF_ALG },
#endif
#ifdef PF_ALG
    { "PF_ALG", PF_ALG },
#endif
#ifdef AF_VSOCK
    { "AF_VSOCK", AF_VSOCK },
#endif
#ifdef PF_VSOCK
    { "PF_VSOCK", PF_VSOCK },
#endif
#ifdef AF_KCM
    { "AF_KCM", AF_KCM },
#endif
#ifdef PF_KCM
    { "PF_KCM", PF_KCM },
#endif
#ifdef AF_XDP
    { "AF_XDP", AF_XDP },
#endif
#ifdef PF_XDP
    { "PF_XDP", PF_XDP },
#endif
#ifdef MSG_EOR
    { "MSG_EOR", MSG_EOR },
#endif
#ifdef MSG_TRUNC
    { "MSG_TRUNC", MSG_TRUNC },
#endif
#ifdef MSG_CTRUNC
    { "MSG_CTRUNC", MSG_CTRUNC },
#endif
#ifdef MSG_DONTWAIT
    { "MSG_DONTWAIT", MSG_DONTWAIT },
#endif
#ifdef MSG_EOF
    { "MSG_EOF", MSG_EOF },
#endif
#ifdef MSG_FLUSH
    { "MSG_FLUSH", MSG_FLUSH },
#endif
#ifdef MSG_HOLD
    { "MSG_HOLD", MSG_HOLD },
#endif
#ifdef MSG_SEND
    { "MSG_SEND", MSG_SEND },
#endif
#ifdef MSG_HAVEMORE
    { "MSG_HAVEMORE", MSG_HAVEMORE },
#endif
#ifdef MSG_RCVMORE
    { "MSG_RCVMORE", MSG_RCVMORE },
#endif
#ifdef MSG_COMPAT
    { "MSG_COMPAT", MSG_COMPAT },
#endif
#ifdef MSG_PROXY
    { "MSG_PROXY", MSG_PROXY },
#endif
#ifdef MSG_CONFIRM
    { "MSG_CONFIRM", MSG_CONFIRM },
#endif
#ifdef MSG_ERRQUEUE
    { "MSG_ERRQUEUE", MSG_ERRQUEUE },
#endif
#ifdef MSG_NOSIGNAL
    { "MSG_NOSIGNAL", MSG_NOSIGNAL },
#endif
#ifdef MSG_MORE
    { "MSG_MORE", MSG_MORE },
#endif
#ifdef SOL_IP
    { "SOL_IP", SOL_IP },
#endif
#ifdef SOL_IPX
    { "SOL_IPX", SOL_IPX },
#endif
#ifdef SOL_AX25
    { "SOL_AX25", SOL_AX25 },
#endif
#ifdef SOL_ATALK
    { "SOL_ATALK", SOL_ATALK },
#endif
#ifdef SOL_TCP
    { "SOL_TCP", SOL_TCP },
#endif
#ifdef SOL_UDP
    { "SOL_UDP", SOL_UDP },
#endif
#ifdef IPPROTO_IGMP
    { "IPPROTO_IGMP", IPPROTO_IGMP },
#endif
#ifdef IPPROTO_GGP
    { "IPPROTO_GGP", IPPROTO_GGP },
#endif
#ifdef IPPROTO_EGP
    { "IPPROTO_EGP", IPPROTO_EGP },
#endif
#ifdef IPPROTO_PUP
    { "IPPROTO_PUP", IPPROTO_PUP },
#endif
#ifdef IPPROTO_IDP
    { "IPPROTO_IDP", IPPROTO_IDP },
#endif
#ifdef IPPROTO_HELLO
    { "IPPROTO_HELLO", IPPROTO_HELLO },
#endif
#ifdef IPPROTO_ND
    { "IPPROTO_ND", IPPROTO_ND },
#endif
#ifdef IPPROTO_TP
    { "IPPROTO_TP", IPPROTO_TP },
#endif
#ifdef IPPROTO_XTP
    { "IPPROTO_XTP", IPPROTO_XTP },
#endif
#ifdef IPPROTO_EON
    { "IPPROTO_EON", IPPROTO_EON },
#endif
#ifdef IPPROTO_AH
    { "IPPROTO_AH", IPPROTO_AH },
#endif
#ifdef IPPROTO_DSTOPTS
    { "IPPROTO_DSTOPTS", IPPROTO_DSTOPTS },
#endif
#ifdef IPPROTO_ESP
    { "IPPROTO_ESP", IPPROTO_ESP },
#endif
#ifdef IPPROTO_FRAGMENT
    { "IPPROTO_FRAGMENT", IPPROTO_FRAGMENT },
#endif
#ifdef IPPROTO_HOPOPTS
    { "IPPROTO_HOPOPTS", IPPROTO_HOPOPTS },
#endif
#ifdef IPPROTO_NONE
    { "IPPROTO_NONE", IPPROTO_NONE },
#endif
#ifdef IPPROTO_ROUTING
    { "IPPROTO_ROUTING", IPPROTO_ROUTING },
#endif
#ifdef IPPROTO_MAX
    { "IPPROTO_MAX", IPPROTO_MAX },
#endif
#ifdef IPPORT_RESERVED
    { "IPPORT_RESERVED", IPPORT_RESERVED },
#else
    { "IPPORT_RESERVED", 1024 },
#endif
#ifdef IPPORT_USERRESERVED
    { "IPPORT_USERRESERVED", IPPORT_USERRESERVED },
#else
    { "IPPORT_USERRESERVED", 5000 },
#endif
#ifdef IPX_TYPE
    { "IPX_TYPE", IPX_TYPE },
#endif
#ifdef INADDR_ANY
    { "INADDR_ANY", INADDR_ANY },
#else
    { "INADDR_ANY", 0x00000000 },
#endif
#ifdef INADDR_BROADCAST
    { "INADDR_BROADCAST", INADDR_BROADCAST },
#else
    { "INADDR_BROADCAST", 0xffffffff },
#endif
#ifdef INADDR_LOOPBACK
    { "INADDR_LOOPBACK", INADDR_LOOPBACK },
#else
    { "INADDR_LOOPBACK", 0x7F000001 },
#endif
#ifdef INADDR_UNSPEC_GROUP
    { "INADDR_UNSPEC_GROUP", INADDR_UNSPEC_GROUP },
#else
    { "INADDR_UNSPEC_GROUP", 0xe0000000 },
#endif
#ifdef INADDR_ALLHOSTS_GROUP
    { "INADDR_ALLHOSTS_GROUP", INADDR_ALLHOSTS_GROUP },
#else
    { "INADDR_ALLHOSTS_GROUP", 0xe0000001 },
#endif
#ifdef INADDR_MAX_LOCAL_GROUP
    { "INADDR_MAX_LOCAL_GROUP", INADDR_MAX_LOCAL_GROUP },
#else
    { "INADDR_MAX_LOCAL_GROUP", 0xe00000ff },
#endif
#ifdef INADDR_NONE
    { "INADDR_NONE", INADDR_NONE },
#else
    { "INADDR_NONE", 0xffffffff },
#endif
#ifdef IP_OPTIONS
    { "IP_OPTIONS", IP_OPTIONS },
#endif
#ifdef IP_RECVOPTS
    { "IP_RECVOPTS", IP_RECVOPTS },
#endif
#ifdef IP_RECVRETOPTS
    { "IP_RECVRETOPTS", IP_RECVRETOPTS },
#endif
#ifdef IP_RECVDSTADDR
    { "IP_RECVDSTADDR", IP_RECVDSTADDR },
#endif
#ifdef IP_RETOPTS
    { "IP_RETOPTS", IP_RETOPTS },
#endif
#ifdef IP_MINTTL
    { "IP_MINTTL", IP_MINTTL },
#endif
#ifdef IP_DONTFRAG
    { "IP_DONTFRAG", IP_DONTFRAG },
#endif
#ifdef IP_SENDSRCADDR
    { "IP_SENDSRCADDR", IP_SENDSRCADDR },
#endif
#ifdef IP_ONESBCAST
    { "IP_ONESBCAST", IP_ONESBCAST },
#endif
#ifdef IP_RECVTTL
    { "IP_RECVTTL", IP_RECVTTL },
#endif
#ifdef IP_RECVIF
    { "IP_RECVIF", IP_RECVIF },
#endif
#ifdef IP_RECVSLLA
    { "IP_RECVSLLA", IP_RECVSLLA },
#endif
#ifdef IP_PORTRANGE
    { "IP_PORTRANGE", IP_PORTRANGE },
#endif
#ifdef IP_DEFAULT_MULTICAST_TTL
    { "IP_DEFAULT_MULTICAST_TTL", IP_DEFAULT_MULTICAST_TTL },
#endif
#ifdef IP_DEFAULT_MULTICAST_LOOP
    { "IP_DEFAULT_MULTICAST_LOOP", IP_DEFAULT_MULTICAST_LOOP },
#endif
#ifdef IP_MAX_MEMBERSHIPS
    { "IP_MAX_MEMBERSHIPS", IP_MAX_MEMBERSHIPS },
#endif
#ifdef IP_ROUTER_ALERT
    { "IP_ROUTER_ALERT", IP_ROUTER_ALERT },
#endif
#ifdef IP_PKTINFO
    { "IP_PKTINFO", IP_PKTINFO },
#endif
#ifdef IP_PKTOPTIONS
    { "IP_PKTOPTIONS", IP_PKTOPTIONS },
#endif
#ifdef IP_MTU_DISCOVER
    { "IP_MTU_DISCOVER", IP_MTU_DISCOVER },
#endif
#ifdef IP_RECVERR
    { "IP_RECVERR", IP_RECVERR },
#endif
#ifdef IP_RECVTOS
    { "IP_RECVTOS", IP_RECVTOS },
#endif
#ifdef IP_MTU
    { "IP_MTU", IP_MTU },
#endif
#ifdef IP_FREEBIND
    { "IP_FREEBIND", IP_FREEBIND },
#endif
#ifdef IP_IPSEC_POLICY
    { "IP_IPSEC_POLICY", IP_IPSEC_POLICY },
#endif
#ifdef IP_PASSSEC
    { "IP_PASSSEC", IP_PASSSEC },
#endif
#ifdef IP_PMTUDISC_DONT
    { "IP_PMTUDISC_DONT", IP_PMTUDISC_DONT },
#endif
#ifdef IP_PMTUDISC_WANT
    { "IP_PMTUDISC_WANT", IP_PMTUDISC_WANT },
#endif
#ifdef IP_PMTUDISC_DO
    { "IP_PMTUDISC_DO", IP_PMTUDISC_DO },
#endif
#ifdef IP_UNBLOCK_SOURCE
    { "IP_UNBLOCK_SOURCE", IP_UNBLOCK_SOURCE },
#endif
#ifdef IP_BLOCK_SOURCE
    { "IP_BLOCK_SOURCE", IP_BLOCK_SOURCE },
#endif
#ifdef IP_ADD_SOURCE_MEMBERSHIP
    { "IP_ADD_SOURCE_MEMBERSHIP", IP_ADD_SOURCE_MEMBERSHIP },
#endif
#ifdef IP_DROP_SOURCE_MEMBERSHIP
    { "IP_DROP_SOURCE_MEMBERSHIP", IP_DROP_SOURCE_MEMBERSHIP },
#endif
#ifdef IP_MSFILTER
    { "IP_MSFILTER", IP_MSFILTER },
#endif
#ifdef MCAST_JOIN_GROUP
    { "MCAST_JOIN_GROUP", MCAST_JOIN_GROUP },
#endif
#ifdef MCAST_BLOCK_SOURCE
    { "MCAST_BLOCK_SOURCE", MCAST_BLOCK_SOURCE },
#endif
#ifdef MCAST_UNBLOCK_SOURCE
    { "MCAST_UNBLOCK_SOURCE", MCAST_UNBLOCK_SOURCE },
#endif
#ifdef MCAST_LEAVE_GROUP
    { "MCAST_LEAVE_GROUP", MCAST_LEAVE_GROUP },
#endif
#ifdef MCAST_JOIN_SOURCE_GROUP
    { "MCAST_JOIN_SOURCE_GROUP", MCAST_JOIN_SOURCE_GROUP },
#endif
#ifdef MCAST_LEAVE_SOURCE_GROUP
    { "MCAST_LEAVE_SOURCE_GROUP", MCAST_LEAVE_SOURCE_GROUP },
#endif
#ifdef MCAST_MSFILTER
    { "MCAST_MSFILTER", MCAST_MSFILTER },
#endif
#ifdef MCAST_EXCLUDE
    { "MCAST_EXCLUDE", MCAST_EXCLUDE },
#endif
#ifdef MCAST_INCLUDE
    { "MCAST_INCLUDE", MCAST_INCLUDE },
#endif
#ifdef SO_DEBUG
    { "SO_DEBUG", SO_DEBUG },
#endif
#ifdef SO_NO_CHECK
    { "SO_NO_CHECK", SO_NO_CHECK },
#endif
#ifdef SO_PRIORITY
    { "SO_PRIORITY", SO_PRIORITY },
#endif
#ifdef SO_PASSCRED
    { "SO_PASSCRED", SO_PASSCRED },
#endif
#ifdef SO_PEERCRED
    { "SO_PEERCRED", SO_PEERCRED },
#endif
#ifdef SO_USELOOPBACK
    { "SO_USELOOPBACK", SO_USELOOPBACK },
#endif
#ifdef SO_ACCEPTFILTER
    { "SO_ACCEPTFILTER", SO_ACCEPTFILTER },
#endif
#ifdef SO_USER_COOKIE
    { "SO_USER_COOKIE", SO_USER_COOKIE },
#endif
#ifdef SO_DONTTRUNC
    { "SO_DONTTRUNC", SO_DONTTRUNC },
#endif
#ifdef SO_WANTMORE
    { "SO_WANTMORE", SO_WANTMORE },
#endif
#ifdef SO_WANTOOBFLAG
    { "SO_WANTOOBFLAG", SO_WANTOOBFLAG },
#endif
#ifdef SO_NREAD
    { "SO_NREAD", SO_NREAD },
#endif
#ifdef SO_NKE
    { "SO_NKE", SO_NKE },
#endif
#ifdef SO_BINDTODEVICE
    { "SO_BINDTODEVICE", SO_BINDTODEVICE },
#endif
#ifdef SO_ATTACH_FILTER
    { "SO_ATTACH_FILTER", SO_ATTACH_FILTER },
#endif
#ifdef SO_DETACH_FILTER
    { "SO_DETACH_FILTER", SO_DETACH_FILTER },
#endif
#ifdef SO_PEERNAME
    { "SO_PEERNAME", SO_PEERNAME },
#endif
#ifdef SO_TIMESTAMPNS
    { "SO_TIMESTAMPNS", SO_TIMESTAMPNS },
#endif
#ifdef SO_BINTIME
    { "SO_BINTIME", SO_BINTIME },
#endif
#ifdef SO_RECVUCRED
    { "SO_RECVUCRED", SO_RECVUCRED },
#endif
#ifdef SO_MAC_EXEMPT
    { "SO_MAC_EXEMPT", SO_MAC_EXEMPT },
#endif
#ifdef SO_ALLZONES
    { "SO_ALLZONES", SO_ALLZONES },
#endif
#ifdef SOPRI_INTERACTIVE
    { "SOPRI_INTERACTIVE", SOPRI_INTERACTIVE },
#endif
#ifdef SOPRI_NORMAL
    { "SOPRI_NORMAL", SOPRI_NORMAL },
#endif
#ifdef SOPRI_BACKGROUND
    { "SOPRI_BACKGROUND", SOPRI_BACKGROUND },
#endif
#ifdef TCP_DEFER_ACCEPT
    { "TCP_DEFER_ACCEPT", TCP_DEFER_ACCEPT },
#endif
#ifdef TCP_INFO
    { "TCP_INFO", TCP_INFO },
#endif
#ifdef TCP_LINGER2
    { "TCP_LINGER2", TCP_LINGER2 },
#endif
#ifdef TCP_MD5SIG
    { "TCP_MD5SIG", TCP_MD5SIG },
#endif
#ifdef TCP_NOOPT
    { "TCP_NOOPT", TCP_NOOPT },
#endif
#ifdef TCP_QUICKACK
    { "TCP_QUICKACK", TCP_QUICKACK },
#endif
#ifdef TCP_SYNCNT
    { "TCP_SYNCNT", TCP_SYNCNT },
#endif
#ifdef TCP_WINDOW_CLAMP
    { "TCP_WINDOW_CLAMP", TCP_WINDOW_CLAMP },
#endif
#ifdef UDP_CORK
    { "UDP_CORK", UDP_CORK },
#endif
#ifdef AI_PASSIVE
    { "AI_PASSIVE", AI_PASSIVE },
#endif
#ifdef AI_CANONNAME
    { "AI_CANONNAME", AI_CANONNAME },
#endif
#ifdef AI_NUMERICHOST
    { "AI_NUMERICHOST", AI_NUMERICHOST },
#endif
#ifdef AI_NUMERICSERV
    { "AI_NUMERICSERV", AI_NUMERICSERV },
#endif
#ifdef AI_MASK
    { "AI_MASK", AI_MASK },
#endif
#ifdef AI_ALL
    { "AI_ALL", AI_ALL },
#endif
#ifdef AI_V4MAPPED_CFG
    { "AI_V4MAPPED_CFG", AI_V4MAPPED_CFG },
#endif
#ifdef AI_ADDRCONFIG
    { "AI_ADDRCONFIG", AI_ADDRCONFIG },
#endif
#ifdef AI_V4MAPPED
    { "AI_V4MAPPED", AI_V4MAPPED },
#endif
#ifdef AI_DEFAULT
    { "AI_DEFAULT", AI_DEFAULT },
#endif
#ifdef NI_MAXHOST
    { "NI_MAXHOST", NI_MAXHOST },
#endif
#ifdef NI_MAXSERV
    { "NI_MAXSERV", NI_MAXSERV },
#endif
#ifdef NI_NOFQDN
    { "NI_NOFQDN", NI_NOFQDN },
#endif
#ifdef NI_NUMERICHOST
    { "NI_NUMERICHOST", NI_NUMERICHOST },
#endif
#ifdef NI_NAMEREQD
    { "NI_NAMEREQD", NI_NAMEREQD },
#endif
#ifdef NI_NUMERICSERV
    { "NI_NUMERICSERV", NI_NUMERICSERV },
#endif
#ifdef NI_DGRAM
    { "NI_DGRAM", NI_DGRAM },
#endif
#ifdef IPV6_CHECKSUM
    { "IPV6_CHECKSUM", IPV6_CHECKSUM },
#endif
#ifdef IPV6_DONTFRAG
    { "IPV6_DONTFRAG", IPV6_DONTFRAG },
#endif
#ifdef IPV6_DSTOPTS
    { "IPV6_DSTOPTS", IPV6_DSTOPTS },
#endif
#ifdef IPV6_HOPLIMIT
    { "IPV6_HOPLIMIT", IPV6_HOPLIMIT },
#endif
#ifdef IPV6_HOPOPTS
    { "IPV6_HOPOPTS", IPV6_HOPOPTS },
#endif
#ifdef IPV6_NEXTHOP
    { "IPV6_NEXTHOP", IPV6_NEXTHOP },
#endif
#ifdef IPV6_PATHMTU
    { "IPV6_PATHMTU", IPV6_PATHMTU },
#endif
#ifdef IPV6_PKTINFO
    { "IPV6_PKTINFO", IPV6_PKTINFO },
#endif
#ifdef IPV6_RECVDSTOPTS
    { "IPV6_RECVDSTOPTS", IPV6_RECVDSTOPTS },
#endif
#ifdef IPV6_RECVERR
    { "IPV6_RECVERR", IPV6_RECVERR },
#endif
#ifdef IPV6_RECVHOPLIMIT
    { "IPV6_RECVHOPLIMIT", IPV6_RECVHOPLIMIT },
#endif
#ifdef IPV6_RECVHOPOPTS
    { "IPV6_RECVHOPOPTS", IPV6_RECVHOPOPTS },
#endif
#ifdef IPV6_RECVPKTINFO
    { "IPV6_RECVPKTINFO", IPV6_RECVPKTINFO },
#endif
#ifdef IPV6_RECVRTHDR
    { "IPV6_RECVRTHDR", IPV6_RECVRTHDR },
#endif
#ifdef IPV6_RECVTCLASS
    { "IPV6_RECVTCLASS", IPV6_RECVTCLASS },
#endif
#ifdef IPV6_RTHDR
    { "IPV6_RTHDR", IPV6_RTHDR },
#endif
#ifdef IPV6_RTHDRDSTOPTS
    { "IPV6_RTHDRDSTOPTS", IPV6_RTHDRDSTOPTS },
#endif
#ifdef IPV6_RTHDR_TYPE_0
    { "IPV6_RTHDR_TYPE_0", IPV6_RTHDR_TYPE_0 },
#endif
#ifdef IPV6_RECVPATHMTU
    { "IPV6_RECVPATHMTU", IPV6_RECVPATHMTU },
#endif
#ifdef IPV6_TCLASS
    { "IPV6_TCLASS", IPV6_TCLASS },
#endif
#ifdef IPV6_USE_MIN_MTU
    { "IPV6_USE_MIN_MTU", IPV6_USE_MIN_MTU },
#endif
#ifdef INET_ADDRSTRLEN
    { "INET_ADDRSTRLEN", INET_ADDRSTRLEN },
#else
    { "INET_ADDRSTRLEN", 16 },
#endif
#ifdef INET6_ADDRSTRLEN
    { "INET6_ADDRSTRLEN", INET6_ADDRSTRLEN },
#else
    { "INET6_ADDRSTRLEN", 46 },
#endif
#ifdef IFNAMSIZ
    { "IFNAMSIZ", IFNAMSIZ },
#endif
#ifdef IFF_802_1Q_VLAN
    { "IFF_802_1Q_VLAN", IFF_802_1Q_VLAN },
#endif
#ifdef IFF_ALLMULTI
    { "IFF_ALLMULTI", IFF_ALLMULTI },
#endif
#ifdef IFF_ALTPHYS
    { "IFF_ALTPHYS", IFF_ALTPHYS },
#endif
#ifdef IFF_AUTOMEDIA
    { "IFF_AUTOMEDIA", IFF_AUTOMEDIA },
#endif
#ifdef IFF_BONDING
    { "IFF_BONDING", IFF_BONDING },
#endif
#ifdef IFF_BRIDGE_PORT
    { "IFF_BRIDGE_PORT", IFF_BRIDGE_PORT },
#endif
#ifdef IFF_BROADCAST
    { "IFF_BROADCAST", IFF_BROADCAST },
#endif
#ifdef IFF_CANTCONFIG
    { "IFF_CANTCONFIG", IFF_CANTCONFIG },
#endif
#ifdef IFF_DEBUG
    { "IFF_DEBUG", IFF_DEBUG },
#endif
#ifdef IFF_DISABLE_NETPOLL
    { "IFF_DISABLE_NETPOLL", IFF_DISABLE_NETPOLL },
#endif
#ifdef IFF_DONT_BRIDGE
    { "IFF_DONT_BRIDGE", IFF_DONT_BRIDGE },
#endif
#ifdef IFF_DORMANT
    { "IFF_DORMANT", IFF_DORMANT },
#endif
#ifdef IFF_DRV_OACTIVE
    { "IFF_DRV_OACTIVE", IFF_DRV_OACTIVE },
#endif
#ifdef IFF_DRV_RUNNING
    { "IFF_DRV_RUNNING", IFF_DRV_RUNNING },
#endif
#ifdef IFF_DYING
    { "IFF_DYING", IFF_DYING },
#endif
#ifdef IFF_DYNAMIC
    { "IFF_DYNAMIC", IFF_DYNAMIC },
#endif
#ifdef IFF_EBRIDGE
    { "IFF_EBRIDGE", IFF_EBRIDGE },
#endif
#ifdef IFF_ECHO
    { "IFF_ECHO", IFF_ECHO },
#endif
#ifdef IFF_ISATAP
    { "IFF_ISATAP", IFF_ISATAP },
#endif
#ifdef IFF_LINK0
    { "IFF_LINK0", IFF_LINK0 },
#endif
#ifdef IFF_LINK1
    { "IFF_LINK1", IFF_LINK1 },
#endif
#ifdef IFF_LINK2
    { "IFF_LINK2", IFF_LINK2 },
#endif
#ifdef IFF_LIVE_ADDR_CHANGE
    { "IFF_LIVE_ADDR_CHANGE", IFF_LIVE_ADDR_CHANGE },
#endif
#ifdef IFF_LOOPBACK
    { "IFF_LOOPBACK", IFF_LOOPBACK },
#endif
#ifdef IFF_LOWER_UP
    { "IFF_LOWER_UP", IFF_LOWER_UP },
#endif
#ifdef IFF_MACVLAN_PORT
    { "IFF_MACVLAN_PORT", IFF_MACVLAN_PORT },
#endif
#ifdef IFF_MASTER
    { "IFF_MASTER", IFF_MASTER },
#endif
#ifdef IFF_MASTER_8023AD
    { "IFF_MASTER_8023AD", IFF_MASTER_8023AD },
#endif
#ifdef IFF_MASTER_ALB
    { "IFF_MASTER_ALB", IFF_MASTER_ALB },
#endif
#ifdef IFF_MASTER_ARPMON
    { "IFF_MASTER_ARPMON", IFF_MASTER_ARPMON },
#endif
#ifdef IFF_MONITOR
    { "IFF_MONITOR", IFF_MONITOR },
#endif
#ifdef IFF_MULTICAST
    { "IFF_MULTICAST", IFF_MULTICAST },
#endif
#ifdef IFF_NOARP
    { "IFF_NOARP", IFF_NOARP },
#endif
#ifdef IFF_NOTRAILERS
    { "IFF_NOTRAILERS", IFF_NOTRAILERS },
#endif
#ifdef IFF_OACTIVE
    { "IFF_OACTIVE", IFF_OACTIVE },
#endif
#ifdef IFF_OVS_DATAPATH
    { "IFF_OVS_DATAPATH", IFF_OVS_DATAPATH },
#endif
#ifdef IFF_POINTOPOINT
    { "IFF_POINTOPOINT", IFF_POINTOPOINT },
#endif
#ifdef IFF_PORTSEL
    { "IFF_PORTSEL", IFF_PORTSEL },
#endif
#ifdef IFF_PPROMISC
    { "IFF_PPROMISC", IFF_PPROMISC },
#endif
#ifdef IFF_PROMISC
    { "IFF_PROMISC", IFF_PROMISC },
#endif
#ifdef IFF_RENAMING
    { "IFF_RENAMING", IFF_RENAMING },
#endif
#ifdef IFF_ROUTE
    { "IFF_ROUTE", IFF_ROUTE },
#endif
#ifdef IFF_RUNNING
    { "IFF_RUNNING", IFF_RUNNING },
#endif
#ifdef IFF_SIMPLEX
    { "IFF_SIMPLEX", IFF_SIMPLEX },
#endif
#ifdef IFF_SLAVE
    { "IFF_SLAVE", IFF_SLAVE },
#endif
#ifdef IFF_SLAVE_INACTIVE
    { "IFF_SLAVE_INACTIVE", IFF_SLAVE_INACTIVE },
#endif
#ifdef IFF_SLAVE_NEEDARP
    { "IFF_SLAVE_NEEDARP", IFF_SLAVE_NEEDARP },
#endif
#ifdef IFF_SMART
    { "IFF_SMART", IFF_SMART },
#endif
#ifdef IFF_STATICARP
    { "IFF_STATICARP", IFF_STATICARP },
#endif
#ifdef IFF_SUPP_NOFCS
    { "IFF_SUPP_NOFCS", IFF_SUPP_NOFCS },
#endif
#ifdef IFF_TEAM_PORT
    { "IFF_TEAM_PORT", IFF_TEAM_PORT },
#endif
#ifdef IFF_TX_SKB_SHARING
    { "IFF_TX_SKB_SHARING", IFF_TX_SKB_SHARING },
#endif
#ifdef IFF_UNICAST_FLT
    { "IFF_UNICAST_FLT", IFF_UNICAST_FLT },
#endif
#ifdef IFF_UP
    { "IFF_UP", IFF_UP },
#endif
#ifdef IFF_WAN_HDLC
    { "IFF_WAN_HDLC", IFF_WAN_HDLC },
#endif
#ifdef IFF_XMIT_DST_RELEASE
    { "IFF_XMIT_DST_RELEASE", IFF_XMIT_DST_RELEASE },
#endif
#ifdef IFF_VOLATILE
    { "IFF_VOLATILE", IFF_VOLATILE },
#endif
#ifdef IFF_CANTCHANGE
    { "IFF_CANTCHANGE", IFF_CANTCHANGE },
#endif
#ifdef IF_NAMESIZE
    { "IF_NAMESIZE", IF_NAMESIZE },
#endif
#ifdef SCM_RIGHTS
    { "SCM_RIGHTS", SCM_RIGHTS },
#endif
#ifdef SCM_TIMESTAMPING
    { "SCM_TIMESTAMPING", SCM_TIMESTAMPING },
#endif
#ifdef SCM_WIFI_STATUS
    { "SCM_WIFI_STATUS", SCM_WIFI_STATUS },
#endif
#ifdef SCM_TIMESTAMP
    { "SCM_TIMESTAMP", SCM_TIMESTAMP },
#endif
#ifdef SCM_TIMESTAMPNS
    { "SCM_TIMESTAMPNS", SCM_TIMESTAMPNS },
#endif
#ifdef SCM_BINTIME
    { "SCM_BINTIME", SCM_BINTIME },
#endif
#ifdef SCM_CREDENTIALS
    { "SCM_CREDENTIALS", SCM_CREDENTIALS },
#endif
#ifdef SCM_CREDS
    { "SCM_CREDS", SCM_CREDS },
#endif
#ifdef SCM_UCRED
    { "SCM_UCRED", SCM_UCRED },
#endif
#ifdef LOCAL_PEERCRED
    { "LOCAL_PEERCRED", LOCAL_PEERCRED },
#endif
#ifdef LOCAL_CREDS
    { "LOCAL_CREDS", LOCAL_CREDS },
#endif
#ifdef LOCAL_CONNWAIT
    { "LOCAL_CONNWAIT", LOCAL_CONNWAIT },
#endif
#ifdef EAI_ADDRFAMILY
    { "EAI_ADDRFAMILY", EAI_ADDRFAMILY },
#endif
#ifdef EAI_AGAIN
    { "EAI_AGAIN", EAI_AGAIN },
#endif
#ifdef EAI_BADFLAGS
    { "EAI_BADFLAGS", EAI_BADFLAGS },
#endif
#ifdef EAI_BADHINTS
    { "EAI_BADHINTS", EAI_BADHINTS },
#endif
#ifdef EAI_FAIL
    { "EAI_FAIL", EAI_FAIL },
#endif
#ifdef EAI_FAMILY
    { "EAI_FAMILY", EAI_FAMILY },
#endif
#ifdef EAI_MEMORY
    { "EAI_MEMORY", EAI_MEMORY },
#endif
#ifdef EAI_NODATA
    { "EAI_NODATA", EAI_NODATA },
#endif
#ifdef EAI_NONAME
    { "EAI_NONAME", EAI_NONAME },
#endif
#ifdef EAI_OVERFLOW
    { "EAI_OVERFLOW", EAI_OVERFLOW },
#endif
#ifdef EAI_PROTOCOL
    { "EAI_PROTOCOL", EAI_PROTOCOL },
#endif
#ifdef EAI_SERVICE
    { "EAI_SERVICE", EAI_SERVICE },
#endif
#ifdef EAI_SOCKTYPE
    { "EAI_SOCKTYPE", EAI_SOCKTYPE },
#endif
#ifdef EAI_SYSTEM
    { "EAI_SYSTEM", EAI_SYSTEM },
#endif
#ifdef EAI_MAX
    { "EAI_MAX", EAI_MAX },
#endif
};

static const SpSockConst *sp_sock_const_find(const char *name) {
  if (!name) return NULL;
  for (size_t i = 0; i < sizeof sp_sock_constants / sizeof sp_sock_constants[0]; i++) {
    const SpSockConst *entry = &sp_sock_constants[i];
    if (entry->name[0] == name[0] && strcmp(entry->name, name) == 0) return entry;
  }
  return NULL;
}

/* Family, type and option callers use -1 for an unknown name. */
sp_int sp_sock_const(const char *name) {
  const SpSockConst *entry = sp_sock_const_find(name);
  return entry ? entry->value : -1;
}

sp_int sp_sock_const_get(const char *name) {
  const SpSockConst *entry = sp_sock_const_find(name);
  if (!entry) {
    const char *msg = sp_sprintf("uninitialized constant Socket::%s", name);
    sp_exc_stage_recv(sp_box_class_name(SPL("Socket")));
    sp_raise_cls("NameError", msg);
  }
  return entry->value;
}
/* The name of the constant at I of the table, its value into *V; NULL past the end. */
const char *sp_sock_const_at(size_t i, sp_int *v) {
  if (i >= sizeof sp_sock_constants / sizeof sp_sock_constants[0]) return NULL;
  *v = sp_sock_constants[i].value;
  return sp_sock_constants[i].name;
}
/* The name after PREFIX of the first constant with that prefix and value V
   ("KEEPALIVE" for "SO_", SO_KEEPALIVE), as CRuby's inspect names an option
   or level; NULL when no constant has them. */
static const char *sp_sock_const_name(const char *prefix, sp_int v) {
  size_t n = strlen(prefix);
  for (size_t i = 0; i < sizeof sp_sock_constants / sizeof sp_sock_constants[0]; i++)
    if (sp_sock_constants[i].value == v && strncmp(sp_sock_constants[i].name, prefix, n) == 0)
      return sp_sock_constants[i].name + n;
  return NULL;
}

/* A direct constant read under defined? already has a single identifier. */
sp_bool sp_sock_const_defined(const char *n) {
  return sp_sock_const_find(n) != NULL;
}

static void sp_sock_wrong_name(const char *s) {
  const char *msg = sp_exc_cat(2, SPL("wrong constant name "), s);
  sp_exc_stage_recv(sp_box_class_name(SPL("Socket")));
  sp_exc_stage_name_str(s);
  sp_raise_cls("NameError", sp_exc_msg_given(msg));
}
/* Socket.const_get of a name known at run time (const_defined? with DEFINED):
   1 with the constant's value in *V, 0 for a name the table does not have.
   Socket::Constants has the same constants, so "Constants::AF_INET" is
   AF_INET, and its miss is named by that module. A NUL makes a name wrong. */
int sp_sock_const_lookup(const char *name, int defined, sp_int *v) {
  if (strlen(name) != sp_str_byte_len(name)) sp_sock_wrong_name(name);
  int path = strncmp(name, "Constants::", 11) == 0;
  const SpSockConst *entry = sp_sock_const_find(path ? name + 11 : name);
  if (entry) *v = entry->value;
  else if (path && !defined && name[11] >= 'A' && name[11] <= 'Z' && !strchr(name + 11, ':'))
    sp_raise_cls("NameError", sp_sprintf("uninitialized constant Socket::%s", name));
  return entry != NULL;
}

/* A Symbol names one constant. A String may walk from Object (::Socket)
   or from Socket, where only the first lookup can inherit Object's Socket.
   A missing segment stops the walk before validation of later segments. */
static sp_bool sp_sock_const_path(const char *s, sp_bool symbol, sp_bool inherit) {
  size_t size = sp_str_byte_len(s);
  const char *end = s + size;
  enum { ROOT, SOCKET_CLASS, CONSTANTS } scope = SOCKET_CLASS;
  const char *seg = s;
  if (!symbol && size >= 2 && s[0] == ':' && s[1] == ':') {
    scope = ROOT;
    seg += 2;
  }
  for (;;) {
    const char *sep = seg;
    if (symbol) sep = end;
    else while (sep < end && !(end - sep >= 2 && sep[0] == ':' && sep[1] == ':')) sep++;
    size_t len = (size_t)(sep - seg);
    if (!len || end - sep == 2) sp_sock_wrong_name(s);
    /* Check only the reached segment, in the original encoding. */
    const char *part = len == size ? s : sp_str_byteslice(s, seg - s, len);
    SP_GC_ROOT_STR(part);
    if (!sp_const_name_p(part)) sp_sock_wrong_name(part);
    if ((scope == ROOT || inherit) && len == 6 && !memcmp(seg, "Socket", 6)) {
      scope = SOCKET_CLASS;
    } else if (scope == SOCKET_CLASS && len == 9 && !memcmp(seg, "Constants", 9)) {
      scope = CONSTANTS;
    } else {
      if (scope == ROOT) return FALSE;
      if (!sp_sock_const_defined(part)) return FALSE;
      if (sep == end) return TRUE;
      /* The platform table holds integers, never namespaces. */
      const char *msg = sp_exc_cat(2, s, SPL(" does not refer to class/module"));
      sp_raise_cls("TypeError", sp_exc_msg_given(msg));
    }
    if (sep == end) return TRUE;
    inherit = FALSE;
    seg = sep + 2;
  }
}

/* Conversion runs after the caller has evaluated the optional inherit flag. */
const char *sp_poly_arg_str_chk_slow(sp_RbVal v);
sp_bool sp_sock_const_defined_val(sp_RbVal name, sp_bool inherit) {
  sp_bool symbol = name.tag == SP_TAG_SYM && sp_sym_name_fn;
  const char *s = symbol ? sp_sym_name_fn((sp_sym)name.v.i) : sp_poly_arg_str_chk_slow(name);
  SP_GC_ROOT_STR(s);
  return sp_sock_const_path(s ? s : sp_str_empty, symbol, inherit);
}

/* UDPSocket.new / UNIXSocket.new / UNIXServer.new -- each wraps its fd in the
   same handle every other stream uses; the kind label is what tells them
   apart. A UDP handle keeps its own datagram path, so it is not fdopen'd. */
static int sp_sock_int_arg(sp_int v);
sp_File *sp_sock_udp_new(sp_int family) {
  extern int sp_net_udp_open(int family);
  int fd = sp_net_udp_open(sp_sock_int_arg(family));
  if (fd < 0) sp_sock_raise_errno("socket(2) - udp");
  sp_File *f = (sp_File *)sp_gc_alloc(sizeof(sp_File), sp_File_fin, sp_File_scan);
  f->fp = fdopen(fd, "r+");
  if (!f->fp) { close(fd); sp_raise_cls("IOError", "fdopen failed"); return NULL; }
  f->path = NULL; f->mode = SPL("udp"); f->lineno = 0; f->is_sock = 1; f->rev_lookup = !sp_sock_dnrl_default;
  return f;
}
/* An Errno from a socket call with an address, as CRuby's ext/socket names
   it: "Connection refused - connect(2) for 127.0.0.1:80" (a packed address
   or a path), "... - sendto(2) for \"127.0.0.1\" port 80" (a host, port) */
SP_NORETURN static void sp_sock_raise_errno_for(const char *syscall, const char *addr) {SP_GC_ROOT_STR(addr);
  int e = errno;
  sp_raise_cls(sp_errno_class_name(e), sp_sprintf("%s - %s for %s", strerror(e), syscall, addr));
}
SP_NORETURN static void sp_sock_raise_errno_host_port(const char *syscall, const char *host, sp_int port) {SP_GC_ROOT_STR(host);
  int e = errno;
  const char *h = host ? sp_str_inspect(host) : SPL("nil");
  SP_GC_ROOT_STR(h);
  const char *addr = sp_sprintf("%s port %lld", h, (long long)port);
  errno = e;
  sp_sock_raise_errno_for(syscall, addr);
}
/* A packed address as Addrinfo#inspect_sockaddr shows it: "127.0.0.1:80",
   "[::1]:80", "/tmp/sock", with no port when it is 0 */
static const char *sp_sock_sa_desc(const char *sa, sp_int salen) {
  extern int sp_net_unpack_sockaddr_in(const void *sa, int salen, char *ipbuf, int cap);
  extern int sp_net_unpack_sockaddr_un(const void *sa, int salen, char *pathbuf, int cap);
  char buf[256];
  if (!sa || salen <= 0) return SPL("empty-sockaddr");
  int port = sp_net_unpack_sockaddr_in(sa, (int)salen, buf, (int)sizeof buf);
  if (port > 0) return sp_sprintf(strchr(buf, ':') ? "[%s]:%d" : "%s:%d", buf, port);
  if (port == 0) return sp_sprintf("%s", buf);
  int n = sp_net_unpack_sockaddr_un(sa, (int)salen, buf, (int)sizeof buf);
  if (n == 0) return SPL("empty-path-AF_UNIX-sockaddr");
  if (n > 0) {
    /* a path of printable bytes as given; "UNIX:00:72" for an abstract
       name or a path with a space */
    int printable = 1;
    for (int i = 0; i < n; i++)
      if (!isgraph((unsigned char)buf[i])) printable = 0;
    if (printable) return sp_sprintf(buf[0] == '/' ? "%s" : "UNIX %s", buf);
    char hex[3 * sizeof buf + 8] = "UNIX";
    for (int i = 0; i < n; i++)
      snprintf(hex + 4 + 3 * i, 4, ":%02x", (unsigned char)buf[i]);
    return sp_sprintf("%s", hex);
  }
  struct sockaddr_storage ss;
  if (salen < (sp_int)(offsetof(struct sockaddr_storage, ss_family) + sizeof ss.ss_family)) return SPL("too-short-sockaddr");
  memcpy(&ss, sa, salen < (sp_int)sizeof ss ? (size_t)salen : sizeof ss);
  return sp_sprintf("unknown address family %d", (int)ss.ss_family);
}
SP_NORETURN static void sp_sock_raise_errno_sa(const char *syscall, const char *sa, sp_int salen) {
  int e = errno;
  const char *addr = sp_sock_sa_desc(sa, salen);
  errno = e;
  sp_sock_raise_errno_for(syscall, addr);
}
SP_NORETURN static void sp_sock_raise_errno_path(const char *syscall, const char *path) {
  if (!path) sp_sock_raise_errno(syscall);
  sp_sock_raise_errno_for(syscall, path);
}
/* A path with a NUL byte in it, which the C path would end at (bound to
   or connected to the part before it), or longer than a sockaddr_un takes,
   as CRuby's UNIXSocket refuses them, the NUL first */
static void sp_sock_unix_path_check(const char *path) {
  extern int sp_net_unix_path_max(void);
  size_t n = path ? strlen(path) : 0;
  if (path && n < sp_str_byte_len(path)) sp_raise_cls("ArgumentError", "path name contains null byte");
  int max = sp_net_unix_path_max();
  if (n > (size_t)max)
    sp_raise_cls("ArgumentError", sp_sprintf("too long unix socket path (%zubytes given but %dbytes max)", n, max));
}
/* a failed bind has connect(2) in its message, as in CRuby's UNIXServer.new */
sp_File *sp_sock_unix_server(const char *path) {SP_GC_ROOT_STR(path);
  extern int sp_net_unix_listen(const char *path, int backlog);
  sp_sock_unix_path_check(path);
  int fd = sp_net_unix_listen(path, 0);   /* 0: SOMAXCONN, as CRuby */
  if (fd < 0) sp_sock_raise_errno_path("connect(2)", path);
  sp_File *f = sp_io_fdopen_sock(fd, SPL("unixserver"));
  /* a server keeps the path it was given, also once it is closed */
  SP_GC_ROOT(f);
  const char *kept = sp_str_retained(sp_sprintf("%s", path ? path : ""));
  sp_gc_wb((void *)f); f->path = kept;
  return f;
}
sp_File *sp_sock_unix_connect(const char *path) {SP_GC_ROOT_STR(path);
  extern int sp_net_unix_connect(const char *path);
  sp_sock_unix_path_check(path);
  int fd = sp_net_unix_connect(path);
  if (fd < 0) sp_sock_raise_errno_path("connect(2)", path);
  return sp_io_fdopen_sock(fd, SPL("unix"));
}
/* Socket.unix(path) and Socket.tcp(host, port), CRuby's convenience
   constructors: the same connection as UNIXSocket.new and TCPSocket.new,
   answered as a Socket, the class these return (#9934) */
sp_File *sp_sock_unix_socket(const char *path) {SP_GC_ROOT_STR(path);
  sp_File *f = sp_sock_unix_connect(path);
  f->mode = SPL("socket");
  return f;
}
/* What a TCPSocket's failed lookup is called in its message: CRuby has "(3)"
   there only for a host that is not a numeric address */
static const char *sp_sock_tcp_gai_name(const char *host) {
  unsigned char abuf[sizeof(struct in6_addr)];
  const char *h = sp_net_host_name(host);
  return h && (inet_pton(AF_INET, h, abuf) == 1 || inet_pton(AF_INET6, h, abuf) == 1) ? "getaddrinfo" : "getaddrinfo(3)";
}
static SP_NORETURN void sp_sock_tcp_socket_failed(const char *host, sp_int port) {SP_GC_ROOT_STR(host);
  extern int sp_net_connect_failed_addr(void *out, int cap);
  struct sockaddr_storage ss;
  int len = sp_net_connect_failed_addr(&ss, (int)sizeof ss);
  if (len > 0) sp_sock_raise_errno_sa("connect(2)", (const char *)&ss, len);
  sp_sock_raise_errno_host_port("connect(2)", host, port);
}
sp_File *sp_sock_tcp_socket(const char *host, sp_int port) {SP_GC_ROOT_STR(host);
  extern int sp_net_connect(const char *host, int port);
  int fd = sp_net_connect(host, (int)port);
  if (fd < 0) {
    sp_sock_raise_if_unresolved("getaddrinfo");
    sp_sock_tcp_socket_failed(host, port);
  }
  sp_File *f = sp_io_fdopen_sock(fd, SPL("tcp"));
  f->mode = SPL("socket");
  return f;
}
/* TCPServer.new(host, port), with a NULL host for TCPServer.new(port). A
   port in use raises EADDRINUSE (#11351). The message says bind(2) for a
   failed listen(2) too. */
sp_File *sp_sock_tcp_server(const char *host, sp_int port) {SP_GC_ROOT_STR(host);
  extern int sp_net_listen_host(const char *host, int port, int backlog);
  int fd = sp_net_listen_host(host, (int)port, 0);
  if (fd < 0) {
    sp_sock_raise_if_unresolved("getaddrinfo");
    sp_sock_raise_errno_host_port("bind(2)", host, port);
  }
  return sp_io_fdopen_sock(fd, SPL("tcpserver"));
}
/* TCPSocket.new(host, port) */
sp_File *sp_sock_tcp_client(const char *host, sp_int port) {SP_GC_ROOT_STR(host);
  extern int sp_net_connect(const char *host, int port);
  int fd = sp_net_connect(host, (int)port);
  if (fd < 0) {
    sp_sock_raise_if_unresolved(sp_sock_tcp_gai_name(host));
    sp_sock_raise_errno_host_port("connect(2)", host, port);
  }
  return sp_io_fdopen_sock(fd, SPL("tcp"));
}
const char *sp_sock_host_arg(sp_RbVal v);
sp_int sp_sock_port_arg_tcp(sp_RbVal v);
/* TCPSocket.new(host, port, local_host, local_port, connect_timeout:
   seconds): a connect nothing answers within the seconds raises CRuby's
   IO::TimeoutError, which names the address it was waiting on. A refusal or
   a failed lookup raises what TCPSocket.new(host, port) raises for it. A
   nil timeout is no limit. A local host or port that is not nil is bound
   first. The timeout converts last, as CRuby reads it after the addresses. */
static int sp_sock_tcp_fd_from(const char *host, sp_int port, const char *lh, int has_lh, sp_RbVal local_port, sp_int *lp,
                               sp_RbVal timeout) {SP_GC_ROOT_STR(host);SP_GC_ROOT_STR(lh);SP_GC_ROOT_RBVAL(timeout);
  extern double sp_sock_connect_seconds(sp_RbVal v);
  int bound = has_lh || local_port.tag != SP_TAG_NIL;
  *lp = bound ? sp_sock_port_arg_tcp(local_port) : 0;
  int lport = bound ? sp_sock_int_arg(*lp) : 0;
  double timeout_s = sp_sock_connect_seconds(timeout);
  return sp_net_connect_from(host, (int)port, lh, bound ? &lport : NULL, timeout_s);
}
/* Where the last connect gave up, as the error of that names it; NULL when it did not */
static const char *sp_sock_connect_timeout_text(void) {
  extern int sp_net_take_connect_timeout(void);
  extern int sp_net_connect_timeout_ip(char *ipbuf, int cap);
  if (!sp_net_take_connect_timeout()) return NULL;
  char ip[64] = "";
  int p = sp_net_connect_timeout_ip(ip, (int)sizeof ip);
  return sp_sprintf(strchr(ip, ':') ? "user specified timeout for [%s]:%d" : "user specified timeout for %s:%d", ip, p);
}
sp_File *sp_sock_tcp_connect_from(const char *host, sp_int port, sp_RbVal local_host, sp_RbVal local_port,
                                  sp_RbVal timeout) {SP_GC_ROOT_STR(host);SP_GC_ROOT_RBVAL(local_host);SP_GC_ROOT_RBVAL(local_port);SP_GC_ROOT_RBVAL(timeout);
  const char *lh = sp_sock_host_arg(local_host);
  SP_GC_ROOT_STR(lh);
  sp_int lp;
  int fd = sp_sock_tcp_fd_from(host, port, lh, local_host.tag != SP_TAG_NIL, local_port, &lp, timeout);
  if (fd < 0) {
    const char *late = sp_sock_connect_timeout_text();
    if (late) sp_raise_cls("IO::TimeoutError", late);
    int at_local = sp_net_take_local_failed();
    sp_sock_raise_if_unresolved(at_local ? "getaddrinfo" : sp_sock_tcp_gai_name(host));
    if (at_local) sp_sock_raise_errno_host_port("bind(2)", lh, lp);
    sp_sock_raise_errno_host_port("connect(2)", host, port);
  }
  return sp_io_fdopen_sock(fd, SPL("tcp"));
}
/* Socket.tcp of the same arguments: a Socket, and an error that names each
   address in Socket's way */
sp_File *sp_sock_tcp_socket_from(const char *host, sp_int port, sp_RbVal local_host, sp_RbVal local_port,
                                 sp_RbVal timeout) {SP_GC_ROOT_STR(host);SP_GC_ROOT_RBVAL(local_host);SP_GC_ROOT_RBVAL(local_port);SP_GC_ROOT_RBVAL(timeout);
  const char *lh = sp_sock_host_arg(local_host);
  SP_GC_ROOT_STR(lh);
  sp_int lp;
  int fd = sp_sock_tcp_fd_from(host, port, lh, local_host.tag != SP_TAG_NIL, local_port, &lp, timeout);
  if (fd < 0) {
    const char *late = sp_sock_connect_timeout_text();
    if (late) sp_raise_cls("Errno::ETIMEDOUT", sp_sprintf("%s - %s", strerror(ETIMEDOUT), late));
    int at_local = sp_net_take_local_failed(), e = errno;
    sp_sock_raise_if_unresolved("getaddrinfo");
    errno = e;
    if (at_local && e == EAFNOSUPPORT) sp_raise_cls("SocketError", "no appropriate local address");
    if (at_local) sp_sock_raise_errno(sp_sprintf("bind(2) for %s", lh ? lh : "localhost"));
    sp_sock_tcp_socket_failed(host, port);
  }
  sp_File *f = sp_io_fdopen_sock(fd, SPL("tcp"));
  f->mode = SPL("socket");
  return f;
}

/* BasicSocket#do_not_reverse_lookup and its writer: a socket's own, so a
   File or a pipe answers NoMethodError, as CRuby does */
static void sp_sock_dnrl_check(sp_File *f, const char *name) {
  if (!f) sp_nil_recv(name);
  if (!f->is_sock)
    sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for an instance of %s",
                                             name, sp_io_kind_name(f)));
}
sp_bool sp_sock_dnrl(sp_File *f) {
  sp_sock_dnrl_check(f, "do_not_reverse_lookup");
  return !f->rev_lookup;
}
void sp_sock_set_dnrl(sp_File *f, sp_bool on) {
  sp_sock_dnrl_check(f, "do_not_reverse_lookup=");
  f->rev_lookup = !on;
}

/* An Errno from a socket call, named by its system call as CRuby's
   rb_sys_fail names it: "Invalid argument - setsockopt(2)" */
SP_NORETURN static void sp_sock_raise_errno(const char *syscall) {
  int e = errno;
  sp_raise_cls(sp_errno_class_name(e), sp_sprintf("%s - %s", strerror(e), syscall));
}

const char *sp_sock_gethostname(void) {
  extern int sp_net_gethostname(char *buf, int cap);
  char buf[256];
  if (sp_net_gethostname(buf, (int)sizeof buf) != 0) sp_sock_raise_errno("gethostname(3)");
  return sp_str_from_bytes(buf, strlen(buf));
}
/* Socket.new(domain, type, protocol) -- a bare socket the bind/listen/connect
   methods then drive. */
sp_File *sp_sock_new(sp_int domain, sp_int type, sp_int proto) {
  extern int sp_net_socket(int domain, int type, int protocol);
  int fd = sp_net_socket((int)domain, (int)type, (int)proto);
  if (fd < 0) sp_sock_raise_errno("socket(2)");
  sp_File *f = (sp_File *)sp_gc_alloc(sizeof(sp_File), sp_File_fin, sp_File_scan);
  f->fp = fdopen(fd, "r+");
  if (!f->fp) { close(fd); sp_raise_cls("IOError", "fdopen failed"); return NULL; }
  /* Socket.new answers Socket, not the protocol-specific subclass CRuby uses
     for TCPSocket.new -- the caller asked for the generic class. */
  f->path = NULL; f->mode = SPL("socket"); f->lineno = 0; f->is_sock = 1; f->rev_lookup = !sp_sock_dnrl_default;
  return f;
}
/* An Integer argument a C int parameter takes, checked in its full width
   first: a wider value cut down to an int could name another port or open
   descriptor. Worded as CRuby's NUM2INT. */
static int sp_sock_int_arg(sp_int v) {
  if (v > INT_MAX) sp_raise_cls("RangeError", sp_sprintf("integer %lld too big to convert to 'int'", (long long)v));
  if (v < INT_MIN) sp_raise_cls("RangeError", sp_sprintf("integer %lld too small to convert to 'int'", (long long)v));
  return (int)v;
}
/* Socket.tcp_server_sockets(host, port) -> [Socket, ...]: a listening Socket
   per address the host resolves to (an IPv4 and an IPv6 one for a nil host on
   a dual-stack machine). Raises what the last address failed with when none
   could be bound, as CRuby does. */
sp_PolyArray *sp_sock_tcp_server_sockets(const char *host, sp_int port) {SP_GC_ROOT_STR(host);
  extern int sp_net_listen_all(const char *host, int port, int *fds, int cap, const char **op);
  int fds[16];
  const char *op = NULL;
  int n = sp_net_listen_all(host, sp_sock_int_arg(port), fds, 16, &op);
  if (n < 0) {
    sp_sock_raise_if_unresolved("getaddrinfo");
    sp_raise_cls("SocketError", sp_sprintf("getaddrinfo: %s", op));
  }
  if (n == 0) {
    int e = errno;
    sp_raise_cls(sp_errno_class_name(e),
                 sp_sprintf("%s - %s for %s:%d", strerror(e), op,
                            (host && *host) ? host : "nil", (int)port));
  }
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < n; i++) {
    sp_File *f = sp_io_fdopen_sock_try(fds[i], SPL("socket"), 1);
    if (!f) {
      while (++i < n) close(fds[i]);
      sp_raise_cls("IOError", "fdopen failed");
    }
    sp_PolyArray_push(a, sp_box_obj(f, SP_BUILTIN_IO));
  }
  return a;
}
/* TCPServer.for_fd(fd) and the other socket classes': wrap a descriptor the
   program already holds as that class. The handle owns the fd from then on,
   so the usual move is to set autoclose = false on the one it came from. */
sp_File *sp_sock_for_fd(sp_int fd, sp_int kind) {
  int d = sp_sock_int_arg(fd);
  if (d < 0 || fcntl(d, F_GETFD) < 0)
    sp_raise_cls("Errno::EBADF", "Bad file descriptor");
  const char *k = kind == 1 ? SPL("tcpserver") : kind == 2 ? SPL("tcp") :
                  kind == 3 ? SPL("udp") : kind == 4 ? SPL("unixserver") :
                  kind == 5 ? SPL("unix") : SPL("socket");
  sp_File *f = sp_io_fdopen_sock_try(d, k, 0);
  if (!f) sp_raise_cls("IOError", "fdopen failed");
  return f;
}
/* The two connected descriptors of a socket pair, into the caller's fds:
   each call keeps its own, so two threads making pairs at once cannot
   hand each other an end. */
void sp_sock_socketpair(sp_int domain, sp_int type, sp_int proto, int fds[2]) {
  extern int sp_net_socketpair(int domain, int type, int protocol, int fds[2]);
  if (sp_net_socketpair((int)domain, (int)type, (int)proto, fds) != 0)
    sp_sock_raise_errno("socketpair(2)");
}

/* End i of a socket pair as a handle: a UNIXSocket for UNIXSocket.pair
   (is_unix set), a Socket for Socket.pair. A failed end 0 closes end 1,
   which has no handle yet. */
sp_File *sp_sock_pair_handle(int fds[2], int i, sp_int is_unix) {
  sp_File *f = sp_io_fdopen_sock_try(fds[i], is_unix ? SPL("unix") : SPL("socket"), 1);
  if (!f) {
    if (i == 0) close(fds[1]);
    sp_raise_cls("IOError", "fdopen failed");
  }
  return f;
}

/* A family or socket type named by a String or Symbol, with or without its
   AF_ or PF_ (SOCK_) prefix, as CRuby reads the name. An unknown name is
   CRuby's SocketError, which names it. */
sp_int sp_sock_named_const(const char *name, sp_int is_family) {SP_GC_ROOT_STR(name);
  const char *bare = name;
  if (is_family && (strncmp(bare, "AF_", 3) == 0 || strncmp(bare, "PF_", 3) == 0)) bare += 3;
  else if (!is_family && strncmp(bare, "SOCK_", 5) == 0) bare += 5;
  if (is_family && strcmp(bare, "UNSPEC") == 0) return 0;
  char full[64];
  snprintf(full, sizeof full, "%s%s", is_family ? "AF_" : "SOCK_", bare);
  sp_int r = sp_sock_const(full);
  if (r < 0)
    sp_raise_cls("SocketError", sp_sprintf("unknown socket %s: %s", is_family ? "domain" : "type", name));
  return r;
}
/* Socket.getaddrinfo: one row per resolution, in CRuby's 7-element shape. */
/* A family or socktype argument of Socket.getaddrinfo: nil is 0
   (unrestricted), an Integer as given, a String or Symbol by name
   (sp_sock_named_const). */
sp_int sp_sock_addrinfo_hint(sp_RbVal v, sp_int is_family) {
  if (v.tag == SP_TAG_NIL) return 0;
  if (v.tag == SP_TAG_INT) return v.v.i;
  const char *name = NULL;
  if (sp_rbval_is_string(v)) name = sp_rbval_string_bytes(v);
  else if (v.tag == SP_TAG_SYM && sp_sym_name_fn) name = sp_sym_name_fn((sp_sym)v.v.i);
  if (!name) sp_raise_cls("TypeError", "no implicit conversion into Integer");
  return sp_sock_named_const(name, is_family);
}

/* Addrinfo.tcp / .udp / .ip (stype 0) of host: a host name is resolved,
   as CRuby's Addrinfo.getaddrinfo does, to its first address, and the name
   is kept for #inspect; a numeric address is written the one way
   inet_ntop(3) does ("::1" for "0:0:0:0:0:0:0:1"), and nil is the loopback.
   One that does not resolve raises Socket::ResolutionError. */
static void sp_addrinfo_keep_name(sp_Addrinfo *a, const char *host, const char *service, const char *ip, sp_int port);
sp_Addrinfo *sp_addrinfo_resolve(const char *host, sp_int port, sp_int stype) {SP_GC_ROOT_STR(host);
  extern SP_NORETURN void sp_raise_resolution_error(int code, const char *msg);
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  unsigned char abuf[sizeof(struct in6_addr)];
  /* the protocol getaddrinfo(3) answers for the type: Addrinfo.tcp's is
     IPPROTO_TCP and .udp's IPPROTO_UDP, as CRuby's; .ip's 0 */
  sp_int proto = stype == SOCK_STREAM ? IPPROTO_TCP : stype == SOCK_DGRAM ? IPPROTO_UDP : 0;
  sp_sock_int_arg(port);   /* (a port past an int is CRuby's RangeError) */
  const char *h = sp_net_host_name(host);
  sp_net_addr_row row;
  row.port = (int)port;
  if (!h && !stype) sp_raise_resolution_error(EAI_NONAME, sp_sprintf("getaddrinfo: %s", gai_strerror(EAI_NONAME)));
  /* (a port no address has is the system's to refuse or cut to 16 bits) */
  int is_port = port >= 0 && port <= 65535;
  if (is_port && h && inet_pton(AF_INET, h, abuf) == 1) inet_ntop(AF_INET, abuf, row.ip, sizeof row.ip);
  else if (is_port && h && inet_pton(AF_INET6, h, abuf) == 1) inet_ntop(AF_INET6, abuf, row.ip, sizeof row.ip);
  else {
    int n = sp_net_getaddrinfo_all(host, (int)port, 0, (int)stype, &row, 1);
    if (n < 0) sp_sock_raise_if_unresolved("getaddrinfo");
    if (n <= 0) sp_raise_cls("SocketError", sp_sprintf("getaddrinfo: no address for %s", host ? host : ""));
  }
  const char *ip = sp_str_from_bytes(row.ip, strlen(row.ip));
  SP_GC_ROOT_STR(ip);
  sp_Addrinfo *a = sp_addrinfo_new(ip, row.port, stype, 0);
  a->protocol = proto;
  SP_GC_ROOT(a);
  const char *asked = sp_sprintf("%lld", (long long)port);
  SP_GC_ROOT_STR(asked);
  sp_addrinfo_keep_name(a, host, asked, ip, row.port);
  return a;
}

static sp_int sp_addrinfo_arg_int(sp_RbVal v, sp_int dflt);

/* Addrinfo#ipv4_loopback?, #ipv6_v4mapped? and the rest: the class of the
   address, false for an address of the other family (or none), as CRuby's
   ext/socket answers them with the IN6_IS_ADDR_ macros, tested here on the
   bytes (the Windows and wasm32-wasi headers have no such macros) */
sp_bool sp_addrinfo_is(sp_Addrinfo *a, int which) {
  if (!a || !a->ip) return 0;
  unsigned char b[16];
  int v4 = a->afamily == AF_INET && inet_pton(AF_INET, a->ip, b) == 1;
  int v6 = a->afamily == AF_INET6 && inet_pton(AF_INET6, a->ip, b) == 1;
  /* the leading zero bytes of an IPv6 address, for the forms that embed
     an IPv4 one or are all zero */
  int z = 0;
  if (v6) while (z < 16 && b[z] == 0) z++;
  int mc = v6 && b[0] == 0xff, scope = b[1] & 0x0f;
  switch (which) {
  case 0: return v4 && b[0] == 127;
  case 1: return v4 && b[0] >= 224 && b[0] <= 239;
  case 2: return v4 && (b[0] == 10 || (b[0] == 172 && (b[1] & 0xf0) == 16) || (b[0] == 192 && b[1] == 168));
  case 3: return v6 && z == 15 && b[15] == 1;
  case 4: return mc;
  case 5: return v6 && b[0] == 0xfe && (b[1] & 0xc0) == 0x80;
  case 6: return v6 && b[0] == 0xfe && (b[1] & 0xc0) == 0xc0;
  case 7: return v6 && (b[0] & 0xfe) == 0xfc;
  case 8: return v6 && z == 16;
  /* ::a.b.c.d, but not :: or ::1 */
  case 9: return v6 && z >= 12 && !(z == 16 || (z == 15 && b[15] == 1));
  case 10: return v6 && z >= 10 && b[10] == 0xff && b[11] == 0xff;
  case 11: return mc && scope == 0x1;
  case 12: return mc && scope == 0x2;
  case 13: return mc && scope == 0x5;
  case 14: return mc && scope == 0x8;
  case 15: return mc && scope == 0xe;
  default: return 0;
  }
}

static const char *sp_sock_str_arg(sp_RbVal v);
/* The port argument as the text getaddrinfo(3) takes: NULL for nil and "" */
static const char *sp_sock_service_arg(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_NIL) return NULL;
  if (v.tag == SP_TAG_INT) return sp_sprintf("%lld", (long long)v.v.i);
  const char *s = sp_sock_str_arg(v);
  SP_GC_ROOT_STR(s);
  if (strlen(s) != sp_str_byte_len(s)) sp_raise_cls("ArgumentError", "string contains null byte");
  if (strlen(s) >= 32)   /* (NI_MAXSERV, the buffer CRuby copies it to) */
    sp_raise_cls("ArgumentError", sp_sprintf("service name too long (%zu)", strlen(s)));
  return *s ? s : NULL;
}
/* A port argument: an Integer, a String of digits, or a service name the
   system knows ("http", "smtp"), as CRuby's getaddrinfo takes one; a name
   it does not know raises Socket::ResolutionError. _st looks the name up
   for a socket type, so a service the type has no port for raises too. */
sp_int sp_sock_port_arg_st(sp_RbVal v, sp_int socktype) {
  SP_GC_ROOT_RBVAL(v);   /* the String's bytes are read through the lookup and its message */
  if (v.tag == SP_TAG_INT) return v.v.i;
  const char *s = sp_sock_service_arg(v);
  SP_GC_ROOT_STR(s);
  if (!s) return 0;
  int port = sp_net_service_port(s, (int)socktype);
  if (port < 0) {
    sp_sock_raise_if_unresolved("getaddrinfo");
    sp_raise_cls("SocketError", sp_sprintf("getaddrinfo: unknown service %s", s));
  }
  return port;
}
sp_int sp_sock_port_arg(sp_RbVal v) { return sp_sock_port_arg_st(v, 0); }
sp_int sp_sock_port_arg_tcp(sp_RbVal v) { return sp_sock_port_arg_st(v, SOCK_STREAM); }
sp_int sp_sock_port_arg_udp(sp_RbVal v) { return sp_sock_port_arg_st(v, SOCK_DGRAM); }
/* A host argument: nil (NULL), a String, or an IPv4 address as an Integer
   (Socket::INADDR_ANY), as CRuby's getaddrinfo takes one. A String's bytes are
   copied, as CRuby copies them: the port's to_str, which runs next, may change
   the String */
const char *sp_sock_host_arg(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_NIL) return NULL;
  if (v.tag == SP_TAG_INT) {
    /* (compared as long long: UINT_MAX does not fit a 32-bit sp_int) */
    if ((long long)v.v.i > (long long)UINT_MAX || (long long)v.v.i < (long long)INT_MIN)
      sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'unsigned int'",
                                            (long long)v.v.i, v.v.i < 0 ? "small" : "big"));
    unsigned a = (unsigned)v.v.i;
    return sp_sprintf("%u.%u.%u.%u", a >> 24, a >> 16 & 255, a >> 8 & 255, a & 255);
  }
  const char *s = sp_sock_str_arg(v);
  SP_GC_ROOT_STR(s);
  size_t n = (size_t)sp_str_byte_len(s);
  if (strlen(s) != n) sp_raise_cls("ArgumentError", "string contains null byte");
  return sp_str_from_bytes(s, n);
}
/* The name an Addrinfo's #inspect shows beside its address, as CRuby keeps
   it: the host asked for and the port's text, each where the address does
   not already say it */
static void sp_addrinfo_keep_name(sp_Addrinfo *a, const char *host, const char *service, const char *ip, sp_int port) {
  SP_GC_ROOT(a); SP_GC_ROOT_STR(host); SP_GC_ROOT_STR(service); SP_GC_ROOT_STR(ip);
  char num[24];
  snprintf(num, sizeof num, "%lld", (long long)port);
  if (host && strcmp(host, ip) == 0) host = NULL;
  if (service && strcmp(service, num) == 0) service = NULL;
  if (!host && !service) return;
  const char *cn = service ? sp_sprintf("%s:%s", host ? host : "", service) : sp_sprintf("%s", host);
  sp_gc_wb((void *)a); a->canon = sp_str_retained(cn);
}

/* sp_addrinfo_resolve of a boxed port: an Integer, digits, nil for 0, or a
   service's name, which #inspect shows after the host as CRuby's does */
sp_Addrinfo *sp_addrinfo_resolve_port(const char *host, sp_RbVal port, sp_int stype) {SP_GC_ROOT_STR(host);SP_GC_ROOT_RBVAL(port);
  extern const char *sp_poly_arg_str_chk_slow(sp_RbVal v);
  if (port.tag != SP_TAG_INT && port.tag != SP_TAG_NIL && !sp_rbval_is_string(port))
    port = sp_box_str_new(sp_poly_arg_str_chk_slow(port));
  sp_Addrinfo *a = sp_addrinfo_resolve(host, sp_sock_port_arg_st(port, stype), stype);
  /* (any text but the port's own digits: "080" and "" too) */
  if (sp_rbval_is_string(port)) sp_addrinfo_keep_name(a, host, sp_rbval_string_bytes(port), a->ip, a->port);
  return a;
}

/* An AF_UNIX Addrinfo of the path's bytes, NULs and all (an abstract name
   is "\0name"), longer than sun_path refused as CRuby refuses it */
static sp_Addrinfo *sp_addrinfo_unix_bytes(const char *p, size_t n, sp_int stype) {
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  size_t max = sizeof(((struct sockaddr_un *)0)->sun_path);
  if (n > max)
    sp_raise_cls("ArgumentError", sp_sprintf("too long unix socket path (%zu bytes given but %zu bytes max)", n, max));
  char *path = (char *)sp_str_from_bytes(p, n);
  sp_str_mark_binary(path);   /* BINARY, as CRuby's unix_path is */
  SP_GC_ROOT_STR(path);
  sp_Addrinfo *a = sp_addrinfo_new(path, 0, stype, 1);
  /* (sp_addrinfo_new copies its argument as a C string: the bytes after a
     NUL go in through this one) */
  sp_gc_wb((void *)a); a->ip = sp_str_retained(path);
  return a;
}

/* Addrinfo#family_addrinfo: an Addrinfo of the receiver's family, socket
   type and protocol, from a host and a port (an IP one) or a path (a UNIX
   one); one given an Addrinfo answers it, when its family and type are the
   receiver's. Any other count of arguments raises ArgumentError. */
/* Addrinfo.unix(path[, socktype]): the path's bytes, a NUL and what
   follows it included (an abstract name) */
sp_Addrinfo *sp_addrinfo_unix(const char *path, sp_int stype) {SP_GC_ROOT_STR(path);
  return sp_addrinfo_unix_bytes(path ? path : "", path ? (size_t)sp_str_byte_len(path) : 0, stype);
}
sp_Addrinfo *sp_addrinfo_family(sp_Addrinfo *a, sp_RbVal x, sp_RbVal y, int argc) {
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(x); SP_GC_ROOT_RBVAL(y);
  if (argc == 0) sp_raise_cls("ArgumentError", "no address specified");
  if (x.tag == SP_TAG_OBJ && x.cls_id == SP_BUILTIN_ADDRINFO) {
    if (argc != 1) sp_raise_cls("ArgumentError", "too many arguments");
    sp_Addrinfo *o = (sp_Addrinfo *)x.v.p;
    if (o->pfamily != a->pfamily) sp_raise_cls("ArgumentError", "Addrinfo type mismatch");
    if (o->socktype != a->socktype) sp_raise_cls("ArgumentError", "Addrinfo type mismatch");
    return o;
  }
  if (a->afamily == AF_UNIX) {
    if (argc != 1) sp_raise_cls("ArgumentError", sp_sprintf("UNIX socket needs single path argument but %d arguments given", argc));
    if (!sp_rbval_is_string(x)) sp_raise_cls("TypeError", "no implicit conversion into String");
    const struct sp_String_s *ps = x.v.p;
    sp_Addrinfo *r = sp_addrinfo_unix_bytes(ps->data, (size_t)ps->len, a->socktype);
    r->pfamily = a->pfamily;
    r->protocol = a->protocol;
    return r;
  }
  if (argc != 2) sp_raise_cls("ArgumentError", sp_sprintf("IP address needs host and port but %d arguments given", argc));
  if (!sp_rbval_is_string(x)) sp_raise_cls("TypeError", "no implicit conversion into String");
  const char *host = sp_sock_host_arg(x);
  SP_GC_ROOT_STR(host);
  /* the service for the receiver's socket type, the address for its
     protocol family (PF_UNSPEC, a packed receiver's, takes either) */
  sp_int port = sp_sock_port_arg_st(y, a->socktype);
  sp_net_addr_row row;
  int n = sp_net_getaddrinfo_hints(host, sp_sock_int_arg(port), (int)a->pfamily, (int)a->socktype, (int)a->protocol, 0, &row, 1);
  if (n < 0) sp_sock_raise_if_unresolved("getaddrinfo");
  if (n <= 0) sp_raise_cls("SocketError", sp_sprintf("getaddrinfo: no address for %s", host));
  const char *ip = sp_str_from_bytes(row.ip, strlen(row.ip));
  SP_GC_ROOT_STR(ip);
  sp_Addrinfo *r = sp_addrinfo_new(ip, row.port, a->socktype, 0);
  r->pfamily = a->pfamily;
  r->protocol = a->protocol;
  SP_GC_ROOT(r);
  const char *svc = sp_rbval_is_string(y) ? sp_rbval_string_bytes(y) : sp_sprintf("%lld", (long long)port);
  SP_GC_ROOT_STR(svc);
  sp_addrinfo_keep_name(r, host, svc, ip, row.port);
  return r;
}

/* Addrinfo.getaddrinfo(host, port, family, socktype, protocol, flags): an
   Addrinfo for each address getaddrinfo(3) answers, with each hint passed
   to it as CRuby passes them; nil leaves each open. The hints convert ahead
   of the host and the port. */
sp_PolyArray *sp_addrinfo_getaddrinfo(sp_RbVal node, sp_RbVal service, sp_RbVal family, sp_RbVal stype,
                                      sp_RbVal proto, sp_RbVal flags) {
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  SP_GC_ROOT_RBVAL(node); SP_GC_ROOT_RBVAL(service); SP_GC_ROOT_RBVAL(family); SP_GC_ROOT_RBVAL(stype);
  SP_GC_ROOT_RBVAL(proto); SP_GC_ROOT_RBVAL(flags);
  sp_int fam = family.tag == SP_TAG_NIL ? 0 : sp_sock_addrinfo_hint(family, 1);
  sp_int st = stype.tag == SP_TAG_NIL ? 0 : sp_sock_addrinfo_hint(stype, 0);
  sp_int pr = proto.tag == SP_TAG_NIL ? 0 : sp_addrinfo_arg_int(proto, 0);
  sp_int fl = flags.tag == SP_TAG_NIL ? 0 : sp_addrinfo_arg_int(flags, 0);
  const char *host = sp_sock_host_arg(node);
  SP_GC_ROOT_STR(host);
  if (service.tag == SP_TAG_INT) sp_sock_int_arg(service.v.i);   /* (Socket.getaddrinfo takes any) */
  const char *text = sp_sock_service_arg(service);
  SP_GC_ROOT_STR(text);
  sp_net_addr_row rows[64];
  int n = sp_net_getaddrinfo_service(host, text, (int)fam, (int)st, (int)pr, (int)fl, rows, 64);
  if (n < 0) sp_sock_raise_if_unresolved("getaddrinfo");
  if (n <= 0) sp_raise_cls("SocketError", sp_sprintf("getaddrinfo: no address for %s", host ? host : ""));
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  /* (CRuby looks no numeric address up, and so has no canonical name for one) */
  unsigned char abuf[sizeof(struct in6_addr)];
  const char *h = sp_net_host_name(host);
  int numeric = h && (inet_pton(AF_INET, h, abuf) == 1 || inet_pton(AF_INET6, h, abuf) == 1);
  /* (the name #inspect shows is made of the first address, for each) */
  const char *first = sp_str_from_bytes(rows[0].ip, strlen(rows[0].ip));
  SP_GC_ROOT_STR(first);
  /* (an empty String is kept as the text it is) */
  const char *svc = text ? text : service.tag == SP_TAG_NIL ? NULL : SPL("");
  for (int i = 0; i < n; i++) {
    const char *ip = sp_str_from_bytes(rows[i].ip, strlen(rows[i].ip));
    SP_GC_ROOT_STR(ip);
    sp_Addrinfo *a = sp_addrinfo_new(ip, (sp_int)rows[i].port, (sp_int)rows[i].socktype, 0);
    a->pfamily = rows[i].family;
    a->protocol = rows[i].protocol;
    SP_GC_ROOT(a);
    sp_addrinfo_keep_name(a, host, svc, first, (sp_int)rows[0].port);
    if (rows[i].canon[0] && !numeric) {
      const char *cn = sp_str_from_bytes(rows[i].canon, strlen(rows[i].canon));
      sp_gc_wb((void *)a); a->canonname = sp_str_retained(cn);
    }
    sp_PolyArray_push(out, sp_box_addrinfo(a));
  }
  return out;
}

/* Socket.getservbyname(service, protocol = "tcp"): the port the service
   has for the protocol (tcp or udp; any other is refused); SocketError for
   one the system does not know */
sp_int sp_sock_getservbyname(const char *service, const char *proto) {
  SP_GC_ROOT_STR(service); SP_GC_ROOT_STR(proto);
  const char *pn = proto ? proto : "tcp";
  int st = strcmp(pn, "tcp") == 0 ? SOCK_STREAM : strcmp(pn, "udp") == 0 ? SOCK_DGRAM : -1;
  int port = st < 0 ? -1 : sp_net_service_port(service, st);
  if (port < 0) sp_raise_cls("SocketError", sp_sprintf("no such service %s/%s", service, pn));
  return port;
}

/* A String argument: a String as it is, anything else as to_str converts it */
static const char *sp_sock_str_arg(sp_RbVal v) {
  extern const char *sp_poly_arg_str_chk_slow(sp_RbVal v);
  extern sp_String *sp_poly_arg_str_obj(sp_RbVal v);
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) return sp_String_cstr_nil(sp_poly_arg_str_obj(v));
  return sp_poly_arg_str_chk_slow(v);
}
/* A String of a gethostby* answer: ASCII-8BIT, as CRuby makes each */
static void sp_sock_push_bytes(sp_PolyArray *out, const char *p, size_t n) {
  SP_GC_ROOT(out);
  char *s = (char *)sp_str_from_bytes(p, n);
  sp_str_mark_binary(s);
  sp_PolyArray_push(out, sp_box_str_new(s));
}
/* The first three elements of a gethostby* answer: the name, the array of
   `names`' aliases (those after its first entry; NULL for none), the family */
static sp_PolyArray *sp_sock_hostent_head(const char *name, const char *names, int family) {
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  sp_sock_push_bytes(out, name, strlen(name));
  sp_PolyArray *al = sp_PolyArray_new();
  SP_GC_ROOT(al);
  if (names)
    for (const char *p = names + strlen(names) + 1; *p; p += strlen(p) + 1) sp_sock_push_bytes(al, p, strlen(p));
  sp_PolyArray_push(out, sp_box_poly_array(al));
  sp_PolyArray_push(out, sp_box_int((sp_int)family));
  return out;
}

/* Socket.gethostbyname(host) and TCPSocket.gethostbyname(host), obsolete in
   CRuby but there: [name, aliases, family, address...], every address the
   name resolves to, packed in 4 or 16 bytes, or as text for TCPSocket's. The
   name is the resolver's canonical one and the aliases gethostbyname(3)'s
   for it. As CRuby reads the host, an Integer is an IPv4 address, "<any>" and
   "" are 0.0.0.0, "<broadcast>" is 255.255.255.255, and nil names no host. */
sp_PolyArray *sp_sock_gethostbyname(sp_RbVal host, sp_bool text) {
  char h[NI_MAXHOST];
  int none = 0;
  if (host.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'unsigned long'");
  if (host.tag == SP_TAG_INT) {
    if ((long long)host.v.i > 4294967295LL)
      sp_raise_cls("RangeError", sp_sprintf("integer %lld too big to convert to 'unsigned int'", (long long)host.v.i));
    if ((long long)host.v.i < INT_MIN)
      sp_raise_cls("RangeError", sp_sprintf("integer %lld too small to convert to 'unsigned int'", (long long)host.v.i));
    unsigned long a = (unsigned long)(uint32_t)host.v.i;
    snprintf(h, sizeof h, "%lu.%lu.%lu.%lu", a >> 24, (a >> 16) & 255, (a >> 8) & 255, a & 255);
  }
  else if (host.tag == SP_TAG_NIL) none = 1;
  else {
    const char *s = sp_sock_str_arg(host);
    size_t n = (size_t)sp_str_byte_len(s);
    if (memchr(s, 0, n)) sp_raise_cls("ArgumentError", "string contains null byte");
    if (n >= sizeof h) sp_raise_cls("ArgumentError", sp_sprintf("hostname too long (%llu)", (unsigned long long)n));
    snprintf(h, sizeof h, "%s", n == 0 || strcmp(s, "<any>") == 0 ? "0.0.0.0"
                              : strcmp(s, "<broadcast>") == 0 ? "255.255.255.255" : s);
  }
  char canon[NI_MAXHOST];
  sp_net_addr_row rows[64];
  int n = sp_net_getaddrinfo_canon(none ? NULL : h, canon, (int)sizeof canon, rows, 64);
  if (n < 0) sp_sock_raise_if_unresolved("getaddrinfo");
  if (n <= 0) sp_raise_cls("SocketError", sp_sprintf("getaddrinfo: no address for %s", h));
  sp_net_hostent he = {0};
  if (canon[0] && sp_net_host_by_name(canon, &he) != 0) he.names = NULL;
  sp_PolyArray *out = sp_sock_hostent_head(canon[0] ? canon : h, he.names, rows[0].family);
  SP_GC_ROOT(out);
  free(he.names); free(he.addrs);
  for (int i = 0; i < n; i++) {
    unsigned char b[16];
    if (text) { sp_sock_push_bytes(out, rows[i].ip, strlen(rows[i].ip)); continue; }
    rows[i].ip[strcspn(rows[i].ip, "%")] = '\0';   /* (an IPv6 scope, which the bytes leave out) */
    if (inet_pton(rows[i].family, rows[i].ip, b) == 1)
      sp_sock_push_bytes(out, (const char *)b, rows[i].family == AF_INET6 ? 16 : 4);
  }
  return out;
}

/* Socket.gethostbyaddr(address, family = nil), obsolete too: the same array,
   packed, for the host a packed address reverse-resolves to. Without a family
   16 bytes are an IPv6 address, and any other count an IPv4 one. */
sp_PolyArray *sp_sock_gethostbyaddr(sp_RbVal addr, sp_RbVal family) {
  SP_GC_ROOT_RBVAL(addr); SP_GC_ROOT_RBVAL(family);
  const char *s = sp_sock_str_arg(addr);
  size_t n = (size_t)sp_str_byte_len(s);
  /* (no address is longer than IPv6's: the length alone fails the lookup) */
  unsigned char buf[17] = {0};
  if (n > sizeof buf) n = sizeof buf;
  memcpy(buf, s, n);
  extern sp_int sp_poly_arg_int_chk_slow(sp_RbVal v);
  int fam = family.tag == SP_TAG_NIL ? (n == 16 ? AF_INET6 : AF_INET)
          : family.tag == SP_TAG_INT ? sp_sock_int_arg(family.v.i)
          : family.tag == SP_TAG_SYM ? (int)sp_sock_named_const(sp_sym_to_s_frozen((sp_sym)family.v.i), 1)
          : sp_rbval_is_string(family) ? (int)sp_sock_named_const(sp_rbval_string_bytes(family), 1)
          : sp_sock_int_arg(sp_poly_arg_int_chk_slow(family));
  sp_net_hostent he = {0};
  if (sp_net_host_by_addr(buf, (int)n, fam, &he) != 0) sp_raise_cls("SocketError", "host not found");
  sp_PolyArray *out = sp_sock_hostent_head(he.names, he.names, he.family);
  SP_GC_ROOT(out);
  for (int i = 0; i < he.naddrs; i++)
    sp_sock_push_bytes(out, (const char *)he.addrs + (size_t)i * (size_t)he.addrlen, (size_t)he.addrlen);
  free(he.names); free(he.addrs);
  return out;
}

/* Addrinfo.new(sockaddr, family = nil, socktype = nil, protocol = nil), as
   CRuby's addrinfo_initialize: `sockaddr` is a packed sockaddr (what
   Socket.sockaddr_in / sockaddr_un and #to_sockaddr give) or the array
   IPSocket#addr gives, ["AF_INET", port, host, address] or ["AF_UNIX",
   path]. A packed one keeps PF_UNSPEC for no family; an array names its
   own. The array's address goes through getaddrinfo(3), numeric, with the
   family and socket type, as CRuby's does: an address of another family or
   a socket type the system has no use for raises SocketError. */
static sp_int sp_addrinfo_arg_int(sp_RbVal v, sp_int dflt) {
  if (v.tag == SP_TAG_NIL) return dflt;
  if (v.tag == SP_TAG_INT) return v.v.i;
  sp_raise_cls("TypeError", "no implicit conversion into Integer");
  return 0;
}
sp_Addrinfo *sp_addrinfo_from(sp_RbVal sa, sp_RbVal family, sp_RbVal stype, sp_RbVal proto) {
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  extern sp_RbVal sp_poly_index_poly_cold(sp_RbVal recv, sp_RbVal idx);
  extern sp_int sp_poly_length_m(sp_RbVal v);
  extern int sp_net_unpack_sockaddr_un(const void *sa, int salen, char *pathbuf, int cap);
  SP_GC_ROOT_RBVAL(sa);
  sp_int pf = family.tag == SP_TAG_NIL ? -1 : sp_sock_addrinfo_hint(family, 1);
  sp_int st = stype.tag == SP_TAG_NIL ? 0 : sp_sock_addrinfo_hint(stype, 0);
  sp_int pr = sp_addrinfo_arg_int(proto, 0);
  sp_Addrinfo *a = NULL;
  if (sp_rbval_is_string(sa)) {
    const struct sp_String_s *str = sa.v.p;
    char buf[INET6_ADDRSTRLEN + 512];
    int port = sp_net_unpack_sockaddr_in(str->data, (int)str->len, buf, (int)sizeof buf);
    if (port >= 0) {
      const char *ip = sp_str_from_bytes(buf, strlen(buf));
      SP_GC_ROOT_STR(ip);
      a = sp_addrinfo_new(ip, port, st, 0);
    } else {
      int n = sp_net_unpack_sockaddr_un(str->data, (int)str->len, buf, (int)sizeof buf);
      if (n == -2) sp_raise_cls("ArgumentError", "too long AF_UNIX path");
      if (n < 0) sp_raise_cls("ArgumentError", "unknown address family in sockaddr");
      a = sp_addrinfo_unix_bytes(buf, (size_t)n, st);
    }
    a->pfamily = pf < 0 ? AF_UNSPEC : pf;
  } else {
    sp_int len = sp_poly_length_m(sa);
    sp_RbVal af = len > 0 ? sp_poly_index_poly_cold(sa, sp_box_int(0)) : sp_box_nil();
    if (!sp_rbval_is_string(af) && af.tag != SP_TAG_SYM && af.tag != SP_TAG_INT)
      sp_raise_cls("TypeError", "expected array of a sockaddr");
    sp_int afam = sp_sock_addrinfo_hint(af, 1);
    if (afam == AF_UNIX) {
      sp_RbVal p = len > 1 ? sp_poly_index_poly_cold(sa, sp_box_int(1)) : sp_box_nil();
      if (!sp_rbval_is_string(p)) sp_raise_cls("TypeError", "no implicit conversion into String");
      const struct sp_String_s *ps = p.v.p;
      /* an array names a stream socket unless told otherwise, as CRuby's */
      a = sp_addrinfo_unix_bytes(ps->data, (size_t)ps->len, stype.tag == SP_TAG_NIL ? SOCK_STREAM : st);
    } else {
      if (len != 4) sp_raise_cls("ArgumentError", sp_sprintf("invalid address representation: %lld elements", (long long)len));
      sp_RbVal pv = sp_poly_index_poly_cold(sa, sp_box_int(1));
      sp_RbVal hv = sp_poly_index_poly_cold(sa, sp_box_int(2));
      sp_RbVal iv = sp_poly_index_poly_cold(sa, sp_box_int(3));
      if (!sp_rbval_is_string(iv)) sp_raise_cls("TypeError", "no implicit conversion into String");
      sp_int port = sp_addrinfo_arg_int(pv, 0);
      const char *ipraw = sp_rbval_string_bytes(iv);
      /* a numeric address (AI_NUMERICHOST: never looked up, a scope such as
         "fe80::1%1" kept), of the protocol family given, else the one the
         array names, with the socket type and protocol, as CRuby resolves it */
      sp_int rf = pf > 0 ? pf : afam;
      sp_net_addr_row row;
      int n = sp_net_getaddrinfo_hints(ipraw, sp_sock_int_arg(port), (int)rf, (int)st, (int)pr, AI_NUMERICHOST, &row, 1);
      if (n <= 0) {
        sp_sock_raise_if_unresolved("getaddrinfo");
        sp_raise_cls("SocketError", sp_sprintf("getaddrinfo: no address for %s", ipraw));
      }
      const char *ip = sp_str_from_bytes(row.ip, strlen(row.ip));
      SP_GC_ROOT_STR(ip);
      a = sp_addrinfo_new(ip, port, st, 0);
      SP_GC_ROOT(a);
      /* the host name beside the address shows in #inspect, as CRuby's */
      if (sp_rbval_is_string(hv) && strcmp(sp_rbval_string_bytes(hv), ipraw) != 0) {
        const char *h = sp_sprintf("%s", sp_rbval_string_bytes(hv));
        sp_gc_wb((void *)a); a->canon = sp_str_retained(h);
      }
    }
    /* PF_UNSPEC, given or not, is the array's own family */
    a->pfamily = pf > 0 ? pf : afam;
  }
  a->protocol = pr;
  return a;
}
/* Addrinfo#marshal_dump: [family, [address, port] or the path, protocol
   family, socket type, protocol, canonical name, the name #inspect shows],
   the numbers by their constants' names, as CRuby's */
static const char *sp_sock_const_name(const char *prefix, sp_int v);
static void sp_mdump_push(sp_PolyArray *r, const char *prefix, sp_int v, const char *what) {
  SP_GC_ROOT(r);
  const char *n = sp_sock_const_name(prefix, v);
  if (!n) sp_raise_cls("SocketError", sp_sprintf("unknown %s: %lld", what, (long long)v));
  sp_PolyArray_push(r, sp_box_str_new(sp_sprintf("%s%s", prefix, n)));
}
static sp_RbVal sp_mdump_bytes(const char *s) {
  SP_GC_ROOT_STR(s);
  char *b = (char *)sp_str_from_bytes(s, (size_t)sp_str_byte_len(s));
  sp_str_mark_binary(b);
  return sp_box_str_new(b);
}
sp_PolyArray *sp_addrinfo_mdump(sp_Addrinfo *a) {
  SP_GC_ROOT(a);
  if (a->afamily != AF_UNIX && a->afamily != AF_INET && a->afamily != AF_INET6)
    sp_raise_cls("SocketError", "getnameinfo: ai_family not supported");
  sp_PolyArray *r = sp_PolyArray_new();
  SP_GC_ROOT(r);
  sp_mdump_push(r, "AF_", a->afamily, "address family");
  if (a->afamily == AF_UNIX) sp_PolyArray_push(r, sp_mdump_bytes(a->ip));
  else {
    sp_PolyArray *hp = sp_PolyArray_new();
    sp_PolyArray_push(r, sp_box_poly_array(hp));
    sp_PolyArray_push(hp, sp_mdump_bytes(a->ip));
    sp_PolyArray_push(hp, sp_mdump_bytes(sp_sprintf("%lld", (long long)a->port)));
  }
  sp_mdump_push(r, "PF_", a->pfamily, "protocol family");
  if (a->socktype) sp_mdump_push(r, "SOCK_", a->socktype, "socktype"); else sp_PolyArray_push(r, sp_box_int(0));
  if (a->protocol && a->afamily != AF_UNIX)
    sp_mdump_push(r, "IPPROTO_", a->protocol, "IP protocol");
  else sp_PolyArray_push(r, sp_box_int(a->protocol));
  sp_PolyArray_push(r, a->canonname ? sp_box_str_new(a->canonname) : sp_box_nil());
  sp_PolyArray_push(r, a->canon ? sp_box_str_new(a->canon) : sp_box_nil());
  return r;
}
/* ...and the Addrinfo Marshal.load makes of one: each number by its name, or a 0 as it is where the dump has one (ZERO) */
static sp_int sp_mload_const(sp_RbVal v, const char *prefix, const char *what, int zero) {
  if (zero && v.tag == SP_TAG_INT && v.v.i == 0) return 0;
  const char *n = sp_poly_arg_str_chk_slow(v);
  if (strlen(n) != sp_str_byte_len(n) || strncmp(n, prefix, strlen(prefix)) != 0 || !sp_sock_const_defined(n))
    sp_raise_cls("TypeError", sp_sprintf("unexpected %s", what));
  return sp_sock_const(n);
}
/* a name field's String, copied with any NUL it has */
static const char *sp_mload_name(sp_RbVal v) {
  const char *s = sp_poly_arg_str_chk_slow(v);
  SP_GC_ROOT_STR(s);
  return sp_str_from_bytes(s, (size_t)sp_str_byte_len(s));
}
/* (an Array of any kind: Marshal.load makes a PolyArray, but its proc may answer one of Strings alone) */
static void sp_mload_array(sp_RbVal v) {
  extern const char *sp_poly_class_name(sp_RbVal v);
  if (v.tag == SP_TAG_OBJ && v.v.p && (v.cls_id == SP_BUILTIN_POLY_ARRAY || (sp_json_kind_fn && sp_json_kind_fn(v) == 1))) return;
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array", v.tag == SP_TAG_NIL ? "nil" : sp_poly_class_name(v)));
}
sp_RbVal sp_addrinfo_mload(sp_RbVal d) {
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  extern SP_NORETURN void sp_raise_resolution_error(int code, const char *msg);
  extern sp_RbVal sp_poly_index_poly_cold(sp_RbVal recv, sp_RbVal idx);
  SP_GC_ROOT_RBVAL(d);
  sp_mload_array(d);
  sp_RbVal e[7];
  for (int i = 0; i < 7; i++) e[i] = sp_poly_index_poly_cold(d, sp_box_int(i));
  /* (d need not go on holding them: a field's own to_str can empty it) */
  SP_GC_ROOT_RBVAL(e[0]); SP_GC_ROOT_RBVAL(e[1]); SP_GC_ROOT_RBVAL(e[2]); SP_GC_ROOT_RBVAL(e[3]);
  SP_GC_ROOT_RBVAL(e[4]); SP_GC_ROOT_RBVAL(e[5]); SP_GC_ROOT_RBVAL(e[6]);
  sp_int af = sp_mload_const(e[0], "AF_", "address family", 0), pf = sp_mload_const(e[2], "PF_", "protocol family", 0);
  sp_int st = sp_mload_const(e[3], "SOCK_", "socktype", 1);
  /* (only an IP protocol has a name: sp_addrinfo_mdump) */
  sp_int pr;
  if (af == AF_INET || af == AF_INET6) pr = sp_mload_const(e[4], "IPPROTO_", "protocol", 1);
  else if (e[4].tag == SP_TAG_INT) pr = e[4].v.i;
  else {
    sp_poly_arg_str_chk_slow(e[4]);
    sp_raise_cls("TypeError", "unexpected protocol");
  }
  sp_Addrinfo *a;
  if (af == AF_UNIX) {
    const char *path = sp_mload_name(e[1]);
    SP_GC_ROOT_STR(path);
    a = sp_addrinfo_unix_bytes(path, (size_t)sp_str_byte_len(path), st);
  }
  else {
    sp_mload_array(e[1]);
    sp_RbVal h = sp_poly_index_poly_cold(e[1], sp_box_int(0)), p = sp_poly_index_poly_cold(e[1], sp_box_int(1));
    SP_GC_ROOT_RBVAL(h); SP_GC_ROOT_RBVAL(p);
    const char *host = sp_poly_arg_str_chk_slow(h);
    SP_GC_ROOT_STR(host);
    if (strlen(host) != sp_str_byte_len(host)) sp_raise_cls("ArgumentError", "string contains null byte");
    if (p.tag != SP_TAG_INT && p.tag != SP_TAG_NIL && !sp_rbval_is_string(p)) {
      /* (the program's to_str may change the host's String) */
      host = sp_str_from_bytes(host, (size_t)sp_str_byte_len(host));
      p = sp_box_str_new(sp_poly_arg_str_chk_slow(p));
    }
    sp_net_addr_row row;
    /* (a number: the dump has no service's name, and CRuby's load looks none up) */
    if (sp_rbval_is_string(p)) {
      const char *digits = sp_rbval_string_bytes(p);
      if (strlen(digits) == sp_str_byte_len(digits) && digits[strspn(digits, "0123456789")])
        sp_raise_resolution_error(EAI_NONAME, sp_sprintf("getaddrinfo: %s", gai_strerror(EAI_NONAME)));
    }
    int port = (int)sp_sock_port_arg_st(p, 0);
    if (sp_net_getaddrinfo_hints(host, port, (int)pf, (int)st, (int)pr, AI_NUMERICHOST, &row, 1) <= 0) {
      sp_sock_raise_if_unresolved("getaddrinfo");
      sp_raise_cls("SocketError", "getaddrinfo: no address");
    }
    const char *ip = sp_str_from_bytes(row.ip, strlen(row.ip));
    SP_GC_ROOT_STR(ip);
    a = sp_addrinfo_new(ip, port, st, 0);
  }
  SP_GC_ROOT(a);
  a->pfamily = pf; a->protocol = pr;
  /* (nil, or a String: another value is the conversion's TypeError) */
  if (e[5].tag != SP_TAG_NIL) {
    const char *s = sp_mload_name(e[5]);
    sp_gc_wb((void *)a); a->canonname = sp_str_retained(s);
  }
  if (e[6].tag != SP_TAG_NIL) {
    const char *s = sp_mload_name(e[6]);
    sp_gc_wb((void *)a); a->canon = sp_str_retained(s);
  }
  return sp_box_addrinfo(a);
}
sp_RbVal sp_addrinfo_mdump_boxed(sp_RbVal v) { return sp_box_poly_array(sp_addrinfo_mdump((sp_Addrinfo *)v.v.p)); }
/* The host name a numeric address reverse-resolves to, into buf: 0, or -1 when it has none */
static int sp_sock_ip_name(const char *ip, int family, char *buf, int cap) {
#ifdef NI_NAMEREQD
  struct sockaddr_storage ss;
  int gai = 0;
  int n = sp_net_first_sockaddr(ip, NULL, family, SOCK_STREAM, &ss, (int)sizeof ss, &gai);
  return n > 0 && sp_net_nameinfo(&ss, n, buf, cap, NULL, 0, NI_NAMEREQD) == 0 ? 0 : -1;
#else
  return -1;   /* (WASI and bare newlib have no resolver) */
#endif
}
/* A protocol or flags argument of Socket.getaddrinfo: an Integer, or nil for 0 */
sp_int sp_sock_hint_int(sp_RbVal v) { return sp_addrinfo_arg_int(v, 0); }
/* Its family or socktype argument: nil for 0, an Integer, or a name */
sp_int sp_sock_hint_arg(sp_RbVal v, sp_int is_family) {
  return v.tag == SP_TAG_NIL ? 0 : sp_sock_addrinfo_hint(v, is_family);
}
/* Socket.getaddrinfo(host, port [, family [, socktype [, protocol [, flags]]]]):
   a family, socktype or protocol of 0 (nil) leaves it unrestricted, as in
   CRuby. The host element is the name the address reverse-resolves to where
   rl (reverse_lookup) asks for it, 1, or is -1 with
   BasicSocket.do_not_reverse_lookup false, and else the address. */
static sp_PolyArray *sp_sock_gai_list(const char *host, const char *service, sp_int family, sp_int socktype,
                                      sp_int protocol, sp_int flags, int rl) {SP_GC_ROOT_STR(host);SP_GC_ROOT_STR(service);
  sp_net_addr_row rows[64];
  if (rl < 0) rl = !sp_sock_dnrl_default;
  int n = sp_net_getaddrinfo_service(host, service, (int)family, (int)socktype, sp_sock_int_arg(protocol),
                                     sp_sock_int_arg(flags), rows, 64);
  if (n < 0) sp_sock_raise_if_unresolved("getaddrinfo");
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  for (int i = 0; i < n; i++) {
    const char *ips = sp_str_from_bytes(rows[i].ip, strlen(rows[i].ip));
    SP_GC_ROOT_STR(ips);   /* held across the row's allocation */
    sp_PolyArray *row = sp_PolyArray_new();
    SP_GC_ROOT(row);
    sp_PolyArray_push(row, sp_box_str_new(rows[i].family == AF_INET6 ? SPL("AF_INET6") : SPL("AF_INET")));
    sp_PolyArray_push(row, sp_box_int((sp_int)rows[i].port));
    /* The numeric host and IP share one String in this row. */
    sp_RbVal address = sp_box_str_new(ips);
    SP_GC_ROOT_RBVAL(address);
    char name[NI_MAXHOST];
    if (rl > 0 && sp_sock_ip_name(rows[i].ip, rows[i].family, name, (int)sizeof name) == 0)
      sp_PolyArray_push(row, sp_box_str_new(sp_str_from_bytes(name, strlen(name))));
    else sp_PolyArray_push(row, address);
    sp_PolyArray_push(row, address);
    sp_PolyArray_push(row, sp_box_int((sp_int)rows[i].family));
    sp_PolyArray_push(row, sp_box_int((sp_int)rows[i].socktype));
    sp_PolyArray_push(row, sp_box_int((sp_int)rows[i].protocol));
    sp_PolyArray_push(out, sp_box_poly_array(row));
  }
  return out;
}

sp_PolyArray *sp_sock_getaddrinfo(const char *host, sp_int port, sp_int family, sp_int socktype, sp_int protocol,
                                  sp_int flags, int rl) {SP_GC_ROOT_STR(host);
  return sp_sock_gai_list(host, sp_sprintf("%d", (int)port), family, socktype, protocol, flags, rl);
}
/* The same of the arguments as given: the hints convert ahead of the host
   and the port, as in CRuby */
sp_PolyArray *sp_sock_getaddrinfo_args(sp_RbVal node, sp_RbVal service, sp_RbVal family, sp_RbVal stype,
                                       sp_RbVal proto, sp_RbVal flags, int rl) {
  SP_GC_ROOT_RBVAL(node); SP_GC_ROOT_RBVAL(service); SP_GC_ROOT_RBVAL(family); SP_GC_ROOT_RBVAL(stype);
  SP_GC_ROOT_RBVAL(proto); SP_GC_ROOT_RBVAL(flags);
  sp_int fam = sp_sock_hint_arg(family, 1), st = sp_sock_hint_arg(stype, 0);
  sp_int pr = sp_sock_hint_int(proto), fl = sp_sock_hint_int(flags);
  const char *host = sp_sock_host_arg(node);
  SP_GC_ROOT_STR(host);
  return sp_sock_gai_list(host, sp_sock_service_arg(service), fam, st, pr, fl, rl);
}

/* IPSocket.getaddress(host): the first address the name resolves to, as
   CRuby answers it; Socket::ResolutionError when the name does not resolve */
const char *sp_sock_getaddress(const char *host) {SP_GC_ROOT_STR(host);
  extern int sp_net_getaddress(const char *host, char *ipbuf, int ipcap, const char **err);
  char ip[64];
  const char *err = NULL;
  if (sp_net_getaddress(host, ip, (int)sizeof ip, &err) != 0) {
    sp_sock_raise_if_unresolved("getaddrinfo");
    sp_raise_cls("SocketError", sp_sprintf("getaddrinfo: %s", err ? err : ""));
  }
  return sp_str_from_bytes(ip, strlen(ip));
}

/* Socket.sockaddr_in(port, host) / Socket.pack_sockaddr_in: the packed
   sockaddr, as a byte string. It carries NUL bytes (a zero port octet, the
   sin_zero padding, an address with a zero octet), so it is built with
   sp_str_from_bytes rather than a C-string constructor -- the string this
   returns is the one connect_nonblock(sockaddr) and bind take. */
const char *sp_sock_pack_sockaddr_in(sp_int port, const char *host) {SP_GC_ROOT_STR(host);
  extern int sp_net_pack_sockaddr_in(const char *host, int port, void *out, int cap);
  char buf[128];
  int n = sp_net_pack_sockaddr_in(host, (int)port, buf, (int)sizeof buf);
  if (n < 0) {
    sp_sock_raise_if_unresolved("getaddrinfo");
    sp_raise_cls("SocketError",
                 sp_sprintf("getaddrinfo: Name or service not known - %s", host ? host : ""));
  }
  /* BINARY, as CRuby answers it */
  char *r = (char *)sp_str_from_bytes(buf, (size_t)n);
  sp_str_mark_binary(r);
  return r;
}

const char *sp_sock_pack_sockaddr_un(const char *path) {SP_GC_ROOT_STR(path);
  extern int sp_net_pack_sockaddr_un(const char *path, int n, void *out, int cap);
  struct sockaddr_un su;
  char buf[sizeof su];
  int plen = path ? (int)sp_str_byte_len(path) : 0;
  int n = sp_net_pack_sockaddr_un(path, plen, buf, (int)sizeof buf);
  if (n < 0)
    sp_raise_cls("ArgumentError",
                 sp_sprintf("too long unix socket path (%d bytes given but %d bytes max)",
                            plen, (int)sizeof su.sun_path));
  char *r = (char *)sp_str_from_bytes(buf, (size_t)n);
  sp_str_mark_binary(r);
  return r;
}

/* Addrinfo#to_sockaddr / #to_s -- the same packed form for an endpoint that is
   already resolved, which is the whole reason the 1-arg connect exists: the
   caller does not pay for the name lookup twice. AF_UNIX goes through the path
   form; everything else is already numeric, so the getaddrinfo below is a
   parse rather than a resolution. */
const char *sp_addrinfo_to_sockaddr(sp_Addrinfo *a) {SP_GC_ROOT(a);
  if (!a) sp_raise_cls("SocketError", "no address");
  if (a->afamily == AF_UNSPEC) {   /* an empty sockaddr packs as "" */
    char *r = (char *)sp_str_from_bytes("", 0);
    sp_str_mark_binary(r);
    return r;
  }
  if (a->raw) return a->raw;
  if (a->afname && strcmp(a->afname, "AF_UNIX") == 0)
    return sp_sock_pack_sockaddr_un(a->ip);
  return sp_sock_pack_sockaddr_in(a->port, a->ip);
}
sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
/* #ip_address and #ip_port: an address of no IP family raises, as CRuby's */
static void sp_addrinfo_need_ip(sp_Addrinfo *a) {
  if (!a || !a->afname || (strcmp(a->afname, "AF_INET") != 0 && strcmp(a->afname, "AF_INET6") != 0))
    sp_raise_cls("SocketError", "need IPv4 or IPv6 address");
}
const char *sp_addrinfo_ip_address(sp_Addrinfo *a) { sp_addrinfo_need_ip(a); return a->ip; }
sp_int sp_addrinfo_ip_port(sp_Addrinfo *a) { sp_addrinfo_need_ip(a); return a->port; }
/* #unix_path: an address of another family raises, as CRuby's */
const char *sp_addrinfo_unix_path(sp_Addrinfo *a) {
  if (!a || !a->afname || strcmp(a->afname, "AF_UNIX") != 0) sp_raise_cls("SocketError", "need AF_UNIX address");
  return a->ip;
}
/* An interface's address of a family with no IP or path (sp_net_ifaddr):
   its sockaddr's bytes, shown as `text` */
static sp_Addrinfo *sp_addrinfo_raw(int family, const char *text, const void *raw, int rawlen) {
  sp_Addrinfo *a = sp_addrinfo_new(text, 0, 0, 0);
  SP_GC_ROOT(a);
  const char *fn = sp_sprintf("%s", family == AF_UNIX ? "AF_UNIX" :
#ifdef AF_PACKET
                                     family == AF_PACKET ? "AF_PACKET" :
#endif
#ifdef AF_LINK
                                     family == AF_LINK ? "AF_LINK" :
#endif
                                     "AF_UNSPEC");
  sp_gc_wb((void *)a); a->afname = sp_str_retained(fn);
  a->afamily = a->pfamily = family;
  char *r = (char *)sp_str_from_bytes((const char *)raw, (size_t)rawlen);
  sp_str_mark_binary(r);
  sp_gc_wb((void *)a); a->raw = sp_str_retained(r);
  return a;
}
/* Socket.getifaddrs's rows, one per entry getifaddrs(3) reports:
   [name, ifindex, flags, addr, netmask, broadaddr, dstaddr, flag text], each
   address an Addrinfo or nil, the flag text as #inspect shows the flags. builtins/socket_ifaddr.rb makes the Socket::Ifaddr of each. */
sp_PolyArray *sp_sock_ifaddr_rows(void) {
  sp_net_ifaddr *rows = NULL;
  int n = sp_net_ifaddrs(&rows);
  if (n < 0) sp_sock_raise_errno("getifaddrs");
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  for (int i = 0; i < n; i++) {
    sp_net_ifaddr *e = &rows[i];
    sp_PolyArray *row = sp_PolyArray_new();
    SP_GC_ROOT(row);
    sp_PolyArray_push(out, sp_box_poly_array(row));
    sp_PolyArray_push(row, sp_box_str_new(sp_str_from_bytes(e->name, strlen(e->name))));
    sp_PolyArray_push(row, sp_box_int((sp_int)e->ifindex));
    sp_PolyArray_push(row, sp_box_int((sp_int)e->flags));
    for (int k = 0; k < 4; k++) {
      sp_net_ifaddr_addr *x = &e->a[k];
      if (!x->family) { sp_PolyArray_push(row, sp_box_nil()); continue; }
      const char *t = sp_str_from_bytes(x->text, strlen(x->text));
      SP_GC_ROOT_STR(t);
      sp_Addrinfo *ai = x->rawlen ? sp_addrinfo_raw(x->family, t, x->raw, x->rawlen) : sp_addrinfo_new(t, 0, 0, 0);
      sp_PolyArray_push(row, sp_box_addrinfo(ai));
    }
    sp_PolyArray_push(row, sp_box_str_new(sp_str_from_bytes(e->flag_text, strlen(e->flag_text))));
  }
  free(rows);
  return out;
}

/* Socket.unpack_sockaddr_in -> [port, host]. The inverse, and what makes a
   packed address inspectable from Ruby without byte hacks. */
sp_PolyArray *sp_sock_unpack_sockaddr_in(const char *sa) {SP_GC_ROOT_STR(sa);
  extern int sp_net_unpack_sockaddr_in(const void *sa, int salen, char *ipbuf, int cap);
  char ip[128];
  int len = sa ? (int)sp_str_byte_len(sa) : 0;
  int port = sp_net_unpack_sockaddr_in(sa, len, ip, (int)sizeof ip);
  if (port < 0) sp_raise_cls("ArgumentError", "not an AF_INET/AF_INET6 sockaddr");
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  sp_PolyArray_push(out, sp_box_int((sp_int)port));
  sp_PolyArray_push(out, sp_box_str_new(sp_str_from_bytes(ip, strlen(ip))));
  return out;
}

/* Socket.unpack_sockaddr_un -> the path, the inverse of sockaddr_un. */
const char *sp_sock_unpack_sockaddr_un(const char *sa) {SP_GC_ROOT_STR(sa);
  extern int sp_net_unpack_sockaddr_un(const void *sa, int salen, char *pathbuf, int cap);
  char path[256];
  int len = sa ? (int)sp_str_byte_len(sa) : 0;
  int n = sp_net_unpack_sockaddr_un(sa, len, path, (int)sizeof path);
  if (n == -2)
    sp_raise_cls("TypeError", sp_sprintf("too long sockaddr_un - %d longer than %d",
                                         len, (int)sizeof(struct sockaddr_un)));
  if (n < 0) sp_raise_cls("ArgumentError", "not an AF_UNIX sockaddr");
  return sp_str_from_bytes(path, (size_t)n);
}

/* UNIXSocket#path: the path this end is bound to, as CRuby's getsockname
   reads it (a UNIXServer's is the path it was made with, a client's is
   empty). Another socket has no path. */
const char *sp_sock_unix_path_of(sp_File *f) {SP_GC_ROOT(f);
  extern int sp_net_unix_path(int fd, int peer, char *buf, int cap);
  const char *k = sp_io_kind_name(f);
  if (strcmp(k, "UNIXSocket") != 0 && strcmp(k, "UNIXServer") != 0) return sp_str_empty;
  SP_IO_OPEN(f);
  if (f->path) return f->path;   /* a server's, as it was given */
  char buf[256];
  buf[0] = '\0';
  int fd = sp_io_fd_use(f);
  sp_net_unix_path(fd, 0, buf, (int)sizeof buf);
  sp_io_fd_unuse(f);
  return buf[0] ? sp_str_dup_external(buf) : sp_str_empty;
}

/* #local_address / #remote_address -> Addrinfo for this end / the peer. */
/* `peer` 0 is #local_address, 1 #remote_address, 2 #connect_address: the
   local one with a wildcard address made the loopback of its family, as a
   peer would connect to it, and SocketError for an unbound socket. */
sp_Addrinfo *sp_sock_address(sp_File *f, sp_int peer) {SP_GC_ROOT(f);
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  extern int sp_net_sock_ip(int fd, int peer, char *ipbuf, int cap);
  extern int sp_net_unix_path(int fd, int peer, char *buf, int cap);
  if (!f || !f->is_sock)
    sp_raise_cls("NoMethodError",
                 sp_sprintf("undefined method '%s' for an instance of %s",
                            peer == 2 ? "connect_address" : peer ? "remote_address" : "local_address",
                            sp_io_kind_name(f)));
  extern int sp_net_sock_name(int fd, int peer, void *out, int cap);
  extern int sp_net_getsockopt_int(int fd, int level, int optname);
  const char *k = sp_io_kind_name(f);
  int conn = peer == 2;
  if (conn) peer = 0;
  if (peer) {   /* (no peer: ENOTCONN) */
    struct sockaddr_storage to;
    int n = sp_net_sock_name(sp_io_fd_use(f), 1, &to, (int)sizeof to), e = errno;
    sp_io_fd_unuse(f);
    if (n < 0) { errno = e; sp_sock_raise_errno("getpeername(2)"); }
  }
  /* The address goes to sp_addrinfo_new as a String: it roots its argument
     across its allocation, and a root on this stack buffer had the
     collector read the byte before the array for a tag. */
  char buf[256];
  buf[0] = '\0';
  int fd = sp_io_fd_use(f);
  /* the family and the type are the socket's own, which a Socket.new
     handle's class does not say: a bound Socket.new(:UNIX, ...) is a UNIX
     endpoint, a Socket.new(:INET, :DGRAM) a datagram one */
  struct sockaddr_storage own;
  memset(&own, 0, sizeof own);
  int fam = sp_net_sock_name(fd, 0, &own, (int)sizeof own) > 0 ? ((struct sockaddr *)&own)->sa_family : AF_UNSPEC;
  int is_unix = fam == AF_UNSPEC ? (strcmp(k, "UNIXSocket") == 0 || strcmp(k, "UNIXServer") == 0) : fam == AF_UNIX;
  int so_type = sp_net_getsockopt_int(fd, SOL_SOCKET, SO_TYPE);
  if (is_unix) {
    sp_net_unix_path(fd, (int)peer, buf, (int)sizeof buf);
    sp_io_fd_unuse(f);
    if (conn && !buf[0]) sp_raise_cls("SocketError", "unbound Unix socket");
    return sp_addrinfo_new(sp_str_dup_external(buf), 0, so_type > 0 ? so_type : SOCK_STREAM, 1);
  }
  int port = sp_net_sock_ip(fd, (int)peer, buf, (int)sizeof buf);
  sp_io_fd_unuse(f);
  if (port < 0) { buf[0] = '\0'; port = 0; }
  if (conn) {
    if (port == 0) sp_raise_cls("SocketError", fam == AF_INET6 ? "unbound IPv6 socket" : "unbound IPv4 socket");
    if (strcmp(buf, "0.0.0.0") == 0) strcpy(buf, "127.0.0.1");
    else if (strcmp(buf, "::") == 0) strcpy(buf, "::1");
  }
  int stype = so_type > 0 ? so_type : (strcmp(k, "UDPSocket") == 0) ? SOCK_DGRAM : SOCK_STREAM;
  return sp_addrinfo_new(sp_str_dup_external(buf), (sp_int)port, stype, 0);
}

/* #getsockname / #getpeername -> the packed sockaddr of this end / the peer,
   as a binary String (what Socket.unpack_sockaddr_in and Addrinfo take). */
const char *sp_sock_getname(sp_File *f, sp_int peer) {SP_GC_ROOT(f);
  extern int sp_net_sock_name(int fd, int peer, void *out, int cap);
  const char *m = peer ? "getpeername" : "getsockname";
  if (!f || !f->is_sock)
    sp_raise_cls("NoMethodError",
                 sp_sprintf("undefined method '%s' for an instance of %s", m, sp_io_kind_name(f)));
  char buf[256];
  int n = sp_net_sock_name(sp_io_fd_use(f), (int)peer, buf, (int)sizeof buf);
  sp_io_fd_unuse(f);
  if (n < 0) {
    int e = errno;
    sp_raise_cls(sp_errno_class_name(e), sp_sprintf("%s - %s(2)", strerror(e), m));
  }
  char *s = (char *)sp_str_from_bytes(buf, (size_t)n);
  sp_str_mark_binary(s);
  return s;
}

/* Only a socket answers the socket-specific methods; say which class the
   receiver actually is when it does not. */
static void sp_sock_require(sp_File *f, const char *m) {SP_GC_ROOT(f);SP_GC_ROOT_STR(m);
  if (!f || !f->is_sock)
    sp_raise_cls("NoMethodError",
                 sp_sprintf("undefined method '%s' for an instance of %s", m, sp_io_kind_name(f)));
  SP_IO_OPEN(f);
}
/* The address a datagram socket's bind, connect or send names, resolved
   within the socket's family into `to`: its length, or -1. The lookup
   parks, so it runs with no use held -- a use spans no park, and a
   Thread#kill delivered there would leave one held -- and the caller takes
   its use for the call alone; a close meanwhile lets the descriptor go,
   and that use raises, where the call would have reached whatever socket
   was given the number next. A port no socket has goes to getaddrinfo as
   the others do, which refuses it, as CRuby's does. */
static int sp_sock_udp_addr(sp_File *f, const char *host, sp_int port,
                            struct sockaddr_storage *to) {SP_GC_ROOT(f);SP_GC_ROOT_STR(host);
  extern int sp_net_udp_addr(int family, const char *host, int port, void *to, int cap);
  extern int sp_net_fd_family(int fd);
  int family = sp_net_fd_family(fileno(sp_io_use(f)));
  sp_io_unuse(f);
  return sp_net_udp_addr(family, host, (int)port, to, (int)sizeof *to);
}
sp_int sp_sock_bind(sp_File *f, const char *host, sp_int port) {SP_GC_ROOT(f);SP_GC_ROOT_STR(host);
  sp_sock_require(f, "bind");
  struct sockaddr_storage at;
  int len = sp_sock_udp_addr(f, host, port, &at);
  int rc = -1;
  if (len >= 0) {
    rc = bind(sp_io_fd_use(f), (const struct sockaddr *)&at, (socklen_t)len);
    sp_io_fd_unuse(f);
  }
  if (rc != 0) {
    sp_sock_raise_if_unresolved("getaddrinfo");
    sp_sock_raise_errno_host_port("bind(2)", host, port);
  }
  return 0;
}
sp_int sp_sock_connect(sp_File *f, const char *host, sp_int port) {SP_GC_ROOT(f);SP_GC_ROOT_STR(host);
  sp_sock_require(f, "connect");
  struct sockaddr_storage at;
  int len = sp_sock_udp_addr(f, host, port, &at);
  int rc = -1;
  if (len >= 0) {
    /* a datagram socket's connect only sets the peer: it never waits, so
       it is no SP_SIG_BLOCKING call, whose default signal would raise with
       the use held and leave it taken for good */
    rc = connect(sp_io_fd_use(f), (const struct sockaddr *)&at, (socklen_t)len);
    sp_io_fd_unuse(f);
  }
  if (rc != 0) {
    sp_sock_raise_if_unresolved("getaddrinfo");
    sp_sock_raise_errno_host_port("connect(2)", host, port);
  }
  return 0;
}
/* Socket#bind / #connect(sockaddr): the address already packed (the binary
   String Socket.sockaddr_in or Addrinfo#to_sockaddr answers), copied out
   aligned, as sp_sock_connect_nb_sa copies it. Only a Socket takes it: a
   UDPSocket's pair takes a host and a port, and the other socket classes
   have neither. */
static void sp_sock_sa_prepare(sp_File *f, const char *m, const char *sa, sp_int salen,
                               struct sockaddr_storage *out) {SP_GC_ROOT(f);SP_GC_ROOT_STR(m);SP_GC_ROOT_STR(sa);
  const char *k = sp_io_kind_name(f);
  if (strcmp(k, "UDPSocket") == 0)
    sp_raise_cls("ArgumentError", "wrong number of arguments (given 1, expected 2)");
  if (strcmp(k, "Socket") != 0)
    sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for an instance of %s", m, k));
  SP_IO_OPEN(f);
  if (!sa || salen <= 0 || salen > (sp_int)sizeof(struct sockaddr_storage)) {
    errno = EINVAL;
    sp_sock_raise_errno_sa(strcmp(m, "bind") == 0 ? "bind(2)" : "connect(2)", sa, salen);
  }
  memcpy(out, sa, (size_t)salen);
}
sp_int sp_sock_bind_sa(sp_File *f, const char *sa, sp_int salen) {SP_GC_ROOT(f);SP_GC_ROOT_STR(sa);
  struct sockaddr_storage aligned_sa;
  sp_sock_sa_prepare(f, "bind", sa, salen, &aligned_sa);
  int rc = bind(sp_io_fd_use(f), (const struct sockaddr *)&aligned_sa, (socklen_t)salen);
  sp_io_fd_unuse(f);
  if (rc != 0) sp_sock_raise_errno_sa("bind(2)", sa, salen);
  return 0;
}
sp_int sp_sock_connect_sa(sp_File *f, const char *sa, sp_int salen) {SP_GC_ROOT(f);SP_GC_ROOT_STR(sa);
  struct sockaddr_storage aligned_sa;
  sp_sock_sa_prepare(f, "connect", sa, salen, &aligned_sa);
#ifdef SP_THREADS
  /* A connect that does not finish at once is waited for parked, and a use
     spans no park: the use is taken for the connect(2) and again for its
     answer, and the wait between them is the close's to cancel, as a read's
     is (sp_io_wait_deadline). */
  extern int sp_net_set_nonblock(int fd);
  int fd = sp_io_fd_use(f);
  sp_net_set_nonblock(fd);
  /* non-blocking, so it does not wait and is no SP_SIG_BLOCKING call: a
     default signal raised there would leave the use taken */
  int rc = connect(fd, (const struct sockaddr *)&aligned_sa, (socklen_t)salen);
  sp_io_fd_unuse(f);
  if (rc != 0 && (errno == EINPROGRESS || errno == EINTR)) {
    sp_io_wait_deadline(f, POLLOUT, -1.0);
    int err = 0;
    socklen_t elen = sizeof err;
    rc = getsockopt(sp_io_fd_use(f), SOL_SOCKET, SO_ERROR, &err, &elen);
    sp_io_fd_unuse(f);
    if (rc == 0 && err) { errno = err; rc = -1; }
  }
#else
  /* Without threads the connect blocks in the kernel, and nothing else runs
     to close the socket meanwhile, so it takes no use: a SIGINT that raises
     Interrupt in the wait (SP_SIG_BLOCKING) would leave one taken, and the
     close the program then makes would never release the descriptor. */
  extern int sp_net_connect_sa(int fd, const void *sa, int len);
  int fd = sp_io_fd_use(f);
  sp_io_fd_unuse(f);
  int rc = sp_net_connect_sa(fd, &aligned_sa, (int)salen);
#endif
  if (rc != 0) sp_sock_raise_errno_sa("connect(2)", sa, salen);
  return 0;
}
/* A send on a handle with its own buffer, whose descriptor is non-blocking:
   one that finds the buffer full waits for room, as CRuby's does, instead of
   answering EAGAIN. `to` NULL is the connected peer's send(2), else
   sendto(2). The caller holds data rooted across the wait. */
static sp_int sp_sock_send_waiting(sp_File *f, const char *data, sp_int len, int flags,
                                   const struct sockaddr *to, socklen_t tolen) {SP_GC_ROOT(f);
  double deadline = sp_io_deadline(f);
  for (;;) {
    int fd = fileno(sp_io_use(f));
    ssize_t put = to ? sendto(fd, data, (size_t)len, flags | SP_MSG_DONTWAIT, to, tolen)
                     : send(fd, data, (size_t)len, flags | SP_MSG_DONTWAIT);
    int e = errno;
    sp_io_unuse(f);
    if (put >= 0) return (sp_int)put;
    if (e == EINTR) continue;
    if (e != EAGAIN && e != EWOULDBLOCK) { errno = e; sp_sock_raise_errno(to ? "sendto(2)" : "send(2)"); }
    sp_io_write_wait(f, deadline);
  }
}
static sp_int sp_sock_send_dest(sp_File *f, const char *data, sp_int len, sp_int flags, int dest, const char *host, sp_int port) {SP_GC_ROOT(f);SP_GC_ROOT_STR(data);SP_GC_ROOT_STR(host);
  sp_sock_require(f, "send");
  int fl = sp_sock_int_arg(flags);   /* raises before a use is taken */
  if (f->own_buf && !dest) return sp_sock_send_waiting(f, data, len, fl, NULL, 0);
  struct sockaddr_storage to;
  int tolen = 0;
  if (dest) {
    /* resolved before the send takes its use (sp_sock_udp_addr) */
    tolen = sp_sock_udp_addr(f, host, port, &to);
    if (tolen < 0) {
      sp_sock_raise_if_unresolved("getaddrinfo");
      sp_sock_raise_errno_host_port("sendto(2)", host, port);
    }
  }
  /* a use around the send alone, as sp_sock_send_waiting holds one: a close
     in another thread retires the FILE only once it is let go */
  int fd = fileno(sp_io_use(f));
  ssize_t n = tolen ? sendto(fd, data, (size_t)len, fl, (const struct sockaddr *)&to, (socklen_t)tolen)
                    : send(fd, data, (size_t)len, fl);
  int e = errno;
  sp_io_unuse(f);
  errno = e;
  if (n < 0) {
    if (!dest) sp_sock_raise_errno("send(2)");
    sp_sock_raise_errno_host_port("sendto(2)", host, port);
  }
  return (sp_int)n;
}
sp_int sp_sock_send(sp_File *f, const char *data, sp_int len, sp_int flags) {
  return sp_sock_send_dest(f, data, len, flags, 0, NULL, 0);
}
/* send(data, flags, host, port): no host (nil) is the loopback */
sp_int sp_sock_send_to(sp_File *f, const char *data, sp_int len, sp_int flags, const char *host, sp_int port) {
  return sp_sock_send_dest(f, data, len, flags, 1, host, port);
}
/* send(data, flags, dest_sockaddr): the packed address Socket.sockaddr_in
   and Addrinfo#to_sockaddr make, handed to sendto(2) as CRuby hands it, so
   no name is resolved on each datagram. nil is no address: the connected
   peer's send(2), as in CRuby. */
sp_int sp_sock_send_sa(sp_File *f, const char *data, sp_int len, sp_int flags, const char *sa) {SP_GC_ROOT(f);SP_GC_ROOT_STR(data);SP_GC_ROOT_STR(sa);
  if (!sa) return sp_sock_send(f, data, len, flags);
  sp_sock_require(f, "send");
  struct sockaddr_storage to;   /* aligned, as the kernel reads it */
  size_t tolen = sp_str_byte_len(sa);
  if (tolen > sizeof to) { errno = EINVAL; sp_sock_raise_errno("sendto(2)"); }
  memcpy(&to, sa, tolen);
  int fl = sp_sock_int_arg(flags);
  if (f->own_buf) return sp_sock_send_waiting(f, data, len, fl, (const struct sockaddr *)&to, (socklen_t)tolen);
  ssize_t put;
  int e;
  do {
    put = sendto(fileno(sp_io_use(f)), data, (size_t)len, fl, (const struct sockaddr *)&to, (socklen_t)tolen);
    e = errno;
    sp_io_unuse(f);
  } while (put < 0 && e == EINTR);
  errno = e;
  if (put < 0) sp_sock_raise_errno("sendto(2)");
  return (sp_int)put;
}
/* #readpartial(n) / #recv(n) on a handle with own_buf: what rbuf holds, or
   what one read of at most n bytes brings (a fill with that limit: the
   bytes past n stay in the pipe or the socket for another reader, a child
   process that inherits the descriptor among them, as CRuby leaves them),
   read before the String exists (the fill can park);
   for an n larger than rbuf and nothing held, one read(2) straight into a
   String of n held rooted, as stdio's read was. NULL at the end of the
   stream, or for a zero-length recv once bytes are there. */
static const char *sp_io_rbuf_partial(sp_File *f, size_t n, int is_recv) {SP_GC_ROOT(f);
  for (;;) {
    char *r;
    size_t got;
    /* A timed recv waits in the direct read, which knows the socket
       timeout and takes at most n bytes. */
    int timed = is_recv && SP_UNLIKELY(SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE));
    if ((timed || n > SP_IO_RBUF_MIN) && !sp_io_pending(f)) {
      r = sp_str_alloc(n);
      SP_GC_ROOT_STR(r);
      got = sp_io_rbuf_direct(f, r, n, 0, is_recv ? "recvfrom(2)" : NULL);
      if (!got) return NULL;
    }
    else {
      if (!sp_io_pending(f) && !sp_io_rbuf_fill_as(f, is_recv ? "recvfrom(2)" : NULL, n)) return NULL;
      if (is_recv && n == 0) return NULL;
      size_t pend = sp_io_pending(f), want = n < pend ? n : pend;
      r = sp_str_alloc(want);
      got = sp_io_rbuf_take(f, r, want);
      if (!got) continue;   /* another reader took them first */
    }
    r[got] = 0;
    sp_str_set_len(r, got);
    sp_str_mark_binary(r);
    return r;
  }
}

/* Maximum byte length a Spinel String header (SP_STR_SIZE_MASK) can represent. */
#define SP_IO_STR_MAX_LEN ((size_t)SP_STR_SIZE_MASK - sizeof(sp_str_hdr) - 2)

/* #recv reads one datagram (or up to `len` stream bytes) as a String;
   #recvfrom pairs it with the sender's address, CRuby's 4-element form.
   The payload is BINARY in every shape, as CRuby answers it. */
const char *sp_sock_recv(sp_File *f, sp_int len) {
  return sp_sock_recv_flags(f, len, 0);
}
/* #recv(len, flags): flags go to recvfrom(2) (MSG_PEEK and the rest) once
   no byte is held on this side; held bytes are served as #recv(len) does */
const char *sp_sock_recv_flags(sp_File *f, sp_int len, sp_int flags) {SP_GC_ROOT(f);
  extern int sp_net_udp_recv_from_flags(int fd, char *buf, int cap, int flags, char *ipbuf, int ipcap, int *port_out);
  sp_sock_require(f, "recv");
  int ilen = sp_sock_int_arg(len);
  if (ilen < 0) sp_raise_cls("ArgumentError", "negative string size (or size too big)");
  if ((size_t)ilen > SP_IO_STR_MAX_LEN) sp_raise_cls("NoMemoryError", "failed to allocate memory");
  /* a stream with its own buffer: what it holds, or what one fill brings; a
     zero-length read waits for the peer and answers nil, as below */
  if (f->own_buf && (flags == 0 || sp_io_pending(f))) return sp_io_rbuf_partial(f, (size_t)ilen, 1);
  /* bytes a read on the stream already pulled into stdio's buffer are the
     peer's next ones: served first, as readpartial does, or recv stepped
     over them (#7195) */
  (void)sp_io_use(f);
  long pend = (long)sp_io_pending(f);
  sp_io_unuse(f);
  /* a zero-length read of a stream with bytes waiting answers nil, as
     recv(2) of none answers 0 below */
  if (pend > 0 && ilen == 0) return NULL;
  if (pend > 0) {
    size_t want = (size_t)ilen < (size_t)pend ? (size_t)ilen : (size_t)pend;
    char *r = sp_str_alloc(want);
    (void)sp_io_use(f);
    int e;
    size_t got = sp_io_fread_err(f, r, want, &e);
    sp_io_unuse(f);
    if (e) sp_io_raise_read_error(f, e, 0);
    r[got] = 0;
    sp_str_set_len(r, got);
    sp_str_mark_binary(r);
    return r;
  }
  /* park until the peer writes, as readpartial does: a close from another
     thread then wakes this one with CRuby's IOError, where a recv(2) already
     blocked in the kernel answered EBADF, or read a descriptor that was by
     then someone else's (#7555) */
  /* (a zero-length read still waits for the peer, as CRuby's does: a
     datagram it then takes is discarded, and a stream answers nil) */
  sp_sock_recv_wait(f, -1);
  size_t cap = ilen > 0 ? (size_t)ilen : 1;
  char sbuf[1024];
  for (;;) {
    FILE *fp = sp_io_use(f);
    int fd = fileno(fp);
    char *buf = sbuf;
    if (cap > sizeof sbuf) {
      buf = (char *)malloc(cap);
      if (!buf) {
        sp_io_unuse(f);
        sp_raise_cls("NoMemoryError", "failed to allocate memory");
      }
    }
    int n = sp_net_udp_recv_from_flags(fd, buf, ilen, (int)flags, NULL, 0, NULL);
    int e = errno;
    /* a handle with its own buffer has a non-blocking descriptor: free any
       heap buffer before parking on EAGAIN (which can raise) and retry */
    if (n < 0 && f->own_buf && (e == EAGAIN || e == EWOULDBLOCK || e == EINTR)) {
      if (buf != sbuf) free(buf);
      sp_io_unuse(f);
      if (e != EINTR) sp_sock_recv_wait(f, fd);
      continue;
    }
    /* a stream socket at EOF answers nil (Ruby 3.3 and later); an empty
       datagram is still "" */
    int st = 0; socklen_t sl = sizeof st;
    int eof = n == 0 && getsockopt(fd, SOL_SOCKET, SO_TYPE, &st, &sl) == 0 && st == SOCK_STREAM;
    sp_io_unuse(f);
    if (n < 0) {
      if (buf != sbuf) free(buf);
      errno = e;
      sp_sock_raise_errno("recvfrom(2)");
    }
    if (eof) {
      if (buf != sbuf) free(buf);
      return NULL;
    }
    if (n > ilen) n = ilen;   /* MSG_TRUNC reports the real datagram size */
    char *s = (char *)sp_str_from_bytes(buf, (size_t)n);
    if (buf != sbuf) free(buf);
    sp_str_mark_binary(s);
    return s;
  }
}
/* The sender as an Addrinfo of the receiving socket's type stype: the
   empty-sockaddr one for a call that reports none (fam AF_UNSPEC) */
static sp_RbVal sp_sock_sender_addrinfo(int fam, const char *addr, int alen, int port, int stype) {
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  extern sp_Addrinfo *sp_addrinfo_empty(sp_int stype);
  if (fam == AF_UNSPEC) return sp_box_addrinfo(sp_addrinfo_empty(stype));
  if (fam == AF_UNIX) return sp_box_addrinfo(sp_addrinfo_unix_bytes(addr, (size_t)alen, stype));
  return sp_box_addrinfo(sp_addrinfo_new(sp_str_from_bytes(addr, strlen(addr)), port, stype, 0));
}
/* The sender row #recvfrom pairs a payload with, as CRuby builds it from
   what recvfrom(2) reports: an IP sender is the 4-element row, a UNIX one
   ["AF_UNIX", path] (an unbound or unreported sender's path is empty), and
   an IP socket's stream, which reports none, answers nil. `sock_fam` is the
   receiving socket's own family, for when no sender is reported. The host is
   the name the address reverse-resolves to where the socket's
   do_not_reverse_lookup is false, and else the address, as #addr has it. A
   Socket answers an Addrinfo of the receiving socket's type instead (an
   empty-sockaddr one for no sender), as CRuby's Socket#recvfrom does. */
static sp_RbVal sp_sock_from_row(sp_File *f, int fam, const char *addr, int alen, int port,
                                 int sock_fam, int stream) {
  if (strcmp(sp_io_kind_name(f), "Socket") == 0)
    return sp_sock_sender_addrinfo(fam, addr, alen, port, stream ? SOCK_STREAM : SOCK_DGRAM);
  if (fam == AF_UNSPEC && sock_fam != AF_UNIX) return sp_box_nil();
  sp_PolyArray *from = sp_PolyArray_new();
  SP_GC_ROOT(from);
  if (fam == AF_UNSPEC || fam == AF_UNIX) {
    sp_PolyArray_push(from, sp_box_obj(sp_String_from_cstr("AF_UNIX"), SP_BUILTIN_STRBUF));
    sp_PolyArray_push(from, sp_box_obj(sp_String_from_cbinstr(fam == AF_UNIX ? addr : "",
                                                              fam == AF_UNIX ? alen : 0),
                                       SP_BUILTIN_STRBUF));
    return sp_box_poly_array(from);
  }
  sp_PolyArray_push(from, sp_box_obj(sp_String_from_cstr(fam == AF_INET6 ? "AF_INET6" : "AF_INET"),
                                     SP_BUILTIN_STRBUF));
  sp_PolyArray_push(from, sp_box_int(port));
  sp_RbVal address = sp_box_obj(sp_String_from_cstr(addr), SP_BUILTIN_STRBUF);
  SP_GC_ROOT_RBVAL(address);
  char name[NI_MAXHOST];
  if (f->rev_lookup && sp_sock_ip_name(addr, fam, name, (int)sizeof name) == 0)
    sp_PolyArray_push(from, sp_box_obj(sp_String_from_cstr(name), SP_BUILTIN_STRBUF));
  else sp_PolyArray_push(from, address);
  sp_PolyArray_push(from, address);
  return sp_box_poly_array(from);
}
/* The payload and its sender row as #recvfrom answers them */
static sp_PolyArray *sp_sock_recvfrom_pair(sp_RbVal payload, sp_RbVal from) {
  SP_GC_ROOT_RBVAL(payload);
  SP_GC_ROOT_RBVAL(from);
  sp_PolyArray *result = sp_PolyArray_new();
  SP_GC_ROOT(result);
  sp_PolyArray_push(result, payload);
  sp_PolyArray_push(result, from);
  return result;
}
/* The receiving socket's family, and whether it is a stream */
static int sp_sock_fd_stream(int fd, int *fam_out) {
  extern int sp_net_fd_family(int fd);
  int st = 0;
  socklen_t sl = sizeof st;
  *fam_out = sp_net_fd_family(fd);
  return getsockopt(fd, SOL_SOCKET, SO_TYPE, &st, &sl) == 0 && st == SOCK_STREAM;
}
/* Returns the binary payload and its sender's address row, or NULL (nil)
   for a stream at its end, as #recv answers nil there. */
sp_PolyArray *sp_sock_recvfrom(sp_File *f, sp_int len) {
  return sp_sock_recvfrom_flags(f, len, 0);
}
/* #recvfrom(len, flags): flags go to recvfrom(2) (MSG_PEEK and the rest) */
sp_PolyArray *sp_sock_recvfrom_flags(sp_File *f, sp_int len, sp_int flags) {SP_GC_ROOT(f);
  extern int sp_net_recv_from_addr(int fd, char *buf, int cap, int flags, char *addrbuf, int addrcap,
                                   int *port_out, int *fam_out);
  sp_sock_require(f, "recvfrom");
  char addr[128];
  int port = 0, fam = AF_UNSPEC, sock_fam = AF_UNSPEC;
  (void)sp_sock_int_arg(len);
  if (len < 0) sp_raise_cls("ArgumentError", "negative string size (or size too big)");
  if ((size_t)len > SP_IO_STR_MAX_LEN) sp_raise_cls("NoMemoryError", "failed to allocate memory");
  /* bytes a read on a stream already took into this side's buffer are the
     peer's next ones: served as #recv serves them, from no reported sender,
     where a recvfrom(2) below waited past them */
  (void)sp_io_use(f);
  int pend = sp_io_pending(f) > 0;
  sp_io_unuse(f);
  if (pend) {
    int stream = sp_sock_fd_stream(sp_io_fd_use(f), &sock_fam);
    sp_io_unuse(f);
    if (stream) {
      const char *s = sp_sock_recv_flags(f, len, flags);
      if (!s) return NULL;
      SP_GC_ROOT_STR(s);
      sp_RbVal payload = sp_box_obj(sp_String_from_cbinstr(s, (int)sp_str_byte_len(s)), SP_BUILTIN_STRBUF);
      SP_GC_ROOT_RBVAL(payload);
      return sp_sock_recvfrom_pair(payload, sp_sock_from_row(f, AF_UNSPEC, "", 0, 0, sock_fam, 1));
    }
  }
  /* (a zero-length read waits and takes a datagram too, as sp_sock_recv) */
  sp_sock_recv_wait(f, -1);
  /* the collector's memory: the park below can raise, or a Thread#raise
     can land in it, and neither comes back to free a malloc'd buffer */
  char *buf = sp_str_alloc(len > 0 ? (size_t)len : 1);
  SP_GC_ROOT_STR(buf);
  FILE *fp = sp_io_try_use(f);
  if (!fp) sp_raise_cls("IOError", "stream closed in another thread");
  int fd = fileno(fp);
  int n = sp_net_recv_from_addr(fd, buf, (int)len, (int)flags, addr, (int)sizeof addr, &port, &fam);
  { int e = errno; sp_io_unuse(f); errno = e; }
  /* a handle with its own buffer has a non-blocking descriptor: park on
     EAGAIN and take the read again (the wait above returned at once). The
     park raises IOError for a close from another thread, before fd could be
     anyone else's. */
  while (n < 0 && f->own_buf && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
    if (errno != EINTR) sp_sock_recv_wait(f, fd);
    fp = sp_io_try_use(f);
    if (!fp) sp_raise_cls("IOError", "stream closed in another thread");
    fd = fileno(fp);
    n = sp_net_recv_from_addr(fd, buf, (int)len, (int)flags, addr, (int)sizeof addr, &port, &fam);
    { int e = errno; sp_io_unuse(f); errno = e; }
  }
  if (n < 0) sp_sock_raise_errno("recvfrom(2)");
  /* a stream socket at its end, or asked for no bytes, answers nil (Ruby
     3.3 and later); an empty datagram is still "" */
  int stream = 0;
  if (n == 0 || fam == AF_UNSPEC || strcmp(sp_io_kind_name(f), "Socket") == 0) {
    stream = sp_sock_fd_stream(sp_io_fd_use(f), &sock_fam);
    sp_io_unuse(f);
    if (n == 0 && stream) return NULL;
  }
  if (n > (int)len) n = (int)len;   /* MSG_TRUNC reports the real datagram size */
  sp_RbVal payload = sp_box_obj(sp_String_from_cbinstr(buf, n), SP_BUILTIN_STRBUF);
  SP_GC_ROOT_RBVAL(payload);
  return sp_sock_recvfrom_pair(payload, sp_sock_from_row(f, fam, addr, port, port, sock_fam, stream));
}
sp_int sp_sock_shutdown(sp_File *f, sp_int how) {SP_GC_ROOT(f);
  extern int sp_net_shutdown(int fd, int how);
  int direction = sp_sock_int_arg(how);
  if (direction != SHUT_RD && direction != SHUT_WR && direction != SHUT_RDWR)
    sp_raise_cls("ArgumentError", "`how' should be either :SHUT_RD, :SHUT_WR, :SHUT_RDWR");
  sp_sock_require(f, "shutdown");
  int rc = sp_net_shutdown(sp_io_fd_use(f), direction);
  sp_io_fd_unuse(f);
  if (rc != 0) sp_sock_raise_errno("shutdown(2)");
  return 0;
}
/* A setsockopt or getsockopt level or option name as the int it names: an
   Integer, or a Symbol or String with or without its prefix (:TCP and
   :IPPROTO_TCP, :NODELAY and :TCP_NODELAY), as CRuby's rsock_level_arg and
   rsock_optname_arg take it. */
static const char *sp_sock_opt_name(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  if (v.tag == SP_TAG_SYM) return sp_sym_to_s_frozen((sp_sym)v.v.i);
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_obj_to_str_fn)
    return sp_String_cstr_nil(sp_obj_to_str_handle(v.cls_id, v.v.p));
  return NULL;
}
/* a name with a NUL in it names nothing */
static int sp_sock_opt_name_nul(const char *name) {
  return sp_str_byte_len(name) != strlen(name);
}
static sp_int sp_sock_opt_int(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) {
    extern sp_int sp_poly_arg_int_obj(sp_RbVal v);
    return sp_poly_arg_int_obj(v);
  }
  if (v.tag == SP_TAG_FLT) return (sp_int)v.v.f;
  if (v.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
  extern const char *sp_poly_class_name(sp_RbVal v);
  const char *what = v.tag == SP_TAG_SYM ? "Symbol"
                   : v.tag == SP_TAG_BOOL ? (v.v.i ? "true" : "false")
                   : sp_poly_class_name(v);
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", what));
  return 0;
}
sp_int sp_sock_level_arg(sp_RbVal v) {SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_INT) return v.v.i;
  const char *name = sp_sock_opt_name(v);
  SP_GC_ROOT_STR(name);
  if (!name) return sp_sock_opt_int(v);
  if (!sp_sock_opt_name_nul(name) && (strcmp(name, "SOCKET") == 0 || strcmp(name, "SOL_SOCKET") == 0)) return SOL_SOCKET;
  const char *full = strncmp(name, "IPPROTO_", 8) == 0 ? name : sp_sprintf("IPPROTO_%s", name);
  sp_int level = sp_sock_opt_name_nul(name) ? -1 : sp_sock_const(full);
  if (level < 0) sp_raise_cls("SocketError", sp_sprintf("unknown protocol level: %s", name));
  return level;
}
sp_int sp_sock_optname_arg(sp_int level, sp_RbVal v) {SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_INT) return v.v.i;
  const char *prefix = NULL, *what = NULL;
  if (level == SOL_SOCKET) { prefix = "SO_"; what = "socket"; }
  else if (level == IPPROTO_IP) { prefix = "IP_"; what = "IP"; }
  else if (level == IPPROTO_TCP) { prefix = "TCP_"; what = "TCP"; }
  else if (level == IPPROTO_UDP) { prefix = "UDP_"; what = "UDP"; }
#ifdef IPPROTO_IPV6
  else if (level == IPPROTO_IPV6) { prefix = "IPV6_"; what = "IPv6"; }
#endif
  if (!prefix) return sp_sock_opt_int(v);
  const char *name = sp_sock_opt_name(v);
  SP_GC_ROOT_STR(name);
  if (!name) return sp_sock_opt_int(v);
  size_t n = strlen(prefix);
  const char *full = strncmp(name, prefix, n) == 0 ? name : sp_sprintf("%s%s", prefix, name);
  sp_int opt = sp_sock_opt_name_nul(name) ? -1 : sp_sock_const(full);
  if (opt < 0) sp_raise_cls("SocketError", sp_sprintf("unknown %s level option name: %s", what, name));
  return opt;
}
/* A shutdown direction: an Integer, nil for SHUT_RDWR, or a Symbol or String
   with or without its prefix (:WR and :SHUT_WR), as CRuby's
   rsock_shutdown_how_arg takes it. */
sp_int sp_sock_shutdown_arg(sp_RbVal v) {SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_INT) return v.v.i;
  if (v.tag == SP_TAG_NIL) return SHUT_RDWR;
  const char *name = sp_sock_opt_name(v);
  SP_GC_ROOT_STR(name);
  if (!name) return sp_sock_opt_int(v);
  const char *full = strncmp(name, "SHUT_", 5) == 0 ? name : sp_sprintf("SHUT_%s", name);
  sp_int how = sp_sock_opt_name_nul(name) ? -1 : sp_sock_const(full);
  if (how < 0) sp_raise_cls("SocketError", sp_sprintf("unknown shutdown argument: %s", name));
  return how;
}

static sp_int sp_sock_setsockopt_bytes(sp_File *f, sp_int level, sp_int opt, const void *data, socklen_t len) {SP_GC_ROOT(f);
  sp_sock_require(f, "setsockopt");
  int rc = setsockopt(sp_io_fd_use(f), (int)level, (int)opt, data, len);
  int err = errno;
  sp_io_fd_unuse(f);
  if (rc != 0) { errno = err; sp_sock_raise_errno("setsockopt(2)"); }
  return 0;
}
sp_int sp_sock_setsockopt(sp_File *f, sp_int level, sp_int opt, sp_int value) {SP_GC_ROOT(f);
  int n = sp_sock_int_arg(value);
  return sp_sock_setsockopt_bytes(f, level, opt, &n, (socklen_t)sizeof n);
}
/* The same with any value, as CRuby's bsock_setsockopt reads it: an Integer,
   true and false as 1 and 0, and otherwise a String's bytes as they are, of
   any length, which setsockopt(2) refuses where the option takes another. */
sp_int sp_sock_setsockopt_poly(sp_File *f, sp_int level, sp_int opt, sp_RbVal v) {SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_INT) return sp_sock_setsockopt(f, level, opt, v.v.i);
  if (v.tag == SP_TAG_BOOL) return sp_sock_setsockopt(f, level, opt, v.v.i != 0);
  const char *bytes = sp_poly_arg_str_chk_slow(v);
  SP_GC_ROOT_STR(bytes);
  return sp_sock_setsockopt_bytes(f, level, opt, bytes, (socklen_t)sp_str_byte_len(bytes));
}
/* The packed sockaddr an address argument gives: an Addrinfo's, or a String
   as it is, as CRuby's SockAddrStringValue takes it */
const char *sp_sock_addr_arg(sp_RbVal v) {SP_GC_ROOT_RBVAL(v);
  extern const char *sp_addrinfo_to_sockaddr(sp_Addrinfo *a);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ADDRINFO && v.v.p)
    return sp_addrinfo_to_sockaddr((sp_Addrinfo *)v.v.p);
  return sp_poly_arg_str_chk_slow(v);
}
/* setsockopt(option): the level, name and bytes of a Socket::Option */
sp_int sp_sock_setsockopt_option(sp_File *f, sp_RbVal v) {SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(v);
  extern const char *sp_poly_class_name(sp_RbVal v);
  if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_SOCKOPT || !v.v.p)
    sp_raise_cls("NoMethodError", v.tag == SP_TAG_NIL ? "undefined method 'level' for nil"
                 : sp_sprintf("undefined method 'level' for an instance of %s", sp_poly_class_name(v)));
  sp_SockOpt *o = (sp_SockOpt *)v.v.p;
  const char *data = o->data;
  SP_GC_ROOT_STR(data);
  return sp_sock_setsockopt_bytes(f, o->level, o->optname, data, (socklen_t)sp_str_byte_len(data));
}
extern sp_SockOpt *sp_sockopt_new(sp_int family, sp_int level, sp_int optname, const char *data);
sp_SockOpt *sp_sock_getsockopt(sp_File *f, sp_int level, sp_int opt) {SP_GC_ROOT(f);
  extern int sp_net_fd_family(int fd);
  sp_sock_require(f, "getsockopt");
  int fd = sp_io_fd_use(f);
  char buf[256];
  socklen_t len = sizeof buf;
  int rc = getsockopt(fd, (int)level, (int)opt, buf, &len);
  int err = errno;
  int family = sp_net_fd_family(fd);
  sp_io_fd_unuse(f);
  if (rc != 0) { errno = err; sp_sock_raise_errno("getsockopt(2)"); }
  char *d = (char *)sp_str_from_bytes(buf, (size_t)len);
  SP_GC_ROOT_STR(d);
  return sp_sockopt_new((sp_int)family, level, opt, d);
}
/* Socket::Option: a family, a level, an option name and the option's bytes,
   as CRuby's option.c keeps them. The constructors read their names as
   setsockopt does (sp_sock_level_arg, sp_sock_optname_arg). */
static sp_int sp_sockopt_family(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  if (sp_rbval_is_string(v)) return sp_sock_named_const(sp_rbval_string_bytes(v), 1);
  if (v.tag == SP_TAG_SYM) return sp_sock_named_const(sp_sym_to_s_frozen((sp_sym)v.v.i), 1);
  return sp_sock_opt_int(v);
}
static sp_int sp_sockopt_intarg(sp_RbVal v) { return v.tag == SP_TAG_INT ? v.v.i : sp_sock_opt_int(v); }
static int sp_sockopt_truthy(sp_RbVal v) { return !(v.tag == SP_TAG_NIL || (v.tag == SP_TAG_BOOL && !v.v.i)); }
static const char *sp_sockopt_pack_int(int v) {
  char *d = (char *)sp_str_from_bytes((const char *)&v, sizeof v);
  sp_str_mark_binary(d);
  return d;
}
sp_SockOpt *sp_sockopt_make(sp_RbVal fam, sp_RbVal lev, sp_RbVal opt, sp_RbVal data) {
  SP_GC_ROOT_RBVAL(fam); SP_GC_ROOT_RBVAL(lev); SP_GC_ROOT_RBVAL(opt); SP_GC_ROOT_RBVAL(data);
  sp_int f = sp_sockopt_family(fam);
  sp_int l = sp_sock_level_arg(lev);
  sp_int o = sp_sock_optname_arg(l, opt);
  if (!sp_rbval_is_string(data)) {
    extern const char *sp_poly_class_name(sp_RbVal v);
    const char *what = data.tag == SP_TAG_NIL ? "nil" : data.tag == SP_TAG_BOOL ? (data.v.i ? "true" : "false")
                     : data.tag == SP_TAG_INT ? "Integer" : sp_poly_class_name(data);
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", what));
  }
  return sp_sockopt_new(f, l, o, sp_rbval_string_bytes(data));
}
sp_SockOpt *sp_sockopt_int_new(sp_RbVal fam, sp_RbVal lev, sp_RbVal opt, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(fam); SP_GC_ROOT_RBVAL(lev); SP_GC_ROOT_RBVAL(opt); SP_GC_ROOT_RBVAL(v);
  sp_int f = sp_sockopt_family(fam);
  sp_int l = sp_sock_level_arg(lev);
  sp_int o = sp_sock_optname_arg(l, opt);
  int n = sp_sock_int_arg(sp_sockopt_intarg(v));
  const char *d = sp_sockopt_pack_int(n);
  SP_GC_ROOT_STR(d);
  return sp_sockopt_new(f, l, o, d);
}
sp_SockOpt *sp_sockopt_bool_new(sp_RbVal fam, sp_RbVal lev, sp_RbVal opt, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(fam); SP_GC_ROOT_RBVAL(lev); SP_GC_ROOT_RBVAL(opt);
  sp_int f = sp_sockopt_family(fam);
  sp_int l = sp_sock_level_arg(lev);
  sp_int o = sp_sock_optname_arg(l, opt);
  const char *d = sp_sockopt_pack_int(sp_sockopt_truthy(v) ? 1 : 0);
  SP_GC_ROOT_STR(d);
  return sp_sockopt_new(f, l, o, d);
}
/* Socket::Option.linger(onoff, secs): onoff true or false, or an Integer
   as given */
sp_SockOpt *sp_sockopt_linger_new(sp_RbVal onoff, sp_RbVal secs) {
  SP_GC_ROOT_RBVAL(onoff); SP_GC_ROOT_RBVAL(secs);
  struct linger lg;
  memset(&lg, 0, sizeof lg);
  lg.l_onoff = onoff.tag == SP_TAG_INT ? sp_sock_int_arg(onoff.v.i) : sp_sockopt_truthy(onoff) ? 1 : 0;
  lg.l_linger = sp_sock_int_arg(sp_sockopt_intarg(secs));
  char *d = (char *)sp_str_from_bytes((const char *)&lg, sizeof lg);
  sp_str_mark_binary(d);
  SP_GC_ROOT_STR(d);
  return sp_sockopt_new(AF_UNSPEC, SOL_SOCKET, SO_LINGER, d);
}
static size_t sp_sockopt_len(sp_SockOpt *o) { return o && o->data ? (size_t)sp_str_byte_len(o->data) : 0; }
sp_int sp_sockopt_int(sp_SockOpt *o) {
  size_t n = sp_sockopt_len(o);
  int v = 0;
  if (n != sizeof v)
    sp_raise_cls("TypeError", sp_sprintf("size differ.  expected as sizeof(int)=%zu but %zu", sizeof v, n));
  memcpy(&v, o->data, sizeof v);
  return v;
}
/* #bool reads an int or a single byte, as CRuby's sockopt_bool */
sp_bool sp_sockopt_bool(sp_SockOpt *o) {
  size_t n = sp_sockopt_len(o);
  if (n == 1) return o->data[0] != 0;
  int v = 0;
  if (n != sizeof v)
    sp_raise_cls("TypeError", sp_sprintf("size differ.  expected as sizeof(int)=%zu but %zu", sizeof v, n));
  memcpy(&v, o->data, sizeof v);
  return v != 0;
}
static int sp_sockopt_is_linger(sp_SockOpt *o) {
  return o && o->level == SOL_SOCKET && o->optname == SO_LINGER;
}
/* #linger: [onoff, secs], onoff true or false where it is 1 or 0 */
sp_PolyArray *sp_sockopt_linger(sp_SockOpt *o) {SP_GC_ROOT(o);
  if (!sp_sockopt_is_linger(o)) sp_raise_cls("TypeError", "linger socket option expected");
  struct linger lg;
  size_t n = sp_sockopt_len(o);
  if (n != sizeof lg)
    sp_raise_cls("TypeError", sp_sprintf("size differ.  expected as sizeof(struct linger)=%zu but %zu", sizeof lg, n));
  memcpy(&lg, o->data, sizeof lg);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, lg.l_onoff == 0 || lg.l_onoff == 1 ? sp_box_bool(lg.l_onoff) : sp_box_int(lg.l_onoff));
  sp_PolyArray_push(a, sp_box_int(lg.l_linger));
  return a;
}
/* The options CRuby's inspect shows as an int, by level */
static int sp_sockopt_int_kind(sp_int level, sp_int opt) {
  static const char *const so[] = { "SO_ACCEPTCONN", "SO_BROADCAST", "SO_DEBUG", "SO_DONTROUTE", "SO_KEEPALIVE",
    "SO_OOBINLINE", "SO_RCVBUF", "SO_RCVLOWAT", "SO_REUSEADDR", "SO_SNDBUF", "SO_SNDLOWAT", NULL };
  static const char *const ip[] = { "IP_MULTICAST_LOOP", "IP_MULTICAST_TTL", NULL };
  static const char *const ip6[] = { "IPV6_MULTICAST_HOPS", "IPV6_MULTICAST_IF", "IPV6_MULTICAST_LOOP",
    "IPV6_UNICAST_HOPS", "IPV6_V6ONLY", NULL };
  static const char *const tcp[] = { "TCP_NODELAY", NULL };
  const char *const *t = level == SOL_SOCKET ? so : level == IPPROTO_IP ? ip : level == IPPROTO_TCP ? tcp : NULL;
#ifdef IPPROTO_IPV6
  if (level == IPPROTO_IPV6) t = ip6;
#endif
  for (int i = 0; t && t[i]; i++) if (sp_sock_const(t[i]) == opt) return 1;
  return 0;
}
const char *sp_sockopt_inspect(sp_SockOpt *o) {SP_GC_ROOT(o);
  if (!o) return sp_sprintf("nil");
  const char *fam = sp_sock_const_name("AF_", o->family);
  int ipfam = o->family == AF_INET;
#ifdef AF_INET6
  ipfam = ipfam || o->family == AF_INET6;
#endif
  const char *lev = NULL, *pre = NULL;
  if (o->level == SOL_SOCKET) { lev = "SOCKET"; pre = "SO_"; }
  else if (ipfam) {
    lev = sp_sock_const_name("IPPROTO_", o->level);
    pre = o->level == IPPROTO_IP ? "IP_" : o->level == IPPROTO_TCP ? "TCP_" : o->level == IPPROTO_UDP ? "UDP_" : NULL;
#ifdef IPPROTO_IPV6
    if (o->level == IPPROTO_IPV6) pre = "IPV6_";
#endif
  }
  const char *opt = pre ? sp_sock_const_name(pre, o->optname) : NULL;
  char head[160];
  int k = fam ? snprintf(head, sizeof head, "#<Socket::Option: %s", fam)
              : snprintf(head, sizeof head, "#<Socket::Option: family:%lld", (long long)o->family);
  k += lev ? snprintf(head + k, sizeof head - k, " %s", lev)
           : snprintf(head + k, sizeof head - k, " level:%lld", (long long)o->level);
  if (opt) snprintf(head + k, sizeof head - k, " %s", opt);
  else snprintf(head + k, sizeof head - k, " optname:%lld", (long long)o->optname);
  size_t n = sp_sockopt_len(o);
  int v = 0;
  if (n == sizeof v) memcpy(&v, o->data, sizeof v);
  if (sp_sockopt_is_linger(o) && n == sizeof(struct linger)) {
    struct linger lg;
    memcpy(&lg, o->data, sizeof lg);
    const char *on = lg.l_onoff == 0 ? "off" : lg.l_onoff == 1 ? "on" : sp_sprintf("%d", lg.l_onoff);
    return sp_sprintf("%s %s %dsec>", head, on, lg.l_linger);
  }
  if (n == sizeof v && o->level == SOL_SOCKET && o->optname == SO_TYPE) {
    const char *t = sp_sock_const_name("SOCK_", v);
    return t ? sp_sprintf("%s SOCK_%s>", head, t) : sp_sprintf("%s %d>", head, v);
  }
  if (n == sizeof v && o->level == SOL_SOCKET && o->optname == SO_ERROR)
    return sp_sprintf("%s %s (%d)>", head, strerror(v), v);
  if (n == sizeof v && (ipfam || o->level == SOL_SOCKET) && sp_sockopt_int_kind(o->level, o->optname))
    return sp_sprintf("%s %d>", head, v);
  extern const char *sp_str_inspect(const char *s);
  return sp_sprintf("%s %s>", head, sp_str_inspect(o->data));
}
/* ---- Socket::AncillaryData's parts (builtins/socket_ancillary_data.rb) ---- */
static int sp_cmsg_is_rights(int level, int type);
static int sp_sock_ip_family(int family) {
#ifdef AF_INET6
  if (family == AF_INET6) return 1;
#endif
  return family == AF_INET;
}
/* A control message's level and type, each an Integer or a name, as CRuby's
   rsock_level_arg and rsock_cmsg_type_arg read them for the family: another
   family than IP's knows the SOCKET level alone. */
void sp_sock_cmsg_ids(int family, sp_RbVal level, sp_RbVal type, sp_int out[2]) {
  SP_GC_ROOT_RBVAL(level); SP_GC_ROOT_RBVAL(type);
  int ip = sp_sock_ip_family(family);
  sp_int l;
  if (level.tag == SP_TAG_INT || ip) l = sp_sock_level_arg(level);
  else {
    const char *name = sp_sock_opt_name(level);
    if (!name) l = sp_sock_opt_int(level);
    else if (!sp_sock_opt_name_nul(name) && (strcmp(name, "SOCKET") == 0 || strcmp(name, "SOL_SOCKET") == 0)) l = SOL_SOCKET;
    else { l = 0; sp_raise_cls("SocketError", sp_sprintf("unknown protocol level: %s", name)); }
  }
  out[0] = sp_sock_int_arg(l);
  if (type.tag == SP_TAG_INT) { out[1] = sp_sock_int_arg(type.v.i); return; }
  const char *prefix = NULL, *what = NULL;
  if (l == SOL_SOCKET) { prefix = "SCM_"; what = "UNIX"; }
  else if (!ip) ;
  else if (l == IPPROTO_IP) { prefix = "IP_"; what = "IP"; }
  else if (l == IPPROTO_TCP) { prefix = "TCP_"; what = "TCP"; }
  else if (l == IPPROTO_UDP) { prefix = "UDP_"; what = "UDP"; }
#ifdef IPPROTO_IPV6
  else if (l == IPPROTO_IPV6) { prefix = "IPV6_"; what = "IPv6"; }
#endif
  const char *name = prefix ? sp_sock_opt_name(type) : NULL;
  SP_GC_ROOT_STR(name);
  if (!name) { out[1] = sp_sock_int_arg(sp_sock_opt_int(type)); return; }
  const char *full = strncmp(name, prefix, strlen(prefix)) == 0 ? name : sp_sprintf("%s%s", prefix, name);
  sp_int t = sp_sock_opt_name_nul(name) ? -1 : sp_sock_const(full);
  if (t < 0) sp_raise_cls("SocketError", sp_sprintf("unknown %s control message: %s", what, name));
  out[1] = t;
}
static sp_RbVal sp_cmsg_bytes(const void *d, size_t n) {
  char *s = (char *)sp_str_from_bytes((const char *)d, n);
  sp_str_mark_binary(s);
  return sp_box_str_new(s);
}
/* The IP address in a packed sockaddr or an Addrinfo, for a pktinfo */
#if defined(IP_PKTINFO) || defined(IPV6_PKTINFO)
static void sp_cmsg_sockaddr(sp_RbVal v, int family, size_t want, const char *what, void *out) {
  extern const char *sp_addrinfo_to_sockaddr(sp_Addrinfo *a);
  extern const char *sp_poly_arg_str_chk_slow(sp_RbVal v);
  const char *s = v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ADDRINFO ? sp_addrinfo_to_sockaddr((sp_Addrinfo *)v.v.p)
                : sp_rbval_is_string(v) ? sp_rbval_string_bytes(v) : sp_poly_arg_str_chk_slow(v);
  const char *fam = family == AF_INET ? "AF_INET" : "AF_INET6";
  if ((size_t)sp_str_byte_len(s) != want)
    sp_raise_cls("ArgumentError", sp_sprintf("%s size different to %s sockaddr", strcmp(what, "spec_dst") == 0 ? "spec_dat" : what, fam));
  memcpy(out, s, want);
  if (((struct sockaddr *)out)->sa_family != family)
    sp_raise_cls("ArgumentError", sp_sprintf("%s is not %s sockaddr", what, fam));
}
/* the interface's name, NULL for one that has none (WASI has no names for them) */
static const char *sp_cmsg_ifname_of(unsigned ifindex, char *name) {
#ifdef IF_NAMESIZE
  return if_indextoname(ifindex, name);
#else
  (void)ifindex; (void)name;
  return NULL;
#endif
}
#ifdef IF_NAMESIZE
#define SP_CMSG_IFNAME IF_NAMESIZE
#else
#define SP_CMSG_IFNAME 1
#endif
static sp_RbVal sp_cmsg_addrinfo(int family, const void *addr, unsigned scope) {
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  char ip[96] = "";
  inet_ntop(family, addr, ip, 64);
  if (scope) {
    char name[SP_CMSG_IFNAME];
    size_t n = strlen(ip);
    if (sp_cmsg_ifname_of(scope, name)) snprintf(ip + n, sizeof ip - n, "%%%s", name);
    else snprintf(ip + n, sizeof ip - n, "%%%u", scope);
  }
  return sp_box_addrinfo(sp_addrinfo_new(sp_str_from_bytes(ip, strlen(ip)), 0, 0, 0));
}
/* " lo", or " ifindex:4" for one that names no interface */
static int sp_cmsg_ifname(char *out, size_t cap, unsigned ifindex) {
  char name[SP_CMSG_IFNAME];
  return sp_cmsg_ifname_of(ifindex, name) ? snprintf(out, cap, " %s", name) : snprintf(out, cap, " ifindex:%d", (int)ifindex);
}
#endif
/* a timestamp's seconds, and its fraction in *ts's tv_nsec as the message has it: microseconds with *micro set,
   else nanoseconds, neither checked for its range; 0 for data that is none */
static int sp_cmsg_time(sp_int level, sp_int type, const char *d, size_t n, struct timespec *ts, int *micro) {
  if (level != SOL_SOCKET) return 0;
#ifdef SCM_TIMESTAMP
  if (type == SCM_TIMESTAMP && n == sizeof(struct timeval)) {
    struct timeval tv;
    memcpy(&tv, d, sizeof tv);
    ts->tv_sec = tv.tv_sec; ts->tv_nsec = (long)tv.tv_usec;
    *micro = 1;
    return 1;
  }
#endif
#ifdef SCM_TIMESTAMPNS
  if (type == SCM_TIMESTAMPNS && n == sizeof *ts) { memcpy(ts, d, sizeof *ts); *micro = 0; return 1; }
#endif
  return 0;
}
/* " INET UDP CORK \"\"": what #inspect shows after the class, as CRuby's
   ancillary_inspect writes it */
static const char *sp_cmsg_inspect(int family, int level, int type, const char *d) {SP_GC_ROOT_STR(d);
  extern const char *sp_str_dump(const char *s);
  size_t n = (size_t)sp_str_byte_len(d);
  int ip = sp_sock_ip_family(family), k;
  char h[512];
  const char *s = sp_sock_const_name("AF_", family), *pre = NULL;
  k = s ? snprintf(h, sizeof h, " %s", s) : snprintf(h, sizeof h, " family:%d", family);
  if (level == SOL_SOCKET) { k += snprintf(h + k, sizeof h - k, " SOCKET"); pre = "SCM_"; }
  else {
    s = ip ? sp_sock_const_name("IPPROTO_", level) : NULL;
    k += s ? snprintf(h + k, sizeof h - k, " %s", s) : snprintf(h + k, sizeof h - k, " cmsg_level:%d", level);
    if (ip) pre = level == IPPROTO_IP ? "IP_" : level == IPPROTO_TCP ? "TCP_" : level == IPPROTO_UDP ? "UDP_" : NULL;
#ifdef IPPROTO_IPV6
    if (ip && level == IPPROTO_IPV6) pre = "IPV6_";
#endif
  }
  s = pre ? sp_sock_const_name(pre, type) : NULL;
  k += s ? snprintf(h + k, sizeof h - k, " %s", s) : snprintf(h + k, sizeof h - k, " cmsg_type:%d", type);
  struct timespec ts;
  int micro;
  if (sp_cmsg_time(level, type, d, n, &ts, &micro)) {
    char t[64];
    struct tm tm;
    time_t sec = ts.tv_sec;
    if (localtime_r(&sec, &tm)) {
      strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S", &tm);
      return micro ? sp_sprintf("%s %s.%06ld", h, t, (long)ts.tv_nsec) : sp_sprintf("%s %s.%09ld", h, t, (long)ts.tv_nsec);
    }
  }
  if (sp_cmsg_is_rights(level, type) && n && n % sizeof(int) == 0) {
    const char *out = sp_sprintf("%s", h);
    SP_GC_ROOT_STR(out);
    for (size_t i = 0; i < n; i += sizeof(int)) {
      int fd;
      memcpy(&fd, d + i, sizeof fd);
      out = sp_sprintf("%s %d", out, fd);
    }
    return out;
  }
#if defined(SCM_CREDENTIALS) && defined(__linux__)
  if (level == SOL_SOCKET && type == SCM_CREDENTIALS && n == 3 * sizeof(unsigned)) {
    unsigned c[3];   /* struct ucred: pid, uid, gid */
    memcpy(c, d, sizeof c);
    return sp_sprintf("%s pid=%u uid=%u gid=%u (ucred)", h, c[0], c[1], c[2]);
  }
#endif
#if defined(IP_PKTINFO) && defined(__linux__)
  if (ip && level == IPPROTO_IP && type == IP_PKTINFO && n == sizeof(struct in_pktinfo)) {
    struct in_pktinfo pi;
    char a[64];
    memcpy(&pi, d, sizeof pi);
    k += snprintf(h + k, sizeof h - k, " %s", inet_ntop(AF_INET, &pi.ipi_addr, a, sizeof a));
    k += sp_cmsg_ifname(h + k, sizeof h - k, (unsigned)pi.ipi_ifindex);
    snprintf(h + k, sizeof h - k, " spec_dst:%s", inet_ntop(AF_INET, &pi.ipi_spec_dst, a, sizeof a));
    return sp_sprintf("%s", h);
  }
#endif
#ifdef IPV6_PKTINFO
  if (ip && level == IPPROTO_IPV6 && type == IPV6_PKTINFO && n == sizeof(struct in6_pktinfo)) {
    struct in6_pktinfo pi;
    char a[64];
    memcpy(&pi, d, sizeof pi);
    k += snprintf(h + k, sizeof h - k, " %s", inet_ntop(AF_INET6, &pi.ipi6_addr, a, sizeof a));
    sp_cmsg_ifname(h + k, sizeof h - k, (unsigned)pi.ipi6_ifindex);
    return sp_sprintf("%s", h);
  }
#endif
  return sp_sprintf("%s %s", h, sp_str_dump(d));
}
/* The sp_Proc sp_sock_cmsg_hook (sp_poly_cold.c) calls. */
void *sp_sock_cmsg_proc;

/* NUM2UINT, which takes an int's negative values as well */
static unsigned sp_sock_uint_arg(sp_int v) {
  if ((long long)v > (long long)UINT_MAX) sp_raise_cls("RangeError", sp_sprintf("integer %lld too big to convert to 'unsigned int'", (long long)v));
  if (v < INT_MIN) sp_raise_cls("RangeError", sp_sprintf("integer %lld too small to convert to 'unsigned int'", (long long)v));
  return (unsigned)v;
}
/* Socket.__sp_cmsg([operation, argument...]) */
sp_RbVal sp_sock_cmsg(sp_RbVal q) {
  extern sp_RbVal sp_poly_index_poly_cold(sp_RbVal recv, sp_RbVal idx);
  extern sp_int sp_poly_length_m(sp_RbVal v);
  extern const char *sp_poly_arg_str_chk_slow(sp_RbVal v);
  extern sp_int sp_poly_arg_int_chk_slow(sp_RbVal v);
  SP_GC_ROOT_RBVAL(q);
  const char *op = sp_rbval_string_bytes(sp_poly_index_poly_cold(q, sp_box_int(0)));
  sp_RbVal v[4] = { sp_box_nil(), sp_box_nil(), sp_box_nil(), sp_box_nil() };   /* (q holds them) */
  for (sp_int i = 1, n = sp_poly_length_m(q); i < n && i <= 4; i++) v[i - 1] = sp_poly_index_poly_cold(q, sp_box_int(i));
  int make = strcmp(op, "new") == 0;
  if (strcmp(op, "hook") == 0) { sp_sock_cmsg_set_hook(v[0]); return sp_box_nil(); }
  if (make || strcmp(op, "ids") == 0) {
    int family;
    if (v[0].tag == SP_TAG_INT) family = sp_sock_int_arg(v[0].v.i);
    else {
      const char *name = sp_sock_opt_name(v[0]);
      if (name && sp_sock_opt_name_nul(name)) sp_raise_cls("SocketError", sp_sprintf("unknown socket domain: %s", name));
      family = name ? (int)sp_sock_named_const(name, 1) : sp_sock_int_arg(sp_sock_opt_int(v[0]));
    }
    sp_int ids[2];
    sp_sock_cmsg_ids(family, v[1], v[2], ids);
    sp_PolyArray *r = sp_PolyArray_new();
    SP_GC_ROOT(r);
    sp_PolyArray_push(r, sp_box_int(family));
    sp_PolyArray_push(r, sp_box_int(ids[0]));
    sp_PolyArray_push(r, sp_box_int(ids[1]));
    if (make) sp_PolyArray_push(r, sp_rbval_is_string(v[3]) ? v[3] : sp_box_str_new(sp_poly_arg_str_chk_slow(v[3])));
    return sp_box_poly_array(r);
  }
  if (strcmp(op, "pack_int") == 0) {
    int i = sp_sock_int_arg(v[0].tag == SP_TAG_INT ? v[0].v.i : sp_poly_arg_int_chk_slow(v[0]));
    return sp_cmsg_bytes(&i, sizeof i);
  }
  if (strcmp(op, "pack_ip") == 0) {
#if defined(IP_PKTINFO) && defined(__linux__)
    struct sockaddr_in sa, sd;
    struct in_pktinfo pi;
    memset(&pi, 0, sizeof pi);
    pi.ipi_ifindex = (int)sp_sock_uint_arg(v[1].tag == SP_TAG_INT ? v[1].v.i : sp_poly_arg_int_chk_slow(v[1]));
    sp_cmsg_sockaddr(v[0], AF_INET, sizeof sa, "addr", &sa);
    sd = sa;
    if (v[2].tag != SP_TAG_NIL) sp_cmsg_sockaddr(v[2], AF_INET, sizeof sd, "spec_dst", &sd);
    pi.ipi_addr = sa.sin_addr;
    pi.ipi_spec_dst = sd.sin_addr;
    return sp_cmsg_bytes(&pi, sizeof pi);
#endif
  }
  else if (strcmp(op, "pack_ipv6") == 0) {
#ifdef IPV6_PKTINFO
    struct sockaddr_in6 sa;
    struct in6_pktinfo pi;
    memset(&pi, 0, sizeof pi);
    pi.ipi6_ifindex = sp_sock_uint_arg(v[1].tag == SP_TAG_INT ? v[1].v.i : sp_poly_arg_int_chk_slow(v[1]));
    sp_cmsg_sockaddr(v[0], AF_INET6, sizeof sa, "addr", &sa);
    pi.ipi6_addr = sa.sin6_addr;
    return sp_cmsg_bytes(&pi, sizeof pi);
#endif
  }
  else if (strcmp(op, "int") == 0) {
    const char *d = sp_rbval_string_bytes(v[0]);
    size_t n = (size_t)sp_str_byte_len(d);
    int i;
    if (n != sizeof i)
      sp_raise_cls("TypeError", sp_sprintf("size differ.  expected as sizeof(int)=%d but %ld", (int)sizeof i, (long)n));
    memcpy(&i, d, sizeof i);
    return sp_box_int(i);
  }
  else if (strcmp(op, "inspect") == 0)
    return sp_box_str_new(sp_cmsg_inspect((int)v[0].v.i, (int)v[1].v.i, (int)v[2].v.i, sp_rbval_string_bytes(v[3])));
  else if (strcmp(op, "time") == 0) {
    const char *d = sp_rbval_string_bytes(v[2]);
    struct timespec ts;
    int micro;
    if (!sp_cmsg_time(v[0].v.i, v[1].v.i, d, (size_t)sp_str_byte_len(d), &ts, &micro))
      sp_raise_cls("TypeError", "timestamp ancillary data expected");
    /* (whole seconds out of the microseconds first: a payload may hold any 64 bits, and the product overflows) */
    long long sec = ts.tv_sec, frac = ts.tv_nsec;
    if (micro) {
      long long whole = frac / 1000000;
      frac = frac % 1000000 * 1000;
      if (__builtin_add_overflow(sec, whole, &sec)) sp_raise_cls("RangeError", "timestamp out of range");
    }
    sp_PolyArray *r = sp_PolyArray_new();
    SP_GC_ROOT(r);
    sp_PolyArray_push(r, sp_box_int((sp_int)sec));
    sp_PolyArray_push(r, sp_box_int((sp_int)frac));
    return sp_box_poly_array(r);
  }
  else if (strcmp(op, "ip") == 0) {
#if defined(IP_PKTINFO) && defined(__linux__)
    const char *d = sp_rbval_string_bytes(v[2]);
    struct in_pktinfo pi;
    if (v[0].v.i != IPPROTO_IP || v[1].v.i != IP_PKTINFO || (size_t)sp_str_byte_len(d) != sizeof pi)
      sp_raise_cls("TypeError", "IP_PKTINFO ancillary data expected");
    memcpy(&pi, d, sizeof pi);
    sp_PolyArray *r = sp_PolyArray_new();
    SP_GC_ROOT(r);
    sp_PolyArray_push(r, sp_cmsg_addrinfo(AF_INET, &pi.ipi_addr, 0));
    sp_PolyArray_push(r, sp_box_int((sp_int)(unsigned)pi.ipi_ifindex));
    sp_PolyArray_push(r, sp_cmsg_addrinfo(AF_INET, &pi.ipi_spec_dst, 0));
    return sp_box_poly_array(r);
#endif
  }
  else if (strcmp(op, "ipv6") == 0) {
#ifdef IPV6_PKTINFO
    const char *d = sp_rbval_string_bytes(v[2]);
    struct in6_pktinfo pi;
    if (v[0].v.i != IPPROTO_IPV6 || v[1].v.i != IPV6_PKTINFO || (size_t)sp_str_byte_len(d) != sizeof pi)
      sp_raise_cls("TypeError", "IPV6_PKTINFO ancillary data expected");
    memcpy(&pi, d, sizeof pi);
    sp_PolyArray *r = sp_PolyArray_new();
    SP_GC_ROOT(r);
    sp_PolyArray_push(r, sp_cmsg_addrinfo(AF_INET6, &pi.ipi6_addr,
                                          IN6_IS_ADDR_LINKLOCAL(&pi.ipi6_addr) ? (unsigned)pi.ipi6_ifindex : 0));
    sp_PolyArray_push(r, sp_box_int((sp_int)(unsigned)pi.ipi6_ifindex));
    return sp_box_poly_array(r);
#endif
  }
  sp_raise_cls("NotImplementedError", "this control message is not supported on this machine");
  return sp_box_nil();
}

/* Socket.getnameinfo(sockaddr, flags = 0): [host, service] of a packed
   sockaddr, an Addrinfo, or an array [family, port, host] / [family, port,
   name, address] (the last element is looked up), as CRuby's
   sock_s_getnameinfo reads them */
sp_PolyArray *sp_sock_getnameinfo(sp_RbVal sa, sp_RbVal flags) {
  extern SP_NORETURN void sp_raise_resolution_error(int code, const char *msg);
  extern sp_RbVal sp_poly_index_poly_cold(sp_RbVal recv, sp_RbVal idx);
  extern sp_int sp_poly_length_m(sp_RbVal v);
  extern const char *sp_addrinfo_to_sockaddr(sp_Addrinfo *a);
  SP_GC_ROOT_RBVAL(sa);
  int fl = flags.tag == SP_TAG_NIL ? 0 : flags.tag == SP_TAG_INT ? (int)flags.v.i : (int)sp_sock_opt_int(flags);
  struct sockaddr_storage ss;
  socklen_t sslen = 0;
  memset(&ss, 0, sizeof ss);
  const char *bytes = NULL;
  size_t blen = 0;
  if (sp_rbval_is_string(sa)) {
    bytes = sp_rbval_string_bytes(sa);
    blen = (size_t)sp_str_byte_len(bytes);
  } else if (sa.tag == SP_TAG_OBJ && sa.cls_id == SP_BUILTIN_ADDRINFO && sa.v.p) {
    bytes = sp_addrinfo_to_sockaddr((sp_Addrinfo *)sa.v.p);
    blen = (size_t)sp_str_byte_len(bytes);
  }
  if (bytes) {
    if (blen > sizeof ss) sp_raise_cls("ArgumentError", "too long sockaddr");
    memcpy(&ss, bytes, blen);
    sslen = (socklen_t)blen;
  } else {
    sp_int len = sp_poly_length_m(sa);
    if (len != 3 && len != 4)
      sp_raise_cls("ArgumentError", sp_sprintf("array size should be 3 or 4, %lld given", (long long)len));
    sp_RbVal af = sp_poly_index_poly_cold(sa, sp_box_int(0));
    SP_GC_ROOT_RBVAL(af);
    sp_RbVal pv = sp_poly_index_poly_cold(sa, sp_box_int(1));
    SP_GC_ROOT_RBVAL(pv);
    sp_RbVal hv = sp_poly_index_poly_cold(sa, sp_box_int(len - 1));
    SP_GC_ROOT_RBVAL(hv);
    sp_int fam = af.tag == SP_TAG_INT ? af.v.i
               : sp_rbval_is_string(af) ? sp_sock_named_const(sp_rbval_string_bytes(af), 1)
               : af.tag == SP_TAG_SYM ? sp_sock_named_const(sp_sym_to_s_frozen((sp_sym)af.v.i), 1)
               : sp_sock_opt_int(af);
    /* the service and the host are copied here: the lookup runs off the
       world, where a collection may move or free a String */
    char port[64], hostbuf[1025];
    const char *serv = NULL;
    if (pv.tag == SP_TAG_INT) { snprintf(port, sizeof port, "%lld", (long long)pv.v.i); serv = port; }
    else if (sp_rbval_is_string(pv)) {
      const char *ps = sp_rbval_string_bytes(pv);
      if (strlen(ps) >= sizeof port) sp_raise_resolution_error(EAI_SERVICE, sp_sprintf("getaddrinfo: %s", gai_strerror(EAI_SERVICE)));
      snprintf(port, sizeof port, "%s", ps); serv = port;
    }
    else if (pv.tag != SP_TAG_NIL) { snprintf(port, sizeof port, "%lld", (long long)sp_sock_opt_int(pv)); serv = port; }
    if (!sp_rbval_is_string(hv) && hv.tag != SP_TAG_NIL)
      sp_raise_cls("TypeError", "no implicit conversion into String");
    const char *host = NULL;
    if (hv.tag != SP_TAG_NIL) {
      const char *hs = sp_rbval_string_bytes(hv);
      if (strlen(hs) >= sizeof hostbuf) sp_raise_resolution_error(EAI_NONAME, sp_sprintf("getaddrinfo: %s", gai_strerror(EAI_NONAME)));
      snprintf(hostbuf, sizeof hostbuf, "%s", hs); host = hostbuf;
    }
#ifdef NI_DGRAM
    int stype = (fl & NI_DGRAM) ? SOCK_DGRAM : 0;
#else
    int stype = 0;
#endif
    int gai = 0;
    int n = sp_net_first_sockaddr(host, serv, (int)fam, stype, &ss, (int)sizeof ss, &gai);
    if (n < 0 && gai != 0) sp_raise_resolution_error(gai, sp_sprintf("getaddrinfo: %s", gai_strerror(gai)));
    if (n < 0) sp_raise_cls("SocketError", "getaddrinfo: no address fits a sockaddr");
    sslen = (socklen_t)n;
  }
  char hbuf[1025], sbuf[64];
  int rc = sp_net_nameinfo(&ss, (int)sslen, hbuf, (int)sizeof hbuf, sbuf, (int)sizeof sbuf, fl);
  if (rc != 0) sp_raise_resolution_error(rc, sp_sprintf("getnameinfo: %s", gai_strerror(rc)));
  sp_PolyArray *r = sp_PolyArray_new();
  SP_GC_ROOT(r);
  sp_PolyArray_push(r, sp_box_str_new(sp_str_dup_external(hbuf)));
  sp_PolyArray_push(r, sp_box_str_new(sp_str_dup_external(sbuf)));
  return r;
}
/* Socket.ip_address_list: an Addrinfo of no socket type for each address
   of the host's interfaces */
sp_PolyArray *sp_sock_ip_address_list(void) {
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  enum { W = 80, CAP = 256 };
  char *rows = (char *)malloc((size_t)W * CAP);
  if (!rows) sp_raise_cls("NoMemoryError", "failed to allocate memory");
  int n = sp_net_ip_address_list(rows, W, CAP);
  if (n < 0) { free(rows); sp_sock_raise_errno("getifaddrs"); }
  sp_PolyArray *r = sp_PolyArray_new();
  SP_GC_ROOT(r);
  for (int i = 0; i < n; i++) {
    const char *ip = sp_str_dup_external(rows + (size_t)i * W);
    SP_GC_ROOT_STR(ip);
    sp_PolyArray_push(r, sp_box_addrinfo(sp_addrinfo_new(ip, 0, 0, 0)));
  }
  free(rows);
  return r;
}
sp_int sp_sock_listen(sp_File *f, sp_int backlog) {SP_GC_ROOT(f);
  sp_sock_require(f, "listen");
  int rc = listen(sp_io_fd_use(f), (int)backlog);
  sp_io_fd_unuse(f);
  if (rc != 0) sp_sock_raise_errno("listen(2)");
  return 0;
}

/* ---- Addrinfo's sockets ---- */
/* Addrinfo#ip_unpack: [address, port] */
sp_PolyArray *sp_addrinfo_ip_unpack(sp_Addrinfo *a) {
  SP_GC_ROOT(a);
  sp_addrinfo_need_ip(a);
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  sp_PolyArray_push(out, sp_box_str_new(a->ip));
  sp_PolyArray_push(out, sp_box_int(a->port));
  return out;
}
/* Addrinfo#ipv6_to_ipv4: the IPv4 address in a v4-mapped or v4-compatible
   one, with port 0 and the type kept, as CRuby's; nil for any other */
sp_RbVal sp_addrinfo_ipv6_to_ipv4(sp_Addrinfo *a) {
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  SP_GC_ROOT(a);
  unsigned char b[16];
  if (!a || a->afamily != AF_INET6 || inet_pton(AF_INET6, a->ip, b) != 1) return sp_box_nil();
  for (int i = 0; i < 10; i++) if (b[i]) return sp_box_nil();
  int mapped = b[10] == 0xff && b[11] == 0xff;
  /* (:: and ::1 are no IPv4 address) */
  if (!mapped && (b[10] || b[11] || (!b[12] && !b[13] && !b[14] && b[15] <= 1))) return sp_box_nil();
  const char *ip = sp_sprintf("%d.%d.%d.%d", b[12], b[13], b[14], b[15]);
  sp_Addrinfo *r = sp_addrinfo_new(ip, 0, a->socktype, 0);
  r->protocol = a->protocol;
  if (a->canon) { sp_gc_wb((void *)r); r->canon = a->canon; }
  if (a->canonname) { sp_gc_wb((void *)r); r->canonname = a->canonname; }
  return sp_box_addrinfo(r);
}
/* the address's packed bytes, copied out of the String: a wait below may
   collect it */
static int sp_addrinfo_sa(sp_Addrinfo *a, struct sockaddr_storage *ss) {
  const char *sa = sp_addrinfo_to_sockaddr(a);
  size_t n = (size_t)sp_str_byte_len(sa);
  memset(ss, 0, sizeof *ss);
  if (n > sizeof *ss) sp_raise_cls("ArgumentError", "too long sockaddr");
  memcpy(ss, sa, n);
  return (int)n;
}
/* an operation on the new socket failed: it is closed, and errno raised */
SP_NORETURN static void sp_addrinfo_sock_failed(sp_File *f, const char *op, const struct sockaddr_storage *ss, int len) {
  int e = errno;
  sp_File_close(f);
  errno = e;
  if (ss) sp_sock_raise_errno_sa(op, (const char *)ss, len);
  sp_sock_raise_errno(op);
}
/* the socket of the address's family, type and protocol, an IPv6 one for
   IPv6 alone, as CRuby makes each of these */
static sp_File *sp_addrinfo_socket(sp_Addrinfo *a, int reuse) {
  sp_File *f = sp_sock_new(a->pfamily, a->socktype, a->protocol);
  int one = 1, fd = sp_io_fd_use(f);
#ifdef IPV6_V6ONLY
  int rc = a->afamily == AF_INET6 ? setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &one, sizeof one) : 0;
#else
  int rc = 0;
#endif
  if (rc == 0 && reuse) rc = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sp_io_fd_unuse(f);
  if (rc != 0) sp_addrinfo_sock_failed(f, "setsockopt(2)", NULL, 0);
  return f;
}
static void sp_addrinfo_bind_to(sp_File *f, sp_Addrinfo *a) {
  struct sockaddr_storage ss;
  int len = sp_addrinfo_sa(a, &ss);
  int rc = bind(sp_io_fd_use(f), (const struct sockaddr *)&ss, (socklen_t)len);
  sp_io_fd_unuse(f);
  if (rc != 0) sp_addrinfo_sock_failed(f, "bind(2)", &ss, len);
}
sp_File *sp_addrinfo_bind(sp_Addrinfo *a) {
  SP_GC_ROOT(a);
  sp_File *f = sp_addrinfo_socket(a, 1);
  SP_GC_ROOT(f);
  sp_addrinfo_bind_to(f, a);
  return f;
}
/* (backlog nil: the call gave none) */
sp_File *sp_addrinfo_listen(sp_Addrinfo *a, sp_RbVal backlog) {
  SP_GC_ROOT(a);
  int n = backlog.tag == SP_TAG_NIL ? SOMAXCONN : sp_sock_int_arg(sp_addrinfo_arg_int(backlog, 0));
  sp_File *f = sp_addrinfo_socket(a, a->pfamily != PF_UNIX);
  SP_GC_ROOT(f);
  sp_addrinfo_bind_to(f, a);
  int rc = listen(sp_io_fd_use(f), n);
  sp_io_fd_unuse(f);
  if (rc != 0) sp_addrinfo_sock_failed(f, "listen(2)", NULL, 0);
  return f;
}
/* a socket connected to `to`, bound to `from` first when there is one.
   `opts` is nil or the keywords, of which there is timeout: alone. */
static sp_File *sp_addrinfo_connect_from_to(sp_Addrinfo *from, sp_Addrinfo *to, sp_RbVal opts) {
  extern sp_RbVal sp_kwargs_one_key(sp_RbVal h, const char *name);
  extern double sp_time_interval_arg(sp_RbVal v);
  extern int sp_net_connect_sa(int fd, const void *sa, int len);
  extern int sp_net_connect_sa_timeout(int fd, const void *sa, int len, double timeout_s);
  SP_GC_ROOT(from);
  SP_GC_ROOT(to);
  sp_RbVal t = opts.tag == SP_TAG_NIL ? opts : sp_kwargs_one_key(opts, "timeout");
  double limit = t.tag == SP_TAG_NIL ? 0 : sp_time_interval_arg(t);
  sp_File *f = sp_addrinfo_socket(to, 0);
  SP_GC_ROOT(f);
  if (from) sp_addrinfo_bind_to(f, from);
  struct sockaddr_storage ss;
  int len = sp_addrinfo_sa(to, &ss);
  SP_STACK_ASK(2048);
  int fd = sp_io_fd_use(f);
  int rc = t.tag == SP_TAG_NIL ? sp_net_connect_sa(fd, &ss, len)
                               : sp_net_connect_sa_timeout(fd, &ss, len, limit);
  int e = errno;
  sp_io_fd_unuse(f);
  errno = e;
  if (rc == -2) {
    sp_File_close(f);
    sp_raise_cls("Errno::ETIMEDOUT", sp_sprintf("%s - user specified timeout for %s:%lld", strerror(ETIMEDOUT),
                                                sp_addrinfo_ip_address(to), (long long)sp_addrinfo_ip_port(to)));
  }
  if (rc != 0) sp_addrinfo_sock_failed(f, "connect(2)", &ss, len);
  return f;
}
sp_File *sp_addrinfo_connect(sp_Addrinfo *a, sp_RbVal opts) { return sp_addrinfo_connect_from_to(NULL, a, opts); }
/* #connect_to(address, ...) and #connect_from: the arguments name the other
   end as #family_addrinfo reads them, and a Hash last is the keywords */
sp_File *sp_addrinfo_connect_args(sp_Addrinfo *a, int from, int argc, sp_RbVal x, sp_RbVal y, sp_RbVal z) {
  SP_GC_ROOT(a);
  SP_GC_ROOT_RBVAL(x);
  SP_GC_ROOT_RBVAL(y);
  SP_GC_ROOT_RBVAL(z);
  sp_RbVal last = argc == 3 ? z : argc == 2 ? y : x;
  sp_RbVal opts = sp_box_nil();
  if (last.tag == SP_TAG_OBJ && (last.cls_id == SP_BUILTIN_SYM_POLY_HASH || last.cls_id == SP_BUILTIN_POLY_POLY_HASH)) {
    opts = last;
    argc--;
  }
  sp_Addrinfo *o = sp_addrinfo_family(a, argc > 0 ? x : sp_box_nil(), argc > 1 ? y : sp_box_nil(), argc);
  return from ? sp_addrinfo_connect_from_to(o, a, opts) : sp_addrinfo_connect_from_to(a, o, opts);
}

/* ---- the non-blocking readiness family ----
   Each call tries once on a non-blocking descriptor. Would-block is not an
   error: with `exception: false` the caller gets :wait_readable /
   :wait_writable, otherwise the matching IO::*Wait* exception, which carries
   both its Errno parent and the IO::Wait* module (see lib/sp_exc.c). */
/* O_NONBLOCK is set for the duration of one call and put back: leaving it on
   would make a later blocking #gets treat EAGAIN as EOF. `fd` is the
   descriptor of a handle the caller holds a use of, for the call between.
   The two hold the writer lock (sp_io_nb_lock, all stripes of sp_io_nb_stripes;
   a thread holding a reader stripe via sp_io_nb_rdlock must never call
   sp_io_nb_lock), so the call between must not raise: its read(2)
   is a plain one, which O_NONBLOCK keeps from waiting. */
static int sp_io_nb_begin(int fd) {
  sp_io_nb_lock();
  int fl = fcntl(fd, F_GETFL);
  if (fl >= 0 && !(fl & O_NONBLOCK)) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
  return fl;
}
static void sp_io_nb_end(int fd, int saved) {
  if (saved >= 0 && !(saved & O_NONBLOCK)) fcntl(fd, F_SETFL, saved);
  sp_io_nb_unlock();
}

static ssize_t sp_io_read_chunk_timed(sp_File *f, char *buf, size_t count) {
  SP_GC_ROOT(f);
  double deadline = -2.0;
  for (;;) {
    (void)sp_io_use(f);
    size_t buffered = sp_io_pending(f);
    if (buffered) {
      size_t want = buffered < count ? buffered : count;
      size_t got = sp_io_take(f, buf, want);
      sp_io_unuse(f);
      if (got) return (ssize_t)got;
      continue;   /* another reader took them first */
    }
    sp_io_unuse(f);
    if (!sp_io_parkable(f)) {
      (void)sp_io_timeout_seconds(f);
      (void)sp_io_use(f);
      int e;
      size_t got = sp_io_fread_err(f, buf, count, &e);
      sp_io_unuse(f);
      if (e) sp_io_raise_read_error(f, e, 0);
      return (ssize_t)got;
    }
    if (deadline == -2.0) deadline = sp_io_deadline(f);
    sp_io_wait_deadline(f, POLLIN, deadline);
    int fd = fileno(sp_io_use(f));
    int saved = sp_io_nb_begin(fd);
    ssize_t got = read(fd, buf, count);
    int error = errno;
    sp_io_nb_end(fd, saved);
    sp_io_unuse(f);
    if (got >= 0) return got;
    if (error == EINTR || error == EAGAIN || error == EWOULDBLOCK) continue;
    errno = error;
    sp_file_raise_errno("read", "");
  }
}

const char *sp_File_read_timed(sp_File *f, sp_int n) {
  SP_GC_ROOT(f);
  sp_io_check_readable(f);
  if (n == 0) return sp_str_empty_binary();
  size_t cap = n < 0 ? 8192 : (size_t)n;
  size_t len = 0;
  char *result = sp_str_alloc(cap);
  SP_GC_ROOT_STR(result);
  for (;;) {
    if (len == cap) {
      if (n >= 0) break;
      if (cap > SIZE_MAX / 2) sp_oom_die();
      char *grown = sp_str_alloc(cap * 2);
      memcpy(grown, result, len);
      result = grown;
      cap *= 2;
    }
    ssize_t got = sp_io_read_chunk_timed(f, result + len, cap - len);
    if (got == 0) break;
    len += (size_t)got;
  }
  if (n > 0 && len == 0) return NULL;
  result[len] = 0;
  sp_str_set_len(result, len);
  if (n >= 0 || sp_File_reads_binary(f)) sp_str_mark_binary(result);
  return result;
}

static void sp_sock_nb_prepare(sp_File *f, const char *m) {SP_GC_ROOT(f);SP_GC_ROOT_STR(m);
  if (!f || !f->is_sock)
    sp_raise_cls("NoMethodError",
                 sp_sprintf("undefined method '%s' for an instance of %s", m, sp_io_kind_name(f)));
  SP_IO_OPEN(f);
}
SP_NORETURN static void sp_sock_raise_wait(int writable, const char *op) {SP_GC_ROOT_STR(op);
  sp_raise_cls(writable ? "IO::EAGAINWaitWritable" : "IO::EAGAINWaitReadable",
               sp_sprintf("Resource temporarily unavailable - %s would block", op));
}
static int sp_sock_would_block(void) {
  return errno == EAGAIN || errno == EWOULDBLOCK;
}
/* The kind of a connection server f accepts: a UNIXServer's is a
   UNIXSocket, a TCPServer's a TCPSocket (#11346), and a Socket's a
   Socket, as CRuby's Socket#accept answers */
static const char *sp_sock_accepted_kind(sp_File *f) {
  if (f && f->mode && strcmp(f->mode, "socket") == 0) return SPL("socket");
  return f && f->mode && strcmp(f->mode, "unixserver") == 0 ? SPL("unix") : SPL("tcp");
}
/* The peer of a connection a Socket accepted, as the Addrinfo CRuby's
   Socket#accept pairs it with: an IP address and port, or a UNIX path
   (empty for an unbound client), of the connection's socket type. */
/* Read peer sockaddr and socket type from fd into caller storage. */
static int sp_sock_peer_sa(int fd, struct sockaddr_storage *ss, int *st) {
  extern int sp_net_sock_name(int fd, int peer, void *out, int cap);
  socklen_t sl = sizeof *st;
  int n = sp_net_sock_name(fd, 1, ss, (int)sizeof *ss);
  if (getsockopt(fd, SOL_SOCKET, SO_TYPE, st, &sl) != 0) *st = SOCK_STREAM;
  return n;
}
static sp_RbVal sp_sock_sa_addrinfo(const struct sockaddr_storage *ss, int n, int st) {
  extern int sp_net_unpack_sockaddr_in(const void *sa, int salen, char *ipbuf, int cap);
  extern int sp_net_unpack_sockaddr_un(const void *sa, int salen, char *pathbuf, int cap);
  extern sp_Addrinfo *sp_addrinfo_new(const char *ip, sp_int port, sp_int stype, sp_int is_unix);
  extern sp_Addrinfo *sp_addrinfo_empty(sp_int stype);
  char buf[256];
  if (n <= 0) return sp_box_addrinfo(sp_addrinfo_empty(st));
  int port = sp_net_unpack_sockaddr_in(ss, n, buf, (int)sizeof buf);
  if (port >= 0)
    return sp_box_addrinfo(sp_addrinfo_new(sp_str_dup_external(buf), (sp_int)port, st, 0));
  int plen = sp_net_unpack_sockaddr_un(ss, n, buf, (int)sizeof buf);
  if (plen >= 0)
    return sp_box_addrinfo(sp_addrinfo_new(sp_str_from_bytes(buf, (size_t)plen), 0, st, 1));
  return sp_box_addrinfo(sp_addrinfo_empty(st));
}
static sp_RbVal sp_sock_peer_addrinfo(int fd) {
  struct sockaddr_storage ss;
  int st = 0;
  int n = sp_sock_peer_sa(fd, &ss, &st);
  return sp_sock_sa_addrinfo(&ss, n, st);
}
/* What accept and accept_nonblock answer for the connection conn that
   server srv took, in a program where a Socket server can meet a TCPServer
   or a UNIXServer: a Socket's [Socket, Addrinfo], the others' connection
   alone, boxed. */
sp_RbVal sp_sock_accept_answer(sp_File *srv, sp_File *conn) {SP_GC_ROOT(srv); SP_GC_ROOT(conn);
  sp_RbVal io = sp_box_nullable_obj(conn, SP_BUILTIN_IO);
  if (!conn || !srv || strcmp(sp_io_kind_name(srv), "Socket") != 0) return io;
  SP_GC_ROOT_RBVAL(io);
  struct sockaddr_storage ss;
  int st = 0;
  int n = sp_sock_peer_sa(sp_io_fd_use(conn), &ss, &st);
  sp_io_fd_unuse(conn);
  sp_RbVal ai = sp_sock_sa_addrinfo(&ss, n, st);
  SP_GC_ROOT_RBVAL(ai);
  sp_PolyArray *pair = sp_PolyArray_new();
  SP_GC_ROOT(pair);
  sp_PolyArray_push(pair, io);
  sp_PolyArray_push(pair, ai);
  return sp_box_poly_array(pair);
}
/* Forked acceptors share the listener flags but have separate locks.
   Restoring blocking mode after a try can strand another process in
   accept(2). Leave the listener non-blocking, as CRuby does. */
static int sp_sock_try_accept(int lfd) {
  sp_io_nb_lock();
  int fd = sp_net_set_nonblock(lfd) < 0 ? -1 : sp_net_accept_nb(lfd);
  int e = errno;
  sp_io_nb_unlock();
  errno = e;
  return fd;
}

/* accept_nonblock -> the new handle, or nil / the :wait_readable marker. */
sp_File *sp_sock_accept_nb(sp_File *f, sp_bool exc) {SP_GC_ROOT(f);
  sp_sock_nb_prepare(f, "accept_nonblock");
  int lfd = sp_io_fd_use(f);
  int fd = sp_sock_try_accept(lfd);
  int e = errno;
  sp_io_fd_unuse(f);
  /* the signals recorded meanwhile run now, with the lock given back: the
     accepted socket is a handle first, so a raise from them leaves no
     descriptor behind */
  extern void sp_sig_after_wait(void);
  if (fd >= 0) { sp_File *a = sp_io_fdopen_sock(fd, sp_sock_accepted_kind(f)); SP_GC_ROOT(a); sp_sig_after_wait(); return a; }
  sp_sig_after_wait();
  errno = e;
  if (sp_sock_would_block()) {
    if (!exc) return NULL;
    sp_sock_raise_wait(0, "accept(2)");
  }
  sp_sock_raise_errno("accept(2)");
}
/* read_nonblock / recv_nonblock -> the bytes read, or nil when it would block
   and the caller asked for no exception. EOF is nil in CRuby only for
   `exception: false`; otherwise it is EOFError. */
/* IO#readpartial / #sysread: at most n bytes, returning as soon as ANY are
   available. It used to be one fread of the full n, which is a different
   operation: fread keeps calling read(2) until it has n bytes or hits EOF. On
   a socket that blocks until the peer sends n or closes, so the read-then-write
   shape every HTTP server has -- read the request, write the response --
   deadlocks, both ends waiting for the other (#3379). Where libc returns a
   short fread instead of blocking, the same call left the stream in a state
   the following write did not survive.

   Buffer first, exactly as sp_sock_read_nb does: whatever stdio already holds
   is data the peer has sent, and a raw read(2) would step over it, so a #gets
   before a #readpartial would lose bytes. Then a single BLOCKING read -- that
   is the only difference from the nonblocking sibling below.

   Park first, like every other read entry point: the blocking read(2) sits on
   the OS worker, which never reaches a safepoint, so the next stop-the-world
   collection waited on it forever and one green thread idle in readpartial
   on a quiet socket froze every other thread's allocation (#4528). */
const char *sp_File_readpartial_or_nil(sp_File *f, sp_int n) {SP_GC_ROOT(f);
  sp_io_check_readable(f);
  if (n < 0) sp_raise_cls("EOFError", "end of file reached");
  if (n == 0) return sp_str_empty_binary();
  if (!sp_io_wait_readable(f)) return NULL;
  /* a handle with its own buffer: what it holds, or what one fill brings,
     read before the String exists (the fill can park) */
  if (f->own_buf) return sp_io_rbuf_partial(f, (size_t)n, 0);
  char *r = sp_str_alloc((size_t)n);
  ssize_t got;
  int fe = 0;
  int locks = sp_io_read_locks(f);
  FILE *fp = sp_io_use(f);
  /* the count and its drain under the stream's lock, which another
     thread's stdio read takes too: a byte it took in between would leave
     the fread short of the count, waiting on the descriptor. Nothing under
     the lock parks; the read(2) of an empty buffer runs after it. */
  flockfile(fp);
  long pend = (long)sp_io_pending(f);
  if (pend > 0) {
    size_t want = (size_t)n < (size_t)pend ? (size_t)n : (size_t)pend;
    /* (bytes stdio holds: the drain does not block, so it runs outside
       SP_SIG_BLOCKING, and no default signal is raised under the lock.
       getc takes an ungetc byte first; an unbuffered fread on FreeBSD
       skips it and reads the descriptor) */
    sp_io_clear_stale(fp);
    size_t buffered = sp_io_ahead_split(f);
    got = 0;
    for (int c; (size_t)got < want && (c = getc_unlocked(fp)) != EOF; ) r[got++] = (char)c;
    sp_io_ahead_read(f, buffered, want, 0);
    if ((size_t)got < want) fe = sp_io_read_errno(f);
    funlockfile(fp);
  }
  else if (locks) {
    /* under the stream's lock, which sp_io_copy_seek takes, so a copy on
       another thread does not move the descriptor back over these bytes. Such
       a read does not wait: nothing raises under the lock */
    do { got = read(fileno(fp), r, (size_t)n); } while (got < 0 && errno == EINTR);
    int e = errno;
    sp_io_offset_moved(fp);
    funlockfile(fp);
    errno = e;
  }
  else {
    funlockfile(fp);
    do { got = SP_SIG_BLOCKING(read(fileno(fp), r, (size_t)n)); } while (got < 0 && errno == EINTR);
  }
  { int e = errno; sp_io_unuse(f); errno = e; }
  if (fe) sp_io_raise_read_error(f, fe, 0);
  if (got < 0) sp_file_raise_errno("read", "");
  if (got == 0) return NULL;
  r[got] = 0;
  sp_str_set_len(r, (size_t)got);
  sp_str_mark_binary(r);   /* readpartial / sysread answer ASCII-8BIT, as CRuby */
  return r;
}

#define SP_RP_STACK_MAX 4096
#define SP_RP_TLS_MAX   65536
static SP_TLS char  *sp_rp_tls_buf = NULL;
static SP_TLS size_t sp_rp_tls_cap = 0;

static char *sp_rp_tls_get(size_t need) {
  if (sp_rp_tls_cap < need) {
    char *nb = (char *)realloc(sp_rp_tls_buf, need);
    if (!nb) sp_raise_cls("NoMemoryError", "failed to allocate memory");
    sp_rp_tls_buf = nb;
    sp_rp_tls_cap = need;
  }
  return sp_rp_tls_buf;
}

static const char *sp_rp_set_buf(sp_String *buf, const char *src, size_t got) {
  if (sp_String_is_immutable(buf)) sp_raise_frozen_str(buf->data);
  if (got > 0) {
    if (!sp_fd_grow(buf, (int64_t)got)) sp_raise_cls("NoMemoryError", "failed to allocate memory");
    memcpy(buf->data, src, got);
  }
  buf->len = (int64_t)got;
  buf->data[got] = 0;
  sp_fd_publish(buf);
  return buf->data;
}

static const char *sp_rp_clear_buf(sp_String *buf) {
  if (sp_String_is_immutable(buf)) sp_raise_frozen_str(buf->data);
  buf->len = 0;
  buf->data[0] = 0;
  sp_fd_publish(buf);
  return NULL;
}

/* readpartial(n, buf) with buf a shared String handle: buf's bytes become
   the bytes read, and keep buf's encoding. For n <= SP_RP_TLS_MAX (64 KiB),
   reads stage into a stack buffer (<= 4 KiB) or per-worker TLS scratch buffer
   (never held across a park) before checking immutability and copying the
   exact byte count into buf: zero GC allocations, zero per-call malloc/free,
   no speculative over-growth on buf, and no mutation of a concurrently frozen
   buf under SP_THREADS. Larger reads fall back to sp_File_readpartial_or_nil.
   NULL at the end of the stream, with buf emptied; else buf's bytes. */
const char *sp_File_readpartial_into(sp_File *f, sp_int n, sp_String *buf) {SP_GC_ROOT(f); SP_GC_ROOT(buf);
  sp_io_check_readable(f);
  if (n < 0) sp_raise_cls("EOFError", "end of file reached");
  if (sp_String_is_immutable(buf)) sp_raise_frozen_str(buf->data);
  if (n == 0) return sp_rp_set_buf(buf, "", 0);
  if ((size_t)n > SP_IO_STR_MAX_LEN) sp_raise_cls("NoMemoryError", "failed to allocate memory");
  if ((size_t)n > SP_RP_TLS_MAX) {
    const char *r = sp_File_readpartial_or_nil(f, n);
    SP_GC_ROOT_STR(r);
    sp_String_set_bin(buf, r ? r : sp_str_empty_binary());
    return r ? buf->data : NULL;
  }
  char sb[SP_RP_STACK_MAX];
  if (f->own_buf) {
    if ((size_t)n <= SP_IO_RBUF_MIN) {
      for (;;) {
        if (!sp_io_pending(f) && !sp_io_rbuf_fill_as(f, NULL, (size_t)n))
          return sp_rp_clear_buf(buf);
        if (sp_String_is_immutable(buf)) sp_raise_frozen_str(buf->data);
        size_t pend = sp_io_pending(f), want = (size_t)n < pend ? (size_t)n : pend;
        char *tmp = want <= sizeof sb ? sb : sp_rp_tls_get(want);
        size_t got = sp_io_rbuf_take(f, tmp, want);
        if (!got) continue;   /* another reader took them first */
        return sp_rp_set_buf(buf, tmp, got);
      }
    }
    int parked = 0;
    for (;;) {
      if (sp_String_is_immutable(buf)) sp_raise_frozen_str(buf->data);
      char *tmp = sp_rp_tls_get((size_t)n);
      FILE *fp = sp_io_use(f);
      int fd = fileno(fp);
      sp_io_rlock(f);
      size_t held = f->rlen - f->rpos;
      ssize_t r;
      if (held) {
        r = (ssize_t)(held < (size_t)n ? held : (size_t)n);
        memcpy(tmp, f->rbuf + f->rpos, (size_t)r);
        f->rpos += (size_t)r;
      }
      else r = sp_io_own_read(f, fd, tmp, (size_t)n);
      int e = errno;
      sp_io_runlock(f);
      sp_io_unuse(f);
      if (r > 0) {
        if (!held && (!parked || (size_t)r == (size_t)n)) { f->park_first = 0; f->park_first_run = 0; }
        return sp_rp_set_buf(buf, tmp, (size_t)r);
      }
      if (r == 0) return sp_rp_clear_buf(buf);
      if (e == EINTR) continue;
      if (e != EAGAIN && e != EWOULDBLOCK) { errno = e; sp_io_raise_read_errno(NULL); }
      f->park_first = 1;
      sp_io_rbuf_park(f, fd);
      parked = 1;
    }
  }
  /* !f->own_buf (regular files, stdio streams): park before touching scratch
     or buf, then drain pending stdio bytes or read(2) into tmp. */
  if (!sp_io_wait_readable(f)) return sp_rp_clear_buf(buf);
  if (sp_String_is_immutable(buf)) sp_raise_frozen_str(buf->data);
  char *tmp = (size_t)n <= sizeof sb ? sb : sp_rp_tls_get((size_t)n);
  ssize_t got;
  int fe = 0;
  int locks = sp_io_read_locks(f);
  FILE *fp = sp_io_use(f);
  flockfile(fp);
  long pend = (long)sp_io_pending(f);
  if (pend > 0) {
    size_t want = (size_t)n < (size_t)pend ? (size_t)n : (size_t)pend;
    /* (bytes stdio holds: the drain does not block, so it runs outside
       SP_SIG_BLOCKING, and no default signal is raised under the lock.
       getc takes an ungetc byte first; an unbuffered fread on FreeBSD
       skips it and reads the descriptor) */
    sp_io_clear_stale(fp);
    size_t buffered = sp_io_ahead_split(f);
    got = 0;
    for (int c; (size_t)got < want && (c = getc_unlocked(fp)) != EOF; ) tmp[got++] = (char)c;
    sp_io_ahead_read(f, buffered, want, 0);
    if ((size_t)got < want) fe = sp_io_read_errno(f);
    funlockfile(fp);
  }
  else if (locks) {
    /* under the stream's lock, which sp_io_copy_seek takes, so a copy on
       another thread does not move the descriptor back over these bytes. Such
       a read does not wait: nothing raises under the lock */
    do { got = read(fileno(fp), tmp, (size_t)n); } while (got < 0 && errno == EINTR);
    int e = errno;
    sp_io_offset_moved(fp);
    funlockfile(fp);
    errno = e;
  }
  else {
    funlockfile(fp);
    do { got = SP_SIG_BLOCKING(read(fileno(fp), tmp, (size_t)n)); } while (got < 0 && errno == EINTR);
  }
  { int e = errno; sp_io_unuse(f); errno = e; }
  if (fe) sp_io_raise_read_error(f, fe, 0);
  if (got < 0) sp_file_raise_errno("read", "");
  if (got == 0) return sp_rp_clear_buf(buf);
  return sp_rp_set_buf(buf, tmp, (size_t)got);
}

/* readpartial / sysread: EOFError at the end of the stream. */
const char *sp_File_readpartial(sp_File *f, sp_int n) {
  const char *r = sp_File_readpartial_or_nil(f, n);
  if (!r) sp_raise_cls("EOFError", "end of file reached");
  return r;
}

/* readpartial checks its count before the stream, as CRuby does; sysread
   words a negative count as the String it cannot make. */
const char *sp_File_readpartial_checked(sp_File *f, sp_int n) {SP_GC_ROOT(f);
  if (n < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)n));
  return sp_File_readpartial(f, n);
}

int sp_io_buffered(sp_File *f) {
  if (f->own_buf) return sp_io_ahead_split(f) > 0;
  (void)sp_io_use(f);
  int r = sp_io_ahead_split(f) > 0;
  sp_io_unuse(f);
  return r;
}

/* sysread reads the descriptor, so it refuses a stream with a buffer, whose
   bytes come first. Those a read(n) left in stdio are still the file's: the
   descriptor goes back over them (a pipe keeps them, and they are read from
   there). A zero count answers before the stream is asked. */
static void sp_io_sysread_start(sp_File *f) {
  SP_GC_ROOT(f);
  sp_io_check_readable(f);
  if (sp_io_buffered(f)) sp_raise_cls("IOError", "sysread for buffered IO");
  sp_io_read_settle(f);
}
/* NULL at the end of the stream */
const char *sp_File_sysread_or_nil(sp_File *f, sp_int n) {SP_GC_ROOT(f);
  if (n < 0) sp_raise_cls("ArgumentError", "negative string size (or size too big)");
  if (n == 0) return sp_str_empty_binary();
  sp_io_sysread_start(f);
  return sp_File_readpartial_or_nil(f, n);
}
/* ... into buf, as sp_File_readpartial_into, where a zero count leaves buf's
   bytes */
const char *sp_File_sysread_into(sp_File *f, sp_int n, sp_String *buf) {SP_GC_ROOT(f); SP_GC_ROOT(buf);
  if (n < 0) sp_raise_cls("ArgumentError", "negative string size (or size too big)");
  if (sp_String_is_immutable(buf)) sp_raise_frozen_str(buf->data);
  if (n == 0) return buf->data;
  sp_io_sysread_start(f);
  return sp_File_readpartial_into(f, n, buf);
}
const char *sp_File_sysread_checked(sp_File *f, sp_int n) {
  const char *r = sp_File_sysread_or_nil(f, n);
  if (!r) sp_raise_cls("EOFError", "end of file reached");
  return r;
}

/* rb_syserr_fail_path in CRuby's io.c: "<strerror> @ <func> - <path>" for
   a File, the bare strerror for a socket or a pipe */
SP_NORETURN void sp_io_raise_path_errno(sp_File *f, const char *func) {
  if (f->path && f->path[0]) sp_file_raise_errno(func, f->path);
  int e = errno;
  sp_raise_cls(sp_errno_class_name(e), strerror(e));
}
static SP_TLS char  *sp_sock_nb_rdbuf = NULL;
static SP_TLS size_t sp_sock_nb_rdcap = 0;
#define SP_SOCK_NB_TLS_MAX (256 * 1024)

static inline void sp_sock_nb_rdbuf_return(char *buf, size_t cap) {
  if (!buf) return;
  if (!sp_sock_nb_rdbuf) {
    sp_sock_nb_rdbuf = buf;
    sp_sock_nb_rdcap = cap;
  } else if (cap > sp_sock_nb_rdcap) {
    free(sp_sock_nb_rdbuf);
    sp_sock_nb_rdbuf = buf;
    sp_sock_nb_rdcap = cap;
  } else {
    free(buf);
  }
}

const char *sp_sock_read_nb(sp_File *f, sp_int len, sp_bool exc, sp_bool is_recv, sp_bool *eof) {SP_GC_ROOT(f);
  /* a negative count (or out-of-int count for recv_nonblock) raises ahead of
     the stream, with or without `exception: false`, as CRuby does */
  if (is_recv) (void)sp_sock_int_arg(len);
  if (len < 0)
    sp_raise_cls("ArgumentError", is_recv ? "negative string size (or size too big)"
                                          : sp_sprintf("negative length %lld given", (long long)len));
  if (eof) *eof = 0;
  if (is_recv) sp_sock_nb_prepare(f, "recv_nonblock");
  /* a socket whose read side is shut still hands over what arrived before,
     as CRuby's read_nonblock and recv do (read and readpartial raise) */
  else if (f && f->is_sock) SP_IO_OPEN(f);
  else sp_io_check_readable(f);
  /* the bytes read are BINARY, as CRuby's read_nonblock and recv answer them */
  if (len <= 0) { char *e = (char *)sp_str_from_bytes("", 0); sp_str_mark_binary(e); return e; }
  if ((size_t)len > SP_IO_STR_MAX_LEN)
    sp_raise_cls("NoMemoryError", is_recv ? "recv_nonblock" : "read_nonblock");
  /* Small reads use a stack buffer; medium reads (up to 256 KiB, such as a
     server's 64 KiB read buffer) take ownership of a per-worker TLS scratch
     buffer (leaving sp_sock_nb_rdbuf NULL while in use so any re-entrant call
     on the same worker allocates its own buffer and cannot overwrite or realloc
     this one); larger reads fall back to malloc/free (sp_sock_read_nb never
     parks). */
  char sbuf[1024];
  char *buf;
  size_t tls_cap = 0;
  int heap_buf = 0;
  if ((size_t)len <= sizeof sbuf) {
    buf = sbuf;
  } else if ((size_t)len <= SP_SOCK_NB_TLS_MAX) {
    buf = sp_sock_nb_rdbuf;
    tls_cap = sp_sock_nb_rdcap;
    sp_sock_nb_rdbuf = NULL;
    sp_sock_nb_rdcap = 0;
    if ((size_t)len > tls_cap) {
      size_t nc = tls_cap ? tls_cap : 65536;
      while (nc < (size_t)len) nc *= 2;
      if (nc > SP_SOCK_NB_TLS_MAX) nc = SP_SOCK_NB_TLS_MAX;
      char *nb = (char *)realloc(buf, nc);
      if (!nb) {
        sp_sock_nb_rdbuf_return(buf, tls_cap);
        sp_raise_cls("NoMemoryError", is_recv ? "recv_nonblock" : "read_nonblock");
      }
      buf = nb;
      tls_cap = nc;
    }
  } else {
    buf = (char *)malloc((size_t)len);
    if (!buf) sp_raise_cls("NoMemoryError", is_recv ? "recv_nonblock" : "read_nonblock");
    heap_buf = 1;
  }
  ssize_t n;
  FILE *fp = sp_io_try_use(f);
  if (!fp) {
    if (tls_cap) sp_sock_nb_rdbuf_return(buf, tls_cap);
    else if (heap_buf) free(buf);
    sp_raise_cls("IOError", "stream closed in another thread");
  }
  long pend = (long)sp_io_pending(f);
  n = 0;
  if (pend > 0) {   /* serve what stdio already holds, as CRuby does */
    size_t want = (size_t)len < (size_t)pend ? (size_t)len : (size_t)pend;
    n = (ssize_t)sp_io_take(f, buf, want);
  }
  if (n == 0) {   /* nothing held, or another reader took it first */
    int fd = fileno(fp);
    int did_nb = 0;
#if defined(MSG_DONTWAIT) && !defined(_WIN32)
    if (f->is_sock) {
      do { n = recv(fd, buf, (size_t)len, MSG_DONTWAIT); } while (n < 0 && errno == EINTR);
      if (n >= 0 || errno != ENOTSOCK) did_nb = 1;
    }
#endif
    if (!did_nb) {
      int saved = sp_io_nb_begin(fd);
      do { n = read(fd, buf, (size_t)len); } while (n < 0 && errno == EINTR);
      int e = errno;
      sp_io_nb_end(fd, saved);
      errno = e;
    }
  }
  { int e = errno; sp_io_unuse(f); errno = e; }
  if (n > 0) {
    char *s = (char *)sp_str_from_bytes(buf, (size_t)n);
    if (tls_cap) sp_sock_nb_rdbuf_return(buf, tls_cap);
    else if (heap_buf) free(buf);
    sp_str_mark_binary(s);
    return s;
  }
  if (tls_cap || heap_buf) {
    int e = errno;
    if (tls_cap) sp_sock_nb_rdbuf_return(buf, tls_cap);
    else free(buf);
    errno = e;
  }
  if (n == 0) {
    if (eof) *eof = 1;
    /* recv_nonblock answers nil at EOF in BOTH forms (Ruby 3.3 and later;
       it was "" before) -- it does not raise EOFError. read_nonblock is the
       one that tells them apart: nil for `exception: false`, EOFError
       otherwise. */
    if (is_recv) return NULL;
    if (!exc) return NULL;                     /* CRuby: nil at EOF */
    sp_raise_cls("EOFError", "end of file reached");
  }
  if (sp_sock_would_block()) {
    if (!exc) return NULL;
    sp_sock_raise_wait(0, is_recv ? "recvfrom(2)" : "read");
  }
  if (is_recv) sp_sock_raise_errno("recvfrom(2)");
  sp_io_raise_path_errno(f, "io_read_nonblock");
}
/* The receiver of recvfrom_nonblock, which of the socket classes only a
   Socket and a UDPSocket have: NoMethodError for any other, ahead of what
   its arguments raise */
void sp_sock_recvfrom_nb_require(sp_File *f) {SP_GC_ROOT(f);
  const char *k = sp_io_kind_name(f);
  if (!f || !f->is_sock || (strcmp(k, "Socket") != 0 && strcmp(k, "UDPSocket") != 0))
    sp_raise_cls("NoMethodError", sp_sprintf("undefined method 'recvfrom_nonblock' for an instance of %s", k));
}
/* recvfrom_nonblock(len, flags, buffer): the payload and its sender as
   #recvfrom pairs them (without `from`, the payload alone), or nil for a
   stream at its end. When it would block and exc is 0 it answers nil with
   *wait set, for :wait_readable. The payload goes into `out` when there is
   one, which keeps its encoding and is what is answered; one that would block
   leaves it alone.
   Bytes a read already buffered are not a datagram's: CRuby's IOError. */
static sp_RbVal sp_sock_receive_nb(sp_File *f, sp_int len, sp_int flags, sp_String *out, sp_bool exc, sp_bool *wait, int from) {SP_GC_ROOT(f);SP_GC_ROOT(out);
  *wait = 0;
  int fl = sp_sock_int_arg(flags), ilen = sp_sock_int_arg(len);
  if (ilen < 0) sp_raise_cls("ArgumentError", "negative string size (or size too big)");
  if (out && sp_String_is_immutable(out)) sp_raise_frozen_str(out->data);
  if ((size_t)ilen > SP_IO_STR_MAX_LEN) sp_raise_cls("NoMemoryError", "failed to allocate memory");
  SP_IO_OPEN(f);
  char addr[128];
  int port = 0, fam = AF_UNSPEC, sock_fam = AF_UNSPEC, stype = 0;
  char *buf = sp_str_alloc(ilen > 0 ? (size_t)ilen : 1);
  SP_GC_ROOT_STR(buf);
  FILE *fp = sp_io_try_use(f);
  if (!fp) sp_raise_cls("IOError", "stream closed in another thread");
  if (sp_io_pending(f) > 0) {
    sp_io_unuse(f);
    sp_raise_cls("IOError", "recvfrom for buffered IO");
  }
  int fd = fileno(fp);
#if defined(MSG_DONTWAIT) && !defined(_WIN32)
  int n = sp_net_recv_from_addr_now(fd, buf, ilen, fl | MSG_DONTWAIT, addr, (int)sizeof addr, &port, &fam);
  int e = errno;
#else
  int saved = sp_io_nb_begin(fd);
  int n = sp_net_recv_from_addr_now(fd, buf, ilen, fl, addr, (int)sizeof addr, &port, &fam);
  int e = errno;
  sp_io_nb_end(fd, saved);
#endif
  if (n >= 0) {
    socklen_t sl = sizeof stype;
    if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &stype, &sl) != 0) stype = 0;
    sock_fam = sp_net_fd_family(fd);
  }
  sp_io_unuse(f);
  if (n < 0) {
    errno = e;
    if (sp_sock_would_block()) {
      if (!exc) { *wait = 1; return sp_box_nil(); }
      sp_sock_raise_wait(0, "recvfrom(2)");
    }
    sp_sock_raise_errno("recvfrom(2)");
  }
  if (n == 0 && stype != SOCK_DGRAM) return sp_box_nil();
  if (n > ilen) n = ilen;   /* MSG_TRUNC reports the real datagram size */
  buf[n] = 0;
  sp_str_set_len(buf, (size_t)n);
  if (out) sp_String_set_bin(out, buf);
  else out = sp_String_from_cbinstr(buf, n);
  sp_RbVal payload = sp_box_obj(out, SP_BUILTIN_STRBUF);
  if (!from) return payload;
  SP_GC_ROOT_RBVAL(payload);
  return sp_box_poly_array(sp_sock_recvfrom_pair(payload,
      strcmp(sp_io_kind_name(f), "Socket") == 0 ? sp_sock_sender_addrinfo(fam, addr, port, port, stype)
                                                : sp_sock_from_row(f, fam, addr, port, port, sock_fam, 0)));
}
sp_RbVal sp_sock_recvfrom_nb(sp_File *f, sp_int len, sp_int flags, sp_String *out, sp_bool exc, sp_bool *wait) {
  return sp_sock_receive_nb(f, len, flags, out, exc, wait, 1);
}
/* recv_nonblock(len, flags, buffer): the payload alone */
sp_RbVal sp_sock_recv_nb(sp_File *f, sp_int len, sp_int flags, sp_String *out, sp_bool exc, sp_bool *wait) {
  return sp_sock_receive_nb(f, len, flags, out, exc, wait, 0);
}
/* The receiver of recvmsg, sendmsg and their _nonblock forms: any socket.
   A closed one raises only after its arguments are converted, as CRuby's. */
void sp_sock_msg_require(sp_File *f, const char *m) {SP_GC_ROOT(f);SP_GC_ROOT_STR(m);
  if (!f || !f->is_sock)
    sp_raise_cls("NoMethodError",
                 sp_sprintf("undefined method '%s' for an instance of %s", m, sp_io_kind_name(f)));
}
/* After a recvmsg(2) or sendmsg(2) that would block: park until the socket
   is ready, so other threads run meanwhile, or IO::TimeoutError at the
   deadline and IOError for a close from another thread. The wait can answer
   at once for a socket whose call still blocks (MSG_ERRQUEUE beside plain
   data), so every wait after the first lets the others run first. */
static void sp_sock_msg_wait(sp_File *f, short events, double deadline, int *waits) {
  extern void sp_Thread_pass(void);
  if ((*waits)++) {
    if (deadline >= 0 && sp_io_monotonic() >= deadline)
      sp_raise_cls("IO::TimeoutError", "Blocking operation timed out!");
    sp_Thread_pass();
  }
  sp_io_wait_deadline(f, events, deadline);
}
/* The family of the socket itself, by which control messages are named */
int sp_sock_own_family(sp_File *f) {SP_GC_ROOT(f);
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  memset(&ss, 0, sizeof ss);
  SP_IO_OPEN(f);
  int rc = getsockname(fileno(sp_io_use(f)), (struct sockaddr *)&ss, &sl);
  sp_io_unuse(f);
  return rc == 0 && sl >= sizeof ss.ss_family ? ss.ss_family : AF_UNSPEC;
}
static int sp_cmsg_is_rights(int level, int type) {
#ifdef SCM_RIGHTS
  return level == SOL_SOCKET && type == SCM_RIGHTS;
#else
  return 0;
#endif
}
/* The IOs of the descriptors a received message passed, in order: a Socket
   for a socket, an IO for any other. Each is wrapped before the next, and
   when one cannot be, those left are closed. A peeked message holds
   descriptors of this process on Linux only. */
static sp_PolyArray *sp_sock_rights_ios(void *ctl, size_t ctllen, int peek) {
  extern sp_File *sp_io_for_fd(sp_int fd, const char *mode, sp_bool autoclose);
  int level, type, bad = 0;
  const char *d;
  size_t n;
#ifndef __linux__
  if (peek) return NULL;
#endif
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  for (void *at = NULL; sp_net_cmsg_next(ctl, ctllen, &at, &level, &type, &d, &n); ) {
    if (!sp_cmsg_is_rights(level, type)) continue;
    for (; n >= sizeof(int); n -= sizeof(int), d += sizeof(int)) {
      int fd;
      struct stat st;
      memcpy(&fd, d, sizeof fd);
      if (bad) { close(fd); continue; }
      int ok = fstat(fd, &st) == 0;
#ifndef MSG_CMSG_CLOEXEC   /* (else recvmsg(2) set it: sp_net_recvmsg_now) */
      ok = ok && fcntl(fd, F_SETFD, FD_CLOEXEC) == 0;
#endif
      if (!ok) { close(fd); bad = 1; continue; }
      sp_File *io = S_ISSOCK(st.st_mode) ? sp_io_fdopen_sock_try(fd, SPL("socket"), 1)
                                         : sp_io_fdopen_try(fd, sp_io_fd_mode(fd), 1);
      if (!io) { bad = 1; continue; }   /* (each closes the descriptor it cannot wrap) */
      io->wown_gen = 0;   /* received from another process: open file may be shared */
      SP_GC_ROOT(io);
      sp_PolyArray_push(out, sp_box_obj(io, SP_BUILTIN_IO));
    }
  }
  if (bad) sp_raise_cls("SocketError", "invalid fd in SCM_RIGHTS");
  return out;
}
static void sp_sock_push_cmsgs(sp_PolyArray *r, int family, void *ctl, size_t ctllen, sp_PolyArray *ios) {
  SP_GC_ROOT(r); SP_GC_ROOT(ios);
  int level, type, next = 0;
  const char *d;
  size_t n;
  for (void *at = NULL; sp_net_cmsg_next(ctl, ctllen, &at, &level, &type, &d, &n); ) {
    sp_PolyArray *row = sp_PolyArray_new();
    SP_GC_ROOT(row);
    sp_PolyArray_push(r, sp_box_poly_array(row));
    sp_PolyArray_push(row, sp_box_int(family));
    sp_PolyArray_push(row, sp_box_int(level));
    sp_PolyArray_push(row, sp_box_int(type));
    char *bytes = (char *)sp_str_from_bytes(d, n);
    sp_str_mark_binary(bytes);
    sp_PolyArray_push(row, sp_box_str_new(bytes));
    if (!ios || !sp_cmsg_is_rights(level, type)) { sp_PolyArray_push(row, sp_box_nil()); continue; }
    sp_PolyArray *mine = sp_PolyArray_new();
    SP_GC_ROOT(mine);
    sp_PolyArray_push(row, sp_box_poly_array(mine));
    for (; n >= sizeof(int); n -= sizeof(int)) sp_PolyArray_push(mine, sp_PolyArray_get(ios, next++));
  }
}
/* the flag of a control list cut short; WASI's sockets carry none */
#ifdef MSG_CTRUNC
#define SP_MSG_CTRUNC MSG_CTRUNC
#else
#define SP_MSG_CTRUNC 0
#endif
/* recvmsg(maxmesglen, flags, maxcontrollen) -> [message, sender Addrinfo,
   flags], or nil for a connection at its end. A negative length is nil's: it
   starts at 4096 bytes and, for a socket that keeps message boundaries,
   grows until the message fits -- the message is looked at with MSG_PEEK
   first and taken once it does, as CRuby reads it. Each try is one call that
   does not wait; a blocking read parks between them. When it would block and
   nonblock is set it raises, or with exc 0 answers nil and sets *wait.
   Each control message follows as [family, level, type, data, IOs or nil],
   of which the caller makes the Socket::AncillaryData. The descriptors one
   passes become IOs where rights asks for them, and are closed otherwise. */
sp_RbVal sp_sock_recvmsg(sp_File *f, sp_int maxdata, sp_int flags, sp_int maxctl, sp_bool rights,
                         sp_bool nonblock, sp_bool exc, sp_bool *wait) {SP_GC_ROOT(f);
  enum { FIRST_LEN = 4096, CTL_ROOM = 65536 };
  int fl = sp_sock_int_arg(flags), grow_data = maxdata < 0, grow_ctl = maxctl < 0;
  size_t dlen = grow_data ? FIRST_LEN : (size_t)maxdata, clen = grow_ctl ? FIRST_LEN : (size_t)maxctl;
  if (dlen > SP_IO_STR_MAX_LEN || clen > SP_IO_STR_MAX_LEN - 16)
    sp_raise_cls("NoMemoryError", "failed to allocate memory");
  *wait = 0;
  SP_IO_OPEN(f);
  int stype = 0;
  socklen_t sl = sizeof stype;
  int fd = fileno(sp_io_use(f));
  int held = sp_io_pending(f) > 0;
  int bad = !held && getsockopt(fd, SOL_SOCKET, SO_TYPE, &stype, &sl) != 0;
  { int e = errno; sp_io_unuse(f); errno = e; }
  if (held) sp_raise_cls("IOError", "recvmsg for buffered IO");
  if (bad) sp_sock_raise_errno("getsockopt(SO_TYPE)");
  int sizing = (grow_data || grow_ctl) && stype != SOCK_STREAM;
  double deadline = nonblock ? -1.0 : sp_io_deadline(f);
  int waits = 0;
  /* the collector's memory: the park below can raise, as in
     sp_sock_recvfrom_flags */
  char *buf = NULL, *ctl = NULL;
  SP_GC_ROOT_STR(buf);
  SP_GC_ROOT_STR(ctl);
  for (;;) {
    if (!buf) buf = sp_str_alloc(dlen ? dlen : 1);
    if (!ctl && clen) ctl = sp_str_alloc(clen + 16);
    void *cm = ctl ? (void *)(((uintptr_t)ctl + 15) & ~(uintptr_t)15) : NULL;   /* aligned for a cmsghdr */
    char addr[128];
    int port = 0, fam = AF_UNSPEC, rflags = 0;
    size_t got_ctl = clen;
    int peek = sizing || (fl & MSG_PEEK);
    FILE *fp = sp_io_try_use(f);
    if (!fp) sp_raise_cls("IOError", "stream closed in another thread");
    fd = fileno(fp);
#if defined(MSG_DONTWAIT) && !defined(_WIN32)
    ssize_t n = sp_net_recvmsg_now(fd, buf, dlen, fl | (sizing ? MSG_PEEK : 0) | MSG_DONTWAIT, cm, &got_ctl,
                                   &rflags, addr, (int)sizeof addr, &port, &fam);
    int e = errno;
#else
    int saved = sp_io_nb_begin(fd);
    ssize_t n = sp_net_recvmsg_now(fd, buf, dlen, fl | (sizing ? MSG_PEEK : 0), cm, &got_ctl,
                                   &rflags, addr, (int)sizeof addr, &port, &fam);
    int e = errno;
    sp_io_nb_end(fd, saved);
#endif
    int take = rights && !sizing && (n > 0 || (n == 0 && stype == SOCK_DGRAM));
    if (n >= 0 && !take) sp_net_close_rights(cm, got_ctl, peek);
    sp_io_unuse(f);
    if (n < 0) {
      errno = e;
      if (!sp_sock_would_block()) sp_sock_raise_errno("recvmsg(2)");
      if (nonblock) {
        if (exc) sp_sock_raise_wait(0, "recvmsg(2)");
        *wait = 1;
        return sp_box_nil();
      }
      sp_sock_msg_wait(f, POLLIN, deadline, &waits);
      continue;
    }
    if (n == 0 && stype != SOCK_DGRAM) return sp_box_nil();
    if (sizing) {
      int grown = 0;
      if (grow_data && (rflags & MSG_TRUNC)) {
        if (dlen > SP_IO_STR_MAX_LEN / 2) sp_raise_cls("ArgumentError", "max data length too big");
        dlen *= 2;
        buf = NULL;
        grown = 1;
      }
      /* (room left beside a truncated list is the descriptor limit's doing,
         which no longer buffer helps) */
      if (grow_ctl && (rflags & SP_MSG_CTRUNC) && !(clen > CTL_ROOM && got_ctl < clen - CTL_ROOM) &&
          clen <= SP_IO_STR_MAX_LEN / 4) {
        clen *= 2;
        ctl = NULL;
        grown = 1;
      }
      if (grown) continue;
      sizing = 0;
      /* it fits: take it, or look once more for the descriptors, which the
         tries above closed */
      if (rights || !(fl & MSG_PEEK)) continue;
    }
    sp_PolyArray *ios = NULL;
    SP_GC_ROOT(ios);
    if (take && got_ctl) ios = sp_sock_rights_ios(cm, got_ctl, peek);
    if ((size_t)n > dlen) n = (ssize_t)dlen;   /* MSG_TRUNC reports the real datagram size */
    sp_RbVal message = sp_box_obj(sp_String_from_cbinstr(buf, (int)n), SP_BUILTIN_STRBUF);
    SP_GC_ROOT_RBVAL(message);
    sp_PolyArray *r = sp_sock_recvfrom_pair(message, sp_sock_sender_addrinfo(fam, addr, port, port, stype));
    SP_GC_ROOT(r);
    sp_PolyArray_push(r, sp_box_int(rflags));
    if (got_ctl) sp_sock_push_cmsgs(r, sp_sock_own_family(f), cm, got_ctl, ios);
    return sp_box_poly_array(r);
  }
}
/* sendmsg(mesg, flags, dest_sockaddr, *controls) -> the bytes sent; sa is the
   packed destination, NULL for the connected peer, and ctls the level, type
   and data of each control message, three elements each. One that finds no room parks
   until there is, or with nonblock raises, or with exc 0 sets *wait. */
sp_int sp_sock_sendmsg(sp_File *f, const char *data, sp_int flags, const char *sa, sp_PolyArray *ctls,
                       sp_bool nonblock, sp_bool exc, sp_bool *wait) {SP_GC_ROOT(f);SP_GC_ROOT_STR(data);SP_GC_ROOT_STR(sa);SP_GC_ROOT(ctls);
  int fl = sp_sock_int_arg(flags), waits = 0;
  size_t len = sp_str_byte_len(data), salen = sa ? sp_str_byte_len(sa) : 0;
  *wait = 0;
  SP_IO_OPEN(f);
  char *room = NULL;
  SP_GC_ROOT_STR(room);
  void *ctl = NULL;
  size_t clen = 0;
  /* (one String may be the data of many controls: the sum can pass a 32-bit size_t, and a String's limit) */
  const size_t most = SP_IO_STR_MAX_LEN - 64;
  for (sp_int i = 0; ctls && i + 2 < ctls->len; i += 3) {
    size_t dl = (size_t)sp_str_byte_len(sp_rbval_string_bytes(ctls->data[i + 2]));
    size_t one = dl < most - 64 ? sp_net_cmsg_put(NULL, 0, 0, NULL, dl) : most;
    if (one >= most - clen) sp_raise_cls("ArgumentError", "control data too big");
    clen += one;
  }
  int sent_rights = 0;
  if (clen) {
    room = sp_str_alloc(clen + 16);
    ctl = (void *)(((uintptr_t)room + 15) & ~(uintptr_t)15);   /* aligned for a cmsghdr */
    char *w = ctl;
    for (sp_int i = 0; i + 2 < ctls->len; i += 3) {
      int level = (int)ctls->data[i].v.i, type = (int)ctls->data[i + 1].v.i;
      if (sp_cmsg_is_rights(level, type)) sent_rights = 1;
      const char *d = sp_rbval_string_bytes(ctls->data[i + 2]);
      w += sp_net_cmsg_put(w, level, type, d, (size_t)sp_str_byte_len(d));
    }
  }
  else if (ctls && ctls->len) sp_raise_cls("NotImplementedError", "control message for sendmsg is unimplemented");
  if (sent_rights) {
    sp_io_nb_lock();
    sp_io_child_fds_given();
    sp_io_nb_unlock();
  }
  double deadline = nonblock ? -1.0 : sp_io_deadline(f);
  for (;;) {
    FILE *fp = sp_io_try_use(f);
    if (!fp) sp_raise_cls("IOError", "stream closed in another thread");
    int fd = fileno(fp);
#if defined(MSG_DONTWAIT) && !defined(_WIN32)
    ssize_t n = sp_net_sendmsg_now(fd, data, len, fl | MSG_DONTWAIT, sa, salen, ctl, clen);
    int e = errno;
#else
    int saved = sp_io_nb_begin(fd);
    ssize_t n = sp_net_sendmsg_now(fd, data, len, fl, sa, salen, ctl, clen);
    int e = errno;
    sp_io_nb_end(fd, saved);
#endif
    sp_io_unuse(f);
    if (n >= 0) return (sp_int)n;
    errno = e;
    if (!sp_sock_would_block()) sp_sock_raise_errno("sendmsg(2)");
    if (nonblock) {
      if (exc) sp_sock_raise_wait(1, "sendmsg(2)");
      *wait = 1;
      return 0;
    }
    if (!waits) {
      /* another thread may change the Strings while this one is parked */
      data = sp_str_from_bytes(data, len);
      if (sa) sa = sp_str_from_bytes(sa, salen);
    }
    sp_sock_msg_wait(f, POLLOUT, deadline, &waits);
  }
}
/* write_nonblock -> the byte count, or nil when it would block.
   Paired like sp_File_write: the _bin entry sizes with the header length and
   is emitted only for a String value; this one stays strlen for a typed
   operand that is not a String, converted with to_s (static class/symbol
   names carry no marker byte). A poly operand takes the _poly entry, or
   the _n entry once converted, which keep its bytes past a NUL. */
static sp_oint sp_sock_write_nb_len(sp_File *f, const char *data, size_t len, sp_bool exc) {SP_GC_ROOT(f);SP_GC_ROOT_STR(data);
  ssize_t n = -1;
  int we = 0;
  int fd = sp_io_fd_use(f);
  int did_nb = 0;
#if defined(__linux__) && defined(MSG_DONTWAIT)
  /* Linux honours MSG_DONTWAIT on send(2) even on a blocking socket (Darwin
     and the BSDs ignore it and sleep when the send buffer is full), so a
     SOCK_STREAM / SOCK_DGRAM write_nonblock avoids the sp_io_nb lock and
     fcntl round-trip. SOCK_SEQPACKET keeps write(2) so Linux sets MSG_EOR. */
  if ((f->is_sock || f->own_buf == SP_OWN_SOCK) && sp_sock_wstream(f, fd) <= 2) {
    do { n = send(fd, data ? data : "", len, MSG_DONTWAIT); } while (n < 0 && errno == EINTR);
    we = errno;
    if (n >= 0 || we != ENOTSOCK) did_nb = 1;
  }
#endif
  if (!did_nb && f->own_buf == SP_OWN_SOCK) {
    /* Connected stream sockets with their own read buffer keep O_NONBLOCK set
       (until a child spawn, fcntl F_SETFL, or ioctl FIONBIO clears it, which
       takes the writer lock and bumps sp_io_nb_clear_gen before releasing it).
       Taking our own reader stripe prevents a concurrent writer from clearing
       O_NONBLOCK mid-write without contending across workers. */
#ifdef SP_THREADS
    int stripe = sp_io_nb_rdlock();
#endif
    if (sp_io_own_nb_locked(f, fd)) {
      do { n = write(fd, data ? data : "", len); } while (n < 0 && errno == EINTR);
      we = errno;
      did_nb = 1;
    }
#ifdef SP_THREADS
    sp_io_nb_rdunlock(stripe);
#endif
  }
  if (!did_nb) {
    int saved = sp_io_nb_begin(fd);
    do { n = write(fd, data ? data : "", len); } while (n < 0 && errno == EINTR);
    we = errno;
    sp_io_nb_end(fd, saved);
  }
  sp_io_fd_unuse(f);
  errno = we;
  if (n >= 0) return sp_oint_of((sp_int)n);
  if (sp_sock_would_block()) {
    if (!exc) return sp_oint_nil();
    sp_sock_raise_wait(1, "write");
  }
  sp_io_raise_path_errno(f, "io_write_nonblock");
}
sp_oint sp_sock_write_nb(sp_File *f, const char *data, sp_bool exc) {SP_GC_ROOT(f);SP_GC_ROOT_STR(data);
  sp_io_check_writable(f);
  return sp_sock_write_nb_len(f, data, data ? strlen(data) : 0, exc);
}
sp_oint sp_sock_write_nb_n(sp_File *f, const char *data, size_t len, sp_bool exc) {SP_GC_ROOT(f);SP_GC_ROOT_STR(data);
  sp_io_check_writable(f);
  return sp_sock_write_nb_len(f, data, len, exc);
}
sp_oint sp_sock_write_nb_poly(sp_File *f, sp_RbVal v, sp_bool exc) {SP_GC_ROOT(f);SP_GC_ROOT_RBVAL(v);
  size_t n;
  const char *text = sp_poly_to_s_bytes(v, &n);
  sp_io_check_writable(f);
  return sp_sock_write_nb_len(f, text, n, exc);
}
sp_oint sp_sock_write_nb_bin(sp_File *f, const char *data, sp_bool exc) {SP_GC_ROOT(f);SP_GC_ROOT_STR(data);
  sp_io_check_writable(f);
  return sp_sock_write_nb_len(f, data, data ? sp_str_byte_len(data) : 0, exc);
}
/* connect_nonblock: an in-flight connect is IO::EINPROGRESSWaitWritable. */
sp_oint sp_sock_connect_nb(sp_File *f, const char *host, sp_int port, sp_bool exc) {SP_GC_ROOT(f);SP_GC_ROOT_STR(host);
  sp_sock_nb_prepare(f, "connect_nonblock");
  struct sockaddr_storage at;
  int len = sp_sock_udp_addr(f, host, port, &at);
  int rc = -1;
  if (len >= 0) {
    int fd = sp_io_fd_use(f);
    int saved = sp_io_nb_begin(fd);
    rc = connect(fd, (const struct sockaddr *)&at, (socklen_t)len);    /* non-blocking: no wait */
    int ce = errno;
    sp_io_nb_end(fd, saved);
    sp_io_fd_unuse(f);
    errno = ce;
  }
  if (rc == 0) return sp_oint_of(0);
  sp_sock_raise_if_unresolved("getaddrinfo");
  if (errno == EINPROGRESS) {
    if (!exc) return sp_oint_nil();
    sp_raise_cls("IO::EINPROGRESSWaitWritable", "operation in progress - connect(2) would block");
  }
  /* already connected is 0 only under exception: false, as in CRuby */
  if (errno == EISCONN && !exc) return sp_oint_of(0);
  sp_sock_raise_errno_host_port("connect(2)", host, port);
}
/* connect_nonblock(sockaddr). The peer is already resolved into a packed
   struct sockaddr (the binary String returned by Socket.sockaddr_in or
   #to_sockaddr on an Addrinfo). connect(2) takes the raw bytes; we just
   pass them through -- from an aligned copy. The GC String's data pointer
   carries no alignment promise, and netstacks may require one: lwIP's
   connect guard (IS_SOCK_ADDR_ALIGNED, MEM_ALIGNMENT=4) silently rejects
   an unaligned address with ERR_ARG -> EIO before any packet is sent
   (observed on ESP32: every 1-arg connect from a freshly allocated
   String failed in microseconds while bind() -- which passes the
   resolver's own aligned addrinfo buffer -- worked). Copy through a
   maximally-aligned local, sized for sockaddr_storage. Same nonblocking
   lifecycle as sp_sock_connect_nb. */
sp_oint sp_sock_connect_nb_sa(sp_File *f, const char *sa, sp_int salen, sp_bool exc) {SP_GC_ROOT(f);SP_GC_ROOT_STR(sa);
  /* sp_sock_nb_prepare runs first: it checks the closed-socket and
     wrong-class guards and raises the matching exception (e.g. IOError
     "closed stream") before we touch the address. The sa/salen guard
     comes after, sets errno = EINVAL, and routes through the same
     errno->raise path every other socket op uses. */
  sp_sock_nb_prepare(f, "connect_nonblock");
  if (!sa || salen <= 0) {
    errno = EINVAL;
    sp_sock_raise_errno_sa("connect(2)", sa, salen);
  }
  if (salen > (sp_int)sizeof(struct sockaddr_storage)) {
    errno = EINVAL;
    sp_sock_raise_errno_sa("connect(2)", sa, salen);
  }
  struct sockaddr_storage aligned_sa;
  memcpy(&aligned_sa, sa, (size_t)salen);
  int fd = sp_io_fd_use(f);
  int saved = sp_io_nb_begin(fd);
  int rc = connect(fd, (const struct sockaddr *)&aligned_sa, (socklen_t)salen);   /* non-blocking: no wait */
  int ce = errno;
  sp_io_nb_end(fd, saved);
  sp_io_fd_unuse(f);
  errno = ce;
  if (rc == 0) return sp_oint_of(0);
  /* Only EINPROGRESS is the wait: a connect still in flight answers
     EALREADY, which CRuby raises as Errno::EALREADY in both modes. */
  if (errno == EINPROGRESS) {
    if (!exc) return sp_oint_nil();
    sp_raise_cls("IO::EINPROGRESSWaitWritable", "operation in progress - connect(2) would block");
  }
  /* Already connected answers 0 under exception: false and raises
     Errno::EISCONN otherwise, as CRuby's sock_connect_nonblock does. */
  if (errno == EISCONN && !exc) return sp_oint_of(0);
  sp_sock_raise_errno_sa("connect(2)", sa, salen);
  return sp_oint_of(-1);
}

/* The accept of TCPServer#accept and #sysaccept: one accept(2) that does not wait first, as CRuby's does,
   so a socket that is not listening raises at once (EINVAL, EOPNOTSUPP),
   where the readable park never ends on it. Without a pending connection,
   park cooperatively -- a blocking accept would stall the whole green-thread
   scheduler -- then answer the new descriptor. Only a socket handle answers
   the method. */
static int sp_sock_accept_fd(sp_File *f, const char *method) {SP_GC_ROOT(f);
  extern int sp_net_accept_unless(int sfd, const unsigned char *cancel);
  if (!f || !f->is_sock)
    sp_raise_cls("NoMethodError",
                 sp_sprintf("undefined method '%s' for an instance of %s", method, sp_io_kind_name(f)));
  SP_IO_OPEN(f);
  SP_STACK_ASK(2048);
  for (;;) {
    int lfd = fileno(sp_io_use(f));
    int fd = sp_sock_try_accept(lfd);
    int e = errno;
    sp_io_unuse(f);
    if (fd >= 0) return fd;
    errno = e;
    if (!sp_sock_would_block()) sp_sock_raise_errno("accept(2)");
    if (SP_LIKELY(!SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE))) break;
    /* Another acceptor can take the connection first. Retry the
       nonblocking accept so the next wait also observes IO#timeout. */
    sp_io_wait_deadline_as(f, POLLIN, sp_io_deadline(f), SP_SOCK_TIMED_OUT);
  }
  sp_io_wait_readable_probe(f, 0);
  /* the one use that spans a park: another acceptor can take the pending
     connection first, and the accept then waits for the next one, a wait
     the close cancels */
  int afd = fileno(sp_io_use(f)), parked = 0;
  for (unsigned int u = SP_ATOMIC_LOAD(&f->uses, __ATOMIC_RELAXED);
       (u & SP_IO_PARKED_MASK) != SP_IO_PARKED_MASK;)
    if (SP_ATOMIC_CAS(&f->uses, &u, u + SP_IO_PARKED_ONE, 1, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) { parked = 1; break; }
  int fd = sp_net_accept_unless(afd, &f->closed);
  { int e = errno;
    if (parked) SP_ATOMIC_SUB_FETCH(&f->uses, SP_IO_PARKED_ONE, __ATOMIC_ACQ_REL);
    sp_io_unuse(f); errno = e; }
  if (fd < 0 && SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) sp_raise_cls("IOError", "stream closed in another thread");
  if (fd < 0) sp_sock_raise_errno("accept(2)");
  return fd;
}
sp_File *sp_sock_accept(sp_File *f) {SP_GC_ROOT(f);
  int fd = sp_sock_accept_fd(f, "accept");
  return sp_io_fdopen_sock(fd, sp_sock_accepted_kind(f));
}
/* sysaccept: the connection's descriptor alone, which the caller owns, and
   for a Socket the pair [descriptor, Addrinfo] */
sp_int sp_sock_sysaccept(sp_File *f) {SP_GC_ROOT(f);
  return sp_sock_accept_fd(f, "sysaccept");
}
typedef struct { int fd; sp_PolyArray *pair; } SpSysaccepted;
static void sp_sock_sysaccept_pair(void *ctx) {
  SpSysaccepted *r = ctx;
  sp_PolyArray_push(r->pair, sp_box_int(r->fd));
  sp_PolyArray_push(r->pair, sp_sock_peer_addrinfo(r->fd));
}
sp_RbVal sp_sock_sysaccept_answer(sp_File *f) {SP_GC_ROOT(f);
  SpSysaccepted r = { -1, NULL };
  SP_GC_ROOT(r.pair);
  if (strcmp(sp_io_kind_name(f), "Socket") != 0) return sp_box_int(sp_sock_accept_fd(f, "sysaccept"));
  r.pair = sp_PolyArray_new();
  r.fd = sp_sock_accept_fd(f, "sysaccept");
  /* (nothing owns the descriptor before the caller has the pair: a raise out of an allocation closes it) */
  sp_exc_guard_state st;
  if (sp_exc_call_guarded(sp_sock_sysaccept_pair, &r, &st)) {
    close(r.fd);
    sp_exc_replay(&st);
  }
  return sp_box_poly_array(r.pair);
}

/* A TCP or UDP socket's #inspect with its own end's address, as CRuby's
   IPSocket#inspect: "#<TCPSocket:fd 5, AF_INET, 127.0.0.1, 80>" */
static const char *sp_sock_ip_inspect(const char *cls, int fd) {
  extern int sp_net_sock_ip(int fd, int peer, char *ipbuf, int cap);
  char ip[128];
  int port = sp_net_sock_ip(fd, 0, ip, (int)sizeof ip);
  if (port < 0) return sp_sprintf("#<%s:fd %d>", cls, fd);
  return sp_sprintf("#<%s:fd %d, %s, %s, %d>", cls, fd, strchr(ip, ':') ? "AF_INET6" : "AF_INET", ip, port);
}
/* `#<File:/etc/passwd>` for a path-backed handle, `#<IO:<STDOUT>>` for a
   standard stream. The path is what tells the two apart, the same way #class
   renders them (a stream's path is bracketed). A socket has its own class. */
const char *sp_File_inspect(sp_File *f) {SP_GC_ROOT(f);
  /* A NULL handle IS nil -- the readiness family answers one on timeout -- so
     it inspects as nil, the way sp_io_kind_name already names it NilClass. It
     rendered as a closed IO instead, which reads wrong in a puts even though
     nil? and truthiness were right (#4316). A handle that is merely CLOSED is
     a different thing and keeps its own rendering below. */
  if (!f) return SPL("nil");
  const char *stat = sp_stat_inspect(f);
  if (stat) return stat;
  const char *p = f->path ? f->path : "";
  const char *cls = sp_io_kind_name(f);
  const int named = p[0] || f->is_file == 2;
  if (!f->fp || f->closed) return named ? sp_sprintf("#<%s:%s (closed)>", cls, p)
                          : sp_sprintf("#<%s:(closed)>", cls);
  /* a pipe end or a wrapped descriptor has no path: CRuby names the fd,
     read with a use held, as a close in another thread releases the FILE */
  if (!named) {
    FILE *fp = sp_io_try_use(f);
    if (!fp) return sp_sprintf("#<%s:(closed)>", cls);
    int fd = fileno(fp);
    const char *s = f->is_sock && (strncmp(cls, "TCP", 3) == 0 || strncmp(cls, "UDP", 3) == 0)
                  ? sp_sock_ip_inspect(cls, fd) : sp_sprintf("#<%s:fd %d>", cls, fd);
    sp_io_unuse(f);
    return s;
  }
  return sp_sprintf("#<%s:%s>", cls, p);
}

/* One puts line as one write: the text and its newline in one buffer, so the
   line of another thread's puts on the same unbuffered stream ($stderr) does
   not land between the text and the newline. */
static void sp_File_puts_n(sp_File *f, const char *s, size_t n) {
  sp_io_check_writable(f);
  /* (a zero in front of the stack buffer: the write roots it as a String,
     whose mark reads that byte) */
  char small[257], *line = (char *)s, *big = NULL;
  small[0] = 0;
  SP_GC_ROOT_STR(big);
  size_t len = n;
  if (n == 0 || s[n - 1] != '\n') {
    /* a long line in a collected String, so a write that raises leaks nothing */
    if (n >= sizeof small - 1) big = sp_str_alloc(n + 1);
    line = big ? big : small + 1;
    memcpy(line, s, n);
    line[n] = '\n';
    len = n + 1;
  }
  /* as IO#write writes: a socket, a sync pipe and stderr park while full */
  sp_File_write_len(f, line, len);
}
void sp_File_puts(sp_File *f, const char *s) {SP_GC_ROOT(f);SP_GC_ROOT_STR(s);
  if (!s) { SP_IO_OPEN(f); return; }
  sp_File_puts_n(f, s, strlen(s));
}
/* Binary-safe puts, the pair of sp_File_write_bin: sizes the operand with the
   header length, so an embedded NUL reaches the descriptor and the trailing
   newline is decided by the real last byte. Reads s[-1], so it is for
   CODEGEN-emitted String values only -- the emitter picks it exactly where
   the write arm picks sp_File_write_bin. */
void sp_File_puts_bin(sp_File *f, const char *s) {SP_GC_ROOT(f);SP_GC_ROOT_STR(s);
  /* a nil String arrives as NULL and prints as `puts nil` does: a newline */
  if (!s) { sp_File_puts_n(f, "", 0); return; }
  sp_File_puts_n(f, s, sp_str_byte_len(s));
}

/* IO#putc's one byte, written as IO#write writes it: a full pipe or socket
   parks the thread (sp_File_write_len). */
void sp_File_put_byte(sp_File *f, int c) {SP_GC_ROOT(f);
  /* the write roots its buffer as a String, whose mark reads the byte in
     front of it: a zero there is no String header */
  char b[2] = { 0, (char)c };
  /* (a handle open for reading alone is IOError, as IO#write's is, not the descriptor's EBADF) */
  sp_io_check_writable(f);
  sp_File_write_len(f, b + 1, 1);
}
void sp_File_put_char(sp_File *f, const char *s, size_t len) {
  sp_io_check_writable(f);
  sp_File_write_len(f, s, sp_str_putc_len(s, len));
}
void sp_File_print(sp_File *f, const char *s) {SP_GC_ROOT(f);SP_GC_ROOT_STR(s);
  if (!s || !s[0]) return;
  sp_io_check_writable(f);
  sp_File_write_len(f, s, strlen(s));
}

sp_int sp_File_flush(sp_File *f) {
  SP_IO_OPEN(f);
#if !SP_IO_STDIO_WBUF_READABLE
  /* beside another thread's large write (sp_io_write_whole) nothing is held to flush, as in CRuby */
  if (SP_UNLIKELY(SP_ATOMIC_LOAD(&f->wwhole, __ATOMIC_ACQUIRE)) && SP_ATOMIC_LOAD(&f->wlen, __ATOMIC_ACQUIRE) == 0) return 0;
#endif
  if (sp_io_wbuf_has_work(f) || (!f->own_buf && sp_io_write_parks(f))) {
    sp_io_flush_pending(f);
    return 0;
  }
  /* a flush that fails raises as the write would (EPIPE: the pipe's reader
     is gone), as CRuby's IO#flush does; a handle open for reading alone
     has nothing to flush and answers EBADF on some libcs */
  int r = fflush(sp_io_enter(f));
  sp_io_leave(f);
  if (r != 0 && errno != EBADF) sp_io_write_stopped(f);
  sp_io_read_settle(f);   /* (fflush does it in glibc, not in BSD stdio) */
  return 0;
}
/* A flush of a handle that writes, as CRuby makes one before a flock. */
void sp_io_flush_writable(sp_File *f) { SP_GC_ROOT(f); if (sp_io_mode_allows(f, 1)) sp_File_flush(f); }

sp_bool sp_File_eof_p(sp_File *f) {
  sp_io_check_readable(f);
  if (!sp_io_wait_readable(f)) return TRUE;
  int c = sp_io_getc(f);
  if (c == EOF) return TRUE;
  sp_io_ungetc(f, c);
  return FALSE;
}

sp_int sp_File_seek(sp_File *f, sp_int off, sp_int whence) {
  SP_IO_OPEN(f);
  /* whence uses the Ruby IO::SEEK_* values (0/1/2), mapped explicitly so we
     never depend on the platform's SEEK_SET/CUR/END numbering. fseeko/ftello
     take off_t rather than fseek's long, so offsets past 2GB survive even
     where long is 32-bit. */
  int w = (whence == 0) ? SEEK_SET : (whence == 1) ? SEEK_CUR : (whence == 2) ? SEEK_END : -1;
#ifdef SEEK_DATA
  /* (these two are the system's own numbers, which differ between systems, and not every fseeko takes them) */
  if (whence == SEEK_DATA || whence == SEEK_HOLE) {
    sp_io_write_settle(f);
    off_t at = lseek(sp_io_fd_use(f), (off_t)off, (int)whence);
    int e = errno;
    sp_io_fd_unuse(f);
    errno = e;
    if (at < 0) sp_file_raise_errno("rb_io_seek", f->path ? f->path : "");
    off = (sp_int)at;
    w = SEEK_SET;
  }
#endif
  /* a refused seek is the descriptor's error, not a -1 return: a negative
     absolute offset is Errno::EINVAL in CRuby, and a caller that rescues
     Errno read the -1 as a successful seek (#4623); so is a whence that
     names no position */
  if (w == -1) { errno = EINVAL; sp_file_raise_errno("rb_io_seek", f->path ? f->path : ""); }
  if (sp_io_seek(f, (off_t)off, w) != 0) sp_file_raise_errno("rb_io_seek", f->path ? f->path : "");
  return 0;
}

static off_t sp_io_tell_used(sp_File *f) {
  /* below 0 when ungetc put back more than was read, as in CRuby, where ftello has no answer */
  if (!f->own_buf) {   /* (stdio can have an offset from before a syswrite or a read of the descriptor) */
    /* what is read ahead goes back to the descriptor, so a sysread after it starts there */
    const off_t held = (off_t)(sp_io_pending(f) + sp_io_behind_backup(f->fp));
    off_t at = lseek(fileno(f->fp), -held, SEEK_CUR);
    if (at >= 0) {
      if (held || sp_io_in_backup(f->fp)) sp_io_read_drop(f->fp);
      return at;
    }
    at = lseek(fileno(f->fp), 0, SEEK_CUR);
    if (at >= 0) return at - held;
  }
  return ftello(f->fp);
}
sp_int sp_File_tell(sp_File *f) {
  SP_IO_OPEN(f);
  sp_io_write_settle(f);   /* (where a write in append mode goes is known once it is out) */
  sp_io_use(f);
  const off_t at = sp_io_tell_used(f);
  sp_io_unuse(f);
  return (sp_int)at;
}

sp_int sp_File_rewind(sp_File *f) {
  SP_IO_OPEN(f);
  if (sp_io_seek(f, 0, SEEK_SET) != 0) {   /* (a pipe: no error, as rewind(3) has none) */
    clearerr(sp_io_use(f));
    sp_io_unuse(f);
  }
  return 0;
}

/* ---- File metadata predicates ----
   libc / WinAPI only, no spinel-string allocation and no shared mutable
   state, so they live here rather than inline in spinel_rt.h. */
sp_bool sp_file_directory(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

sp_bool sp_file_file(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

sp_bool sp_file_symlink(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && lstat(path, &st) == 0 && S_ISLNK(st.st_mode);
}

/* map errno to the matching Errno:: class (see sp_io.h) */
SP_NORETURN void sp_file_raise_errno(const char *op, const char *path) {SP_GC_ROOT_STR(op);SP_GC_ROOT_STR(path);
  int e = errno;   /* read once, before the formatting can touch it */
  /* the SIGPIPE of the failed write was recorded on the way out of write(2):
     its trap proc runs here, before the raise, as CRuby runs it in the write,
     and a proc that raises raises in place of Errno::EPIPE */
  if (e == EPIPE) { extern void sp_sig_after_wait(void); sp_sig_after_wait(); }
  sp_raise_cls(sp_errno_class_name(e),
               sp_sprintf("%s @ %s - %s", strerror(e), op, path ? path : ""));
}

int sp_io_read_errno(sp_File *f) {
  FILE *fp = f->fp;
  if (!fp || !ferror(fp)) return 0;
  int e = errno;
  clearerr(fp);
  return (e == EAGAIN || e == EWOULDBLOCK || e == EINTR) ? 0 : e;
}

SP_NORETURN void sp_io_raise_read_error(sp_File *f, int e, int fillbuf) {SP_GC_ROOT(f);
  const char *msg;
  if (fillbuf) {
    /* the number read with a use held, as the close of another thread
       releases the FILE */
    FILE *fp = sp_io_try_use(f);
    int fd = fp ? fileno(fp) : -1;
    if (fp) sp_io_unuse(f);
    msg = sp_sprintf("%s @ io_fillbuf - fd:%d %s", strerror(e), fd, f->path ? f->path : "");
  }
  else if (f->path) msg = sp_sprintf("%s @ io_fread - %s", strerror(e), f->path);
  else msg = sp_sprintf("%s", strerror(e));
  sp_raise_cls(sp_errno_class_name(e), msg);
}

static SP_NORETURN void sp_io_raise_write(sp_File *f, int e) {
  errno = e;
  sp_file_raise_errno("write", f->path && f->path[0] ? f->path : "pipe");
}

#ifdef __APPLE__
/* A named FIFO polls writable with less than PIPE_BUF bytes of room, where a
   blocking write(2) sleeps holding the worker the reader is pinned to, and
   kevent does not report a FIFO whose reader has gone. So IO.copy_stream with
   a length writes one non-blocking and tries again after a pause. A piece of
   PIPE_BUF bytes or less goes whole or not at all; a longer one is halved
   until it fits. */
static ssize_t sp_io_fifo_write(int fd, const char *s, size_t n) {
  int whole = n <= PIPE_BUF;
  sp_io_nb_lock();
  int fl = fcntl(fd, F_GETFL);
  if (fl >= 0 && !(fl & O_NONBLOCK)) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
  ssize_t put;
  do { put = write(fd, s, n); }
  while (put < 0 && (errno == EINTR || (errno == EAGAIN && !whole && (n /= 2) > 0)));
  int e = errno;
  if (fl >= 0 && !(fl & O_NONBLOCK)) fcntl(fd, F_SETFL, fl);
  sp_io_nb_unlock();
  errno = e;
  return put;
}

static void sp_io_fifo_send(sp_File *f, const char *s, size_t n, size_t *sent_out) {
  /* s may be a raw malloc'd wbuf (no sp_str_hdr at s[-1]); GC-heap callers
     (sp_io_copy_write, sp_io_flush_pending) root their own strings. */
  SP_GC_ROOT(f);
  double deadline = sp_io_deadline(f);
  int tries = 0;
  for (size_t off = 0; off < n;) {
    FILE *fp = sp_io_use(f);
    ssize_t put = sp_io_fifo_write(fileno(fp), s + off, n - off);
    int e = errno;
    sp_io_unuse(f);
    if (put > 0) {
      off += (size_t)put;
      if (sent_out) *sent_out = off;
      tries = 0;
      deadline = sp_io_deadline(f);
      continue;
    }
    if (put < 0 && e != EAGAIN) sp_io_raise_write(f, e);
    if (deadline >= 0.0 && sp_io_monotonic() >= deadline)
      sp_raise_cls("IO::TimeoutError", "Blocking operation timed out!");
    /* a reader that keeps up is only yielded to; one that does not is
       waited for in longer steps, up to 10 ms */
#ifdef SP_THREADS
    extern void sp_Thread_pass(void);
    extern void sp_sched_sleep(double seconds);
    if (tries < 1) sp_Thread_pass();
    else sp_sched_sleep(tries < 16 ? 0.00005 * tries : 0.01);
#else
    extern void sp_Thread_pass(void);
    sp_Thread_pass();
    if (tries >= 1) (void)SP_SIG_BLOCKING(poll(NULL, 0, 1));
#endif
    if (tries < 16) tries++;
    if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED))
      sp_raise_cls("IOError", "stream closed in another thread");
  }
}
#endif

/* All n bytes of IO.copy_stream with a length to a pipe, a socket or a
   device, waiting for room off the worker */
static void sp_io_copy_send_tracked(sp_File *f, const char *s, size_t n, size_t *sent_out) {
#ifdef __APPLE__
  FILE *fp = sp_io_use(f);
  int fifo = sp_io_named_fifo(fileno(fp));
  sp_io_unuse(f);
  if (fifo) { sp_io_fifo_send(f, s, n, sent_out); return; }
#endif
  sp_sock_write_tracked(f, s, n, "write", sent_out);
}
static void sp_io_copy_send(sp_File *f, const char *s, size_t n) {
  sp_io_copy_send_tracked(f, s, n, NULL);
}

typedef struct {
  sp_File *f;
  const char *s;
  size_t n;
  size_t sent;
} sp_io_flush_send_ctx;

static void sp_io_flush_send_run(void *p) {
  sp_io_flush_send_ctx *c = (sp_io_flush_send_ctx *)p;
  sp_io_copy_send_tracked(c->f, c->s, c->n, &c->sent);
}

/* Opaque-FILE fallback (e.g. musl where sp_io_output returns len > 0 with
   base == NULL): retry fflush across writable parks while honoring f's
   timeout so a full pipe or socket does not fail with EAGAIN or stall the
   worker. */
static void sp_io_flush_opaque(sp_File *f) {
  SP_GC_ROOT(f);
  double deadline = sp_io_deadline(f);
  for (;;) {
    FILE *fp = sp_io_use(f);
    flockfile(fp);
    const char *base;
    size_t now = sp_io_output(fp, &base);
    int nb = now ? sp_io_nb_now_fd(f, fileno(fp)) : 1;
    funlockfile(fp);
    sp_io_unuse(f);
    if (!now) return;
    if (!nb) sp_io_write_wait(f, deadline);
    fp = sp_io_use(f);
    flockfile(fp);
    now = sp_io_output(fp, &base);
    int r = now ? fflush(fp) : 0;
    int err = r != 0 ? errno : 0;
    if (r != 0) clearerr(fp);
    size_t after = r != 0 ? sp_io_output(fp, &base) : 0;
    funlockfile(fp);
    sp_io_unuse(f);
    if (!now || r == 0 || err == EBADF) return;
    if (err == EINTR) continue;
    if (err == EAGAIN || err == EWOULDBLOCK) {
      if (after < now) deadline = sp_io_deadline(f);
      sp_io_write_wait(f, deadline);
      continue;
    }
    sp_io_raise_write(f, err);
  }
}

static void sp_io_flush_pending_owned(void *p) {
  sp_File *f = (sp_File *)p;
  SP_GC_ROOT(f);
  size_t wlen = 0;
  char *wb = sp_io_wbuf_take(f, &wlen);
  if (wb) {
    sp_io_flush_send_ctx ctx = { f, wb, wlen, 0 };
    sp_exc_guard_state st;
    if (sp_exc_call_guarded(sp_io_flush_send_run, &ctx, &st)) {
      if (ctx.sent < ctx.n && !SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED))
        sp_io_wbuf_prepend(f, wb + ctx.sent, ctx.n - ctx.sent);
      free(wb);
      sp_exc_replay(&st);
    }
    free(wb);
  }
  if (f->own_buf) return;
  int regular = !sp_io_parkable(f);
  const char *base;
  /* a use around each look at the stream: a close on another thread cannot
     free it then, and it is dropped before a raise */
  FILE *fp = sp_io_try_use(f);
  if (!fp) sp_raise_cls("IOError", "stream closed in another thread");
  size_t len = sp_io_output(fp, &base);
  if (!len) {
    sp_io_unuse(f);
    return;
  }
  if (regular) {
    int e = 0;
    if (fflush(fp) != 0) {
      e = errno;
      clearerr(fp);
    }
    sp_io_unuse(f);
    if (e && e != EBADF) sp_io_raise_write(f, e);
    return;
  }
  if (!base) {
    sp_io_unuse(f);
    sp_io_flush_opaque(f);
    return;
  }
  sp_io_unuse(f);
  char *copy = NULL; SP_GC_ROOT_STR(copy);
  for (int taken = 0; !taken;) {
    copy = sp_str_alloc(len);
    fp = sp_io_try_use(f);
    if (!fp) sp_raise_cls("IOError", "stream closed in another thread");
    flockfile(fp);
    size_t now = sp_io_output(fp, &base);
    if (now <= len) {
      if (now) memcpy(copy, base, now);
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
      fpurge(fp);
#elif !defined(_WIN32)
      __fpurge(fp);
#endif
      taken = 1;
    }
    funlockfile(fp);
    sp_io_unuse(f);
    len = now;
  }
  if (!len) return;
  sp_io_flush_send_ctx ctx = { f, copy, len, 0 };
  sp_exc_guard_state st;
  if (sp_exc_call_guarded(sp_io_flush_send_run, &ctx, &st)) {
    if (ctx.sent < ctx.n && !SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED))
      sp_io_wbuf_prepend(f, copy + ctx.sent, ctx.n - ctx.sent);
    sp_exc_replay(&st);
  }
}

void sp_io_flush_pending(sp_File *f) {
  SP_GC_ROOT(f);
  /* Fast path when nothing is retained or in flight: avoid taking wflush_owner
     if stdio also has no pending output. */
  if (!sp_io_wbuf_has_work(f) && sp_io_wactive_count(f) == 0) {
    if (f->own_buf) return;
    const char *base;
    FILE *fp = sp_io_use(f);
    size_t len = sp_io_output(fp, &base);
    sp_io_unuse(f);
    if (!len && !sp_io_wbuf_has_work(f) && sp_io_wactive_count(f) == 0) return;
  }
  int owned = sp_io_wflush_acquire(f);
  unsigned char prev_flushing = SP_ATOMIC_LOAD(&f->wflushing, __ATOMIC_RELAXED);
  SP_ATOMIC_STORE(&f->wflushing, 1, __ATOMIC_RELEASE);
  sp_exc_guard_state st;
  int raised = sp_exc_call_guarded(sp_io_flush_pending_owned, f, &st);
  SP_ATOMIC_STORE(&f->wflushing, prev_flushing, __ATOMIC_RELEASE);
  if (owned) sp_io_wflush_release(f);
  if (raised) sp_exc_replay(&st);
}

/* A regular file's stream set where its next byte goes or comes from, which
   is the descriptor's offset less the bytes stdio holds unread or pushed
   back. Counted from the descriptor, since a read(2) under the stream leaves
   the offset stdio remembers behind. Only a stream that reads needs it. All
   of it is under the stream's lock, so another thread's read or write does
   not come between. A source that has still to read the bytes held keeps them
   (SP_SEEK_BEFORE_READ), and after its reads it keeps a pushed-back byte
   (SP_SEEK_AFTER_READ, with took as sp_io_pushed_left has it). Answers how
   many bytes it holds. */
size_t sp_io_copy_seek(sp_File *f, int when, int took) {
  if (f->own_buf || sp_io_parkable(f) || !sp_io_mode_allows(f, 0)) return 0;
  FILE *fp = sp_io_hold(f);
  if (!fp) return 0;
  size_t held = 0;
  flockfile(fp);
  const char *base;
  int e = 0;
  if (sp_io_output(fp, &base) && fflush(fp) != 0) {
    e = errno;
    clearerr(fp);
  }
  off_t at = e ? -1 : lseek(fileno(fp), 0, SEEK_CUR);
  if (at >= 0) held = sp_io_pending(f) + sp_io_behind_backup(fp);
  if (at >= 0 && !(when == SP_SEEK_BEFORE_READ && held) &&
      !(when == SP_SEEK_AFTER_READ && sp_io_pushed_left(fp, took))) {
    off_t unread = (off_t)held;
    at = at > unread ? at - unread : 0;
    if (unread || sp_io_in_backup(fp)) {
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
      fpurge(fp);
#elif !defined(_WIN32)
      __fpurge(fp);
#endif
    }
#if defined(__FreeBSD__) || defined(__NetBSD__)
    /* a seek of a read-only stream reads ahead here, and fflush leaves the
       descriptor past what it read: move the descriptor without one */
    if (!sp_io_mode_allows(f, 1)) {
      sp_io_read_drop(fp);
      if (lseek(fileno(fp), at, SEEK_SET) < 0) e = errno;
    }
    else
#endif
    {
      /* the fflush makes glibc forget its remembered offset, so the seek
         reaches the descriptor */
      if (fflush(fp) != 0) clearerr(fp);
      if (fseeko(fp, at, SEEK_SET) != 0) {
        e = errno;
        clearerr(fp);
      }
      /* BSD stdio's seek may read ahead: the descriptor goes back */
      else if (fflush(fp) != 0) clearerr(fp);
    }
  }
  funlockfile(fp);
  sp_io_unuse(f);
  if (e && e != EBADF) sp_io_raise_write(f, e);
  return held;
}

/* a chunk through a regular file's stream, under the stream's lock as
   IO#write is; the rest of a write cut short follows */
static void sp_io_write_stdio(sp_File *f, const char *s, size_t n) {
  for (size_t off = 0; off < n;) {
    unsigned int wgen;
    for (;;) {
      if (SP_UNLIKELY(SP_ATOMIC_LOAD(&f->wflush_owner, __ATOMIC_ACQUIRE) != 0))
        sp_io_flush_pending(f);
      wgen = sp_io_wactive_enter(f);
      unsigned long long owner = SP_ATOMIC_LOAD(&f->wflush_owner, __ATOMIC_SEQ_CST);
      unsigned long long me = owner ? sp_io_cur_owner() : 0;
      if (SP_UNLIKELY(owner != 0 && owner != me)) {
        sp_io_wactive_leave(f, wgen);
        continue;
      }
      break;
    }
    FILE *fp = sp_io_try_use(f);
    if (!fp) {
      sp_io_wactive_leave(f, wgen);
      sp_raise_cls("IOError", "stream closed in another thread");
    }
    size_t put = fwrite(s + off, 1, n - off, fp);
    int e = put < n - off ? errno : 0;
    if (e) clearerr(fp);
    sp_io_unuse(f);
    sp_io_wactive_leave(f, wgen);
    off += put;
    if (e && e != EINTR && e != EAGAIN && e != EWOULDBLOCK) sp_io_raise_write(f, e);
  }
}

sp_int sp_io_copy_write(sp_File *f, const char *s, size_t n) {
  SP_GC_ROOT(f); SP_GC_ROOT_STR(s);
  if (sp_io_wbuf_has_work(f))
    sp_io_flush_pending(f);
  if (sp_io_write_parks(f) || sp_io_parkable(f)) sp_io_copy_send(f, s, n);
  else sp_io_write_stdio(f, s, n);
  return (sp_int)n;
}

/* Up to max of the bytes behind a backup buffer (sp_io_behind_backup), else
   NULL */
static const char *sp_io_read_behind(sp_File *f, size_t max) {
  SP_GC_ROOT(f);
  char *r = NULL; SP_GC_ROOT_STR(r);
  size_t cap = 0;
  for (;;) {
    FILE *fp = sp_io_use(f);
    /* one look and read under the stream's lock: another thread's read
       cannot take the bytes in between, so the fread stays in the buffer.
       Nothing under the lock allocates or raises. */
    flockfile(fp);
    size_t pending = sp_io_pending(f);
    size_t behind = pending ? 0 : sp_io_behind_backup(fp);
    size_t got = 0;
    if (behind && r) got = fread(r, 1, behind < cap ? behind : cap, fp);
    funlockfile(fp);
    sp_io_unuse(f);
    if (!behind) return NULL;
    if (got) {
      r[got] = 0;
      sp_str_set_len(r, got);
      sp_str_mark_binary(r);
      return r;
    }
    cap = behind < max ? behind : max;
    r = sp_str_alloc(cap);
  }
}

/* A regular file is read through its stream under the stream's lock, as
   IO#read(n) reads it, so Threads sharing a source get each byte once. A
   pipe, a socket or a device answers what it has, as readpartial does. */
const char *sp_io_copy_read(sp_File *f, size_t max) {
  SP_GC_ROOT(f);
  sp_io_check_readable(f);
  if (f->own_buf) return sp_File_readpartial_or_nil(f, (sp_int)max);
  if (sp_io_parkable(f)) {
    sp_io_flush_pending(f);
    const char *held = sp_io_read_behind(f, max);
    return held ? held : sp_File_readpartial_or_nil(f, (sp_int)max);
  }
  char *r = sp_str_alloc(max); SP_GC_ROOT_STR(r);
  FILE *fp = sp_io_use(f);
  /* a regular file's read does not wait: no SP_SIG_BLOCKING, so no default
     signal is raised with the use and the lock held */
  flockfile(fp);
  const char *base;
  int e = 0;
  if (sp_io_output(fp, &base) && fflush(fp) != 0) {
    e = errno;
    clearerr(fp);
  }
  size_t got = 0;
  while (!e && got < max) {
    sp_io_clear_stale(fp);
    got += fread(r + got, 1, max - got, fp);
    if (got == max || !ferror(fp)) break;
    /* a signal cut the read short: the source has not ended */
    int err = errno;
    clearerr(fp);
    if (err == EAGAIN || err == EWOULDBLOCK) break;
    if (err != EINTR) e = err;
  }
  funlockfile(fp);
  sp_io_unuse(f);
  if (e) sp_raise_cls(sp_errno_class_name(e), sp_sprintf("%s - read", strerror(e)));
  if (!got) return NULL;
  r[got] = 0;
  sp_str_set_len(r, got);
  sp_str_mark_binary(r);
  return r;
}

void sp_pread_check(sp_File *f, sp_int len, sp_bool outbuf) {
  if (len == 0 && f && !outbuf) return;
  sp_io_check_readable(f);
  sp_io_flush_pending(f);
}

sp_bool sp_file_owned(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && stat(path, &st) == 0 && st.st_uid == geteuid();
}
sp_bool sp_file_grpowned(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && stat(path, &st) == 0 && st.st_gid == getegid();
}
sp_bool sp_file_setuid(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && stat(path, &st) == 0 && (st.st_mode & S_ISUID) != 0;
}
sp_bool sp_file_setgid(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && stat(path, &st) == 0 && (st.st_mode & S_ISGID) != 0;
}
sp_bool sp_file_sticky(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && stat(path, &st) == 0 && (st.st_mode & S_ISVTX) != 0;
}
sp_bool sp_file_socket(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && stat(path, &st) == 0 && S_ISSOCK(st.st_mode);
}
sp_bool sp_file_blockdev(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && stat(path, &st) == 0 && S_ISBLK(st.st_mode);
}
sp_bool sp_file_chardev(const char *path) { sp_file_path_nil(path);
  struct stat st;
  return path && stat(path, &st) == 0 && S_ISCHR(st.st_mode);
}
/* world_readable? / world_writable?: the permission bits (0..0777) when the
   other-read / other-write bit is set, else nil (#3005) */
sp_oint sp_file_world_readable(const char *path) { sp_file_path_nil(path);
  struct stat st;
  if (!(path && stat(path, &st) == 0 && (st.st_mode & S_IROTH))) return sp_oint_nil();
  return sp_oint_of((sp_int)(st.st_mode & 0777));
}
sp_oint sp_file_world_writable(const char *path) { sp_file_path_nil(path);
  struct stat st;
  if (!(path && stat(path, &st) == 0 && (st.st_mode & S_IWOTH))) return sp_oint_nil();
  return sp_oint_of((sp_int)(st.st_mode & 0777));
}
/* the errno of a call on two paths: both are named, but for a target that is
   there already, which CRuby names alone */
static void sp_file_raise_errno2(const char *op, const char *a, const char *b) {SP_GC_ROOT_STR(a); SP_GC_ROOT_STR(b);
  int e = errno;
  if (e == EEXIST) sp_raise_cls("Errno::EEXIST", sp_sprintf("%s @ syserr_fail2_in - %s", strerror(e), b));
  const char *pair = sp_sprintf("(%s, %s)", a, b);
  errno = e;
  sp_file_raise_errno(op, pair);
}
sp_int sp_file_do_symlink(const char *oldp, const char *newp) {SP_GC_ROOT_STR(newp); sp_file_path_nil(oldp); sp_file_path_nil(newp);
  if (symlink(oldp, newp) != 0) sp_file_raise_errno2("rb_file_s_symlink", oldp, newp);
  return 0;
}
sp_int sp_file_do_link(const char *oldp, const char *newp) {SP_GC_ROOT_STR(newp); sp_file_path_nil(oldp); sp_file_path_nil(newp);
  if (link(oldp, newp) != 0) sp_file_raise_errno2("rb_file_s_link", oldp, newp);
  return 0;
}
/* umask(2) reads the mask only by setting one, so a read sets the mask twice;
   one lock keeps another thread's read or change out of the middle. */
sp_int sp_file_umask(sp_int mask, int have_arg) {
#ifdef SP_THREADS
  static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
  sp_mutex_rt_lock(&mu);
#endif
  mode_t cur = umask(have_arg ? (mode_t)mask : 0);
  if (!have_arg) umask(cur);
#ifdef SP_THREADS
  sp_mutex_rt_unlock(&mu);
#endif
  return (sp_int)cur;
}
sp_int sp_file_mkfifo(const char *path, sp_int mode) {SP_GC_ROOT_STR(path); sp_file_path_nil(path);
  if (mkfifo(path, (mode_t)mode) != 0) sp_file_raise_errno("rb_file_s_mkfifo", path);
  return 0;
}
/* File.utime / File.lutime. The times arrive as a whole second and a
   nanosecond REMAINDER, not as a double: a Time carries nanoseconds and a
   timestamp near 2^31 seconds leaves a double about 100ns of resolution, so
   the fraction was lost long before utimes' microseconds were (#4635).
   utimensat takes the pair as it stands; the `l` form is the same call with
   AT_SYMLINK_NOFOLLOW, the way lstat is to stat. */
static sp_int sp_file_utime_at(int64_t asec, int32_t ansec, int64_t msec, int32_t mnsec,
                               const char *path, int flags) {
  sp_file_path_nil(path);
  struct timespec ts[2];
  ts[0].tv_sec = (time_t)asec; ts[0].tv_nsec = (long)ansec;
  ts[1].tv_sec = (time_t)msec; ts[1].tv_nsec = (long)mnsec;
  if (utimensat(AT_FDCWD, path, ts, flags) != 0) sp_file_raise_errno("apply2files", path);
  return 1;
}
sp_int sp_file_utime_ns(int64_t asec, int32_t ansec, int64_t msec, int32_t mnsec,
                        const char *path) {SP_GC_ROOT_STR(path);
  return sp_file_utime_at(asec, ansec, msec, mnsec, path, 0);
}
sp_int sp_file_lutime_ns(int64_t asec, int32_t ansec, int64_t msec, int32_t mnsec,
                         const char *path) {SP_GC_ROOT_STR(path);
  return sp_file_utime_at(asec, ansec, msec, mnsec, path, AT_SYMLINK_NOFOLLOW);
}

/* stat, not fopen: opening a FIFO for read blocks until a writer appears, so
   the old fopen probe hung File.exist? on a fresh mkfifo path (#3118). stat
   also answers true for directories, matching CRuby. */
sp_bool sp_file_exist(const char *path) { sp_file_path_nil(path); struct stat st; return path && stat(path, &st) == 0; }
/* unlink(2), not remove(3): remove would take a directory too, which
   File.delete refuses (EPERM here, EISDIR on Linux), as CRuby does. */
void sp_file_path_nil(const char *path) {
  if (!path) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
}
void sp_file_path_check(const char *path) {
  sp_file_path_nil(path);
  if (memchr(path, '\0', sp_str_byte_len(path)))
    sp_raise_cls("ArgumentError", "path name contains null byte");
}
void sp_file_delete(const char *path) {SP_GC_ROOT_STR(path);
  sp_file_path_check(path);
  if (unlink(path) != 0) sp_file_raise_errno("apply2files", path);
}
void sp_file_rename(const char *from, const char *to) {SP_GC_ROOT_STR(from);SP_GC_ROOT_STR(to);
  sp_file_path_check(from); sp_file_path_check(to);
  if (rename(from, to) != 0) {
    int e = errno;
    const char *pair = sp_sprintf("(%s, %s)", from, to);
    errno = e;
    sp_file_raise_errno("rb_file_s_rename", pair);
  }
}

/* --- IO instance methods that ride the underlying fd (#3038) ------------- */

/* IO#readbyte: like #getbyte but EOFError at end of file. */
sp_int sp_File_readbyte(sp_File *f) {
  sp_io_check_readable(f);
  if (!sp_io_wait_readable(f)) sp_raise_cls("EOFError", "end of file reached");
  int ch = sp_io_getc(f);
  if (ch == EOF) sp_raise_cls("EOFError", "end of file reached");
  return (sp_int)(unsigned char)ch;
}
/* IO#ungetbyte: push one byte back onto the read buffer; returns nil. */
void sp_File_ungetbyte(sp_File *f, sp_int byte) {
  sp_io_check_readable(f);
  sp_io_ungetc(f, (int)(unsigned char)byte);
}
/* IO#binmode?: true after #binmode, or for a handle opened in binary mode.
   A socket is binary too, as CRuby's is (its encoding is BINARY). */
sp_bool sp_File_binmode_p(sp_File *f) {
  SP_IO_OPEN(f);
  if (f->bin_flag || f->is_sock) return 1;
  return f->mode && strchr(f->mode, 'b') != NULL;
}
/* Stop at the first mismatching byte so a pipe need not supply a full mark.
   Put back the bytes of an incomplete or unsupported mark in reverse order. */
sp_RbVal sp_File_set_encoding_by_bom(sp_File *f) {
  SP_GC_ROOT(f);
  if (!sp_File_binmode_p(f)) sp_raise_cls("ArgumentError", "ASCII incompatible encoding needs binmode");
  if (f->ext_enc && f->ext_enc != 2)
    sp_raise_cls("ArgumentError", f->ext_enc == 3 ? "encoding is set to US-ASCII already" : "encoding is set to UTF-8 already");
  if (!sp_io_mode_allows(f, 0)) return sp_box_nil();
  sp_io_check_readable(f);
  if (!sp_io_wait_readable(f)) return sp_box_nil();
  int first = sp_io_getc(f);
  const char *tail;
  int len;
  switch (first) {
    case EOF: return sp_box_nil();
    case 0xef: tail = "\xbb\xbf"; len = 2; break;
    case 0xfe: tail = "\xff"; len = 1; break;
    case 0xff: tail = "\xfe"; len = 1; break;
    case 0: tail = "\0\xfe\xff"; len = 3; break;
    default: sp_io_ungetc(f, first); return sp_box_nil();
  }
  int n = 0;
  while (n < len && sp_io_wait_readable(f)) {
    int b = sp_io_getc(f);
    if (b == EOF) break;
    if (b != (unsigned char)tail[n]) { sp_io_ungetc(f, b); break; }
    n++;
  }
  if (n == len && first == 0xef) {
    f->ext_enc = 1;
    return sp_File_external_encoding(f);
  }
  int wide = n == len;
  while (n) sp_io_ungetc(f, (unsigned char)tail[--n]);
  sp_io_ungetc(f, first);
  if (wide) sp_raise_cls("NotImplementedError", "IO#set_encoding_by_bom: UTF-16 and UTF-32 are unsupported");
  return sp_box_nil();
}
/* binmode makes the external encoding ASCII-8BIT again, whatever an earlier
   #set_encoding chose */
void sp_File_set_binmode(sp_File *f) { SP_IO_OPEN(f); f->bin_flag = 1; f->ext_enc = 0; }
/* The handle flags codegen used to read straight off the struct (#2792,
   #3131): a closed handle answers IOError for them as for everything else.
   #sync= keeps the flush a truthy value implies (#4229). */
sp_int sp_last_lineno;
sp_int sp_File_lineno(sp_File *f) { sp_io_check_readable(f); return f->lineno; }
sp_int sp_File_set_lineno(sp_File *f, sp_int n) { SP_IO_OPEN(f); f->lineno = n; return n; }
sp_bool sp_File_sync_p(sp_File *f) { SP_IO_OPEN(f); return (f->is_sock || f->sync_on) ? 1 : 0; }

static void sp_io_set_sync_mode(sp_File *f, sp_bool on) {
  SP_ATOMIC_STORE(&f->sync_on, on ? 1 : 0, __ATOMIC_RELEASE);
  /* A sync handle is unbuffered, as in CRuby: every write reaches the
     descriptor before the call returns. Kernel#puts writes straight through
     stdio, so the flag alone did nothing for a file or a pipe -- a test that
     set `$stdout.sync = true` and was killed by the CI timeout left an EMPTY
     output, with no clue where it had hung. The stream is flushed first so
     the buffer swap loses nothing. A handle on a terminal stays unbuffered
     when sync goes off: CRuby writes a terminal through whatever #sync
     answers (sp_main_stack_run does the same for STDOUT at start). A handle
     on the open file of an IO.pipe write end (wown) stays unbuffered too: its
     writes park (sp_io_write_parks), and bytes a bare print or puts left in
     the stream would reach the pipe after them. So does a handle whose
     descriptor is O_NONBLOCK (cached in wnb_gen, read via sp_io_wnb_is_nb),
     where a flush of a full pipe fails with EAGAIN. */
  FILE *fp = sp_io_enter(f);
  fflush(fp);
  if (fp != sp_io_closed_sentinel()) {
    /* FreeBSD's setvbuf drops what a read had buffered without seeking
       back, so a seekable stream holding such bytes is put back at its
       logical offset */
    off_t pos = !f->own_buf && sp_io_pending(f) > 0 ? ftello(fp) : -1;
    int fd = fileno(fp);
    setvbuf(fp, NULL, (on || f->wown || sp_io_nb_now_fd(f, fd) || isatty(fd)) ? _IONBF : _IOFBF, 0);
    if (pos >= 0) fseeko(fp, pos, SEEK_SET);
    /* sync is about writes alone in CRuby: a read still takes all that has
       arrived. Unbuffered, stdio left the rest with the terminal, and macOS
       echoes that again, and holds it back until a newline, when raw mode
       ends. (Not stdin, whose stream the bare gets and the children share.) */
    if (on && !f->own_buf && fp != stdin && isatty(fd) && sp_io_mode_allows(f, 0) && !sp_io_pending(f) && !sp_io_stdio_forced())
      f->own_buf = SP_OWN_TTY;
  }
  sp_io_leave(f);
  sp_io_stdout_raw_note(f);
}
sp_bool sp_File_set_sync(sp_File *f, sp_bool on) {
  SP_GC_ROOT(f);
  SP_IO_OPEN(f);
  /* (under the lock of an append, which either finishes first and is drained here or sees the new mode) */
  sp_io_wlock(f);
  SP_ATOMIC_STORE(&f->sync_on, on ? 1 : 0, __ATOMIC_RELEASE);
  sp_io_wunlock(f);
  if (sp_io_wbuf_has_work(f) || (!f->own_buf && sp_io_write_parks(f)))
    sp_io_flush_pending(f);
  sp_io_set_sync_mode(f, on);
  return on;
}
sp_bool sp_File_autoclose_p(sp_File *f) { SP_IO_OPEN(f); return !f->no_autoclose; }
void sp_File_set_autoclose(sp_File *f, sp_bool on) { SP_IO_OPEN(f); f->no_autoclose = !on; }
/* #reopen: the handle's descriptor is another one now. The bytes rbuf held
   were the old one's, and its flag answer too; the new one reads through
   its own buffer only if it is a connected stream socket as well. */
/* #reopen: whether the descriptor's writes can block, and whether it was
   set non-blocking for a parked write, were the old one's; the new one is
   asked again on its first write */
static void sp_io_write_state_reopened(sp_File *f) {
  sp_io_wbuf_release(f);
  SP_ATOMIC_STORE(&f->park, 0, __ATOMIC_RELAXED);
  SP_ATOMIC_STORE(&f->wnb_gen, 0, __ATOMIC_RELEASE);
  f->wown = 0;   /* a descriptor the reopen took over: its flags are left alone */
  f->wown_gen = 0;
  f->park_first = 0;
  f->park_first_run = 0;
  sp_io_stdout_raw_note(f);
}
static void sp_io_own_buf_reopened(sp_File *f) {
  sp_io_rlock(f);
  f->rpos = f->rlen = 0;
  sp_io_runlock(f);
  f->own_buf = 0;
  SP_ATOMIC_STORE(&f->wnb_gen, 0, __ATOMIC_RELEASE);
  f->park_first = 0;
  f->park_first_run = 0;
  sp_io_take_own_buf(f);
}

/* A standard stream keeps its side wherever #reopen moves it, as CRuby's
   does: STDIN reads, STDOUT and STDERR write, and a move onto a file or a
   stream that cannot is CRuby's ArgumentError, before anything moves */
static void sp_io_std_side_check(sp_File *f, int ofl, int nfl) {
  int need = f->fp == stdin ? O_RDONLY : (f->fp == stdout || f->fp == stderr) ? O_WRONLY : -1;
  int acc = nfl & O_ACCMODE;
  if (need < 0 || acc == O_RDWR || acc == need) return;
  sp_raise_cls("ArgumentError", sp_sprintf("%s can't change access mode from \"%s\" to \"%s\"",
                                           f->path ? f->path : "", sp_io_fdopen_mode(ofl), sp_io_fdopen_mode(nfl)));
}

/* IO#reopen(io): rebind this handle's descriptor onto the other stream. */
static FILE *sp_io_stream_reside(sp_File *f, const char *path, const char *sm, int fd, int take, const char *what);   /* below, with #reopen(path) */
static void sp_io_stdout_rebuffer(sp_File *f, int was_tty);   /* below, with #reopen(path) */
typedef struct {
  sp_File *f;
  sp_File *other;
  sp_File *second;
  int owned2;
} sp_io_reopen_io_ctx;
static void sp_File_reopen_io_body(void *p) {
  sp_io_reopen_io_ctx *ctx = (sp_io_reopen_io_ctx *)p;
  sp_File *f = ctx->f, *other = ctx->other;
  SP_GC_ROOT(f); SP_GC_ROOT(other);
  SP_IO_OPEN(f);
  SP_IO_OPEN(other);
  sp_stack_ask(2048);
  sp_io_flush_pending(f);
  fflush(sp_io_enter(f));
  sp_io_leave(f);
  int was_tty = f->fp == stdout && isatty(fileno(stdout));
  /* and the other's side, as CRuby's reopen takes its mode: STDIN moved
     onto a file open for writing writes to it. A socket's stream reads and
     writes */
  int ofl = f->mode ? sp_io_mode_open_flags(f->mode) : -1;
  int nfl = other->mode ? sp_io_mode_open_flags(other->mode) : -1;
  if (ofl < 0) ofl = O_RDWR;
  if (nfl < 0) nfl = O_RDWR;
  sp_io_std_side_check(f, ofl, nfl);
  if (other != f)
    sp_io_flush_pending(other);
  /* the other's descriptor is read under a use of it (sp_io_hold): a close
     from another thread meanwhile would leave its number closed, or given
     to the next open. A close that came first is the IOError of one before
     the reopen. A change of side takes a copy of it, so the use ends before
     the wait for this handle's uses (sp_io_stream_reside), which the
     other's close then cannot reach */
  const char *opath = other->path ? other->path : "";
  FILE *ofp = sp_io_hold(other);
  if (!ofp) sp_raise_cls("IOError", "stream closed in another thread");
  /* (its buffered output too: unheld, the stream could be one a close had
     already released, sp_io_retire; flushed after the side check, which
     raises with no use taken, as CRuby's flushes after its own) */
  fflush(ofp);
  if ((ofl & O_ACCMODE) != (nfl & O_ACCMODE)) {
    int take = dup(fileno(ofp)), e = errno;
    sp_io_release(other);
    if (take < 0) { errno = e; sp_file_raise_errno("reopen", opath); }
    { int fdf = fcntl(take, F_GETFD); if (fdf >= 0) fcntl(take, F_SETFD, fdf | FD_CLOEXEC); }
    sp_io_stream_reside(f, "/dev/null", sp_io_fdopen_mode(nfl), take, take, opath);
  } else {
    FILE *fp = sp_io_try_use(f);
    int r = fp ? dup2(fileno(ofp), fileno(fp)) : -1, e = errno;
    if (fp) sp_io_unuse(f);
    sp_io_release(other);
    if (!fp) sp_raise_cls("IOError", "stream closed in another thread");
    if (r < 0) { errno = e; sp_file_raise_errno("reopen", opath); }
  }
  sp_io_stdout_rebuffer(f, was_tty);
  if (f->own_buf || other->own_buf) sp_io_own_buf_reopened(f);
  sp_io_write_state_reopened(f);   /* the new descriptor is asked again */
  /* the other's sync, as CRuby's reopen takes its mode: onto an IO.pipe
     write end the handle writes through, and a full pipe parks its writer
     in the scheduler (sp_io_write_parks) instead of holding the worker in
     write(2) while a reader thread on that worker waits to drain it; back
     onto a dup of the stream it is buffered again. */
  /* and the other's open file is the program's own IO.pipe end, made
     before any child had it: a write may set it non-blocking, so two
     writers between a poll and a write cannot sleep in the kernel either */
  if (other->wown) {
    f->wown = 1;
    f->wown_gen = other->wown_gen;
  } else if (other->own_buf) {
    f->wown_gen = other->wown_gen;
  }
  /* the descriptor shares the other's open file, and O_NONBLOCK with it: a
     buffered write past the room would lose bytes on EAGAIN in stdio, so a
     write parks (sp_io_write_parks), and the stream is unbuffered */
  {
    int fd = sp_io_fd_use(f);
#ifdef SP_THREADS
    int stripe = sp_io_nb_rdlock();
#endif
    unsigned int gen = SP_ATOMIC_LOAD(&sp_io_nb_clear_gen, __ATOMIC_ACQUIRE);
    int fl = fcntl(fd, F_GETFL);
    if (fl >= 0 && (fl & O_NONBLOCK)) SP_ATOMIC_STORE(&f->wnb_gen, SP_WNB_PACK(gen, 1), __ATOMIC_RELEASE);
#ifdef SP_THREADS
    sp_io_nb_rdunlock(stripe);
#endif
    sp_io_fd_unuse(f);
  }
  sp_io_stdout_raw_note(f);
  { int osync = other->is_sock || other->sync_on;
    if (osync && !f->sync_on) sp_io_set_sync_mode(f, 1);
    else if (!osync) sp_io_set_sync_mode(f, 0); }   /* buffered again, unless wown or O_NONBLOCK (wnb_gen) */
  /* a thread parked on the number waits on the old file, which the event
     set holds, not the number: readied now (sp_sched_ev_forget), it writes
     to the new one, as #reopen(path) does */
  sp_sched_ev_forget(sp_io_fd_use(f));
  sp_io_fd_unuse(f);
  /* the other's Strings, which it may not outlive: a standard stream
     keeps them with no scan to mark them (sp_io_mark_static_stream) */
  sp_io_static_stream_rooted(f);
  sp_gc_wb((void*)f);
  f->path = other->path;
  f->mode = other->mode;
  f->bin_flag = other->bin_flag;
  f->ext_enc = other->ext_enc;
  f->shut = other->shut;        /* the sides the other socket has shut, none for a file */
  f->wstream = 0;
  f->lineno = 0;
}
static void sp_File_reopen_io_with_second(void *p) {
  sp_io_reopen_io_ctx *ctx = (sp_io_reopen_io_ctx *)p;
  if (ctx->second) {
    sp_File *second = ctx->second;
    SP_GC_ROOT(second);
    ctx->owned2 = sp_io_wflush_acquire(second);
  }
  sp_File_reopen_io_body(ctx);
}
sp_File *sp_File_reopen_io(sp_File *f, sp_File *other) {SP_GC_ROOT(f);SP_GC_ROOT(other); sp_gc_wb((void*)f);
  if (!f || !other) return f;
  /* a closed handle on either side is CRuby's IOError, not a quiet no-op */
  SP_IO_OPEN(f);
  SP_IO_OPEN(other);
  SP_STACK_ASK(2048);
  sp_File *first = f;
  sp_File *second = NULL;
  if (f != other) {
    if ((uintptr_t)f < (uintptr_t)other) {
      first = f;
      second = other;
    } else {
      first = other;
      second = f;
    }
  }
  SP_GC_ROOT(first);
  SP_GC_ROOT(second);
  int owned1 = sp_io_wflush_acquire(first);
  sp_io_reopen_io_ctx ctx = { f, other, second, 0 };
  sp_exc_guard_state st;
  int raised = sp_exc_call_guarded(sp_File_reopen_io_with_second, &ctx, &st);
  if (ctx.owned2) sp_io_wflush_release(second);
  if (owned1) sp_io_wflush_release(first);
  if (raised) sp_exc_replay(&st);
  return f;
}
/* The fopen mode a descriptor's own access mode answers ("r", "w", "a" or
   "r+"), as CRuby derives it. A marked literal: the handle keeps the pointer
   as f->mode, and the collector reads its marker byte. */
const char *sp_io_fd_mode(int fd) {
  int fl = fcntl(fd, F_GETFL);
  int acc = fl >= 0 ? (fl & O_ACCMODE) : O_RDONLY;
  if (acc == O_WRONLY) return (fl & O_APPEND) ? SPL("a") : SPL("w");
  if (acc == O_RDWR) return SPL("r+");
  return SPL("r");
}

/* IO#dup / #clone: a new handle on a dup(2) of the descriptor, as CRuby makes
   it. The two share the open file (its offset and status flags) but not the
   descriptor, so closing or reopening one leaves the other as it was:
   `orig = $stdout.dup; $stdout.reopen(f); ...; $stdout.reopen(orig)` puts
   stdout back. The original's stream is first brought to its logical
   position -- buffered output written, read-ahead given back to the
   descriptor -- so the copy starts where the original stands. glibc's and
   musl's fflush do both; BSD's only writes. A descriptor with no offset (a
   pipe) keeps its read-ahead with the original, as CRuby's does. The copy is close-on-exec, and sync where the
   original is. A File::Stat shares the handle type and
   has no descriptor: it is answered as itself, as before. */
sp_File *sp_File_dup(sp_File *f, int keep_frozen) {SP_GC_ROOT(f);
  if (f && f->mode && (strcmp(f->mode, "stat") == 0 || strcmp(f->mode, "lstat") == 0)) return f;
  SP_IO_OPEN(f);
  /* Buffered output that cannot be written is an error here, as in CRuby.
     Only a writable stream is checked: BSD stdio's fflush on a read-only
     stream fails with EBADF, whatever the descriptor's own mode. The flush
     comes first: NetBSD's ftello flushes too, and the failed write it made
     left the fflush after it nothing to fail on. */
  if (sp_io_wbuf_has_work(f) || sp_io_mode_allows(f, 1))
    sp_io_flush_pending(f);
  FILE *fp = sp_io_enter(f);
  if (fflush(fp) != 0 && f->mode && strpbrk(f->mode, "wa+")) {
    sp_io_leave(f);
    sp_file_raise_errno("rb_sys_fail_on_write", f->path ? f->path : "");
  }
  off_t pos = ftello(fp);
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
  /* BSD stdio's fflush leaves a read stream's read-ahead in place: give it
     back to the descriptor by hand */
  if (pos >= 0 && lseek(fileno(fp), 0, SEEK_CUR) != pos) {
    fpurge(fp);
    lseek(fileno(fp), pos, SEEK_SET);
  }
#else
  (void)pos;
#endif
  int d = dup(fileno(fp));
  sp_io_leave(f);
  if (d < 0) sp_file_raise_errno("dup", f->path ? f->path : "");
  { int fdf = fcntl(d, F_GETFD); if (fdf >= 0) fcntl(d, F_SETFD, fdf | FD_CLOEXEC); }
  sp_File *g = sp_io_fdopen_ex(d, sp_io_fd_mode(d), 1); SP_GC_ROOT(g);
  sp_gc_wb((void *)g);
  g->path = f->path;
  g->mode = f->mode;
  g->lineno = f->lineno;
  g->bin_flag = f->bin_flag;
  g->ext_enc = f->ext_enc;
  g->is_sock = f->is_sock;
  g->shut = f->shut;            /* a side shut down stays shut in the copy */
  if (f->own_buf) {   /* the dup shares the open file, and its flag */
    g->own_buf = f->own_buf; g->wstream = f->wstream;
    SP_ATOMIC_STORE(&g->wnb_gen, SP_ATOMIC_LOAD(&f->wnb_gen, __ATOMIC_ACQUIRE), __ATOMIC_RELAXED);
  }
  g->wown = f->wown;   /* the same open file, given to the same children */
  g->wown_gen = f->wown_gen;
  if (f->wown && !f->own_buf)
    SP_ATOMIC_STORE(&g->wnb_gen, SP_ATOMIC_LOAD(&f->wnb_gen, __ATOMIC_ACQUIRE), __ATOMIC_RELAXED);
  /* the descriptor shares the open file, and O_NONBLOCK with it: a write
     parks (sp_io_write_parks), as on a stream reopened onto it */
  if (!SP_WNB_STATE(SP_ATOMIC_LOAD(&g->wnb_gen, __ATOMIC_RELAXED))) {
#ifdef SP_THREADS
    int stripe = sp_io_nb_rdlock();
#endif
    unsigned int gen = SP_ATOMIC_LOAD(&sp_io_nb_clear_gen, __ATOMIC_ACQUIRE);
    int fl = fcntl(d, F_GETFL);
    if (fl >= 0 && (fl & O_NONBLOCK)) SP_ATOMIC_STORE(&g->wnb_gen, SP_WNB_PACK(gen, 1), __ATOMIC_RELEASE);
#ifdef SP_THREADS
    sp_io_nb_rdunlock(stripe);
#endif
  }
  g->rev_lookup = f->rev_lookup;
  g->is_file = f->is_file;
  g->frozen = keep_frozen ? f->frozen : 0;
  g->timeout = SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE);
  if (f->sync_on) sp_io_set_sync_mode(g, 1);
  return g;
}
/* IO#close_on_exec? / #close_on_exec= via the FD_CLOEXEC descriptor flag. */
sp_bool sp_File_close_on_exec_p(sp_File *f) {
  int fl = fcntl(sp_io_fd_use(f), F_GETFD);
  sp_io_fd_unuse(f);
  return fl >= 0 && (fl & FD_CLOEXEC) != 0;
}
void sp_File_set_close_on_exec(sp_File *f, sp_bool on) {
  int fd = sp_io_fd_use(f);
  int fl = fcntl(fd, F_GETFD);
  if (fl >= 0) fcntl(fd, F_SETFD, on ? (fl | FD_CLOEXEC) : (fl & ~FD_CLOEXEC));
  sp_io_fd_unuse(f);
}
/* Is descriptor fd on the file stdout is on? */
static int sp_io_fd_on_stdout(int fd) {
  struct stat a, b;
  return fstat(fd, &a) == 0 && fstat(fileno(stdout), &b) == 0 && a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}
/* O_NONBLOCK set on the file stdout is on: the bytes in stdio's buffer
   are written first, and a full pipe is waited for in the scheduler, so
   a reader thread on this worker can drain it. glibc drops its buffer
   when a flush fails with EAGAIN, so there the flush runs while the
   descriptor blocks, once the pipe has room (PIPE_BUF bytes, the size
   of glibc's buffer for a pipe). Apple's stdio has the bytes after
   EAGAIN, and the flush follows the flag. */
static void sp_io_stdout_nb_before(void) {
#if defined(__linux__)
  if (__fpending(stdout)) sp_io_wait_writable(sp_io_stdout());
#endif
#if !defined(__APPLE__)
  fflush(stdout);
#endif
}
static void sp_io_stdout_nb_after(void) {
#if defined(__APPLE__)
  sp_io_stdout_drain(sp_io_stdout());
#endif
  sp_io_stdout_nb_note();
}
/* rb_io_set_nonblock: O_NONBLOCK set on a descriptor that may have no handle here. 0, or the errno */
int sp_io_fd_set_nonblock(int fd) {
  int so = sp_io_fd_on_stdout(fd);
  if (so) sp_io_stdout_nb_before();
  /* (read under the lock: another thread's read(2) may have the flag set for its own length) */
  sp_io_nb_lock();
  int flags = fcntl(fd, F_GETFL), set = flags >= 0 && !(flags & O_NONBLOCK);
  int error = flags < 0 || (set && fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) ? errno : 0;
  if (set && !error) sp_io_nb_flags_cleared();
  sp_io_nb_unlock();
  if (!error && so) sp_io_stdout_nb_after();
  return error;
}
/* fcntl(cmd, arg); or, for nb 0 or 1, F_SETFL of the open file's own flags with O_NONBLOCK cleared or set */
static sp_int sp_io_fcntl_nb(sp_File *f, sp_int cmd, sp_int arg, int nb) {SP_GC_ROOT(f);
  SP_IO_OPEN(f);
  int so = 0, set = cmd == F_SETFL && (arg & O_NONBLOCK), clear = cmd == F_SETFL && !(arg & O_NONBLOCK);
  if (set || clear) {
    so = sp_io_fd_on_stdout(sp_io_fd_use(f));
    sp_io_fd_unuse(f);
  }
  if (so && set) sp_io_stdout_nb_before();
  /* a set of the open file's flags waits for a non-blocking read or write
     of a handle that shares it (sp_io_nb_begin to sp_io_nb_end): cleared
     between that call's set and its read(2) or write(2), the flag left it
     blocked, and the other end's reader could be that same thread */
  int fd = sp_io_fd_use(f);
  if (cmd == F_SETFL) sp_io_nb_lock();
  int r = 0;
  if (nb >= 0) {
    r = fcntl(fd, F_GETFL);
    arg = nb ? (r | O_NONBLOCK) : (r & ~O_NONBLOCK);
  }
  if (r >= 0) r = fcntl(fd, (int)cmd, (long)arg);
  int fe = errno;
  unsigned int clear_gen = 0;
  if (clear && r >= 0) {
    sp_io_nb_flags_cleared();
    clear_gen = SP_ATOMIC_LOAD(&sp_io_nb_clear_gen, __ATOMIC_RELAXED);
    SP_ATOMIC_STORE(&f->wnb_gen, SP_WNB_PACK(clear_gen, 2), __ATOMIC_RELEASE);
  }
  if (cmd == F_SETFL) sp_io_nb_unlock();
  sp_io_fd_unuse(f);
  errno = fe;
  if (r < 0) sp_file_raise_errno("finish_narg", f->path ? f->path : "");
  if (so && set) sp_io_stdout_nb_after();
  /* O_NONBLOCK cleared: the handle's descriptor blocks, and STDOUT's when
     the file is stdout's. 2 from here on, also before the first write
     asked (0), so a write on an IO.pipe end leaves the flag clear. */
  if (clear) {
    sp_io_stdout_raw_note(f);
    /* (a file opened twice has two sets of flags: STDOUT's own is read) */
    int ofl = so ? fcntl(fileno(stdout), F_GETFL) : -1;
    if (so && ofl >= 0 && !(ofl & O_NONBLOCK)) {
      sp_File *o = sp_io_stdout();
      SP_ATOMIC_STORE(&o->wnb_gen, SP_WNB_PACK(clear_gen, 2), __ATOMIC_RELEASE);
      sp_io_stdout_raw_note(o);
    }
  }
  return (sp_int)r;
}
/* IO#fcntl(cmd, arg=0): the raw descriptor command. */
sp_int sp_File_fcntl(sp_File *f, sp_int cmd, sp_int arg) { return sp_io_fcntl_nb(f, cmd, arg, -1); }
void sp_io_set_nonblock(sp_File *f, int on) { sp_io_fcntl_nb(f, F_SETFL, on ? O_NONBLOCK : 0, on != 0); }
/* IO#pwrite(str, offset): write without moving the file position. */
sp_int sp_File_pwrite_n(sp_File *f, const char *s, size_t n, sp_int off) {
  SP_GC_ROOT(f); SP_GC_ROOT_STR(s);
  SP_IO_OPEN(f);
  FILE *fp = sp_io_enter(f);
  fflush(fp);
  ssize_t put = pwrite(fileno(fp), s ? s : "", n, (off_t)off);
  sp_io_leave(f);
  if (put < 0) sp_file_raise_errno("pwrite", f->path ? f->path : "");
  return (sp_int)put;
}
sp_int sp_File_pwrite(sp_File *f, const char *s, sp_int off) {
  return sp_File_pwrite_n(f, s, s ? strlen(s) : 0, off);
}
/* Binary-safe pwrite, the pair of sp_File_write_bin: sizes the operand with
   the header length, so an embedded NUL reaches the descriptor instead of
   cutting the write short. Reads s[-1], so it is for CODEGEN-emitted String
   values only -- the emitter picks it exactly where the write arm picks
   sp_File_write_bin. */
sp_int sp_File_pwrite_bin(sp_File *f, const char *s, sp_int off) {
  return sp_File_pwrite_n(f, s, s ? sp_str_byte_len(s) : 0, off);
}
/* IO#advise(sym, offset=0, len=0): a hint, and nil either way. POSIX
   fadvise is Linux-ish; where it is absent the hint is simply dropped. */
void sp_File_advise(sp_File *f, const char *kind, sp_int off, sp_int len) {
  SP_IO_OPEN(f);
#ifdef POSIX_FADV_NORMAL
  int a = POSIX_FADV_NORMAL;
  if (!kind) return;
  if (!strcmp(kind, "sequential")) a = POSIX_FADV_SEQUENTIAL;
  else if (!strcmp(kind, "random")) a = POSIX_FADV_RANDOM;
  else if (!strcmp(kind, "willneed")) a = POSIX_FADV_WILLNEED;
  else if (!strcmp(kind, "dontneed")) a = POSIX_FADV_DONTNEED;
  else if (!strcmp(kind, "noreuse")) a = POSIX_FADV_NOREUSE;
  int e = posix_fadvise(sp_io_fd_use(f), (off_t)off, (off_t)len, a);   /* the error is the answer, not errno */
  sp_io_fd_unuse(f);
  if (e && e != ENOSYS)
    sp_raise_cls(sp_errno_class_name(e), sp_sprintf("%s - %s (%lld, %lld, %s)", strerror(e), f->path ? f->path : "",
                                                    (long long)off, (long long)len, kind));
#else
  (void)kind; (void)off; (void)len;
#endif
}
/* IO#close_read / #close_write. A plain file is not duplex, so half-closing
   the side it does not have raises; half-closing the side it IS just closes
   the handle, which is what CRuby does. */
void sp_File_close_half(sp_File *f, sp_bool reading) {SP_GC_ROOT(f);
  /* a closed File or pipe answers nil, as CRuby's IO#close_read and
     #close_write do, ahead of the duplex check; a closed socket raises, as
     BasicSocket's do */
  if (f && f->closed) {
    if (f->is_sock && !(f->mode && strcmp(f->mode, "popen") == 0)) sp_io_raise_closed();
    return;
  }
  /* A socket shuts that direction down and keeps the other; once both are
     down the handle closes. #close_write on a socket that reads no more
     closes it without a shutdown. A failed shutdown (the peer is gone, or
     the side is already down) is not an error here. */
  if (f && f->is_sock && f->fp) {
    if (!reading && sp_io_wbuf_close_needs_flush(f)) {
      sp_exc_guard_state flush_st;
      int flush_raised = sp_exc_call_guarded(sp_io_flush_pending_run, f, &flush_st);
      const char *fmsg = flush_raised ? flush_st.msg : NULL;
      void *fobj = flush_raised ? flush_st.obj : NULL;
      void *fcause = flush_raised ? flush_st.cause : NULL;
      sp_RbVal fuw = flush_raised ? flush_st.uw_value : sp_box_nil();
      SP_GC_ROOT_STR(fmsg); SP_GC_ROOT(fobj); SP_GC_ROOT(fcause); SP_GC_ROOT_RBVAL(fuw);
      if (!(f->shut & 1)) {
        extern int sp_net_shutdown(int fd, int how);
        FILE *fp = sp_io_try_use(f);
        if (fp) {
          (void)sp_net_shutdown(fileno(fp), 1);   /* SHUT_WR */
          sp_io_unuse(f);
        }
      }
      f->shut |= 2;
      if (f->shut == 3) sp_io_close_handle(f);
      else if (flush_raised) sp_io_wbuf_release(f);
      if (flush_raised) sp_exc_replay(&flush_st);
      return;
    }
    if (reading || !(f->shut & 1)) {
      extern int sp_net_shutdown(int fd, int how);
      int fd = fileno(sp_io_use(f));
      (void)sp_net_shutdown(fd, reading ? 0 : 1);   /* SHUT_RD / SHUT_WR */
      sp_io_unuse(f);
    }
    f->shut |= reading ? 1 : 2;
    if (f->shut == 3) sp_io_close_handle(f);
    return;
  }
  const char *m = (f && f->mode) ? f->mode : "r";
  sp_bool writable = strchr(m, 'w') || strchr(m, 'a') || strchr(m, '+');
  sp_bool readable = strchr(m, 'r') || strchr(m, '+');
  if (reading ? !readable : !writable)
    sp_raise_cls("IOError", reading ? "closing non-duplex IO for reading"
                                    : "closing non-duplex IO for writing");
  if (reading ? writable : readable)
    sp_raise_cls("IOError", reading ? "closing non-duplex IO for reading"
                                    : "closing non-duplex IO for writing");
  if (f && f->fp && !f->closed) {
    if (!reading && sp_io_close_begin_wbuf(f, f->fp)) {
      sp_exc_guard_state flush_st;
      int flush_raised = sp_exc_call_guarded(sp_io_flush_pending_run, f, &flush_st);
      const char *fmsg = flush_raised ? flush_st.msg : NULL;
      void *fobj = flush_raised ? flush_st.obj : NULL;
      void *fcause = flush_raised ? flush_st.cause : NULL;
      sp_RbVal fuw = flush_raised ? flush_st.uw_value : sp_box_nil();
      SP_GC_ROOT_STR(fmsg); SP_GC_ROOT(fobj); SP_GC_ROOT(fcause); SP_GC_ROOT_RBVAL(fuw);
      if (!SP_ATOMIC_LOAD(&f->closed, __ATOMIC_RELAXED)) {
        if (flush_raised) sp_io_wbuf_release(f);
        sp_io_close_handle(f);
      }
      if (flush_raised) sp_exc_replay(&flush_st);
      return;
    }
    sp_io_close_handle(f);
  }
}
/* IO#reopen(path, mode): rebind the handle to another file. */
/* The open(2) flags of a mode string, as File.open and IO#reopen read it:
   the access letter, "+" for both sides, "x" for an exclusive create (a w
   mode only); "b", "t" and "e" pass and mean nothing to open(2), and an
   encoding suffix is not read. -1 for a mode File.open refuses: the mode is
   read before anything is opened or truncated. */
int sp_io_mode_open_flags(const char *m) {
  int fl;
  switch (m[0]) {
    case 'r': fl = O_RDONLY; break;
    case 'w': fl = O_WRONLY | O_CREAT | O_TRUNC; break;
    case 'a': fl = O_WRONLY | O_CREAT | O_APPEND; break;
    default: return -1;
  }
  for (const char *q = m + 1; *q && *q != ':'; q++) {
    if (*q == '+') fl = (fl & ~O_ACCMODE) | O_RDWR;
    else if (*q == 'x' && m[0] == 'w') fl |= O_EXCL;
    else if (*q != 'b' && *q != 't' && *q != 'e') return -1;
  }
  return fl;
}

/* The stdio mode that fits the flags: fdopen reads its own grammar ("wx+"
   is write-only to it), so it gets the access the flag word says, and
   freopen gets no "x", which would refuse the file the open made. */
const char *sp_io_fdopen_mode(int fl) {
  int acc = fl & O_ACCMODE;
  return (acc == O_RDONLY) ? "r"
       : (acc == O_WRONLY) ? ((fl & O_APPEND) ? "a" : "w")
       : ((fl & O_APPEND) ? "a+" : (fl & O_TRUNC) ? "w+" : "r+");
}

/* STDOUT is unbuffered while it is on a terminal (sp_main_stack_run), and
   that goes with the descriptor, as CRuby's handle takes the other's
   terminal flag: moved onto a terminal the stream is written through, and
   moved off one it is buffered again, or every puts into the file it now
   writes would be two write(2) calls. The buffer is handed over because
   glibc and musl give an unbuffered stream none of their own back. */
static void sp_io_stdout_rebuffer(sp_File *f, int was_tty) {
  if (f->fp != stdout || f->sync_on) return;
  static char buf[BUFSIZ];
  size_t n = sizeof buf;
#if defined(__linux__)
  /* (a pipe's buffer is PIPE_BUF bytes at most, glibc's own size for one:
     the room a writable pipe has, so the flush ahead of IO#fcntl's
     O_NONBLOCK is one whole write; Apple's sp_File_fcntl sets the flag
     first and waits in sp_io_stdout_drain) */
  struct stat st;
  if (fstat(fileno(stdout), &st) == 0 && S_ISFIFO(st.st_mode) && n > PIPE_BUF) n = PIPE_BUF;
#endif
  if (isatty(fileno(stdout))) setvbuf(stdout, NULL, _IONBF, 0);
  else if (was_tty) setvbuf(stdout, buf, _IOFBF, n);
}

/* An open stream takes another descriptor under its own number, as it
   takes the other IO's in #reopen(io): the FILE stays, a standard stream's
   among them, which C code writes through. What the stream read ahead of
   the old file is dropped (BSD stdio's fflush leaves it in place), and the
   end of file or the offset it saw on it is forgotten (rewind). */
static int sp_io_stream_take_fd(sp_File *f, int fd) {
  FILE *fp = sp_io_try_use(f);
  if (!fp) {
    close(fd);
    sp_raise_cls("IOError", "stream closed in another thread");
  }
  int n = fileno(fp);
  int was_tty = fp == stdout && isatty(n);
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
  fpurge(fp);
#elif !defined(_WIN32)
  __fpurge(fp);
#endif
  if (dup2(fd, n) < 0) { sp_io_fd_unuse(f); return -1; }
  /* close-on-exec as the open gave it, which dup2 does not carry over; a
     standard stream stays inherited, as CRuby's rb_cloexec_dup2 leaves it */
  if (n > 2) fcntl(n, F_SETFD, FD_CLOEXEC);
  /* the stream is at the start of the new file, and remembers no end of
     file or offset of the old one (BSD stdio keeps the offset of a seekable
     stream in the FILE, and a read to the end measures against it); a
     stream on a FIFO or a terminal cannot seek, and loses nothing by it */
  rewind(fp);
  sp_io_unuse(f);
  sp_io_stdout_rebuffer(f, was_tty);
  /* a reader parked on the number waits on the old file, which the event
     set holds, not the number: readied now (sp_sched_ev_forget), it reads
     the new one */
  sp_sched_ev_forget(n);
  return 0;
}

/* A change of the side of an open stream wants a FILE of that mode under
   the same number, which freopen alone makes, for a standard stream too:
   onto path, or onto take's open file when take is a descriptor, which the
   number then shares. fd, when one, is closed on every way out, after take
   is taken: fd may be take, a descriptor of the caller's own. A reader
   parked on the number is readied before, as a close readies it
   (sp_sched_ev_forget), and again after, for one that parked again
   meanwhile. Should freopen fail all the same, the stream is gone with it,
   so the handle is closed from there, with the sentinel a close leaves
   (sp_io_retire) */
static FILE *sp_io_stream_reside(sp_File *f, const char *path, const char *sm, int fd, int take, const char *what) {
  int n = -1;
  FILE *fp = sp_io_try_use(f);   /* (NULL for a close that has begun: the wait below raises) */
  if (fp) {
    n = fileno(fp);
    sp_io_unuse(f);
    sp_sched_ev_forget(n);
  }
  /* freopen frees the stream when its own open fails, so no other thread
     may be using it meanwhile (a spawn's flush holds it outside the world,
     sp_io_hold): the reopen waits for the uses held to end, then holds
     the handle against new ones until the stream is settled. It reaches
     no safepoint while it holds the handle, as the uses that wait for it
     reach none (sp_io_try_use). A close that comes first leaves the
     handle closed and the reopen raises, as one after the close does.
     The wait raises nothing, so fd is closed on every way out: it polls
     the collector's stop and the preemption, as a loop's back-edge does,
     which deliver no #raise and run no trap (a Thread.pass would). A holder needs no turn of this worker: a spawn's
     flush runs outside the world, and a read on another worker spans no
     park */
  extern void sp_fiber_defer_inject(void), sp_fiber_undefer_inject(void);   /* lib/sp_fiber.c */
  sp_fiber_defer_inject();
  for (;;) {
    unsigned int u = SP_ATOMIC_LOAD(&f->uses, __ATOMIC_ACQUIRE);
    if (u & SP_IO_CLOSING) {
      sp_fiber_undefer_inject();
      if (fd >= 0) close(fd);
      sp_raise_cls("IOError", "stream closed in another thread");
    }
    /* every use held is an accept's, parked on the number */
    if (!(u & SP_IO_REOPENING) && (u & SP_IO_USE_MASK) == (u & SP_IO_PARKED_MASK) / SP_IO_PARKED_ONE &&
        SP_ATOMIC_CAS(&f->uses, &u, u | SP_IO_REOPENING, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) break;
#ifdef SP_THREADS
    extern void sp_safepoint(void);
    sp_safepoint();
    sched_yield();
#endif
  }
  /* (a #raise the wait held fires at the thread's next check, after the
     reopen: nothing between here and the release of the handle checks) */
  sp_fiber_undefer_inject();
  FILE *nf = freopen(path, sm, f->fp);
  int e = errno;
  if (nf && take >= 0 && dup2(take, fileno(nf)) < 0) { e = errno; fclose(nf); nf = NULL; }
  if (fd >= 0) close(fd);
  unsigned int u = SP_ATOMIC_LOAD(&f->uses, __ATOMIC_RELAXED), nu;
  if (!nf) {
    SP_ATOMIC_STORE(&f->fp, sp_io_closed_sentinel(), __ATOMIC_RELAXED);
    SP_ATOMIC_STORE(&f->closed, 1, __ATOMIC_RELAXED);
    /* closed, with an accept's use still counted: the accept, woken by
       the closed flag, retires the handle as it leaves (sp_io_unuse) */
    do nu = (u & SP_IO_USE_MASK) ? ((u & ~SP_IO_REOPENING) | SP_IO_CLOSING) : (SP_IO_CLOSING | SP_IO_RETIRED);
    while (!SP_ATOMIC_CAS(&f->uses, &u, nu, 1, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED));
    sp_sched_ev_forget(n);
    errno = e;
    sp_file_raise_errno("reopen", what);
  }
  SP_ATOMIC_STORE(&f->fp, nf, __ATOMIC_RELAXED);
  while (!SP_ATOMIC_CAS(&f->uses, &u, u & ~SP_IO_REOPENING, 1, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {}
  if (n > 2) fcntl(n, F_SETFD, FD_CLOEXEC);   /* as the open gave it; a standard stream stays inherited */
  sp_sched_ev_forget(n);
  return nf;
}

typedef struct {
  sp_File *f;
  const char *path;
  const char *mode;
  const char *om;
  const char *km;
  int fl;
  int reserved;
  int open_stream;
  const char *encoding;
} sp_io_reopen_ctx;

static void sp_File_reopen_body(void *p) {
  sp_io_reopen_ctx *ctx = (sp_io_reopen_ctx *)p;
  sp_File *f = ctx->f;
  const char *path = ctx->path;
  const char *mode = ctx->mode;
  const char *om = ctx->om;
  const char *km = ctx->km;
  int fl = ctx->fl;
  int open_stream = ctx->open_stream;
  const char *encoding = ctx->encoding;
  SP_GC_ROOT(f); SP_GC_ROOT_STR(path); SP_GC_ROOT_STR(mode); SP_GC_ROOT_STR(encoding);
  if (open_stream) {
    if (!f->closed) sp_io_flush_pending(f);
    fflush(sp_io_enter(f));
    sp_io_leave(f);
  }
  /* the file is opened first, as CRuby's rb_io_reopen opens before it
     moves the descriptor: a path that cannot be opened raises and leaves
     the handle as it was (freopen closes the stream when its own open
     fails, POSIX, and glibc frees it too, so a handle left holding it was
     freed a second time by its close or its finalizer). It is the one open
     of the path, made as File.open makes it: a FIFO's peer is met once,
     with the other green threads running meanwhile, one descriptor is
     spent, and it is close-on-exec. The sentinel is made first, so a
     failure below never has to open it */
  (void)sp_io_closed_sentinel();
  int fd = sp_open_fifo_aware(path ? path : "", fl | O_CLOEXEC, 0666);
  if (fd < 0) {
    if (ctx->reserved) {
      SP_ATOMIC_STORE(&f->uses, SP_IO_CLOSING | SP_IO_RETIRED, __ATOMIC_RELEASE);
      ctx->reserved = 0;
    }
    sp_file_raise_errno("reopen", path ? path : "");
  }
  const char *sm = sp_io_fdopen_mode(fl);
  FILE *nf;
  int ofl = open_stream && f->mode ? sp_io_mode_open_flags(f->mode) : -1;
  if (!open_stream) {
    /* a closed handle: a fresh stream over the descriptor */
    nf = fdopen(fd, sm);
    if (!nf) {
      int e = errno;
      close(fd);
      if (ctx->reserved) {
        SP_ATOMIC_STORE(&f->uses, SP_IO_CLOSING | SP_IO_RETIRED, __ATOMIC_RELEASE);
        ctx->reserved = 0;
      }
      errno = e;
      sp_file_raise_errno("reopen", path ? path : "");
    }
  } else if (ofl >= 0 && (ofl & O_ACCMODE) == (fl & O_ACCMODE)) {
    /* the stream keeps its FILE and its number, which take the descriptor
       (sp_io_stream_take_fd), while the side of the stream stays */
    int rc = sp_io_stream_take_fd(f, fd);
    int e = errno;
    close(fd);
    if (rc < 0) { errno = e; sp_file_raise_errno("reopen", path ? path : ""); }
    nf = f->fp;
  } else {
    /* the path is opened a second time for the FILE of the new side, with
       the first open held, so a FIFO's peer stays */
    nf = sp_io_stream_reside(f, path ? path : "", sm, fd, -1, path ? path : "");
  }
  SP_ATOMIC_STORE(&f->fp, nf, __ATOMIC_RELAXED);
  if (SP_ATOMIC_LOAD(&f->closed, __ATOMIC_ACQUIRE)) {
    sp_io_wlock(f);
    SP_ATOMIC_STORE(&f->wclosing, 0, __ATOMIC_RELEASE);
    sp_io_wunlock(f);
  }
  SP_ATOMIC_STORE(&f->closed, 0, __ATOMIC_RELEASE);
  if (nf == stdout) sp_io_stdout_closed = 0;   /* bare output follows the handle again */
  if (ctx->reserved) {
    SP_ATOMIC_STORE(&f->uses, 0, __ATOMIC_RELEASE);
    ctx->reserved = 0;
  }
  if (f->own_buf) sp_io_own_buf_reopened(f);
  sp_io_write_state_reopened(f);   /* the new descriptor is asked again */
  /* the path and the mode are the handle's now: a standard stream keeps
     them with no scan to mark them (sp_io_mark_static_stream) */
  sp_io_static_stream_rooted(f);
  /* the barrier again: the opens above allocate, and a collection there
     may have aged f and forgotten it, so an old handle would take a young
     path (and mode) a minor collection never marks */
  sp_gc_wb((void*)f);
  f->path = sp_str_retained(path);
  /* a mode given replaces the handle's, as CRuby's does: an earlier
     #binmode or #set_encoding no longer decides what a read answers */
  if (mode && mode[0]) { f->bin_flag = 0; f->ext_enc = 0; }
  /* and the sync too: the new mode carries none */
  if (mode && mode[0] && f->sync_on) sp_io_set_sync_mode(f, 0);
  if (om != km) f->mode = om;
  if (encoding) sp_File_with_enc_val(f, sp_box_str_new(encoding));
  f->lineno = 0;
}

sp_File *sp_File_reopen(sp_File *f, const char *path, const char *mode) {SP_GC_ROOT(f);SP_GC_ROOT_STR(path);SP_GC_ROOT_STR(mode); sp_gc_wb((void*)f);
  path = sp_str_keep(path);   /* (the File keeps its path, sp_str_keep) */
  if (!f) return f;
  SP_STACK_ASK(4096);
  /* with no mode the handle keeps its own, as CRuby's does: a "w" handle
     reopens for writing (and truncates), an "rb" one stays binary. fopen
     takes the access part of it only: no encoding suffix, no "x" */
  const char *encoding = NULL; SP_GC_ROOT_STR(encoding);
  const char *sep = mode ? strchr(mode, ':') : NULL;
  if (sep && sep != mode) {
    encoding = sp_str_from_bytes(sep + 1, strlen(sep + 1));
    mode = sp_str_from_bytes(mode, (size_t)(sep - mode));
  }
  char km[8]; const char *om = mode && mode[0] ? mode : "r";
  if (!(mode && mode[0]) && f->mode && (f->mode[0] == 'r' || f->mode[0] == 'w' || f->mode[0] == 'a')) {
    int n = 0;
    for (const char *q = f->mode; *q && *q != ':' && n < (int)sizeof km - 1; q++)
      if (*q == 'r' || *q == 'w' || *q == 'a' || *q == '+' || *q == 'b') km[n++] = *q;
    km[n] = 0;
    om = km;
  }
  /* a closed handle carries the shared sentinel, which must not be
     reopened: it gets a fresh stream, once no thread is still inside a
     read of the old one (sp_io_use), whose release would close the new.
     The handle stays reserved until the new stream is in place, so no use
     is taken of the sentinel meanwhile and no second #reopen starts, and
     goes back to closed if the open fails: it was left with neither, and
     every later #reopen of it raised */
  int reserved = 0;
  /* a closed standard stream kept its FILE and its descriptor (sp_File_close):
     it reopens as an open handle does, the descriptor taking the new file,
     and reads as closed until the new stream is in place, so a mode or a
     path that fails leaves it closed */
  int std_closed = SP_ATOMIC_LOAD(&f->closed, __ATOMIC_ACQUIRE) &&
                   (f->fp == stdout || f->fp == stderr || f->fp == stdin);
  if (f->closed && !std_closed) {
    unsigned int u = SP_IO_CLOSING | SP_IO_RETIRED;
    if (!SP_ATOMIC_CAS(&f->uses, &u, SP_IO_CLOSING | SP_IO_RETIRED | SP_IO_REOPENING, 0,
                       __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
      sp_raise_cls("IOError", "stream closed in another thread");
    reserved = 1;
  }
  /* the mode is read first, as File.open reads it, and one it refuses
     raises before anything is opened or truncated */
  int fl = sp_io_mode_open_flags(om);
  if (fl < 0) {
    if (reserved) SP_ATOMIC_STORE(&f->uses, SP_IO_CLOSING | SP_IO_RETIRED, __ATOMIC_RELEASE);
    sp_raise_cls("ArgumentError", sp_sprintf("invalid access mode %s", om));
  }
  if (f->mode && sp_io_mode_open_flags(f->mode) >= 0) sp_io_std_side_check(f, sp_io_mode_open_flags(f->mode), fl);
  /* what the stream buffered goes to the old file before the new one is
     opened: a reopen onto the file's own path truncates after it, as
     CRuby's does, which flushes first */
  int open_stream = (!f->closed || std_closed) && f->fp;
  int owned = (open_stream && !f->closed) ? sp_io_wflush_acquire(f) : 0;
  sp_io_reopen_ctx ctx = { f, path, mode, om, km, fl, reserved, open_stream, encoding };
  sp_exc_guard_state st;
  int raised = sp_exc_call_guarded(sp_File_reopen_body, &ctx, &st);
  if (raised && ctx.reserved)
    SP_ATOMIC_STORE(&f->uses, SP_IO_CLOSING | SP_IO_RETIRED, __ATOMIC_RELEASE);
  if (owned) sp_io_wflush_release(f);
  if (raised) sp_exc_replay(&st);
  return f;
}
