/* lib/sp_process.c -- Process.spawn and Process.waitpid2 (CRuby-compatible)
 *
 * Lives in its own TU because the codegen calls sp_process_spawn
 * with pre-resolved positional args (in_fd, out_fd, err_fd, pgroup,
 * rlimit_cpu, rlimit_as, chdir, owned). The codegen turns each option
 * into one of them; the in/out/err redirects are found in opts at run
 * time by sp_process_redirect_value (lib/sp_poly_cold.c), grouped keys
 * ([:out, :err] =>) included; the runtime just needs primitive int
 * / int-fd / int-pgroup / int-rlimit values. The cmd is either a
 * String or an Array (boxed as a PolyArray). args is a PolyArray of
 * extra String args appended after cmd.
 *
 * The TU deliberately does NOT include spinel_rt.h (it pulls in only
 * sp_alloc.h and the low-level headers). spinel_rt.h's static-inline
 * family references sp_class_to_s / sp_sym_to_s which are emitted
 * per-program by the codegen and not present in the runtime archive;
 * including spinel_rt.h from here would force those symbols into the
 * link and break the build.
 *
 * Process.spawn(cmd, *args, opts) -> child pid
 * Process.waitpid2(pid) -> [pid, raw_status]
 *
 * opts is a PolyArray with these slots (slots after 7 are optional):
 *   [0] in_fd        - Integer fd (>= 0), -1 for false/nil/absent, -2 for :close (SP_SPAWN_FD_CLOSE). An IO
 *                      was resolved to its fd by the codegen; a String
 *                      path was opened here, by sp_process_open_redirect,
 *                      which the generated program calls before this
 *   [1] out_fd       - same conventions
 *   [2] err_fd       - same conventions
 *   [3] pgroup       - Integer (0=inherit, 1=new, >1=specific pgid)
 *   [4] rlimit_cpu   - Integer (seconds), nil = no limit
 *   [5] rlimit_as    - Integer (bytes), nil = no limit
 *   [6] chdir        - String path or nil
 *   [7] owned        - Integer bit mask, bit 0/1/2 set when [0]/[1]/[2]
 *                      is an fd sp_process_open_redirect opened for this
 *                      spawn; those are closed here once the child has
 *                      its copies, and on every raise this file makes
 *                      before the fork.
 *                      A caller's IO or Integer fd is never in the mask.
 *   [8] env          - the Hash a call gave before the command, or nil.
 *   [9] unsetenv_others - true clears inherited entries; false/nil keeps them.
 *  [10] past_std     - the redirections of the descriptors past 2
 *                      (`3 => w`), or nil: a flat Array of six values each,
 *                      which sp_process_redirect_past_std builds
 *                      (lib/sp_poly_cold.c): the descriptor of the child,
 *                      the kind (SP_SPAWN_X_*), a descriptor (of this
 *                      process for a dup, of the child for [:child, n]), a
 *                      path, its open flags and its permission. The child
 *                      opens a path itself, so no fd of these is the
 *                      parent's to close.
 *  [11] close_others - true marks unredirected descriptors past 2 close-on-exec.
 *  [12] umask        - Integer the child's umask is set to; nil keeps the parent's.
 *  [13] the options Hash as the call gave it, when it gave one: its keys are
 *                      checked after the redirections and the command
 *                      (spawn_keys_check).
 *
 * An IO value in opts[0..2] is resolved to its fd by the codegen (which
 * has access to sp_File_fileno); a String value reaches the runtime
 * through sp_process_open_redirect. The [:child, :out|:err|Integer]
 * form is resolved by the codegen (it sees the literal array at parse
 * time).
 */

#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>
#if defined(__linux__)
#include <sys/syscall.h>
#endif

#if defined(_WIN32)
#include <spawn.h>
#else
#include <dirent.h>
#include <poll.h>
#endif

#include "sp_alloc.h"   /* sp_PolyArray, sp_RbVal, sp_box_*, sp_raise_cls */
#include "sp_process_status.h"   /* sp_ProcessStatus, sp_box_process_status */
#include "sp_system.h"   /* sp_last_status: $? */
#include "sp_io.h"       /* sp_File: the File a $stdout the program assigns holds */
#include "sp_exc.h"      /* sp_exc_cls_matches */

/* The program's buffered output, ahead of a child's: stdout and stderr, the two
   CRuby flushes. fflush(NULL) takes every stream's lock, and on macOS it could
   wait for good on one, with Files opened and closed on other threads. A thread
   parked for a collection, or a fiber switched out while its worker held one,
   may hold such a lock, and the
   collection would wait for this thread while it waits for the lock. So the
   flush is done out of the world, as a blocking native call is: the flush
   touches no Ruby object. */
#ifdef SP_THREADS
extern int sp_stack_lacks(size_t frames);   /* lib/sp_fiber.c */
extern SP_NORETURN void sp_stack_too_deep(void);
extern void sp_native_enter(void);   /* lib/sp_sched.c; see the note at the top on this TU's includes */
extern void sp_native_leave(void);
#endif
/* A program that assigns $stdout or $stderr gives the address of its global
   here at start, with whether the global is boxed (it may hold a StringIO):
   the File it holds is what CRuby flushes. The File is read, and a use of its
   stream taken, in the world, before the flush leaves it: out of the world
   this worker's roots are only what it published on the way out, and another
   thread may reassign the global and close the File meanwhile. So the File
   is rooted here before the way out publishes the roots, and the use keeps a
   close from releasing the FILE under the flush; it is dropped back in the
   world. */
void *sp_std_out_slot = NULL, *sp_std_err_slot = NULL;
int sp_std_out_boxed = 0, sp_std_err_boxed = 0;
static sp_File *sp_std_slot_file(void *slot, int boxed) {
  if (!slot) return NULL;
  if (boxed) {
    sp_RbVal v = *(sp_RbVal *)slot;
    return (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO) ? (sp_File *)v.v.p : NULL;
  }
  return *(sp_File **)slot;
}
static void sp_flush_std_now(FILE *out, FILE *err) {
  if (out) fflush(out);
  if (err) fflush(err);
  fflush(stdout);
  fflush(stderr);
}
static void sp_flush_std_pending_run(void *p) {
  sp_io_flush_pending((sp_File *)p);
}
void sp_io_flush_std_file(sp_File *f) {
  if (!f || sp_File_closed_p(f)) return;
  SP_GC_ROOT(f);
  sp_exc_guard_state st;
  if (sp_exc_call_guarded(sp_flush_std_pending_run, f, &st)) {
    if (st.uw_kind != 0 || st.stack_overflow || !st.cls ||
        (!sp_exc_cls_matches(st.cls, "IOError") &&
         !sp_exc_cls_matches(st.cls, "SystemCallError")))
      sp_exc_replay(&st);
  }
}
static void sp_flush_std_streams_run(void *p) {
  (void)p;
  sp_flush_std_streams();
}
void sp_flush_std_streams(void) {
  sp_File *fo = sp_std_slot_file(sp_std_out_slot, sp_std_out_boxed);
  sp_File *fe = sp_std_slot_file(sp_std_err_slot, sp_std_err_boxed);
  sp_File *so = sp_io_stdout();
  sp_File *se = sp_io_stderr();
  SP_GC_ROOT(fo); SP_GC_ROOT(fe);
  /* Drain retained wbuf and parkable stdio output before taking sp_io_hold
     and leaving the world, where parking is safe. */
  sp_io_flush_std_file(fo);
  if (fe && fe != fo) sp_io_flush_std_file(fe);
  if (so && so != fo && so != fe) sp_io_flush_std_file(so);
  if (se && se != fo && se != fe && se != so) sp_io_flush_std_file(se);
  FILE *out = sp_io_hold(fo), *err = sp_io_hold(fe);
#ifdef SP_THREADS
  sp_native_enter();
  sp_flush_std_now(out, err);
  sp_native_leave();
#else
  sp_flush_std_now(out, err);
#endif
  if (out) sp_io_release(fo);
  if (err) sp_io_release(fe);
}

#if !defined(_WIN32)
extern char **environ;
#endif

/* Local error-message builder. Returns a static buffer; copy the
   result before another call. Avoids sp_sprintf which would pull
   sp_class_to_s / sp_sym_to_s into the link. */
static SP_TLS char sp_err_buf[512];
static const char *sp_errf_errno(const char *prefix, int err) {
  snprintf(sp_err_buf, sizeof sp_err_buf, "%s - %s", prefix, strerror(err));
  return sp_err_buf;
}
/* CRuby's SystemCallError message for a named path: the strerror text,
   then the path that failed, as `No such file or directory - /bin/nope`. */
static const char *sp_errf_path(int err, const char *path) {
  snprintf(sp_err_buf, sizeof sp_err_buf, "%s - %s", strerror(err), path);
  return sp_err_buf;
}

/* CRuby's TypeError for a [program, argv0] element that is no String */
static const char *sp_errf_conv(sp_RbVal v) {
  const char *k = v.tag == SP_TAG_INT ? "Integer" : v.tag == SP_TAG_FLT ? "Float"
                : v.tag == SP_TAG_NIL ? "nil" : v.tag == SP_TAG_SYM ? "Symbol"
                : v.tag == SP_TAG_BOOL ? (v.v.i ? "true" : "false") : "Object";
  snprintf(sp_err_buf, sizeof sp_err_buf, "no implicit conversion of %s into String", k);
  return sp_err_buf;
}

