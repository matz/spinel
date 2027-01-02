/* sp_etc.c -- the user and group databases for the `etc` spin package
   (Path B carried C), linked on demand when `require "etc"` appears.

   Each lookup answers one record as a String on the GC heap, or NULL for
   nil when there is no such entry: the fields of the passwd(5) entry
   (name, passwd, uid, gid, gecos, dir, shell) or of the group(5) entry
   (name, passwd, gid, the members joined by commas), separated by the
   unit separator (0x1f). A walk is CRuby's, one getpwent(3) or
   getgrent(3) per step between set*ent and end*ent. The Ruby of the
   package splits the fields and builds the Structs; a walk is
   no more thread-safe than getpwent(3) and getgrent(3) are.

   wasm32-wasi has no user or group database (docs/wasm.md): there a
   lookup finds no entry, a walk finds none, and the login name is
   $USER's. Android's libc has getpwent(3) from API 26, and a build for an
   older API walks no users on any device: Termux's clang targets 24, and
   Termux's own Ruby walks none either.

   The system's configuration (uname, sysconf, confstr and the SC_, CS_
   and PC_ constants) is POSIX's: on Windows and wasm32-wasi the calls
   fail with ENOSYS, which the package raises as NotImplementedError, as
   CRuby leaves them unimplemented where the platform has none. Android's
   libc has no confstr(3), so there confstr fails the same way. */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE   /* sched_getaffinity / CPU_COUNT for Etc.nprocessors */
#endif
#include "spinel/runtime.h"
#ifndef __wasi__
#include <grp.h>
#endif
#if !defined(_WIN32) && !defined(__wasi__)
#include <sys/utsname.h>
#define SP_ETC_POSIX_CONF 1
#endif
#include <errno.h>
#include "sp_userdb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __linux__
#include <sched.h>
#endif

#define SP_ETC_FS "\x1f"

/* A growing byte buffer that ends as one GC string. Only the final
   allocation touches the GC heap, so nothing needs rooting. */
typedef struct {
  char *p;
  size_t n, cap;
} etc_buf;

static void buf_add(etc_buf *b, const char *s, size_t n) {
  if (b->n + n + 1 > b->cap) {
    size_t cap = b->cap ? b->cap * 2 : 256;
    while (cap < b->n + n + 1) cap *= 2;
    char *p = realloc(b->p, cap);
    if (!p) sp_oom_die();
    b->p = p;
    b->cap = cap;
  }
  memcpy(b->p + b->n, s, n);
  b->n += n;
}

static void buf_str(etc_buf *b, const char *s) {
  if (s) buf_add(b, s, strlen(s));
}

static void buf_int(etc_buf *b, long long v) {
  char t[32];
  int n = snprintf(t, sizeof t, "%lld", v);
  buf_add(b, t, (size_t)n);
}

static void buf_fs(etc_buf *b) { buf_add(b, SP_ETC_FS, 1); }

static const char *buf_done(etc_buf *b) {
  char *r = sp_str_alloc_raw(b->n + 1);
  if (b->n) memcpy(r, b->p, b->n);
  r[b->n] = '\0';
  sp_str_set_len(r, b->n);
  free(b->p);
  return r;
}

static void passwd_record(etc_buf *b, const struct passwd *pw) {
  buf_str(b, pw->pw_name);
  buf_fs(b);
  buf_str(b, pw->pw_passwd);
  buf_fs(b);
  buf_int(b, (long long)pw->pw_uid);
  buf_fs(b);
  buf_int(b, (long long)pw->pw_gid);
  buf_fs(b);
  buf_str(b, pw->pw_gecos);
  buf_fs(b);
  buf_str(b, pw->pw_dir);
  buf_fs(b);
  buf_str(b, pw->pw_shell);
}

#ifndef __wasi__
static void group_record(etc_buf *b, const struct group *gr) {
  buf_str(b, gr->gr_name);
  buf_fs(b);
  buf_str(b, gr->gr_passwd);
  buf_fs(b);
  buf_int(b, (long long)gr->gr_gid);
  buf_fs(b);
  for (char **m = gr->gr_mem; m && *m; m++) {
    if (m != gr->gr_mem) buf_add(b, ",", 1);
    buf_str(b, *m);
  }
}

static const char *one_passwd(const struct passwd *pw) {
  if (!pw) return NULL;
  etc_buf b = { 0 };
  passwd_record(&b, pw);
  return buf_done(&b);
}

static const char *one_group(const struct group *gr) {
  if (!gr) return NULL;
  etc_buf b = { 0 };
  group_record(&b, gr);
  return buf_done(&b);
}
/* the entry a lookup found in the memory buf, which is NULL where it found none */
static const char *found_passwd(char *buf, const struct passwd *pw) {
  const char *r = one_passwd(buf ? pw : NULL);
  free(buf);
  return r;
}

static const char *found_group(char *buf, const struct group *gr) {
  const char *r = one_group(buf ? gr : NULL);
  free(buf);
  return r;
}
#endif

/* Etc.getlogin: getlogin(3), else $USER, else nil, as CRuby's etc.c. */
const char *sp_etc_getlogin(void) {
#ifdef __wasi__
  const char *l = NULL;
#else
  const char *l = getlogin();
#endif
  char *own = !l || !*l ? sp_env_dup("USER") : NULL;
  if (own) l = own;
  if (!l || !*l) { free(own); return NULL; }
  size_t n = strlen(l);
  char *r = sp_str_alloc_raw(n + 1);
  memcpy(r, l, n + 1);
  sp_str_set_len(r, n);
  free(own);
  return r;
}