/* Apply the redirect in the child: dup2 src_fd onto target_fd, close src.
   src_fd < 0 means the caller did not pass that slot in the opts hash
   (the codegen initialises every slot to -1 and overwrites only the ones
   the user set); in that case the fd is left inherited from the parent.
   CRuby semantics: an unset :in/:out/:err slot is inherit, not /dev/null.
   The previous /dev/null behaviour silently swallowed the child's stderr
   and made `Process.spawn("cc -c foo.c")` in verbose mode look like it
   produced no output. */
/* `in: :close`: the child's descriptor is closed, once every copy is made
   (close_std_marked): `in: :close, out: 0` copies the parent's stdin to the
   child's stdout first. */
#define SP_SPAWN_FD_CLOSE (-2)
static int apply_redirect(int target_fd, int src_fd) {
  if (src_fd < 0) return 0;   /* (unset, or :close) */
  if (src_fd != target_fd) { dup2(src_fd, target_fd); return 0; }
  /* already in place (a pipe took a free fd 0): no dup2 clears close-on-exec */
  int fl = fcntl(target_fd, F_GETFD);
  if (fl < 0) return -1;
  return (fl & FD_CLOEXEC) ? fcntl(target_fd, F_SETFD, fl & ~FD_CLOEXEC) : 0;
}

/* Close the source descriptors, once every dup2 above has been made. Not
   inside apply_redirect: `out: f, err: f` names one descriptor twice, and
   closing it after the first redirect left the second dup2 working on a
   closed fd -- silently, so the child's stderr went nowhere (#4176). */
static void close_redirect_srcs(int in_fd, int out_fd, int err_fd) {
  int fds[3]; int n = 0;
  if (in_fd  > 2) fds[n++] = in_fd;
  if (out_fd > 2) fds[n++] = out_fd;
  if (err_fd > 2) fds[n++] = err_fd;
  for (int i = 0; i < n; i++) {
    int dup = 0;
    for (int j = 0; j < i; j++) if (fds[j] == fds[i]) dup = 1;
    if (!dup) close(fds[i]);
  }
}

/* The program a spawn starts, or an exec becomes, gets its standard streams
   blocking, as CRuby hands them over: the redirected ones, and the ones it
   inherits (-1, a slot left as it is) -- a stream the program reopened on an
   end of IO.pipe, which is O_NONBLOCK (sp_io_pipe_reader, sp_sock_write),
   failed the program's read with EAGAIN before anything was written, and
   its write once the pipe was full. A stream the program closes
   (SP_SPAWN_FD_CLOSE) is not its to give. The flag lives on the description
   the child shares, so it is cleared here, before the fork, and the
   parent's own handles on it ask for it again. */
void sp_process_give_blocking(int in_fd, int out_fd, int err_fd) {
  int fds[3] = { in_fd, out_fd, err_fd };
  for (int i = 0; i < 3; i++) if (fds[i] == -1) fds[i] = i;
  /* sp_io_nb_lock (all stripes of sp_io_nb_stripes): a clear between another
     thread's set of the flag and its read(2) or write(2) would leave that
     call waiting (sp_io.c). Always bump child_fds_gen even when 0..2 are
     closed, because extra redirections (3 => io) or close_others: false may
     still share open file descriptions with the child. */
  extern void sp_io_nb_lock(void), sp_io_nb_unlock(void);
  extern void sp_io_child_fds_given(void);
  sp_io_nb_lock();
  for (int i = 0; i < 3; i++) {
    if (fds[i] < 0) continue;
    int fl = fcntl(fds[i], F_GETFL);
    if (fl >= 0 && (fl & O_NONBLOCK)) fcntl(fds[i], F_SETFL, fl & ~O_NONBLOCK);
  }
  sp_io_child_fds_given();
  sp_io_nb_unlock();
}

/* The fds this spawn opened itself, one slot each for in/out/err and -1
   where the slot came from the caller (an IO, an Integer, nothing). Only
   these are the spawn's to close: the child closes its copies after the
   dup2s above, and the parent closes its own once the child has them. */
static void close_owned(const int *owned) {
  for (int i = 0; i < 3; i++) if (owned[i] >= 0) close(owned[i]);
}

/* Raise on the spawn's behalf: the fds it opened are released first, so a
   spawn that never forks does not leave them behind. errno survives the
   closes for the Errno class the raise builds. */
SP_NORETURN void sp_process_spawn_fail(int *owned, const char *cls, const char *msg) {
  int e = errno;
  close_owned(owned);
  errno = e;
  sp_raise_cls(cls, msg);
}

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* A filename redirection, opened here rather than by the generated program:
   read-only for slot 0 (:in), created and truncated for :out and :err. The
   fd is recorded in owned[slot]. A failed open raises the Errno class CRuby
   raises, with CRuby's message, after releasing the fds already opened for
   this spawn. The ladder is sp_file_open_raise's four (sp_cold.c) plus the
   six more errnos open(2) answers for a path; anything else is a bare
   SystemCallError. The message is built in a buffer sized for a path, and
   sp_raise_cls copies it before it can allocate, so a local is enough. */
int sp_process_open_redirect_flags(const char *path, int flags, int perm, int slot, int *owned);
int sp_process_open_redirect(const char *path, int slot, int *owned) {
  return sp_process_open_redirect_flags(path, slot == 0 ? O_RDONLY : O_WRONLY | O_CREAT | O_TRUNC, 0644, slot, owned);
}
/* The same for `[path, mode]` and `[path, mode, perm]`, with the flags and
   the permission the caller read from them (sp_process_open_redirect_array,
   lib/sp_poly_cold.c). */
/* the copies start above the descriptors the options name, so a copy never takes a descriptor that
   `9 => 3` reads as the parent's own (sp_process_redirect_past_std raises it) */
SP_TLS int sp_process_dup_floor = 3;
SP_TLS int sp_process_named[64], sp_process_nnamed;
/* Set when Process.spawn fails while opening a redirect file (standard
   stream in the parent, or descriptor past 2 in the child). Kernel#system
   re-raises such an Errno even without exception: true and clears $?. */
static SP_TLS int sp_spawn_redir_failed = 0;
void sp_process_spawn_redir_clear(void) { sp_spawn_redir_failed = 0; }
/* Set by IO.popen's own spawn (Process.__sp_popen_spawn), after its arguments ran and right before the call: that
   spawn takes keys that are no spawn option, as CRuby's popen reads them as IO options or ignores them. The spawn
   takes it and clears it. */
static SP_TLS int sp_spawn_popen_marked = 0;
void sp_process_popen_mark(void) { sp_spawn_popen_marked = 1; }
sp_bool sp_process_system_redir_err(void) {
  if (!sp_spawn_redir_failed) return FALSE;
  sp_spawn_redir_failed = 0;
  sp_last_pid = 0;
  sp_last_status = 0;
  return TRUE;
}
/* the floor is past the descriptor limit when the options name a descriptor at its top: the lowest free one
   the options do not name then */
static int sp_process_dup_unnamed(int fd) {
  for (int k = 3;;) {
    int n = fcntl(fd, F_DUPFD_CLOEXEC, k), named = 0;
    if (n < 0) return n;
    for (int i = 0; i < sp_process_nnamed && !named; i++) named = sp_process_named[i] == n;
    if (!named) return n;
    close(n);
    k = n + 1;
  }
}
static SP_NORETURN void sp_process_dup_fail(int *owned, int e) {
  const char *cls = e == EBADF ? "Errno::EBADF" :
                    e == EMFILE ? "Errno::EMFILE" :
                    e == EINVAL ? "Errno::EINVAL" : "SystemCallError";
  errno = e;
  sp_process_spawn_fail(owned, cls, strerror(e));
}
int sp_process_dup_std(int fd, int slot, int *owned) {
  int n = fcntl(fd, F_DUPFD_CLOEXEC, sp_process_dup_floor);
  if (n < 0 && sp_process_dup_floor > 3 && (errno == EINVAL || errno == EMFILE)) n = sp_process_dup_unnamed(fd);
  if (n < 0) sp_process_dup_fail(owned, errno);
  if (owned[slot] >= 0) close(owned[slot]);
  owned[slot] = n;
  return n;
}
int sp_process_open_redirect_flags(const char *path, int flags, int perm, int slot, int *owned) {
#ifdef O_CLOEXEC
  flags |= O_CLOEXEC;
#endif
  int fd = open(path, flags, (mode_t)perm);
  if (fd < 0) {
    int e = errno;
    const char *cls = e == ENOENT ? "Errno::ENOENT" :
                      e == EACCES ? "Errno::EACCES" :
                      e == EEXIST ? "Errno::EEXIST" :
                      e == EISDIR ? "Errno::EISDIR" :
                      e == ENOTDIR ? "Errno::ENOTDIR" :
                      e == ENAMETOOLONG ? "Errno::ENAMETOOLONG" :
                      e == ELOOP ? "Errno::ELOOP" :
                      e == EROFS ? "Errno::EROFS" :
                      e == EMFILE ? "Errno::EMFILE" :
                      e == ENFILE ? "Errno::ENFILE" : "SystemCallError";
    char msg[PATH_MAX + 64];
    snprintf(msg, sizeof msg, "%s - %s", strerror(e), path);
    errno = e;
    sp_spawn_redir_failed = 1;
    sp_process_spawn_fail(owned, cls, msg);
  }
#ifndef _WIN32
  /* Move above sp_process_dup_floor (>= 3) so a closed fd 0..2 or a parent fd
     named by a later redirect is never reused by open(). */
  if (fd < sp_process_dup_floor) {
    int hi = fcntl(fd, F_DUPFD_CLOEXEC, sp_process_dup_floor);
    if (hi < 0 && sp_process_dup_floor > 3 && (errno == EINVAL || errno == EMFILE))
      hi = sp_process_dup_unnamed(fd);
    int e = errno;
    close(fd);
    if (hi < 0) { sp_spawn_redir_failed = 1; sp_process_dup_fail(owned, e); }
    fd = hi;
  }
#endif
  if (owned[slot] >= 0) close(owned[slot]);
  owned[slot] = fd;
  return fd;
}