#ifdef __wasi__
const char *sp_etc_getpwnam(const char *name) { (void)name; return NULL; }
const char *sp_etc_getpwuid(sp_int uid) { (void)uid; return NULL; }
const char *sp_etc_getgrnam(const char *name) { (void)name; return NULL; }
const char *sp_etc_getgrgid(sp_int gid) { (void)gid; return NULL; }
#else
const char *sp_etc_getpwnam(const char *name) { struct passwd pw; char *buf = sp_userdb_user(name, &pw); return found_passwd(buf, &pw); }
const char *sp_etc_getpwuid(sp_int uid) { struct passwd pw; char *buf = sp_userdb_uid((uid_t)uid, &pw); return found_passwd(buf, &pw); }
const char *sp_etc_getgrnam(const char *name) { struct group gr; char *buf = sp_userdb_group(name, &gr); return found_group(buf, &gr); }
const char *sp_etc_getgrgid(sp_int gid) { struct group gr; char *buf = sp_userdb_gid((gid_t)gid, &gr); return found_group(buf, &gr); }
#endif

/* Etc.nprocessors: the CPUs in this process's affinity mask on Linux,
   else the online CPUs, as CRuby's etc.c counts them */
sp_int sp_etc_nprocessors(void) {
#ifdef __linux__
  /* a mask wider than the set passed is EINVAL: try a larger set, as
     ruby/etc does */
  for (int ncpu = CPU_SETSIZE; ncpu <= 64 * CPU_SETSIZE; ncpu *= 2) {
    cpu_set_t *set = CPU_ALLOC(ncpu);
    if (!set) break;
    size_t size = CPU_ALLOC_SIZE(ncpu);
    CPU_ZERO_S(size, set);
    int r = sched_getaffinity(0, size, set), err = errno;
    int a = r == 0 ? CPU_COUNT_S(size, set) : 0;
    CPU_FREE(set);
    if (r == 0) { if (a > 0) return a; break; }
    if (err != EINVAL) break;
  }
#endif
#ifdef _SC_NPROCESSORS_ONLN
  long c = sysconf(_SC_NPROCESSORS_ONLN);
  if (c > 0) return (sp_int)c;
#endif
  return 1;
}

/* Etc.getpwent and its kin: one step of the walk over a database, which
   CRuby leaves to the caller to start (setpwent) and end (endpwent). */
#if defined(__wasi__) || (defined(__ANDROID__) && __ANDROID_API__ < 26)
const char *sp_etc_getpwent(void) { return NULL; }
void sp_etc_setpwent(void) {}
void sp_etc_endpwent(void) {}
#else
const char *sp_etc_getpwent(void) { return one_passwd(getpwent()); }
void sp_etc_setpwent(void) { setpwent(); }
void sp_etc_endpwent(void) { endpwent(); }
#endif
#ifdef __wasi__
const char *sp_etc_getgrent(void) { return NULL; }
void sp_etc_setgrent(void) {}
void sp_etc_endgrent(void) {}
#else
const char *sp_etc_getgrent(void) { return one_group(getgrent()); }
void sp_etc_setgrent(void) { setgrent(); }
void sp_etc_endgrent(void) { endgrent(); }
#endif

/* The errno of the last uname, sysconf or confstr that failed, or 0: per
   worker (SP_TLS), and read by the package right after the call, with no
   switch of green thread between, so one thread's failure is not another's. */
static SP_TLS int etc_errno;

sp_int sp_etc_errno(void) { return etc_errno; }

static const char *gc_str(const char *s, size_t n) {
  char *r = sp_str_alloc_raw(n + 1);
  memcpy(r, s, n);
  r[n] = '\0';
  sp_str_set_len(r, n);
  return r;
}

/* The value of an SC_, CS_ or PC_ constant of <unistd.h>, or
   SP_ETC_NONE for a name the platform lacks, which the package leaves
   undefined, as CRuby's ext/etc does. The names are the ones CRuby's
   ext/etc/mkconstants.rb lists. */
#define SP_ETC_NONE (-1)
sp_int sp_etc_const(const char *name) {
#ifdef SP_ETC_POSIX_CONF
  static const struct { const char *name; long value; } k[] = {
#ifdef _SC_AIO_LISTIO_MAX
    { "SC_AIO_LISTIO_MAX", _SC_AIO_LISTIO_MAX },
#endif
#ifdef _SC_AIO_MAX
    { "SC_AIO_MAX", _SC_AIO_MAX },
#endif
#ifdef _SC_AIO_PRIO_DELTA_MAX
    { "SC_AIO_PRIO_DELTA_MAX", _SC_AIO_PRIO_DELTA_MAX },
#endif
#ifdef _SC_ARG_MAX
    { "SC_ARG_MAX", _SC_ARG_MAX },
#endif
#ifdef _SC_ATEXIT_MAX
    { "SC_ATEXIT_MAX", _SC_ATEXIT_MAX },
#endif
#ifdef _SC_BC_BASE_MAX
    { "SC_BC_BASE_MAX", _SC_BC_BASE_MAX },
#endif
#ifdef _SC_BC_DIM_MAX
    { "SC_BC_DIM_MAX", _SC_BC_DIM_MAX },
#endif
#ifdef _SC_BC_SCALE_MAX
    { "SC_BC_SCALE_MAX", _SC_BC_SCALE_MAX },
#endif
#ifdef _SC_BC_STRING_MAX
    { "SC_BC_STRING_MAX", _SC_BC_STRING_MAX },
#endif
#ifdef _SC_CHILD_MAX
    { "SC_CHILD_MAX", _SC_CHILD_MAX },
#endif
#ifdef _SC_CLK_TCK
    { "SC_CLK_TCK", _SC_CLK_TCK },
#endif
#ifdef _SC_COLL_WEIGHTS_MAX
    { "SC_COLL_WEIGHTS_MAX", _SC_COLL_WEIGHTS_MAX },
#endif
#ifdef _SC_DELAYTIMER_MAX
    { "SC_DELAYTIMER_MAX", _SC_DELAYTIMER_MAX },
#endif
#ifdef _SC_EXPR_NEST_MAX
    { "SC_EXPR_NEST_MAX", _SC_EXPR_NEST_MAX },
#endif
#ifdef _SC_HOST_NAME_MAX
    { "SC_HOST_NAME_MAX", _SC_HOST_NAME_MAX },
#endif
#ifdef _SC_IOV_MAX
    { "SC_IOV_MAX", _SC_IOV_MAX },
#endif
#ifdef _SC_LINE_MAX
    { "SC_LINE_MAX", _SC_LINE_MAX },
#endif
#ifdef _SC_LOGIN_NAME_MAX
    { "SC_LOGIN_NAME_MAX", _SC_LOGIN_NAME_MAX },
#endif
#ifdef _SC_NGROUPS_MAX
    { "SC_NGROUPS_MAX", _SC_NGROUPS_MAX },
#endif
#ifdef _SC_GETGR_R_SIZE_MAX
    { "SC_GETGR_R_SIZE_MAX", _SC_GETGR_R_SIZE_MAX },
#endif
#ifdef _SC_GETPW_R_SIZE_MAX
    { "SC_GETPW_R_SIZE_MAX", _SC_GETPW_R_SIZE_MAX },
#endif
#ifdef _SC_MQ_OPEN_MAX
    { "SC_MQ_OPEN_MAX", _SC_MQ_OPEN_MAX },
#endif
#ifdef _SC_MQ_PRIO_MAX
    { "SC_MQ_PRIO_MAX", _SC_MQ_PRIO_MAX },
#endif
#ifdef _SC_OPEN_MAX
    { "SC_OPEN_MAX", _SC_OPEN_MAX },
#endif
#ifdef _SC_ADVISORY_INFO
    { "SC_ADVISORY_INFO", _SC_ADVISORY_INFO },
#endif
#ifdef _SC_BARRIERS
    { "SC_BARRIERS", _SC_BARRIERS },
#endif
#ifdef _SC_ASYNCHRONOUS_IO
    { "SC_ASYNCHRONOUS_IO", _SC_ASYNCHRONOUS_IO },
#endif
#ifdef _SC_CLOCK_SELECTION
    { "SC_CLOCK_SELECTION", _SC_CLOCK_SELECTION },
#endif
#ifdef _SC_CPUTIME
    { "SC_CPUTIME", _SC_CPUTIME },
#endif
#ifdef _SC_FSYNC
    { "SC_FSYNC", _SC_FSYNC },
#endif
#ifdef _SC_IPV6
    { "SC_IPV6", _SC_IPV6 },
#endif
#ifdef _SC_JOB_CONTROL
    { "SC_JOB_CONTROL", _SC_JOB_CONTROL },
#endif
#ifdef _SC_MAPPED_FILES
    { "SC_MAPPED_FILES", _SC_MAPPED_FILES },
#endif
#ifdef _SC_MEMLOCK
    { "SC_MEMLOCK", _SC_MEMLOCK },
#endif
#ifdef _SC_MEMLOCK_RANGE
    { "SC_MEMLOCK_RANGE", _SC_MEMLOCK_RANGE },
#endif
#ifdef _SC_MEMORY_PROTECTION
    { "SC_MEMORY_PROTECTION", _SC_MEMORY_PROTECTION },
#endif
#ifdef _SC_MESSAGE_PASSING
    { "SC_MESSAGE_PASSING", _SC_MESSAGE_PASSING },
#endif
#ifdef _SC_MONOTONIC_CLOCK
    { "SC_MONOTONIC_CLOCK", _SC_MONOTONIC_CLOCK },
#endif
#ifdef _SC_PRIORITIZED_IO
    { "SC_PRIORITIZED_IO", _SC_PRIORITIZED_IO },
#endif
#ifdef _SC_PRIORITY_SCHEDULING
    { "SC_PRIORITY_SCHEDULING", _SC_PRIORITY_SCHEDULING },
#endif
#ifdef _SC_RAW_SOCKETS
    { "SC_RAW_SOCKETS", _SC_RAW_SOCKETS },
#endif
#ifdef _SC_READER_WRITER_LOCKS
    { "SC_READER_WRITER_LOCKS", _SC_READER_WRITER_LOCKS },
#endif
#ifdef _SC_REALTIME_SIGNALS
    { "SC_REALTIME_SIGNALS", _SC_REALTIME_SIGNALS },
#endif
#ifdef _SC_REGEXP
    { "SC_REGEXP", _SC_REGEXP },
#endif
#ifdef _SC_SAVED_IDS
    { "SC_SAVED_IDS", _SC_SAVED_IDS },
#endif
#ifdef _SC_SEMAPHORES
    { "SC_SEMAPHORES", _SC_SEMAPHORES },
#endif
#ifdef _SC_SHARED_MEMORY_OBJECTS
    { "SC_SHARED_MEMORY_OBJECTS", _SC_SHARED_MEMORY_OBJECTS },
#endif
#ifdef _SC_SHELL
    { "SC_SHELL", _SC_SHELL },
#endif
#ifdef _SC_SPAWN
    { "SC_SPAWN", _SC_SPAWN },
#endif
#ifdef _SC_SPIN_LOCKS
    { "SC_SPIN_LOCKS", _SC_SPIN_LOCKS },
#endif
#ifdef _SC_SPORADIC_SERVER
    { "SC_SPORADIC_SERVER", _SC_SPORADIC_SERVER },
#endif
#ifdef _SC_SS_REPL_MAX
    { "SC_SS_REPL_MAX", _SC_SS_REPL_MAX },
#endif
#ifdef _SC_SYNCHRONIZED_IO
    { "SC_SYNCHRONIZED_IO", _SC_SYNCHRONIZED_IO },
#endif
#ifdef _SC_THREAD_ATTR_STACKADDR
    { "SC_THREAD_ATTR_STACKADDR", _SC_THREAD_ATTR_STACKADDR },
#endif
#ifdef _SC_THREAD_ATTR_STACKSIZE
    { "SC_THREAD_ATTR_STACKSIZE", _SC_THREAD_ATTR_STACKSIZE },
#endif
#ifdef _SC_THREAD_CPUTIME
    { "SC_THREAD_CPUTIME", _SC_THREAD_CPUTIME },
#endif
#ifdef _SC_THREAD_PRIO_INHERIT
    { "SC_THREAD_PRIO_INHERIT", _SC_THREAD_PRIO_INHERIT },
#endif
#ifdef _SC_THREAD_PRIO_PROTECT
    { "SC_THREAD_PRIO_PROTECT", _SC_THREAD_PRIO_PROTECT },
#endif
#ifdef _SC_THREAD_PRIORITY_SCHEDULING
    { "SC_THREAD_PRIORITY_SCHEDULING", _SC_THREAD_PRIORITY_SCHEDULING },
#endif
#ifdef _SC_THREAD_PROCESS_SHARED
    { "SC_THREAD_PROCESS_SHARED", _SC_THREAD_PROCESS_SHARED },
#endif
#ifdef _SC_THREAD_ROBUST_PRIO_INHERIT
    { "SC_THREAD_ROBUST_PRIO_INHERIT", _SC_THREAD_ROBUST_PRIO_INHERIT },
#endif
#ifdef _SC_THREAD_ROBUST_PRIO_PROTECT
    { "SC_THREAD_ROBUST_PRIO_PROTECT", _SC_THREAD_ROBUST_PRIO_PROTECT },
#endif
#ifdef _SC_THREAD_SAFE_FUNCTIONS
    { "SC_THREAD_SAFE_FUNCTIONS", _SC_THREAD_SAFE_FUNCTIONS },
#endif
#ifdef _SC_THREAD_SPORADIC_SERVER
    { "SC_THREAD_SPORADIC_SERVER", _SC_THREAD_SPORADIC_SERVER },
#endif
#ifdef _SC_THREADS
    { "SC_THREADS", _SC_THREADS },
#endif
#ifdef _SC_TIMEOUTS
    { "SC_TIMEOUTS", _SC_TIMEOUTS },
#endif
#ifdef _SC_TIMERS
    { "SC_TIMERS", _SC_TIMERS },
#endif
#ifdef _SC_TRACE
    { "SC_TRACE", _SC_TRACE },
#endif
#ifdef _SC_TRACE_EVENT_FILTER
    { "SC_TRACE_EVENT_FILTER", _SC_TRACE_EVENT_FILTER },
#endif
#ifdef _SC_TRACE_EVENT_NAME_MAX
    { "SC_TRACE_EVENT_NAME_MAX", _SC_TRACE_EVENT_NAME_MAX },
#endif
#ifdef _SC_TRACE_INHERIT
    { "SC_TRACE_INHERIT", _SC_TRACE_INHERIT },
#endif
#ifdef _SC_TRACE_LOG
    { "SC_TRACE_LOG", _SC_TRACE_LOG },
#endif
#ifdef _SC_TRACE_NAME_MAX
    { "SC_TRACE_NAME_MAX", _SC_TRACE_NAME_MAX },
#endif
#ifdef _SC_TRACE_SYS_MAX
    { "SC_TRACE_SYS_MAX", _SC_TRACE_SYS_MAX },
#endif
#ifdef _SC_TRACE_USER_EVENT_MAX
    { "SC_TRACE_USER_EVENT_MAX", _SC_TRACE_USER_EVENT_MAX },
#endif
#ifdef _SC_TYPED_MEMORY_OBJECTS
    { "SC_TYPED_MEMORY_OBJECTS", _SC_TYPED_MEMORY_OBJECTS },
#endif
#ifdef _SC_VERSION
    { "SC_VERSION", _SC_VERSION },
#endif
#ifdef _SC_V7_ILP32_OFF32
    { "SC_V7_ILP32_OFF32", _SC_V7_ILP32_OFF32 },
#endif
#ifdef _SC_V7_ILP32_OFFBIG
    { "SC_V7_ILP32_OFFBIG", _SC_V7_ILP32_OFFBIG },
#endif
#ifdef _SC_V7_LP64_OFF64
    { "SC_V7_LP64_OFF64", _SC_V7_LP64_OFF64 },
#endif
#ifdef _SC_V7_LPBIG_OFFBIG
    { "SC_V7_LPBIG_OFFBIG", _SC_V7_LPBIG_OFFBIG },
#endif
#ifdef _SC_V6_ILP32_OFF32
    { "SC_V6_ILP32_OFF32", _SC_V6_ILP32_OFF32 },
#endif
#ifdef _SC_V6_ILP32_OFFBIG
    { "SC_V6_ILP32_OFFBIG", _SC_V6_ILP32_OFFBIG },
#endif
#ifdef _SC_V6_LP64_OFF64
    { "SC_V6_LP64_OFF64", _SC_V6_LP64_OFF64 },
#endif
#ifdef _SC_V6_LPBIG_OFFBIG
    { "SC_V6_LPBIG_OFFBIG", _SC_V6_LPBIG_OFFBIG },
#endif
#ifdef _SC_2_C_BIND
    { "SC_2_C_BIND", _SC_2_C_BIND },
#endif
#ifdef _SC_2_C_DEV
    { "SC_2_C_DEV", _SC_2_C_DEV },
#endif
#ifdef _SC_2_CHAR_TERM
    { "SC_2_CHAR_TERM", _SC_2_CHAR_TERM },
#endif
#ifdef _SC_2_FORT_DEV
    { "SC_2_FORT_DEV", _SC_2_FORT_DEV },
#endif
#ifdef _SC_2_FORT_RUN
    { "SC_2_FORT_RUN", _SC_2_FORT_RUN },
#endif
#ifdef _SC_2_LOCALEDEF
    { "SC_2_LOCALEDEF", _SC_2_LOCALEDEF },
#endif
#ifdef _SC_2_PBS
    { "SC_2_PBS", _SC_2_PBS },
#endif
#ifdef _SC_2_PBS_ACCOUNTING
    { "SC_2_PBS_ACCOUNTING", _SC_2_PBS_ACCOUNTING },
#endif
#ifdef _SC_2_PBS_CHECKPOINT
    { "SC_2_PBS_CHECKPOINT", _SC_2_PBS_CHECKPOINT },
#endif
#ifdef _SC_2_PBS_LOCATE
    { "SC_2_PBS_LOCATE", _SC_2_PBS_LOCATE },
#endif
#ifdef _SC_2_PBS_MESSAGE
    { "SC_2_PBS_MESSAGE", _SC_2_PBS_MESSAGE },
#endif
#ifdef _SC_2_PBS_TRACK
    { "SC_2_PBS_TRACK", _SC_2_PBS_TRACK },
#endif
#ifdef _SC_2_SW_DEV
    { "SC_2_SW_DEV", _SC_2_SW_DEV },
#endif
#ifdef _SC_2_UPE
    { "SC_2_UPE", _SC_2_UPE },
#endif
#ifdef _SC_2_VERSION
    { "SC_2_VERSION", _SC_2_VERSION },
#endif
#ifdef _SC_PAGE_SIZE
    { "SC_PAGE_SIZE", _SC_PAGE_SIZE },
#endif
#ifdef _SC_PAGESIZE
    { "SC_PAGESIZE", _SC_PAGESIZE },
#endif
#ifdef _SC_THREAD_DESTRUCTOR_ITERATIONS
    { "SC_THREAD_DESTRUCTOR_ITERATIONS", _SC_THREAD_DESTRUCTOR_ITERATIONS },
#endif
#ifdef _SC_THREAD_KEYS_MAX
    { "SC_THREAD_KEYS_MAX", _SC_THREAD_KEYS_MAX },
#endif
#ifdef _SC_THREAD_STACK_MIN
    { "SC_THREAD_STACK_MIN", _SC_THREAD_STACK_MIN },
#endif
#ifdef _SC_THREAD_THREADS_MAX
    { "SC_THREAD_THREADS_MAX", _SC_THREAD_THREADS_MAX },
#endif
#ifdef _SC_RE_DUP_MAX
    { "SC_RE_DUP_MAX", _SC_RE_DUP_MAX },
#endif
#ifdef _SC_RTSIG_MAX
    { "SC_RTSIG_MAX", _SC_RTSIG_MAX },
#endif
#ifdef _SC_SEM_NSEMS_MAX
    { "SC_SEM_NSEMS_MAX", _SC_SEM_NSEMS_MAX },
#endif
#ifdef _SC_SEM_VALUE_MAX
    { "SC_SEM_VALUE_MAX", _SC_SEM_VALUE_MAX },
#endif
#ifdef _SC_SIGQUEUE_MAX
    { "SC_SIGQUEUE_MAX", _SC_SIGQUEUE_MAX },
#endif
#ifdef _SC_STREAM_MAX
    { "SC_STREAM_MAX", _SC_STREAM_MAX },
#endif
#ifdef _SC_SYMLOOP_MAX
    { "SC_SYMLOOP_MAX", _SC_SYMLOOP_MAX },
#endif
#ifdef _SC_TIMER_MAX
    { "SC_TIMER_MAX", _SC_TIMER_MAX },
#endif
#ifdef _SC_TTY_NAME_MAX
    { "SC_TTY_NAME_MAX", _SC_TTY_NAME_MAX },
#endif
#ifdef _SC_TZNAME_MAX
    { "SC_TZNAME_MAX", _SC_TZNAME_MAX },
#endif
#ifdef _SC_XOPEN_CRYPT
    { "SC_XOPEN_CRYPT", _SC_XOPEN_CRYPT },
#endif
#ifdef _SC_XOPEN_ENH_I18N
    { "SC_XOPEN_ENH_I18N", _SC_XOPEN_ENH_I18N },
#endif
#ifdef _SC_XOPEN_REALTIME
    { "SC_XOPEN_REALTIME", _SC_XOPEN_REALTIME },
#endif
#ifdef _SC_XOPEN_REALTIME_THREADS
    { "SC_XOPEN_REALTIME_THREADS", _SC_XOPEN_REALTIME_THREADS },
#endif
#ifdef _SC_XOPEN_SHM
    { "SC_XOPEN_SHM", _SC_XOPEN_SHM },
#endif
#ifdef _SC_XOPEN_STREAMS
    { "SC_XOPEN_STREAMS", _SC_XOPEN_STREAMS },
#endif
#ifdef _SC_XOPEN_UNIX
    { "SC_XOPEN_UNIX", _SC_XOPEN_UNIX },
#endif
#ifdef _SC_XOPEN_UUCP
    { "SC_XOPEN_UUCP", _SC_XOPEN_UUCP },
#endif
#ifdef _SC_XOPEN_VERSION
    { "SC_XOPEN_VERSION", _SC_XOPEN_VERSION },
#endif
#ifdef _SC_PHYS_PAGES
    { "SC_PHYS_PAGES", _SC_PHYS_PAGES },
#endif
#ifdef _SC_AVPHYS_PAGES
    { "SC_AVPHYS_PAGES", _SC_AVPHYS_PAGES },
#endif
#ifdef _SC_NPROCESSORS_CONF
    { "SC_NPROCESSORS_CONF", _SC_NPROCESSORS_CONF },
#endif
#ifdef _SC_NPROCESSORS_ONLN
    { "SC_NPROCESSORS_ONLN", _SC_NPROCESSORS_ONLN },
#endif
#ifdef _SC_CPUSET_SIZE
    { "SC_CPUSET_SIZE", _SC_CPUSET_SIZE },
#endif
#ifdef _CS_PATH
    { "CS_PATH", _CS_PATH },
#endif
#ifdef _CS_POSIX_V7_ILP32_OFF32_CFLAGS
    { "CS_POSIX_V7_ILP32_OFF32_CFLAGS", _CS_POSIX_V7_ILP32_OFF32_CFLAGS },
#endif
#ifdef _CS_POSIX_V7_ILP32_OFF32_LDFLAGS
    { "CS_POSIX_V7_ILP32_OFF32_LDFLAGS", _CS_POSIX_V7_ILP32_OFF32_LDFLAGS },
#endif
#ifdef _CS_POSIX_V7_ILP32_OFF32_LIBS
    { "CS_POSIX_V7_ILP32_OFF32_LIBS", _CS_POSIX_V7_ILP32_OFF32_LIBS },
#endif
#ifdef _CS_POSIX_V7_ILP32_OFFBIG_CFLAGS
    { "CS_POSIX_V7_ILP32_OFFBIG_CFLAGS", _CS_POSIX_V7_ILP32_OFFBIG_CFLAGS },
#endif
#ifdef _CS_POSIX_V7_ILP32_OFFBIG_LDFLAGS
    { "CS_POSIX_V7_ILP32_OFFBIG_LDFLAGS", _CS_POSIX_V7_ILP32_OFFBIG_LDFLAGS },
#endif
#ifdef _CS_POSIX_V7_ILP32_OFFBIG_LIBS
    { "CS_POSIX_V7_ILP32_OFFBIG_LIBS", _CS_POSIX_V7_ILP32_OFFBIG_LIBS },
#endif
#ifdef _CS_POSIX_V7_LP64_OFF64_CFLAGS
    { "CS_POSIX_V7_LP64_OFF64_CFLAGS", _CS_POSIX_V7_LP64_OFF64_CFLAGS },
#endif
#ifdef _CS_POSIX_V7_LP64_OFF64_LDFLAGS
    { "CS_POSIX_V7_LP64_OFF64_LDFLAGS", _CS_POSIX_V7_LP64_OFF64_LDFLAGS },
#endif
#ifdef _CS_POSIX_V7_LP64_OFF64_LIBS
    { "CS_POSIX_V7_LP64_OFF64_LIBS", _CS_POSIX_V7_LP64_OFF64_LIBS },
#endif
#ifdef _CS_POSIX_V7_LPBIG_OFFBIG_CFLAGS
    { "CS_POSIX_V7_LPBIG_OFFBIG_CFLAGS", _CS_POSIX_V7_LPBIG_OFFBIG_CFLAGS },
#endif
#ifdef _CS_POSIX_V7_LPBIG_OFFBIG_LDFLAGS
    { "CS_POSIX_V7_LPBIG_OFFBIG_LDFLAGS", _CS_POSIX_V7_LPBIG_OFFBIG_LDFLAGS },
#endif
#ifdef _CS_POSIX_V7_LPBIG_OFFBIG_LIBS
    { "CS_POSIX_V7_LPBIG_OFFBIG_LIBS", _CS_POSIX_V7_LPBIG_OFFBIG_LIBS },
#endif
#ifdef _CS_POSIX_V7_THREADS_CFLAGS
    { "CS_POSIX_V7_THREADS_CFLAGS", _CS_POSIX_V7_THREADS_CFLAGS },
#endif
#ifdef _CS_POSIX_V7_THREADS_LDFLAGS
    { "CS_POSIX_V7_THREADS_LDFLAGS", _CS_POSIX_V7_THREADS_LDFLAGS },
#endif
#ifdef _CS_POSIX_V7_WIDTH_RESTRICTED_ENVS
    { "CS_POSIX_V7_WIDTH_RESTRICTED_ENVS", _CS_POSIX_V7_WIDTH_RESTRICTED_ENVS },
#endif
#ifdef _CS_V7_ENV
    { "CS_V7_ENV", _CS_V7_ENV },
#endif
#ifdef _CS_POSIX_V6_ILP32_OFF32_CFLAGS
    { "CS_POSIX_V6_ILP32_OFF32_CFLAGS", _CS_POSIX_V6_ILP32_OFF32_CFLAGS },
#endif
#ifdef _CS_POSIX_V6_ILP32_OFF32_LDFLAGS
    { "CS_POSIX_V6_ILP32_OFF32_LDFLAGS", _CS_POSIX_V6_ILP32_OFF32_LDFLAGS },
#endif
#ifdef _CS_POSIX_V6_ILP32_OFF32_LIBS
    { "CS_POSIX_V6_ILP32_OFF32_LIBS", _CS_POSIX_V6_ILP32_OFF32_LIBS },
#endif
#ifdef _CS_POSIX_V6_ILP32_OFFBIG_CFLAGS
    { "CS_POSIX_V6_ILP32_OFFBIG_CFLAGS", _CS_POSIX_V6_ILP32_OFFBIG_CFLAGS },
#endif
#ifdef _CS_POSIX_V6_ILP32_OFFBIG_LDFLAGS
    { "CS_POSIX_V6_ILP32_OFFBIG_LDFLAGS", _CS_POSIX_V6_ILP32_OFFBIG_LDFLAGS },
#endif
#ifdef _CS_POSIX_V6_ILP32_OFFBIG_LIBS
    { "CS_POSIX_V6_ILP32_OFFBIG_LIBS", _CS_POSIX_V6_ILP32_OFFBIG_LIBS },
#endif
#ifdef _CS_POSIX_V6_LP64_OFF64_CFLAGS
    { "CS_POSIX_V6_LP64_OFF64_CFLAGS", _CS_POSIX_V6_LP64_OFF64_CFLAGS },
#endif
#ifdef _CS_POSIX_V6_LP64_OFF64_LDFLAGS
    { "CS_POSIX_V6_LP64_OFF64_LDFLAGS", _CS_POSIX_V6_LP64_OFF64_LDFLAGS },
#endif
#ifdef _CS_POSIX_V6_LP64_OFF64_LIBS
    { "CS_POSIX_V6_LP64_OFF64_LIBS", _CS_POSIX_V6_LP64_OFF64_LIBS },
#endif
#ifdef _CS_POSIX_V6_LPBIG_OFFBIG_CFLAGS
    { "CS_POSIX_V6_LPBIG_OFFBIG_CFLAGS", _CS_POSIX_V6_LPBIG_OFFBIG_CFLAGS },
#endif
#ifdef _CS_POSIX_V6_LPBIG_OFFBIG_LDFLAGS
    { "CS_POSIX_V6_LPBIG_OFFBIG_LDFLAGS", _CS_POSIX_V6_LPBIG_OFFBIG_LDFLAGS },
#endif
#ifdef _CS_POSIX_V6_LPBIG_OFFBIG_LIBS
    { "CS_POSIX_V6_LPBIG_OFFBIG_LIBS", _CS_POSIX_V6_LPBIG_OFFBIG_LIBS },
#endif
#ifdef _CS_POSIX_V6_WIDTH_RESTRICTED_ENVS
    { "CS_POSIX_V6_WIDTH_RESTRICTED_ENVS", _CS_POSIX_V6_WIDTH_RESTRICTED_ENVS },
#endif
#ifdef _CS_V6_ENV
    { "CS_V6_ENV", _CS_V6_ENV },
#endif
#ifdef _CS_GNU_LIBC_VERSION
    { "CS_GNU_LIBC_VERSION", _CS_GNU_LIBC_VERSION },
#endif
#ifdef _CS_GNU_LIBPTHREAD_VERSION
    { "CS_GNU_LIBPTHREAD_VERSION", _CS_GNU_LIBPTHREAD_VERSION },
#endif
#ifdef _PC_FILESIZEBITS
    { "PC_FILESIZEBITS", _PC_FILESIZEBITS },
#endif
#ifdef _PC_LINK_MAX
    { "PC_LINK_MAX", _PC_LINK_MAX },
#endif
#ifdef _PC_MAX_CANON
    { "PC_MAX_CANON", _PC_MAX_CANON },
#endif
#ifdef _PC_MAX_INPUT
    { "PC_MAX_INPUT", _PC_MAX_INPUT },
#endif
#ifdef _PC_NAME_MAX
    { "PC_NAME_MAX", _PC_NAME_MAX },
#endif
#ifdef _PC_PATH_MAX
    { "PC_PATH_MAX", _PC_PATH_MAX },
#endif
#ifdef _PC_PIPE_BUF
    { "PC_PIPE_BUF", _PC_PIPE_BUF },
#endif
#ifdef _PC_2_SYMLINKS
    { "PC_2_SYMLINKS", _PC_2_SYMLINKS },
#endif
#ifdef _PC_ALLOC_SIZE_MIN
    { "PC_ALLOC_SIZE_MIN", _PC_ALLOC_SIZE_MIN },
#endif
#ifdef _PC_REC_INCR_XFER_SIZE
    { "PC_REC_INCR_XFER_SIZE", _PC_REC_INCR_XFER_SIZE },
#endif
#ifdef _PC_REC_MAX_XFER_SIZE
    { "PC_REC_MAX_XFER_SIZE", _PC_REC_MAX_XFER_SIZE },
#endif
#ifdef _PC_REC_MIN_XFER_SIZE
    { "PC_REC_MIN_XFER_SIZE", _PC_REC_MIN_XFER_SIZE },
#endif
#ifdef _PC_REC_XFER_ALIGN
    { "PC_REC_XFER_ALIGN", _PC_REC_XFER_ALIGN },
#endif
#ifdef _PC_SYMLINK_MAX
    { "PC_SYMLINK_MAX", _PC_SYMLINK_MAX },
#endif
#ifdef _PC_CHOWN_RESTRICTED
    { "PC_CHOWN_RESTRICTED", _PC_CHOWN_RESTRICTED },
#endif
#ifdef _PC_NO_TRUNC
    { "PC_NO_TRUNC", _PC_NO_TRUNC },
#endif
#ifdef _PC_VDISABLE
    { "PC_VDISABLE", _PC_VDISABLE },
#endif
#ifdef _PC_ASYNC_IO
    { "PC_ASYNC_IO", _PC_ASYNC_IO },
#endif
#ifdef _PC_PRIO_IO
    { "PC_PRIO_IO", _PC_PRIO_IO },
#endif
#ifdef _PC_SYNC_IO
    { "PC_SYNC_IO", _PC_SYNC_IO },
#endif
#ifdef _PC_TIMESTAMP_RESOLUTION
    { "PC_TIMESTAMP_RESOLUTION", _PC_TIMESTAMP_RESOLUTION },
#endif
  };
  for (size_t i = 0; i < sizeof k / sizeof k[0]; i++)
    if (strcmp(k[i].name, name) == 0) return (sp_int)k[i].value;
#else
  (void)name;
#endif
  return SP_ETC_NONE;
}