/* An environment Hash's names and values are Strings, a value may be nil,
   and a name holds no '=', as CRuby checks them before it starts a child. */
static void sp_spawn_env_check(sp_RbVal env, int *owned) {
  sp_int n = sp_json_len_fn(env);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal key, val;
    sp_json_hpair_fn(env, i, &key, &val);
    if (!sp_rbval_is_string(key)) sp_process_spawn_fail(owned, "TypeError", sp_errf_conv(key));
    if (!sp_rbval_is_string(val) && val.tag != SP_TAG_NIL) sp_process_spawn_fail(owned, "TypeError", sp_errf_conv(val));
    const char *name = sp_rbval_string_bytes(key);
    if (strchr(name, '=')) {
      snprintf(sp_err_buf, sizeof sp_err_buf, "environment name contains a equal : %s", name);
      sp_process_spawn_fail(owned, "ArgumentError", sp_err_buf);
    }
  }
}

/* The child's environment for a checked Hash (or nil): unless cleared, this
   process's environment less every name the Hash mentions, then each name
   whose value is a String. One block, the entries after the pointers; NULL
   when out of memory. Cleared, *path is this process's PATH (or NULL), at
   the end of the block. */
static char **sp_spawn_envp(sp_RbVal env, int unsetenv_others, const char **path) {
  sp_int n = env.tag == SP_TAG_NIL ? 0 : sp_json_len_fn(env);
  size_t nenv = 0, bytes = 0;
  /* (copies: another thread's setenv moves and frees the process's own) */
  char **cur = unsetenv_others ? NULL : sp_env_snapshot();
  char *own = unsetenv_others ? sp_env_dup("PATH") : NULL;
  for (; cur && cur[nenv]; nenv++) bytes += strlen(cur[nenv]) + 1;
  if (path) *path = NULL;
  if (own) bytes += strlen(own) + 1;
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal key, val;
    sp_json_hpair_fn(env, i, &key, &val);
    if (sp_rbval_is_string(val)) bytes += strlen(sp_rbval_string_bytes(key)) + strlen(sp_rbval_string_bytes(val)) + 2;
  }
  char **envp = (char **)malloc(sizeof(char *) * (nenv + (size_t)n + 1) + bytes);
  if (!envp) { free(cur); free(own); return NULL; }
  char *entry = (char *)(envp + nenv + (size_t)n + 1);
  size_t at = 0;
  for (size_t e = 0; e < nenv; e++) {
    int named = 0;
    for (sp_int i = 0; i < n && !named; i++) {
      sp_RbVal key, val;
      sp_json_hpair_fn(env, i, &key, &val);
      const char *name = sp_rbval_string_bytes(key);
      size_t len = strlen(name);
      named = strncmp(cur[e], name, len) == 0 && cur[e][len] == '=';
    }
    if (named) continue;
    size_t el = strlen(cur[e]) + 1;
    envp[at++] = (char *)memcpy(entry, cur[e], el);
    entry += el;
  }
  free(cur);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal key, val;
    sp_json_hpair_fn(env, i, &key, &val);
    if (!sp_rbval_is_string(val)) continue;
    envp[at++] = entry;
    const char *k = sp_rbval_string_bytes(key), *v = sp_rbval_string_bytes(val);
    size_t kl = strlen(k), vl = strlen(v);
    memcpy(entry, k, kl);
    entry[kl] = '=';
    memcpy(entry + kl + 1, v, vl + 1);
    entry += kl + vl + 2;
  }
  if (own) { *path = (const char *)memcpy(entry, own, strlen(own) + 1); free(own); }
  envp[at] = NULL;
  return envp;
}

/* Kernel#system with an environment Hash ahead of the command: the Hash is
   checked and the child's environment built as Process.spawn's is, then the
   command runs as sp_system_args runs it. */
void sp_system_env_check(sp_RbVal env) {
  sp_spawn_redir_failed = 0;
  int owned[3] = { -1, -1, -1 };
  sp_spawn_env_check(env, owned);
}
/* prog, for system([program, argv0], ...), is the program and argv[0] the
   argv0 it sees; NULL when argv[0] is the program. env is nil for none. */
int sp_system_prog_env_args(sp_RbVal env, const char *prog, int argc, const char *const *argv) {
  if (env.tag == SP_TAG_NIL) return sp_system_prog_envp(prog, argc, argv, NULL);
  SP_GC_ROOT_RBVAL(env);
  sp_system_env_check(env);
  char **envp = sp_spawn_envp(env, 0, NULL);
  if (!envp) sp_raise_cls("NoMemoryError", "out of memory");
  int ok = sp_system_prog_envp(prog, argc, argv, envp);
  free(envp);
  return ok;
}

/* A standard stream's slot for [:child, n] holds SP_SPAWN_CHILD_REF - n: the child's descriptor n as the
   options leave it, whichever stream is moved first. */
#define SP_SPAWN_CHILD_REF (-100)
/* Extract a resolved Integer fd from a pre-resolved opts slot. The
   codegen turns IO/false into Integer before passing, and a String
   path arrives as the fd sp_process_open_redirect returned; we just
   unbox. -1 means "not set": inherit the parent's, per apply_redirect. */
static int slot_to_fd(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return -1;
  if (v.tag == SP_TAG_BOOL && v.v.i == 0) return -1;
  if (v.tag == SP_TAG_INT) return (int)v.v.i;
  sp_raise_cls("TypeError", "redirect slot must be Integer (codegen bug)");
  return -1;
}

/* A redirection of a descriptor past 2: a dup of a descriptor of this
   process, a close, a dup of a descriptor of the child ([:child, :out], or
   the first member of a group), or a file the child opens. The numbers are
   those sp_process_redirect_past_std writes (lib/sp_poly_cold.c). */
#define SP_SPAWN_X_DUP 0
#define SP_SPAWN_X_CLOSE 1
#define SP_SPAWN_X_CHILD 2
#define SP_SPAWN_X_OPEN 3
#define SP_SPAWN_X_MAX 32

/* The options of a spawn or an exec, read from the array the generated
   program builds (the slots at the top of this file): the descriptors of
   the three standard streams, -1 for one left as it is; the process group;
   the rlimits; the umask; the directory; the environment Hash and unsetenv_others. */
typedef struct {
  int in_fd, out_fd, err_fd;
  int pgroup;                /* 0 inherit, 1 new, >1 the pgid */
  int rlimit_cpu_set, rlimit_as_set;
  rlim_t rlimit_cpu_val, rlimit_as_val;
  const char *chdir_to;      /* NULL for none */
  sp_RbVal env;              /* nil for none */
  int unsetenv_others;
  int close_limit;            /* exclusive upper bound for close_others, 0 when off */
  int umask_val;              /* -1 for none */
  /* the descriptors past 2 (slot 10), in the order of the options */
  int nx;
  int xdst[SP_SPAWN_X_MAX];          /* the descriptor of the child */
  int xkind[SP_SPAWN_X_MAX];         /* SP_SPAWN_X_* */
  int xsrc[SP_SPAWN_X_MAX];          /* DUP: a descriptor of this process; CHILD: one of the child */
  const char *xpath[SP_SPAWN_X_MAX]; /* OPEN: the file, with its flags and permission */
  int xflags[SP_SPAWN_X_MAX], xperm[SP_SPAWN_X_MAX];
  int xtmp[SP_SPAWN_X_MAX];          /* the source held above every target while the streams move */
} sp_spawn_opts;

/* Lowering RLIMIT_NOFILE leaves descriptors above it open. Sample the
   highest open descriptor before fork, where readdir may allocate. Keep
   the soft limit too, for descriptors opened after this scan. */
static long spawn_close_limit(void) {
  long limit = sysconf(_SC_OPEN_MAX);
  if (limit < 0) return -1;
#ifndef _WIN32
#ifdef __linux__
  DIR *dir = opendir("/proc/self/fd");
#else
  DIR *dir = opendir("/dev/fd");
#endif
  if (dir) {
    struct dirent *entry;
    for (;;) {
      errno = 0;
      entry = readdir(dir);
      if (!entry) break;
      char *end;
      long fd = strtol(entry->d_name, &end, 10);
      if (!*end && fd >= limit && fd < INT_MAX) limit = fd + 1;
    }
    int error = errno;
    closedir(dir);
    if (!error) return limit;
  }
  {
    struct rlimit rl;
    if (getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_max < INT_MAX &&
        (long)rl.rlim_max > limit) limit = (long)rl.rlim_max;
  }
#endif
  return limit;
}

/* Read the options array into *o; owned gets the fds the generated program
   opened for this call (slot 7), which the raises below release. */
static void spawn_opts_read(sp_RbVal opts_box, sp_spawn_opts *o, int *owned) {
  if (opts_box.tag != SP_TAG_OBJ ||
      opts_box.cls_id != SP_BUILTIN_POLY_ARRAY) {
    sp_raise_cls("TypeError", "opts must be a PolyArray (codegen bug)");
  }
  sp_PolyArray *opts = (sp_PolyArray *)opts_box.v.p;
  if (opts->len < 8) {
    sp_raise_cls("ArgumentError", "opts array too short (codegen bug)");
  }
  o->in_fd  = slot_to_fd(opts->data[0]);
  o->out_fd = slot_to_fd(opts->data[1]);
  o->err_fd = slot_to_fd(opts->data[2]);
  /* Slot 7: a bit per slot the generated program had this file open for
     it, so those fds are the call's to close; a caller's IO stays open. */
  int owned_mask = opts->data[7].tag == SP_TAG_INT ? (int)opts->data[7].v.i : 0;
  owned[0] = owned_mask & 1 ? o->in_fd : -1;
  owned[1] = owned_mask & 2 ? o->out_fd : -1;
  owned[2] = owned_mask & 4 ? o->err_fd : -1;
#ifdef SP_THREADS
  /* (the redirects are open by now, and exec_prog holds a path) */
  if (sp_stack_lacks(5120)) { close_owned(owned); sp_stack_too_deep(); }
#endif

  o->pgroup = 0;
  if (opts->data[3].tag == SP_TAG_NIL) o->pgroup = 0;
  else if (opts->data[3].tag == SP_TAG_BOOL && opts->data[3].v.i == 1) o->pgroup = 1;
  else if (opts->data[3].tag == SP_TAG_INT) o->pgroup = (int)opts->data[3].v.i;
  else sp_process_spawn_fail(owned, "TypeError", "pgroup must be true, 0, or Integer");

  o->rlimit_cpu_set = 0;
  o->rlimit_cpu_val = 0;
  if (opts->data[4].tag == SP_TAG_INT) { o->rlimit_cpu_set = 1; o->rlimit_cpu_val = (rlim_t)opts->data[4].v.i; }
  else if (opts->data[4].tag != SP_TAG_NIL)
    sp_process_spawn_fail(owned, "TypeError", "rlimit_cpu must be Integer");

  o->rlimit_as_set = 0;
  o->rlimit_as_val = 0;
#ifdef RLIMIT_AS
  if (opts->data[5].tag == SP_TAG_INT) { o->rlimit_as_set = 1; o->rlimit_as_val = (rlim_t)opts->data[5].v.i; }
  else if (opts->data[5].tag != SP_TAG_NIL)
    sp_process_spawn_fail(owned, "TypeError", "rlimit_as must be Integer");
#else
  /* OpenBSD has no RLIMIT_AS: CRuby does not know the option there */
  if (opts->data[5].tag != SP_TAG_NIL)
    sp_process_spawn_fail(owned, "ArgumentError", "wrong exec option symbol: rlimit_as");
#endif

  sp_RbVal dir = opts->data[6];
  o->chdir_to = sp_rbval_string_bytes(dir);
  if (dir.tag != SP_TAG_NIL && !sp_rbval_is_string(dir))
    sp_process_spawn_fail(owned, "TypeError", "chdir must be a String");

  o->env = opts->len > 8 ? opts->data[8] : sp_box_nil();
  sp_RbVal clear = opts->len > 9 ? opts->data[9] : sp_box_nil();
  if (clear.tag != SP_TAG_NIL && clear.tag != SP_TAG_BOOL)
    sp_process_spawn_fail(owned, "ArgumentError", "expected true or false as unsetenv_others");
  o->unsetenv_others = clear.tag == SP_TAG_BOOL && clear.v.b;
  sp_RbVal others = opts->len > 11 ? opts->data[11] : sp_box_nil();
  if (others.tag != SP_TAG_NIL && others.tag != SP_TAG_BOOL)
    sp_process_spawn_fail(owned, "ArgumentError", "expected true or false as close_others");
  o->close_limit = 0;
  if (others.tag == SP_TAG_BOOL && others.v.b) {
    long limit = spawn_close_limit();
    if (limit < 0) sp_process_spawn_fail(owned, "RuntimeError", "cannot determine open file limit");
    o->close_limit = limit > INT_MAX ? INT_MAX : (int)limit;
  }
  sp_RbVal um = opts->len > 12 ? opts->data[12] : sp_box_nil();
  if (um.tag != SP_TAG_NIL && um.tag != SP_TAG_INT)
    sp_process_spawn_fail(owned, "TypeError", "umask must be Integer");
  o->umask_val = um.tag == SP_TAG_INT ? (int)(um.v.i & 0777) : -1;
  if (o->env.tag != SP_TAG_NIL) sp_spawn_env_check(o->env, owned);

  /* Slot 10: the descriptors past 2, six values each. The paths stay the
     Strings of the array, which the caller roots. */
  o->nx = 0;
  if (opts->len > 10 && opts->data[10].tag == SP_TAG_OBJ && opts->data[10].cls_id == SP_BUILTIN_POLY_ARRAY) {
    sp_PolyArray *x = (sp_PolyArray *)opts->data[10].v.p;
    if (x->len / 6 > SP_SPAWN_X_MAX)
      sp_process_spawn_fail(owned, "ArgumentError", "too many redirections of descriptors past 2");
    for (sp_int i = 0; i + 5 < x->len; i += 6) {
      int k = o->nx++;
      o->xdst[k] = (int)x->data[i].v.i;
      o->xkind[k] = (int)x->data[i + 1].v.i;
      o->xsrc[k] = (int)x->data[i + 2].v.i;
      o->xpath[k] = sp_rbval_string_bytes(x->data[i + 3]);
      o->xflags[k] = (int)x->data[i + 4].v.i;
      o->xperm[k] = (int)x->data[i + 5].v.i;
      o->xtmp[k] = -1;
    }
  }
  /* [:child, n] of a standard stream is what the options give n, followed through further [:child]s; n itself
     where they give it nothing to copy (the check of the generated code refuses a loop) */
  { int *fd[3] = { &o->in_fd, &o->out_fd, &o->err_fd };
    for (int i = 0; i < 3; i++) {
      for (int steps = 0; *fd[i] <= SP_SPAWN_CHILD_REF && steps < 4; steps++) {
        int n = SP_SPAWN_CHILD_REF - *fd[i], to = n <= 2 ? *fd[n] : -1;
        for (int k = 0; n > 2 && k < o->nx; k++)
          if (o->xdst[k] == n && o->xkind[k] == SP_SPAWN_X_DUP) to = o->xsrc[k];
        *fd[i] = to >= 0 || to <= SP_SPAWN_CHILD_REF ? to : n;
      }
      if (*fd[i] <= SP_SPAWN_CHILD_REF) *fd[i] = i;
    }
  }
  /* A source is a descriptor of this process that is open now: asked here,
     before the error pipe of the spawn or a held source takes the number
     of a closed one, and the child would hand that on. */
  for (int i = 0; i < o->nx; i++)
    if (o->xkind[i] == SP_SPAWN_X_DUP && fcntl(o->xsrc[i], F_GETFD) < 0)
      sp_process_spawn_fail(owned, "Errno::EBADF", "Bad file descriptor");
  /* [:child, n] names a descriptor that the options redirect, and no loop
     of them, as CRuby checks both before it starts a child */
  for (int i = 0; i < o->nx; i++) {
    if (o->xkind[i] != SP_SPAWN_X_CHILD) continue;
    int src = o->xsrc[i], made = src == 0 ? o->in_fd >= 0 : src == 1 ? o->out_fd >= 0 : src == 2 ? o->err_fd >= 0 : 0;
    for (int k = 0; k < o->nx && !made; k++) made = k != i && o->xdst[k] == src;
    if (!made) {
      snprintf(sp_err_buf, sizeof sp_err_buf, "child fd %d is not redirected", src);
      sp_process_spawn_fail(owned, "ArgumentError", sp_err_buf);
    }
    for (int at = i, steps = 0; steps <= o->nx; steps++) {
      int next = -1;
      for (int k = 0; k < o->nx; k++)
        if (o->xkind[k] == SP_SPAWN_X_CHILD && o->xdst[k] == o->xsrc[at]) next = k;
      if (next < 0) break;
      if (next == i) {
        snprintf(sp_err_buf, sizeof sp_err_buf, "cyclic child fd redirection from %d", src);
        sp_process_spawn_fail(owned, "ArgumentError", sp_err_buf);
      }
      at = next;
    }
  }
}