/* Etc.uname: the five fields of uname(2), separated by the unit
   separator, or NULL with the errno kept. */
const char *sp_etc_uname(void) {
#ifdef SP_ETC_POSIX_CONF
  struct utsname u;
  if (uname(&u) == -1) { etc_errno = errno; return NULL; }
  etc_errno = 0;
  etc_buf b = { 0 };
  buf_str(&b, u.sysname);
  buf_fs(&b);
  buf_str(&b, u.nodename);
  buf_fs(&b);
  buf_str(&b, u.release);
  buf_fs(&b);
  buf_str(&b, u.version);
  buf_fs(&b);
  buf_str(&b, u.machine);
  return buf_done(&b);
#else
  etc_errno = ENOSYS;
  return NULL;
#endif
}

/* Etc.sysconf: sysconf(3); -1 with the errno kept, 0 for no limit. */
sp_int sp_etc_sysconf(sp_int name) {
#ifdef SP_ETC_POSIX_CONF
  errno = 0;
  long r = sysconf((int)name);
  etc_errno = r == -1 ? errno : 0;
  return (sp_int)r;
#else
  (void)name;
  etc_errno = ENOSYS;
  return -1;
#endif
}

/* Etc.confstr: confstr(3), or NULL with the errno kept (0 when the
   variable has no value). */
const char *sp_etc_confstr(sp_int name) {
#if defined(SP_ETC_POSIX_CONF) && !defined(__ANDROID__)
  errno = 0;
  size_t n = confstr((int)name, NULL, 0);
  if (n == 0) { etc_errno = errno; return NULL; }
  char *buf = malloc(n);
  if (!buf) sp_oom_die();
  errno = 0;
  size_t m = confstr((int)name, buf, n);
  if (m == 0 || m > n) { etc_errno = m ? EAGAIN : errno; free(buf); return NULL; }
  etc_errno = 0;
  const char *r = gc_str(buf, strlen(buf));
  free(buf);
  return r;
#else
  (void)name;
  etc_errno = ENOSYS;
  return NULL;
#endif
}

/* Etc.sysconfdir: the system's configuration directory. CRuby answers
   the sysconfdir it was built with; a compiled program has none, so
   this is the one such a build uses on the platform. */
const char *sp_etc_sysconfdir(void) {
#ifdef _WIN32
  const char *d = getenv("ProgramData");
  if (!d || !*d) d = "C:\\ProgramData";
#else
  const char *d = "/etc";
#endif
  return gc_str(d, strlen(d));
}

/* Etc.systmpdir: the system's temporary directory, ignoring $TMPDIR:
   the per-user one on macOS, as CRuby's, else /tmp; on Windows the
   Temp directory under the system root. */
const char *sp_etc_systmpdir(void) {
#if defined(_CS_DARWIN_USER_TEMP_DIR)
  char path[1024];
  size_t n = confstr(_CS_DARWIN_USER_TEMP_DIR, path, sizeof path);
  if (n > 0 && n <= sizeof path) return gc_str(path, n - 1);
#elif defined(_WIN32)
  const char *root = getenv("SystemRoot");
  if (!root || !*root) root = "C:\\Windows";
  size_t n = strlen(root);
  char *r = sp_str_alloc_raw(n + 6);
  memcpy(r, root, n);
  memcpy(r + n, "\\Temp", 6);
  sp_str_set_len(r, n + 5);
  return r;
#endif
  return gc_str("/tmp", 4);
}