/* The first descriptor above every target of the redirections past 2: a
   source held from there up is not one a later dup2 or close takes. */
static int spawn_past_std_floor(const sp_spawn_opts *o) {
  int floor = 3;
  for (int i = 0; i < o->nx; i++) if (o->xdst[i] >= floor) floor = o->xdst[i] + 1;
  return floor;
}

/* The descriptors past 2, first half, before the standard streams move: a
   source is a descriptor of this process as it is now (`3 => $stdout`
   beside `out: f`), so each is held above every target: a dup of the
   descriptor, or the file opened. Only async-signal-safe calls: this runs
   in the child of a fork. 0, or -1 with errno set and *which 2 + the index
   of the file that did not open (0 for a dup). */
static void spawn_past_std_release(sp_spawn_opts *o);
static int spawn_past_std_hold(sp_spawn_opts *o, int *which) {
  int floor = spawn_past_std_floor(o);
  for (int i = 0; i < o->nx; i++) {
    int fd = -1;
    if (o->xkind[i] == SP_SPAWN_X_DUP) {
      fd = fcntl(o->xsrc[i], F_DUPFD_CLOEXEC, floor);
      if (fd < 0) { *which = 0; spawn_past_std_release(o); return -1; }
    }
    else if (o->xkind[i] == SP_SPAWN_X_OPEN) {
      int got = open(o->xpath[i], o->xflags[i] | O_CLOEXEC, (mode_t)o->xperm[i]);
      if (got < 0) { *which = 2 + i; spawn_past_std_release(o); return -1; }
      fd = got;
      if (got < floor) {
        fd = fcntl(got, F_DUPFD_CLOEXEC, floor);
        int e = errno;
        close(got);
        if (fd < 0) { errno = e; *which = 2 + i; spawn_past_std_release(o); return -1; }
      }
    }
    o->xtmp[i] = fd;
  }
  return 0;
}

/* Release the sources still held, after a step that failed: an exec that
   fails goes on in this process. errno is kept. */
static void spawn_past_std_release(sp_spawn_opts *o) {
  int e = errno;
  for (int i = 0; i < o->nx; i++)
    if (o->xtmp[i] >= 0) { close(o->xtmp[i]); o->xtmp[i] = -1; }
  errno = e;
}

/* The second half, after the standard streams. Each target takes its held
   source first (dup2 leaves the target open across the exec). Then the
   targets that name a descriptor of the child take it as the redirections
   have made it, whatever the order of the options: one whose source is a
   target of this kind that has not been made yet waits for it (the reader
   refuses a loop). The closes come last. */
static int spawn_past_std_place(sp_spawn_opts *o, int *which) {
  *which = 0;
  for (int i = 0; i < o->nx; i++) {
    if (o->xtmp[i] < 0) continue;
    if (dup2(o->xtmp[i], o->xdst[i]) < 0) { spawn_past_std_release(o); return -1; }
    close(o->xtmp[i]);
    o->xtmp[i] = -1;
  }
  int placed[SP_SPAWN_X_MAX] = { 0 };
  for (int round = 0, left = 1; left && round <= o->nx; round++) {
    left = 0;
    for (int i = 0; i < o->nx; i++) {
      if (o->xkind[i] != SP_SPAWN_X_CHILD || placed[i]) continue;
      int waits = 0;
      for (int k = 0; k < o->nx; k++)
        if (k != i && o->xkind[k] == SP_SPAWN_X_CHILD && !placed[k] && o->xdst[k] == o->xsrc[i]) waits = 1;
      if (waits) { left = 1; continue; }
      if (o->xsrc[i] != o->xdst[i] && dup2(o->xsrc[i], o->xdst[i]) < 0) return -1;
      placed[i] = 1;
    }
  }
  for (int i = 0; i < o->nx; i++)
    if (o->xkind[i] == SP_SPAWN_X_CLOSE) close(o->xdst[i]);
  return 0;
}

/* (A descriptor past 2 keeps its O_NONBLOCK in the child, where one of a
   standard stream turns blocking (sp_process_give_blocking): CRuby clears the flag
   for the standard streams only, so a child that reads `3 => r` of an
   IO.pipe with nothing in it yet gets EAGAIN under CRuby too.) */

/* Mark before spawn_past_std_place: dup2 clears FD_CLOEXEC on the targets,
   including a descriptor redirected to itself through its held copy. An
   exec that fails leaves the caller's descriptors open. */
static int spawn_close_others(int limit) {
#if defined(__linux__) && defined(SYS_close_range)
  const unsigned cloexec = 1U << 2;  /* CLOSE_RANGE_CLOEXEC since Linux 5.11 */
  if (syscall(SYS_close_range, 3U, UINT_MAX, cloexec) == 0) return 0;
#endif
  for (int fd = 3; fd < limit; fd++) {
    int flags = fcntl(fd, F_GETFD);
    if (flags < 0) {
      if (errno == EBADF) continue;
      return -1;
    }
    if (!(flags & FD_CLOEXEC) && fcntl(fd, F_SETFD, flags | FD_CLOEXEC) < 0) return -1;
  }
  return 0;
}

/* Apply the options to this process: the directory, the rlimits, the
   umask, the process group, then the redirections, in the order the forked child of a
   spawn has always made them. The sources of the redirections are closed in
   a child (for_exec 0); an exec marks them close-on-exec instead, so a
   failed exec still has them. 0, or -1 with errno set and *which 1 for a
   chdir that failed and 0 for a redirection, as the child reports them. */
static int spawn_opts_apply(sp_spawn_opts *o, int for_exec, int *which) {
  /* (before the chdir: a path of a descriptor past 2 is one of the
     directory of the call, as the file of a standard stream is, which the
     caller opened) */
  if (spawn_past_std_hold(o, which) != 0) return -1;
  if (o->chdir_to && chdir(o->chdir_to) != 0) { *which = 1; spawn_past_std_release(o); return -1; }
  if (o->rlimit_cpu_set) {
    struct rlimit rl = { o->rlimit_cpu_val, RLIM_INFINITY };
    setrlimit(RLIMIT_CPU, &rl);
  }
#ifdef RLIMIT_AS
  if (o->rlimit_as_set) {
    struct rlimit rl = { o->rlimit_as_val, RLIM_INFINITY };
    setrlimit(RLIMIT_AS, &rl);
  }
#endif
  if (o->umask_val >= 0) umask((mode_t)o->umask_val);
  if (o->pgroup == 1) setpgid(0, 0);
  else if (o->pgroup > 1) setpgid(0, o->pgroup);
  if (apply_redirect(0, o->in_fd) != 0 || apply_redirect(1, o->out_fd) != 0 ||
      apply_redirect(2, o->err_fd) != 0) { *which = 0; spawn_past_std_release(o); return -1; }
  { int fds[3] = { o->in_fd, o->out_fd, o->err_fd };
    for (int i = 0; i < 3; i++) if (fds[i] == SP_SPAWN_FD_CLOSE) close(i); }
  if (!for_exec) close_redirect_srcs(o->in_fd, o->out_fd, o->err_fd);
  else {
    int fds[3] = { o->in_fd, o->out_fd, o->err_fd };
    for (int i = 0; i < 3; i++) {
      if (fds[i] <= 2) continue;
      int fl = fcntl(fds[i], F_GETFD);
      if (fl >= 0) fcntl(fds[i], F_SETFD, fl | FD_CLOEXEC);
    }
  }
  if (o->close_limit && spawn_close_others(o->close_limit) != 0) {
    *which = 0;
    spawn_past_std_release(o);
    return -1;
  }
  return spawn_past_std_place(o, which);
}

/* Become prog: execvp, through the search path of the parent's environment
   when the child's has none (unsetenv_others, with no PATH of its own).
   Returns only when the exec failed, with its errno. */
static void exec_prog(const char *prog, char **argv, const char *search_path) {
  if (search_path && !strchr(prog, '/')) {
    for (const char *p = search_path;;) {
      const char *end = strchr(p, ':');
      size_t len = end ? (size_t)(end - p) : strlen(p);
      char path[PATH_MAX];
      if (len + strlen(prog) + 2 > sizeof path) errno = ENAMETOOLONG;
      else {
        snprintf(path, sizeof path, "%.*s/%s", (int)(len ? len : 1), len ? p : ".", prog);
        execvp(path, argv);
      }
      if (errno != EACCES && errno != ENOENT && errno != ENOTDIR && errno != ENAMETOOLONG) return;
      if (!end) { errno = ENOENT; return; }
      p = end + 1;
    }
  }
  execvp(prog, argv);
}

extern const char *sp_errno_class_name(int e);

static const char *spawn_errno_class(int e) {
  return sp_errno_class_name(e);
}

typedef struct {
  const char *prog;          /* named by a failure; it may point inside argv */
  const char *target;
  char **argv;
  char **envp;
  const char *search_path;
} sp_spawn_cmd;

/* Resolve cmd + args + env into argv/envp/target/search_path for both
   sp_process_spawn and sp_process_exec. Validates every argument before
   allocating argv so an error cannot leak argv. */
static void spawn_prepare_cmd_env(sp_RbVal cmd, sp_RbVal args_box,
                                  const sp_spawn_opts *o, int owned[3],
                                  sp_spawn_cmd *out) {
  out->prog = NULL;
  out->target = NULL;
  out->argv = NULL;
  out->envp = NULL;
  out->search_path = NULL;

  sp_PolyArray *args = NULL;
  if (args_box.tag == SP_TAG_OBJ && args_box.cls_id == SP_BUILTIN_POLY_ARRAY) {
    args = (sp_PolyArray *)args_box.v.p;
  } else if (args_box.tag != SP_TAG_NIL) {
    sp_process_spawn_fail(owned, "TypeError", "args must be a PolyArray of extra args");
  }

  sp_int na = args ? args->len : 0;
  const char *prog = NULL, *argv0 = NULL;
  if (sp_rbval_is_string(cmd)) {
    prog = argv0 = sp_rbval_string_bytes(cmd);
  } else if (cmd.tag == SP_TAG_OBJ && cmd.cls_id == SP_BUILTIN_POLY_ARRAY) {
    /* [program, argv0]: run program with argv0 as its argv[0], exactly two
       Strings, as CRuby takes them */
    sp_PolyArray *pa = (sp_PolyArray *)cmd.v.p;
    if (pa->len != 2) sp_process_spawn_fail(owned, "ArgumentError", "wrong first argument");
    for (int i = 0; i < 2; i++)
      if (!sp_rbval_is_string(pa->data[i]))
        sp_process_spawn_fail(owned, "TypeError", sp_errf_conv(pa->data[i]));
    prog = sp_rbval_string_bytes(pa->data[0]);
    argv0 = sp_rbval_string_bytes(pa->data[1]);
  } else {
    sp_process_spawn_fail(owned, "TypeError",
                          "wrong first argument type (expected String or Array)");
  }
  for (sp_int i = 0; i < na; i++)
    if (!sp_rbval_is_string(args->data[i]))
      sp_process_spawn_fail(owned, "TypeError", sp_errf_conv(args->data[i]));

  /* One string and no arguments is a command LINE, as for Kernel#system:
     CRuby hands it to the shell when it carries a shell character (or
     starts with a word the shell answers) and splits it into words
     otherwise, exec'd with no shell -- so a missing program is ENOENT,
     not the shell's exit 127 (sp_cmdline_shell_p). */
  int line = sp_rbval_is_string(cmd) && na == 0;
  int via_shell = line && sp_cmdline_shell_p(prog);
  const char *target = prog;
  char **argv;
  if (line && !via_shell) {
    int wn = 0;
    if (!(argv = sp_cmdline_words(prog, &wn)))
      sp_process_spawn_fail(owned, "NoMemoryError", "out of memory");
    /* (a line of no word is a program of no name, which is not there: the child's exec says so, and $? is the child's) */
    prog = target = wn > 0 ? argv[0] : "";
  } else {
    if (na < 0 || (uint64_t)na > SIZE_MAX / sizeof(char *) - 4)
      sp_process_spawn_fail(owned, "NoMemoryError", "out of memory");
    argv = (char **)malloc(sizeof(char *) * ((size_t)na + 4));
    if (!argv) sp_process_spawn_fail(owned, "NoMemoryError", "out of memory");
    sp_int ai = 0;
    if (via_shell) { argv[ai++] = (char *)"/bin/sh"; argv[ai++] = (char *)"-c"; }
    argv[ai++] = (char *)argv0;
    for (sp_int i = 0; i < na; i++) argv[ai++] = (char *)sp_rbval_string_bytes(args->data[i]);
    argv[ai] = NULL;
  }

  char **envp = NULL;
  const char *search_path = NULL;
  if ((o->env.tag != SP_TAG_NIL || o->unsetenv_others) &&
      !(envp = sp_spawn_envp(o->env, o->unsetenv_others, &search_path))) {
    free(argv);
    sp_process_spawn_fail(owned, "NoMemoryError", "out of memory");
  }
  /* A missing child PATH still uses the parent's for command lookup. */
  if (o->unsetenv_others) {
    for (char **e = envp; *e; e++)
      if (strncmp(*e, "PATH=", 5) == 0) search_path = NULL;
  }
  out->prog = prog;
  /* (the error of a failed exec names the command line, not the shell) */
  out->target = via_shell ? "/bin/sh" : target;
  out->argv = argv;
  out->envp = envp;
  out->search_path = search_path;
}

/* CRuby's ArgumentError for the first key of spawn's options that names no option. CRuby checks each key in turn as
   it reads the options; here it comes after the checks of the redirections, the other options' values and the
   command, ahead of the fork. IO.popen's spawn (sp_spawn_popen_marked) takes any key. */
const char *sp_process_option_keys_error(sp_RbVal opts);   /* lib/sp_poly_cold.c */
static void spawn_keys_check(sp_RbVal opts_box, int owned[3], sp_spawn_cmd *c, int popen_marked) {
  sp_PolyArray *opts = (sp_PolyArray *)opts_box.v.p;
  if (popen_marked || opts->len < 14) return;
  const char *msg = sp_process_option_keys_error(opts->data[13]);
  if (!msg) return;
  free(c->argv);
  free(c->envp);
  sp_process_spawn_fail(owned, "ArgumentError", msg);
}

sp_int sp_process_spawn(sp_RbVal cmd, sp_RbVal args_box,
                        sp_RbVal opts_box) {
  SP_GC_ROOT_RBVAL(cmd);
  SP_GC_ROOT_RBVAL(args_box);
  SP_GC_ROOT_RBVAL(opts_box);

  sp_spawn_redir_failed = 0;
  int popen_marked = sp_spawn_popen_marked;
  sp_spawn_popen_marked = 0;
  int owned[3] = { -1, -1, -1 };
  sp_spawn_opts o;
  spawn_opts_read(opts_box, &o, owned);
  int in_fd = o.in_fd, out_fd = o.out_fd, err_fd = o.err_fd;
  const char *chdir_to = o.chdir_to;

  sp_spawn_cmd c;
  spawn_prepare_cmd_env(cmd, args_box, &o, owned, &c);
  spawn_keys_check(opts_box, owned, &c, popen_marked);

#if defined(_WIN32)
  /* posix_spawn, where there is no fork (lib/win32 answers it over
     CreateProcess). The child's setup is the file actions -- the same dup2s and closes the fork
     path makes, in the same order -- and the attributes: chdir, and a new
     process group. There is no posix_spawn counterpart for the rlimits;
     they are not applied on this path. The directory is checked here, so a
     missing one raises naming it, as the fork path's chdir failure does;
     posix_spawn reports an exec failure as its return value. */
  {
    posix_spawn_file_actions_t fa;
    posix_spawnattr_t at;
    /* (CreateProcess hands a child the three standard handles only) */
    if (o.nx > 0) {
      free(c.argv);
      free(c.envp);
      sp_process_spawn_fail(owned, "NotImplementedError", "a redirection of a descriptor past 2 is unimplemented on this machine");
    }
    if (chdir_to) {
      struct stat cst;
      int sr = stat(chdir_to, &cst);
      if (sr != 0 || !S_ISDIR(cst.st_mode)) {
        int e = sr != 0 ? errno : ENOTDIR;
        free(c.argv);
        free(c.envp);
        sp_last_status = 127 << 8;   /* as after the fork path's child fails its chdir */
        errno = e;
        sp_process_spawn_fail(owned, spawn_errno_class(e), sp_errf_path(e, chdir_to));
      }
    }
    {
      sp_exc_guard_state flush_st;
      if (sp_exc_call_guarded(sp_flush_std_streams_run, NULL, &flush_st)) {
        free(c.argv);
        free(c.envp);
        close_owned(owned);
        sp_exc_replay(&flush_st);
      }
    }
    posix_spawn_file_actions_init(&fa);
    posix_spawnattr_init(&at);
    if (chdir_to) posix_spawn_file_actions_addchdir_np(&fa, chdir_to);
    if (in_fd  >= 0 && in_fd  != 0) posix_spawn_file_actions_adddup2(&fa, in_fd, 0);
    if (out_fd >= 0 && out_fd != 1) posix_spawn_file_actions_adddup2(&fa, out_fd, 1);
    if (err_fd >= 0 && err_fd != 2) posix_spawn_file_actions_adddup2(&fa, err_fd, 2);
    if (in_fd  == SP_SPAWN_FD_CLOSE) posix_spawn_file_actions_addclose(&fa, 0);
    if (out_fd == SP_SPAWN_FD_CLOSE) posix_spawn_file_actions_addclose(&fa, 1);
    if (err_fd == SP_SPAWN_FD_CLOSE) posix_spawn_file_actions_addclose(&fa, 2);
    { int srcs[3] = { in_fd, out_fd, err_fd };
      for (int i = 0; i < 3; i++) {
        if (srcs[i] <= 2) continue;
        int dup = 0;
        for (int j = 0; j < i; j++) if (srcs[j] == srcs[i]) dup = 1;
        if (!dup) posix_spawn_file_actions_addclose(&fa, srcs[i]);
      } }
    if (o.pgroup) {
      posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
      posix_spawnattr_setpgroup(&at, o.pgroup == 1 ? 0 : (pid_t)o.pgroup);
    }
    pid_t pid = 0;
    int rc = posix_spawnp(&pid, c.target, &fa, &at, c.argv, c.envp ? c.envp : environ);
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    close_owned(owned);
    const char *msg = rc != 0 ? sp_errf_path(rc, c.prog) : NULL;
    free(c.argv);
    free(c.envp);
    if (rc != 0) {
      /* $? reads the 127 a failed exec exits with under the fork path */
      sp_last_status = 127 << 8;
      errno = rc;
      sp_raise_cls(spawn_errno_class(rc), msg);
    }
    return (sp_int)pid;
  }
#else
  /* Pre-exec error pipe: the child writes the exec errno here if execve
     fails, so the parent can raise the matching Errno (CRuby raises
     Errno::ENOENT for "no such file or directory" instead of returning
     a dead pid). Both ends are close-on-exec from creation, so a
     successful execvp closes the write end and the parent sees a
     zero-byte read and no raise. */
  /* what the parent has buffered for its streams is written before the
     child can write to the same descriptors, as CRuby flushes them */
  {
    sp_exc_guard_state flush_st;
    if (sp_exc_call_guarded(sp_flush_std_streams_run, NULL, &flush_st)) {
      free(c.argv);
      free(c.envp);
      close_owned(owned);
      sp_exc_replay(&flush_st);
    }
  }
  extern int sp_io_make_pipe(int fds[2]);
  extern void sp_fork_exec_lock(void), sp_fork_exec_unlock(void), sp_io_wait_fd_readable(int fd);
  int err_pipe[2];
  if (sp_io_make_pipe(err_pipe) < 0) {
    int pipe_err = errno;
    free(c.argv);
    free(c.envp);
    errno = pipe_err;
    sp_process_spawn_fail(owned, "SystemCallError", sp_errf_errno("pipe failed", pipe_err));
  }

  sp_process_give_blocking(in_fd, out_fd, err_fd);
  /* (test/process_spawn_raise_in_exec_wait.rb: the child reads a byte from
     this fd before it execs, so a test can act while the parent waits) */
  int hold_fd = -1;
  { const char *h = getenv("SPINEL_TEST_SPAWN_HOLD_FD"); char *end;
    long v = h && *h >= '0' && *h <= '9' ? strtol(h, &end, 10) : -1;
    if (v > 2 && v < INT_MAX && *end == '\0') hold_fd = (int)v; }
  extern void sp_sig_hold_begin(void), sp_sig_hold_end(void);   /* lib/sp_cold.c */
  sp_sig_hold_begin();
  sp_fork_exec_lock();
  sp_env_lock();   /* (the child execs with its copy of environ) */
  pid_t pid = fork();
  int fork_err = pid < 0 ? errno : 0;
  if (pid != 0) sp_env_unlock();
  if (pid != 0) { sp_fork_exec_unlock(); free(c.envp); }
  if (pid < 0) {
    close(err_pipe[0]);
    close(err_pipe[1]);
    sp_sig_hold_end();
    free(c.argv);
    errno = fork_err;
    sp_process_spawn_fail(owned, "SystemCallError", sp_errf_errno("fork failed", fork_err));
  }
  if (pid == 0) {
    /* CHILD. If chdir or execve fails, write the errno and which of
       the two failed to the parent's pipe and exit 127; the parent
       will raise the matching Errno (Errno::ENOENT for "no such
       file") naming the directory or the program, as CRuby does.
       Using a pipe (not relying on the child's exit code alone)
       because the exit code is the same regardless of exec failure
       reason. */
    close(err_pipe[0]);
    /* the child starts with SIGPIPE at its default, though the parent
       started with it ignored, as CRuby's spawn child does */
#ifdef SIGPIPE
    signal(SIGPIPE, SIG_DFL);
#endif
    /* (IO.pipe's read end is O_NONBLOCK: on EAGAIN, poll and read again) */
    if (hold_fd >= 0) for (char ch;;) {
      if (read(hold_fd, &ch, 1) >= 0) break;
      if (errno == EINTR) continue;
      if (errno != EAGAIN && errno != EWOULDBLOCK) break;
      struct pollfd hp; hp.fd = hold_fd; hp.events = POLLIN; hp.revents = 0;
      (void)poll(&hp, 1, -1);
    }
    /* A redirection past 2 may name the number this pipe took, and the pipe
       took a standard number when the parent had one closed, which a :close
       or a copy of the child's would take from it: the pipe moves above
       every target first, and keeps its close-on-exec. */
    { int floor = o.nx > 0 ? spawn_past_std_floor(&o) : 3;
    if (err_pipe[1] < floor) {
      int up = fcntl(err_pipe[1], F_DUPFD_CLOEXEC, floor);
      if (up < 0) {   /* no descriptor that high: said through the pipe as it is */
        int fail[2] = { errno, 0 };
        (void)!write(err_pipe[1], fail, sizeof fail);
        _exit(127);
      }
      close(err_pipe[1]);
      err_pipe[1] = up;
    } }
    { int which = 0;
      if (spawn_opts_apply(&o, 0, &which) != 0) {
        int fail[2] = { errno, which };
        (void)!write(err_pipe[1], fail, sizeof fail);
        _exit(127);
      } }
    if (c.envp) environ = c.envp;
    exec_prog(c.target, c.argv, c.search_path);
    /* exec returned: failure. Send the errno to the parent. */
    int fail[2] = { errno, 0 };
    (void)!write(err_pipe[1], fail, sizeof fail);
    _exit(127);
  }
  /* PARENT. The child has its own copies of the redirections now, so the
     ones this spawn opened are closed here, on the exec-failure path too;
     then close the child's write end and read the errno if any. */
  close(err_pipe[1]);
  close_owned(owned);
  /* (parked until the child execs or fails, as sp_system_start's read). A
     Thread#raise or #kill is held until the spawn returns, so the caller
     has the pid. */
  extern void sp_fiber_defer_inject(void), sp_fiber_undefer_inject(void);   /* lib/sp_fiber.c */
  int fail[2] = { 0, 0 };
  ssize_t got;
  sp_fiber_defer_inject();
  /* (a Thread#raise wakes the park: it goes on until the pipe is readable,
     so the read below does not block a worker) */
  for (;;) {
    sp_io_wait_fd_readable(err_pipe[0]);
    struct pollfd rp; rp.fd = err_pipe[0]; rp.events = POLLIN; rp.revents = 0;
    int pr = poll(&rp, 1, 0);
    if (pr > 0 || (pr < 0 && errno != EINTR)) break;
  }
  /* (with sp_sig_hold set the signal handler returns, so read can fail with EINTR) */
  do { got = SP_SIG_BLOCKING(read(err_pipe[0], fail, sizeof fail)); } while (got < 0 && errno == EINTR);
  sp_fiber_undefer_inject();
  close(err_pipe[0]);
  if (got <= 0) free(c.argv);
  else {
    /* The child failed to exec: it wrote its errno and is exiting 127.
       It is reaped here before the raise, as CRuby does, so a failed
       spawn leaves no zombie and no stray pid for a later waitpid2(-1)
       to answer with instead of ECHILD. This is a plain blocking wait,
       not sp_sched_wait_child (#4381, #4528): the child has written its
       errno and is exiting, so it holds nothing this thread must drain,
       the wait takes no lock, and it is cheap: two hundred failed spawns
       take 0.36 to 0.52 s on master and 0.39 to 0.59 s with this wait.
       The polling arm would put a scheduler yield inside a half-finished
       spawn instead. */
    { int st = 0; pid_t r;
      do { r = SP_SIG_BLOCKING(waitpid(pid, &st, 0)); } while (r < 0 && errno == EINTR);
      /* the reaped child is the last one waited for, so $? reads its
         exit 127, as it does under CRuby */
      /* (a file of a descriptor past 2 that does not open: CRuby opens it
         before it forks, so $? stays as it was) */
      if (r == pid && fail[1] < 2) { sp_last_status = st; sp_last_pid = (int)pid; }
      else if (fail[1] >= 2) sp_spawn_redir_failed = 1; }
    sp_sig_hold_end();
    const char *msg = sp_errf_path(fail[0], fail[1] == 1 && chdir_to ? chdir_to :
                                            fail[1] >= 2 && fail[1] - 2 < o.nx && o.xpath[fail[1] - 2] ? o.xpath[fail[1] - 2] : c.prog);
    free(c.argv);
    errno = fail[0];
    sp_raise_cls(spawn_errno_class(errno), msg);
  }
  sp_sig_hold_end();
  return (sp_int)pid;
#endif
}

/* Kernel#exec / Process.exec: replace the process with the command, read
   as spawn reads it -- one String a command line, through the shell when it
   carries a shell character; [program, argv0]; the arguments Strings -- with
   spawn's options (spawn_opts_read): the redirections of the standard
   streams, chdir:, pgroup:, the rlimits, and the environment Hash ahead of
   the command. The options are applied to this process, which becomes the
   command. What the program has buffered for its streams is not written, as
   under CRuby. Returns only by raising the Errno the exec, or a chdir of
   its, failed with; the environment is then as it was, and the streams and
   the directory stay as the options made them, as CRuby leaves them. */
void sp_process_exec(sp_RbVal cmd, sp_RbVal args_box, sp_RbVal opts_box) {
  SP_GC_ROOT_RBVAL(cmd);
  SP_GC_ROOT_RBVAL(args_box);
  SP_GC_ROOT_RBVAL(opts_box);
  sp_spawn_redir_failed = 0;
  int popen_marked = sp_spawn_popen_marked;
  sp_spawn_popen_marked = 0;
  int owned[3] = { -1, -1, -1 };
  sp_spawn_opts o;
  spawn_opts_read(opts_box, &o, owned);
#if defined(_WIN32)
  /* (as in sp_process_spawn: a program gets the three standard handles only) */
  if (o.nx > 0)
    sp_process_spawn_fail(owned, "NotImplementedError", "a redirection of a descriptor past 2 is unimplemented on this machine");
#endif
  sp_spawn_cmd c;
  spawn_prepare_cmd_env(cmd, args_box, &o, owned, &c);
  spawn_keys_check(opts_box, owned, &c, popen_marked);
  sp_process_give_blocking(o.in_fd, o.out_fd, o.err_fd);
  int which = 0;
  int applied = spawn_opts_apply(&o, 1, &which);
  sp_env_lock();
  char **env_was = environ;   /* (a failure gives the environment back) */
  if (applied == 0) {
    if (c.envp) environ = c.envp;
    exec_prog(c.target, c.argv, c.search_path);
  }
  int e = errno;
  environ = env_was;
  sp_env_unlock();
  const char *at = applied != 0 && which == 1 ? o.chdir_to :
                   applied != 0 && which >= 2 && o.xpath[which - 2] ? o.xpath[which - 2] : c.prog;
  const char *msg = sp_errf_path(e, at);
  free(c.argv);
  free(c.envp);
  errno = e;
  sp_process_spawn_fail(owned, spawn_errno_class(e), msg);
}

/* The wait itself lives in the scheduler (sp_sched_wait_child): a blocking
   waitpid answers for the OS worker, and a started green thread is pinned to
   its worker, so blocking here stalls the thread that may have to drain this
   child's output before it can exit (#4381). */
/* The wait of each form: the pid reaped, 0 for a child still running
   under WNOHANG, and the errors raised as CRuby raises them. $? and $$'s
   last pid follow the child this wait reaped, as after Kernel#system and a
   backtick; before, a waitpid2 left $? at whatever the last system call or
   backtick stored. */
static pid_t process_wait_reap(sp_int pid, int flags, int *status) {
  extern int sp_sched_wait_child_flags(int pid, int *status, int flags);   /* see the note at the top on this TU's includes */
  extern void sp_sig_after_wait(void);                                     /* lib/sp_cold.c */
  *status = 0;
  pid_t r = (pid_t)sp_sched_wait_child_flags((int)pid, status, flags);
  if (r < 0) {
    if (errno == ECHILD) {
      sp_raise_cls("Errno::ECHILD", "No child processes");
    }
    sp_raise_cls("SystemCallError", sp_errf_errno("waitpid failed", errno));
  }
  if (r > 0) {
    sp_last_status = *status;
    sp_last_pid = (int)r;
  }
  /* a signal recorded while the wait went on runs now that $? is stored, as
     CRuby runs it on the way out of its wait (lib/sp_cold.c) */
  sp_sig_after_wait();
  return r;
}

/* [pid, status]: the status is a Process::Status instance wrapping (pid,
   status), not a raw int -- .signaled? / .termsig dispatch on the boxed
   cls_id. */
static sp_PolyArray *process_wait_pair(pid_t r, int status) {
  sp_PolyArray *pa = sp_PolyArray_new(); SP_GC_ROOT(pa);   /* the status object below is an allocation */
  sp_PolyArray_push(pa, sp_box_int((sp_int)r));
  sp_PolyArray_push(pa, sp_box_process_status(sp_process_status_new((sp_int)r, (sp_int)status)));
  return pa;
}

/* Process.wait / waitpid: the same wait as waitpid2, answering only the
   pid; the status goes to $? */
sp_int sp_process_waitpid(sp_int pid) {
  int status;
  return (sp_int)process_wait_reap(pid, 0, &status);
}

/* Process.wait, waitpid, wait2 and waitpid2 with the flags of waitpid(2)
   (Process::WNOHANG, Process::WUNTRACED): the pid, or [pid, status] when
   pair is set, boxed; nil when WNOHANG finds the child still running. */
sp_RbVal sp_process_wait_flags(sp_int pid, sp_int flags, int pair) {
  int status;
  pid_t r = process_wait_reap(pid, (int)flags, &status);
  if (r == 0) return sp_box_nil();
  if (!pair) return sp_box_int((sp_int)r);
  return sp_box_poly_array(process_wait_pair(r, status));
}

sp_PolyArray *sp_process_waitpid2(sp_int pid) {
  int status;
  pid_t r = process_wait_reap(pid, 0, &status);
  return process_wait_pair(r, status);
}

/* Process.waitall: waits for every child, answering [[pid, status], ...]
   in the order they are reaped ([] with none); $? is the last one's. */
sp_PolyArray *sp_process_waitall(void) {
  extern int sp_sched_wait_child_flags(int pid, int *status, int flags);
  extern void sp_sig_after_wait(void);
  sp_PolyArray *all = sp_PolyArray_new(); SP_GC_ROOT(all);
  /* $? is nil until a child is reaped, so a call that finds none leaves it
     nil, as CRuby's does */
  sp_last_pid = 0; sp_last_status = 0;
  for (;;) {
    int status = 0;
    pid_t r = (pid_t)sp_sched_wait_child_flags(-1, &status, 0);
    if (r < 0) {
      if (errno == ECHILD) break;
      sp_raise_cls("SystemCallError", sp_errf_errno("waitpid failed", errno));
    }
    sp_last_status = status;
    sp_last_pid = (int)r;
    sp_sig_after_wait();
    sp_PolyArray_push(all, sp_box_poly_array(process_wait_pair(r, status)));
  }
  return all;
}

/* Process.daemon(nochdir, noclose): the process carries on as a child of
   itself in a session of its own, detached from the terminal, as CRuby's
   daemon(3) does. The parent leaves at once with status 0 and runs none of
   the program's exit handlers. Unless nochdir, the child moves to "/";
   unless noclose, its stdin, stdout and stderr read and write /dev/null.
   Answers 0. The flags arrive already checked (sp_process_daemon_flag). */
/* Where there is no fork, CRuby's Process.daemon raises NotImplementedError
   before it looks at its arguments; the call checks this first. */
void sp_process_daemon_available(void) {
#if defined(__wasi__) || defined(_WIN32)
  sp_raise_cls("NotImplementedError", "daemon() function is unimplemented on this machine");
#endif
}
sp_int sp_process_daemon(int nochdir, int noclose) {
#if defined(__wasi__) || defined(_WIN32)
  (void)nochdir; (void)noclose;
  sp_process_daemon_available();
  return 0;
#else
  /* see the note at the top on this TU's includes */
  extern int sp_sched_threads_started(void);
  extern const char *sp_errno_class_name(int e);
  /* the worker pool, its monitor and the collector's sweepers are threads a
     fork leaves behind, and the child's scheduler would wait on them (the
     SPINEL_ALLOC_REPORT reader is one too, but only a debugging report
     waits on it, and the child just goes without) */
  if (sp_sched_threads_started())
    sp_raise_cls("NotImplementedError",
                 "Process.daemon after a Thread has started: spinel's threads do not survive a fork");
  /* what the program has buffered is written once, by the parent, before
     the child's streams move to /dev/null */
  fflush(NULL);
  pid_t pid = fork();
  if (pid > 0) _exit(0);
  if (pid == 0) {
    extern void sp_sig_fork_child(void);   /* lib/sp_cold.c */
    sp_sig_fork_child();
    /* as CRuby's own daemon path goes: a setsid failure only means the
       process already leads its group, the redirect is skipped when
       /dev/null will not open, and a failed chdir raises after it */
    (void)setsid();
    int err = nochdir ? 0 : chdir("/");
    int e = errno;
    if (!noclose) {
      int fd = open("/dev/null", O_RDWR);
      if (fd >= 0) {
        (void)dup2(fd, 0);
        (void)dup2(fd, 1);
        (void)dup2(fd, 2);
        if (fd > 2) close(fd);
      }
    }
    if (err == 0) return 0;
    errno = e;
  }
  /* CRuby's rb_sys_fail("daemon"): `Resource temporarily unavailable - daemon` */
  int e = errno;
  sp_raise_cls(sp_errno_class_name(e), sp_errf_path(e, "daemon"));
  return 0;
#endif
}
