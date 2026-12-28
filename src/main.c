/* spinel: the single-binary Spinel compiler *and* driver.
 *
 * One executable does the whole job, with no shell wrapper and no chain of
 * helper binaries (the legacy parse -> analyze -> codegen pipeline collapsed
 * into this process). It:
 *   1. parses the .rb (the Prism walk fills the in-memory node table),
 *   2. infers types and emits C (codegen_program),
 *   3. invokes the C compiler (cc) to link the generated C against
 *      libspinel_rt.a into a native binary, and
 *   4. optionally runs that binary (-E).
 *
 * Usage:
 *   spinel app.rb               compile to ./app
 *   spinel app.rb -o myapp      compile to ./myapp
 *   spinel app.rb -c            emit C only (app.c)
 *   spinel app.rb -S            print C to stdout
 *   spinel -e 'puts 42'         compile inline source (default name: a)
 *   spinel -E app.rb a b c      compile to a temp dir, run, ARGV=[a,b,c]
 */
#include "node_table.h"
#include "value_pos.h"
#include "value_origin.h"
#include "implied_calls.h"
#include "implicit_calls.h"
#include "spinel_rev.h"
#include "codegen.h"
#include "analyze.h"
#include "repr.h"
#include "csplit.h"
#include "unit_cache.h"
#include "decide.h"
#include "method_table_check.h"
#include "order_plan.h"
#include "pre_const.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <unistd.h>
#if defined(__APPLE__)
  #include <mach-o/dyld.h>
#endif
#include <sys/wait.h>
#if defined(__linux__)
#include <sys/prctl.h>
#endif
#include <sys/stat.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <dirent.h>
#include <spawn.h>
#if defined(__GLIBC__)
#include <malloc.h>
#elif defined(__APPLE__)
#include <malloc/malloc.h>
#endif
#include "timing.h"

/* Native Windows builds its programs differently, over the lib/win32 shim,
   and says how in a header of its own (SPINEL_PLATFORM_CFLAGS / _LIBS go on
   every program's command line, "@LIB@" in them spelled as the runtime's lib
   directory); the defaults are POSIX's. */
#if defined(_WIN32)
#include "sp_win32_driver.h"
#endif
#ifndef SPINEL_DEFAULT_CC
#define SPINEL_DEFAULT_CC "cc"
#endif
#ifndef SPINEL_EXE_SUFFIX
#define SPINEL_EXE_SUFFIX ""
#endif
#define PATH_SEP '/'
#define EXE_SUFFIX SPINEL_EXE_SUFFIX

/* ---------- tiny growable string ---------- */
typedef struct { char *p; size_t len, cap; } Str;
static void s_reserve(Str *s, size_t extra) {
  if (s->len + extra + 1 > s->cap) {
    s->cap = (s->len + extra + 1) * 2;
    s->p = sp_xrealloc(s->p, s->cap);
  }
}
static void s_add(Str *s, const char *t) {
  size_t n = strlen(t);
  s_reserve(s, n);
  memcpy(s->p + s->len, t, n);
  s->len += n;
  s->p[s->len] = '\0';
}
/* Append a shell-quoted token followed by a space (paths may contain spaces). */
/* Copy `in` with a `_mt` variant marker removed from before its extension, so
   sp_x.o and sp_x_mt.o compare as the same package object. */
static void s_strip_mt(const char *in, char *out, size_t cap) {
  snprintf(out, cap, "%s", in ? in : "");
  char *dot = strrchr(out, '.');
  if (!dot || (size_t)(dot - out) < 3) return;
  if (strncmp(dot - 3, "_mt", 3) != 0) return;
  memmove(dot - 3, dot, strlen(dot) + 1);
}

static void s_add_arg(Str *s, const char *t) {
  s_add(s, "\"");
  s_add(s, t);
  s_add(s, "\" ");
}

/* --print-build writes the ingredients spinel is authoritative about, one per
   line as `kind value`. The consumer is a program, and the previous spelling
   of this printed the whole cc command line instead -- which meant `spin pack`
   had to carry a quote-aware shell splitter and a token classifier to recover
   the categories the command had just been assembled from. Naming a compiler
   was the other half of the mistake: which cc compiles the C is the caller's
   decision (a cross toolchain, say), and none of spinel's business. What IS
   spinel's business is the defines, the include paths, the libraries and the
   inputs, because those have to agree with how the runtime archive was built.
   Optimisation, warnings, diagnostics and section GC are deliberately absent:
   they are how THIS build was run, not what the program requires. */
static void bi_put(Str *bi, const char *kind, const char *val) {
  if (!val || !*val) return;
  s_add(bi, kind); s_add(bi, " "); s_add(bi, val); s_add(bi, "\n");
}
static void bi_put_toks(Str *bi, const char *kind, const char *toks) {
  if (!toks || !*toks) return;
  char *d = sp_xstrdup(toks);
  for (char *t = strtok(d, " \t"); t; t = strtok(NULL, " \t")) bi_put(bi, kind, t);
  free(d);
}

/* The host libraries a native program needs beyond libc and libm.
   BSD's backtrace(3), which the runtime archive calls, is
   libexecinfo's rather than libc's. String#crypt is libc crypt(3), linked
   only when the program calls it: Darwin's and OpenBSD's libc have it,
   with no libcrypt, and elsewhere a linker without a default --as-needed
   (Fedora's) otherwise made libcrypt a dependency of every binary (#6674). */
static void add_host_libs(Str *cmd, Str *bi, int uses_crypt, int cross_win) {
#if defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)
  s_add(cmd, "-lexecinfo ");
  bi_put(bi, "lib", "-lexecinfo");
#elif defined(__ANDROID__) && __ANDROID_API__ < 33
  /* bionic has backtrace(3) from API 33: before it, Termux's library */
  s_add(cmd, "-landroid-execinfo ");
  bi_put(bi, "lib", "-landroid-execinfo");
#endif
#if !defined(__APPLE__) && !defined(__OpenBSD__)
  if (uses_crypt) {
    s_add(cmd, "-lcrypt ");
    bi_put(bi, "lib", "-lcrypt");
  }
#endif
#if defined(__GLIBC__)
  /* dladdr(3), which the runtime's backtraces call, is libdl's on glibc
     before 2.34 (RHEL 8, Debian 11, Ubuntu 20.04): every program failed to
     link there. From 2.34 libdl is an empty stub, and the flag costs
     nothing. Not for a cross compiler to Windows, which has no libdl. */
  if (!cross_win) {
    s_add(cmd, "-ldl ");
    bi_put(bi, "lib", "-ldl");
  }
#endif
  (void)uses_crypt;
  (void)cross_win;
}

#if defined(_WIN32)
/* The platform's own flags (SPINEL_PLATFORM_CFLAGS / _LIBS) onto the command
   line, "@LIB@" spelled as the runtime's lib directory (quoted: it may hold a
   space), and into the --print-build report by kind. */
static void add_platform_flags(Str *cmd, Str *bi, const char *flags, const char *lib_dir) {
  if (!flags || !*flags) return;
  char *d = sp_xstrdup(flags);
  for (char *t = strtok(d, " "); t; t = strtok(NULL, " ")) {
    char tok[4200];
    const char *at = strstr(t, "@LIB@");
    if (at) snprintf(tok, sizeof tok, "%.*s%s%s", (int)(at - t), t, lib_dir, at + 5);
    else snprintf(tok, sizeof tok, "%s", t);
    if ((tok[0] == '-' && (tok[1] == 'I' || tok[1] == 'L')) && at) {
      char q[4300]; snprintf(q, sizeof q, "-%c\"%s\" ", tok[1], tok + 2); s_add(cmd, q);
    }
    else { s_add(cmd, tok); s_add(cmd, " "); }
    bi_put(bi, tok[1] == 'I' ? "include" : tok[1] == 'D' ? "define" :
               (tok[1] == 'l' || tok[1] == 'L' || tok[1] == 'W' || !strcmp(tok, "-static")) ? "lib" : "cflag",
           tok[1] == 'I' ? tok + 2 : tok);
  }
  free(d);
}
#endif

static void set_env(const char *k, const char *v) {
  setenv(k, v, 1);
}

static int file_exists(const char *p) {
  FILE *f = fopen(p, "rb");
  if (f) { fclose(f); return 1; }
  return 0;
}

static int proc_id(void) {
  return (int)getpid();
}

/* Build "<tmpdir>/spinel_<tag>_<pid>_<n><ext>" into `out`. */
/* The directory the generated C is written in under --file-prefix-map (empty for none), removed at exit once the
   C in it is */
static char g_c_tmp_dir[4096];
static void c_tmp_dir_remove(void) {
  if (g_c_tmp_dir[0]) rmdir(g_c_tmp_dir);
}
static void make_temp_path(char *out, size_t sz, const char *tag, int n, const char *ext) {
  snprintf(out, sz, "%s%cspinel_%s_%d_%d%s", sp_driver_temp_dir(), PATH_SEP, tag, proc_id(), n, ext);
}

/* The file a bare command name runs, found on PATH as the shell finds it:
   where the system names no executable path of the process (OpenBSD has no
   /proc), a compiler run from PATH has only that name in argv[0]. */
static int sp_path_lookup(const char *name, char *out, size_t outsz) {
  const char *path = getenv("PATH");
  if (!name || strchr(name, '/') || !path) return 0;
  for (;;) {
    const char *end = strchr(path, ':');
    size_t len = end ? (size_t)(end - path) : strlen(path);
    struct stat st;
    /* (an empty entry is the current directory; a candidate must be a
       regular executable file) */
    int n = len ? snprintf(out, outsz, "%.*s/%s", (int)len, path, name) : snprintf(out, outsz, "./%s", name);
    if (n > 0 && n < (int)outsz && stat(out, &st) == 0 && S_ISREG(st.st_mode) && access(out, X_OK) == 0)
      return 1;
    if (!end) break;
    path = end + 1;
  }
  return 0;
}

/* Directory containing this executable (no trailing separator). */
static void exe_dir(const char *argv0, char *out, size_t outsz) {
  char buf[4096];
  buf[0] = '\0';
#if defined(__APPLE__)
  uint32_t bsz = (uint32_t)sizeof buf;
  if (_NSGetExecutablePath(buf, &bsz) != 0) buf[0] = '\0';
#else
  ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
  if (n > 0) buf[n] = '\0'; else buf[0] = '\0';
#endif
  if (!buf[0]) {
    /* Fall back to argv0 (resolve when it carries a path, or found on PATH). */
    char found[4096];
    if (sp_path_lookup(argv0, found, sizeof found)) argv0 = found;
    if (!realpath(argv0, buf)) { strncpy(buf, argv0, sizeof buf - 1); buf[sizeof buf - 1] = '\0'; }
  }
  else {
    /* Canonicalize: _NSGetExecutablePath returns the path spinel was invoked
       through WITHOUT following symlinks, so the installed tree's
       /usr/local/bin/spinel symlink resolved lib/ against bin/ and the link
       line pointed at bin/lib/libspinel_rt.a. (/proc/self/exe is already
       fully resolved; realpath is a no-op on that branch.) */
    char rp[4096];
    if (realpath(buf, rp)) { strncpy(buf, rp, sizeof buf - 1); buf[sizeof buf - 1] = '\0'; }
  }
  char *slash = strrchr(buf, '/');
  if (slash) *slash = '\0';
  else strcpy(buf, ".");
  strncpy(out, buf, outsz - 1);
  out[outsz - 1] = '\0';
}

/* Resolve the lib/ directory: a dev tree builds the binary at build/spinel
   (lib at ../lib); an installed tree drops it next to lib/. */
static void resolve_lib_dir(const char *argv0, char *out, size_t outsz) {
  char dir[4096], cand[4096];
  exe_dir(argv0, dir, sizeof dir);
  snprintf(cand, sizeof cand, "%s%clib%clibspinel_rt.a", dir, PATH_SEP, PATH_SEP);
  if (file_exists(cand)) { snprintf(out, outsz, "%s%clib", dir, PATH_SEP); return; }
  snprintf(cand, sizeof cand, "%s%c..%clib%clibspinel_rt.a", dir, PATH_SEP, PATH_SEP, PATH_SEP);
  if (file_exists(cand)) { snprintf(out, outsz, "%s%c..%clib", dir, PATH_SEP, PATH_SEP); return; }
  /* Last resort: assume sibling lib/ (may not exist; cc will report). */
  snprintf(out, outsz, "%s%clib", dir, PATH_SEP);
}

/* Append the FFI link/cflag markers the codegen embedded in the C source.
   Each marker line is a C comment of the form  PREFIX <flags> SP/  where
   PREFIX is e.g. the SPINEL_LINK opener; `prefix` includes that opener. */
static void scrape_ffi_markers(const char *csrc, const char *prefix, Str *out) {
  size_t plen = strlen(prefix);
  const char *p = csrc;
  while (p && *p) {
    const char *eol = strchr(p, '\n');
    size_t llen = eol ? (size_t)(eol - p) : strlen(p);
    if (llen > plen && strncmp(p, prefix, plen) == 0) {
      /* strip the trailing space + comment close */
      const char *body = p + plen;
      size_t blen = llen - plen;
      while (blen > 0 && (body[blen-1] == ' ' || body[blen-1] == '/' || body[blen-1] == '*')) blen--;
      char tmp[1024];
      if (blen >= sizeof tmp) blen = sizeof tmp - 1;
      memcpy(tmp, body, blen);
      tmp[blen] = '\0';
      s_add(out, tmp);
      s_add(out, " ");
    }
    if (!eol) break;
    p = eol + 1;
  }
}

/* The banner every emitted translation unit opens with. spin reads it to keep
   spinel's own output out of a package's carried C (#4362); the guard below
   reads it to keep that output from landing ON a source in the first place. */
#define SP_EMIT_BANNER "/* Generated by Spinel AOT compiler */"

/* Whether the regular file at path opens with spinel's banner: 1 it does,
   0 it does not, -1 there is no regular file to read. */
static int spinel_output(const char *path) {
  struct stat st;
  if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return -1;
  FILE *f = fopen(path, "rb");
  if (!f) return -1;
  char head[sizeof SP_EMIT_BANNER];
  size_t n = fread(head, 1, sizeof head - 1, f);
  fclose(f);
  head[n] = 0;
  return sp_streq(head, SP_EMIT_BANNER);
}

/* Refuse to write C over a file spinel did not write. `spinel app.rb -c -o
   sp_json.c` inside a package destroys the source and leaves the generated
   unit under its name, and nothing downstream can undo that: the compile then
   fails on a wall of duplicate symbols naming no file, and the source is gone.
   Re-emitting over spinel's OWN output is the ordinary case and stays silent.
   `--force` is the way through for anyone who means it. Only a regular file
   is looked into, as refuse_log_overwrite does: `-o /dev/stdout` into a pipe
   opened the pipe to read it and waited for a writer that is this process. */
static int g_force_overwrite = 0;
static int refuse_overwrite(const char *path) {
  if (g_force_overwrite) return 0;
  /* -1: nothing there to lose; 1: our own previous output */
  if (spinel_output(path) != 0) return 0;
  fprintf(stderr,
          "spinel: refusing to overwrite '%s': it is not spinel's output.\n"
          "spinel:   emitting there would replace that file with a translation\n"
          "spinel:   unit and lose what is in it. Choose another -o path, or\n"
          "spinel:   pass --force if you mean to replace it.\n", path);
  return 1;
}

/* The decisions log is emptied before the source is read, so the same care
   comes first there: `spinel --decisions-log=app.rb app.rb` would leave
   nothing to compile. A log is lines of `kind@site` (src/decide.c), a kind
   being lowercase words joined by hyphens (nn-read, root-frame); a file
   that opens with anything else is not replaced.

   Only a regular file is looked into. A pipe, a FIFO or /dev/stdout has
   nothing to lose, and opening one to read it would wait for a writer that
   is this process. */
static int refuse_log_overwrite(const char *path) {
  if (g_force_overwrite || !path || !*path) return 0;
  struct stat st;
  if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size == 0) return 0;
  /* one that cannot be read cannot be shown to be a log */
  char head[64];
  size_t n = 0;
  FILE *f = fopen(path, "rb");
  if (f) { n = fread(head, 1, sizeof head - 1, f); fclose(f); }
  head[n] = 0;
  size_t k = strspn(head, "abcdefghijklmnopqrstuvwxyz-");
  if (k > 2 && head[k] == '@' && head[0] != '-' && head[k - 1] != '-' && memchr(head, '-', k)) return 0;
  fprintf(stderr,
          "spinel: refusing to overwrite '%s': it is not a decisions log.\n"
          "spinel:   Choose another --decisions-log path, or pass --force if\n"
          "spinel:   you mean to replace it.\n", path);
  return 1;
}

/* Whether the C compiler spells things clang's way. The two spellings of the
   caret suppression are not interchangeable -- gcc takes
   -fno-diagnostics-show-caret and refuses clang's -fno-caret-diagnostics, and
   clang the reverse -- and an unknown -f flag is an error on both rather than
   the warning an unknown -W is, so there is no spelling to pass blind. Asked
   once: the answer cannot change inside one run, and the question costs a
   process. */
/* --jobs=N (#4847 C1): preprocess the generated unit, split it into N parts
   (csplit.c), compile the parts in parallel and link them with the rest of
   the command. `cmd` is the whole single-unit command; the source sits at
   [src_at, src_end) in it, the compile flags before it and the link inputs
   after it. Returns 0 when the binary is built; anything else leaves the
   caller to run the single-unit command, whose diagnostics name the .rb. */
/* the generated unit's size from which a build splits unasked */
#define SPLIT_AUTO_BYTES (4L << 20)
/* ...and from which --jobs=1 cuts it too, its parts compiled one after
   another: clang -O0 held 15 GB for the 409 MB of an app with aasm whole, and
   6.6 GB for its largest part of 20 */
#define SPLIT_ONE_JOB_BYTES (128L << 20)
#define SPLIT_ONE_JOB_PART (20L << 20)
/* what cc is allowed for when it compiles a part of about that size: gcc -O2
   took under 700 MB for one, and grows with the part */
#define SPLIT_PART_MEMORY (768LL << 20)

/* The machine's memory in bytes, or a container's limit where that is less;
   0 when neither can be read. */
static long long sp_driver_memory(void) {
  long long bytes = 0;
#if defined(_SC_PHYS_PAGES) && defined(_SC_PAGESIZE)
  long pages = sysconf(_SC_PHYS_PAGES), size = sysconf(_SC_PAGESIZE);
  if (pages > 0 && size > 0) bytes = (long long)pages * size;
#endif
#if defined(__linux__)
  FILE *f = fopen("/sys/fs/cgroup/memory.max", "r");
  if (f) {
    long long limit = 0;   /* ("max" where there is none, which reads nothing) */
    if (fscanf(f, "%lld", &limit) == 1 && limit > 0 && (!bytes || limit < bytes)) bytes = limit;
    fclose(f);
  }
#endif
  return bytes;
}

/* How many compiles an unasked split runs at once: one a core, as far as
   three quarters of the memory go. Eight of gcc on a 100 MB program used to
   run a machine of 8 GB out of memory, and the single unit tried next needs
   more than they did. */
static int split_auto_jobs(void) {
  long nc = sysconf(_SC_NPROCESSORS_ONLN);
  int jobs = nc > 16 ? 16 : nc > 1 ? (int)nc : 1;
  long long fit = sp_driver_memory() / 4 * 3 / SPLIT_PART_MEMORY;
  /* (at least two, so that the unit is still cut in parts) */
  if (fit > 0 && fit < jobs) jobs = fit > 2 ? (int)fit : 2;
  return jobs;
}

/* --split-parts=M: the parts the split cuts, apart from the compiles that
   run at once (--jobs); 0 or below --jobs is --jobs, except in a split
   nobody asked for, whose parts stay near SPLIT_AUTO_BYTES. More parts than slots
   go through the slots as a queue, the biggest first, so the slowest part
   does not run alone at the end of the build (#10325). */
static int g_split_parts = 0;

/* the order to start parts in: by preprocessed size, biggest first (ties
   keep the part order) */
static off_t *cc_part_bytes;
static int cc_part_cmp(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  if (cc_part_bytes[x] != cc_part_bytes[y]) return cc_part_bytes[x] < cc_part_bytes[y] ? 1 : -1;
  return x - y;
}

/* Give the pages malloc keeps for freed memory back to the system. The
   native step frees much and then waits on cc for most of the build, and
   until this the process stays as large as it was. */
static void cc_release_freed_memory(void) {
#if defined(__GLIBC__)
  malloc_trim(0);
#elif defined(__APPLE__)
  malloc_zone_pressure_relief(NULL, 0);
#endif
}

static int cc_split_build(const char *cmd, size_t src_at, size_t src_end,
                          const char *c_path, int jobs) {
  if (jobs > 64) jobs = 64;
  int nparts = g_split_parts > jobs ? g_split_parts : jobs;
  if (nparts > 256) nparts = 256;
  /* the scratch goes where TMPDIR (or TEMP/TMP on Windows) says, /tmp by
     default: a large program's preprocessed unit and parts take several GB (#9267) */
  const char *tmpd = sp_driver_temp_dir();
  char dir[4096];
  snprintf(dir, sizeof dir, "%s/spinel_split_XXXXXX", tmpd);
#if defined(_WIN32)
  for (char *s = dir; *s; s++) if (*s == '\\') *s = '/';
#endif
  if (!mkdtemp(dir)) return -1;
  char *flags = sp_xmalloc(src_at + 1);
  memcpy(flags, cmd, src_at); flags[src_at] = 0;
  char pre[4200]; snprintf(pre, sizeof pre, "%s/pre.i", dir);
  size_t cl = src_at + strlen(c_path) + strlen(pre) + 64;
  char *c1 = sp_xmalloc(cl);
  /* -E keeps the line markers: csplit.c replays them, so the parts know which
     lines are system headers and which are the .rb (#8579). */
  snprintf(c1, cl, "%s -E " SP_SHQ "%s" SP_SHQ " -o " SP_SHQ "%s" SP_SHQ, flags, c_path, pre);
  double tm_pre = sp_timing_now();
  int rc = system(c1);
  free(c1);
  sp_timing_end(tm_pre, "cc_preprocess", "");
  double tm_split = sp_timing_now();
  char (*parts)[4096] = sp_xmalloc(sizeof(*parts) * (size_t)nparts);
  char hdr[4200];
  if (rc == 0 && c_split(pre, dir, nparts, parts, hdr, sizeof hdr) != nparts) rc = -1;
  sp_timing_end(tm_split, "cc_split", "");
  /* the split's tables are freed; the parts compile for most of the build */
  cc_release_freed_memory();
  double tm_cc = sp_timing_now();
  /* the parts through `jobs` slots, the biggest first */
  if (rc == 0) {
    int *order = sp_xmalloc(sizeof(int) * (size_t)nparts);
    off_t *bytes = sp_xcalloc((size_t)nparts, sizeof(off_t));
    for (int k = 0; k < nparts; k++) {
      struct stat pst;
      order[k] = k;
      if (stat(parts[k], &pst) == 0) bytes[k] = pst.st_size;
    }
    cc_part_bytes = bytes;
    qsort(order, (size_t)nparts, sizeof order[0], cc_part_cmp);
    cc_part_bytes = NULL;
    char **cmds = sp_xmalloc(sizeof(char *) * (size_t)nparts);
    for (int i = 0; i < nparts; i++) {
      int k = order[i];
      size_t ql = src_at + 2 * strlen(parts[k]) + 64;
      cmds[i] = sp_xmalloc(ql);
      snprintf(cmds[i], ql, "%s -c " SP_SHQ "%s" SP_SHQ " -o " SP_SHQ "%s.o" SP_SHQ, flags, parts[k], parts[k]);
    }
    if (sp_driver_pool_run(cmds, nparts, jobs) >= 0) rc = -1;
    for (int i = 0; i < nparts; i++) free(cmds[i]);
    free(cmds); free(order); free(bytes);
  }
  { char ex[48]; snprintf(ex, sizeof ex, " jobs=%d parts=%d", jobs, nparts); sp_timing_end(tm_cc, "cc_compile", ex); }
  double tm_lk = sp_timing_now();
  if (rc == 0) {
    size_t ll = strlen(cmd) + (size_t)nparts * 4200 + 16;
    char *lk = sp_xmalloc(ll);
    char *lf = c_link_flags(flags);
    size_t w = (size_t)snprintf(lk, ll, "%s", lf);
    free(lf);
    for (int k = 0; k < nparts; k++) w += (size_t)snprintf(lk + w, ll - w, SP_SHQ "%s.o" SP_SHQ " ", parts[k]);
    snprintf(lk + w, ll - w, "%s", cmd + src_end);
    rc = system(lk);
    free(lk);
  }
  sp_timing_end(tm_lk, "cc_link", "");
  /* the pieces are scratch either way */
  if (!getenv("SPINEL_KEEP_SPLIT")) sp_driver_rm_flat_dir(dir);
  else fprintf(stderr, "spinel: split kept at %s\n", dir);
  free(flags);
  free(parts);
  return rc;
}

/* Apple's clang moves a path it thinks unlikely, a write through nil among them, into a `.cold` function, and the
   linker places those after sp_fiber_text_end, where a fault is not converted. common.mk gives the runtime the
   same flag. Asked of the compiler: one that does not take the flag is not given it. */
static int cc_splits_cold(const char *cc_cmd) {
  static int answer = -1;
  if (answer >= 0) return answer;
  char q[1100];
  snprintf(q, sizeof q, "%s -Xclang -fno-split-cold-code -E -x c /dev/null >/dev/null 2>&1", cc_cmd);
  answer = system(q) == 0;
  return answer;
}

static int cc_is_clang(const char *cc_cmd) {
  static int answer = -1;
  if (answer >= 0) return answer;
  answer = 0;
  char q[1024];
  snprintf(q, sizeof q, "%s --version 2>/dev/null", cc_cmd);
  FILE *fp = popen(q, "r");
  if (fp) {
    char line[512] = {0};
    if (fgets(line, sizeof line, fp) && strstr(line, "clang")) answer = 1;
    pclose(fp);
  }
  return answer;
}

/* gcc 11 or 12, whose control-dependent dead code elimination (part of -ftree-dce) drops the condition of a
   call that has to run, in a function with a setjmp: `[*x]` answered [] for [1], with no warning. Scalar
   replacement of aggregates (-ftree-sra) gives the code the shape it trips on. gcc 9 and 13 and clang answer
   right. Both passes are turned off.
   cc_gnuc: __GNUC__ as probe_target_platform read it, 0 for a compiler that is not gcc, -1 where it did not
   ask (the plain `cc`): then -dumpversion, which runs no compiler proper ("11", "12.4.0"; clang answers a
   number of its own). */
static int cc_gnuc = -1;
static int cc_dce_loses_calls(const char *cc_cmd) {
  if (cc_gnuc < 0) {
    cc_gnuc = 0;
    char q[1024];
    snprintf(q, sizeof q, "%s -dumpversion 2>/dev/null", cc_cmd);
    FILE *fp = popen(q, "r");
    if (fp) {
      char line[64] = {0};
      if (fgets(line, sizeof line, fp)) cc_gnuc = atoi(line);
      pclose(fp);
    }
    if ((cc_gnuc == 11 || cc_gnuc == 12) && cc_is_clang(cc_cmd)) cc_gnuc = 0;
  }
  return cc_gnuc == 11 || cc_gnuc == 12;
}

static void usage(void) {
  fprintf(stderr,
    "Spinel AOT Compiler\n\n"
    "Usage: spinel app.rb              - compile to ./app\n"
    "       spinel app.rb -o myapp     - compile to ./myapp\n"
    "       spinel app.rb -c           - generate app.c only\n"
    "       spinel app.rb -S           - print C to stdout\n"
    "       spinel app.rb --print-build - print the build ingredients, compile nothing\n"
    "       spinel -e 'puts 42'        - compile inline source\n"
    "       spinel -E app.rb a b c     - compile + run with ARGV=[a, b, c]\n"
    "       spinel run app.rb a b c    - run on the interpreter, with the\n"
    "                                    command line of ruby (make fluxpinel)\n"
    "       spinel irb                 - IRB on the interpreter\n\n"
    "Options:\n"
    "  -o FILE     Output file\n"
    "  --link ARG  Extra link input (object/archive/-lLIB); repeatable\n"
    "  -v, --version  Print the compiler version and build revision\n"
    "  -c          C source only (don't compile)\n"
    "  --force     overwrite an -o path (with -c) or a --decisions-log path\n"
    "              that spinel did not write\n"
    "  -I DIR      Add a feature search root for `require \"name\"` (like ruby -I)\n"
    "  -D NAME[=VALUE]  Define a compile-time constant (NAME=true without =VALUE)\n"
    "              for constant-branch pruning before require resolution and inference\n"
    "  --embed-file=PATH  Compile a library's whole-file reads of an absolute path into the\n"
    "              binary (may be given more than once)\n"
    "  --file-prefix-map OLD=NEW  Write a source path that begins with OLD into the C\n"
    "              as NEW instead (raise frames, Proc and Method locations, __FILE__,\n"
    "              __dir__, #line); may be given more than once, the last match wins\n"
    "  --strict-require  Refuse an unresolvable require instead of warning\n"
    "  --emit-rbs  Dump inferred type signatures as RBS (-> app.rbs), no binary\n"
    "  --emit-types Dump per-position inferred types + diagnostics as JSON\n"
    "  -w          Also write the parser's warnings that ruby -w adds (an\n"
    "              unused local, a statement not reached, ...); the ones\n"
    "              ruby writes by default are always written\n"
    "  --warn-widen  Warn, at the slot, for each parameter or return that\n"
    "              widened to untyped (the boxed slow path)\n"
    "  --warn-conditional-def  Warn, at the definition, for each method, constant,\n"
    "              mixin or visibility word that may not run as the program loads\n"
    "              (under a condition, in a block, in a method body)\n"
    "  --check-stores  Warn, at the store, for each value written raw into a\n"
    "              C slot of another C type (a compiler self-check)\n"
    "  --emit-symbol-map  Dump emitted-symbol -> Ruby-name map as JSON, no binary\n"
    "  -S          Print C to stdout\n"
    "  -E          Run the compiled binary; leftover args become its ARGV\n"
    "  -O LEVEL    Optimization level (default: 2)\n"
    "  -g          Add debug info (-g) + #line, leaving -O as-is (at -O2 an inlined\n"
    "              method has no frame in Exception#backtrace; --debug keeps them)\n"
    "  --timing    Report on stderr how long each compile phase took (the\n"
    "              analysis, its passes, the C generation, the cc steps);\n"
    "              the same as SP_TIMING=1 (docs/profiling.md)\n"
    "  --profile   Profiling build: -O2 -g -fno-omit-frame-pointer, unstripped,\n"
    "              and writes <out>.symbols.json (perf record -g ready)\n"
    "  --debug     Debug build: step through the .rb in gdb/lldb (#line, -g -O0)\n"
    "  --no-line-map  Suppress #line directives\n"
    "  --defer-refusals  Build anyway: a refused statement raises\n"
    "               NotImplementedError when reached (a refusal outside any\n"
    "               statement of a method, when the method is called)\n"
    "  --ext-init NAME    Emit a host-callable library: NAME() replaces main\n"
    "  --ext-entry M.m,.. Export these module methods (with -c; writes a .h contract)\n"
    "  --ext-class C,..   Export the instance methods of these classes (or `all`)\n"
    "               by name: sp_ext_send and sp_ext_methods in the contract\n"
    "  --ext cruby        Also generate the CRuby extension shim (<out>_ext.c)\n"
    "  --no-inline-hot  Do not force small leaf methods inline (default: do).\n"
    "                 Forcing is worth a sixth of optcarrot's frame rate and\n"
    "                 costs up to twice the C compile time\n"
    "  --decisions-log=FILE  Write the key of each optimization decision that\n"
    "              would be a miscompile if its check were wrong, one per line\n"
    "  --decisions=FILE  Take only the decisions FILE lists (an empty file:\n"
    "              none); `spinel bisect` searches the list for a wrong answer\n"
    "  --cc=CMD    C compiler (default: cc)\n"
    "  --jobs=N    compile the generated C as N units in parallel\n"
    "              (default: split only a unit of 4 MB or more, and no wasm32-wasi\n"
    "              module, as many at once as cores and memory allow; --jobs=1\n"
    "              only one of 128 MB or more, its parts one after another)\n"
    "  --split-parts=M  With a split: cut M parts and compile them N at a time,\n"
    "              the biggest first (default: M = N; parts of about 4 MB when\n"
    "              --jobs is not given, of about 20 MB with --jobs=1)\n"
    "  --incremental  Development build: compile the C in units, reuse the cached\n"
    "              objects of units whose text did not change (not with -S, --emit-*)\n"
    "  --unit-bytes=N[K|M]  With --incremental: the target size of one unit\n"
    "              (default 256K); another size shares no cached object\n"
    "  --cache-stats  With --incremental: print the cache hits and misses\n"
    "              on stderr after the build\n"
    "  --target=wasm32-wasi  Build a WebAssembly module for a WASI host with the\n"
    "              wasi-sdk at $WASI_SDK (default /opt/wasi-sdk); Integer is 32-bit,\n"
    "              and Fiber, Thread, processes and sockets are not available there\n"
    "  --target=wasm32-emscripten  Build for a browser or Node with emcc ($EMCC,\n"
    "              default the one on PATH): -o app.js, or -o app.html for a page;\n"
    "              the same language as wasm32-wasi, with Emscripten's libraries\n"
    "              (WebGL, input, audio) to link against\n"
    "  --exceptions=abort  No exception handling, for a wasm host without it or a\n"
    "              small target: a raise prints `Class: message` and traps\n"
    "              (with --debug or -g, the full uncaught report first), and\n"
    "              rescue, retry, catch and a break or return that leaves a\n"
    "              block through a frame are refused\n"
    "  --gc=none   No garbage collector: memory is allocated and never reclaimed,\n"
    "              for a short run under a host's memory cap (also --no-gc;\n"
    "              --gc=on is the default). The collector leaves the build, and\n"
    "              the runtime linked is the one built without its bookkeeping\n"
    "              (lib/libspinel_rt_nogc.a)\n"
    "  -e STR      Inline Ruby source (repeatable; joined with newlines)\n"
    "  --rbs DIR   Seed analyzer with RBS signatures from DIR (advisory;\n"
    "              repeatable; DIR may also be one .rbs file)\n"
    "  --no-inline-rbs  Ignore inline RBS comments (`#: ...`, `# @rbs ...`)\n"
    "              in the program (default: apply them; docs/inline-rbs.md)\n"
    "  --strict-rbs  Refuse at compile time any call site, assignment, return, or\n"
    "              inherited layout that drops, widens, or contradicts an RBS\n"
    "              signature pin instead of degrading or raising TypeError at run time\n"
    "  --int-overflow=MODE  Int +/-/* overflow handling (default: raise)\n"
    "  --no-bigint No value may be a Bignum: loop accumulators stay Integer and\n"
    "              raise on overflow, a value that could only be a Bignum is a\n"
    "              compile error; the bigint runtime leaves the link (small\n"
    "              targets; docs/int-overflow.md)\n"
    "  --dump-ast  Print the text AST and exit (debug)\n"
    "  --dump-load-graph  Print the files the program loads and what each require\n"
    "              resolves to, and exit (debug)\n"
    "  --dump-value-positions  Print the value positions of each method body and of\n"
    "              the program, and exit (debug)\n"
    "  --check-value-pos  Check the value-position iterator's limits and exit (debug)\n"
    "  --check-value-origin  Check the value-origin memoization and DAG invariants and exit (debug)\n"
    "  --dump-implied-calls  Print the methods CRuby calls for each node of the program\n"
    "              that its text does not name, and exit (debug)\n"
    "  --method-table-check  Print the reads of the static method tables made outside\n"
    "              call_target, and the answers that are the table's last definition (debug)\n\n"
    "Environment:\n"
    "  SPINEL_SKIP_BUILD_IF=SCRIPT  Before building from a Ruby file, run the shell script\n"
    "              with the Ruby source and generated C paths. Exit 0 skips the build.\n");
}

/* --dump-ast (1), --dump-value-positions (2), --check-value-pos (3),
   --dump-implied-calls (5) and --dump-load-graph (4, which the parse prints as it resolves the requires)
   work on the parsed table and stop; the mode a flag names, or 0. */
static int table_mode_of(const char *a) {
  if (sp_streq(a, "--dump-ast")) return 1;
  if (sp_streq(a, "--dump-value-positions")) return 2;
  if (sp_streq(a, "--dump-implied-calls")) return 5;
  if (sp_streq(a, "--dump-load-graph")) return g_dump_load_graph = 4;
  if (sp_streq(a, "--check-value-origin")) return 6;
  return sp_streq(a, "--check-value-pos") ? 3 : 0;
}

/* The flags the parse reads: `--strict-require` refuses an unresolvable
   require instead of warning past it -- inside a resolved dependency set the
   universe is known, so a require that resolves to nothing is a bug; `spin
   build` has always compiled this way through SPINEL_STRICT_REQUIRE, and `spin
   flags` needs to hand the same gate to a caller driving the compiler itself
   (#4105). 1 when `a` is one of them. */
static int parse_flag(const char *a) {
  if (sp_streq(a, "--strict-require")) return g_strict_require_cli = 1;
  return 0;
}
/* The dumps of an analysis answer, printed once the analysis has it:
   --dump-repr (the representations, as the compile settles them),
   --dump-order (the operand-order record, --dump-order=all with the lists
   that have no row) and
   --dump-load-record (the load phase's points, after the scope walk). 1
   when `a` is one of them. */
static int analysis_dump_flag(const char *a) {
  if (sp_streq(a, "--dump-repr")) return g_dump_repr = 1;
  if (sp_streq(a, "--dump-order")) return g_dump_order = 1;
  if (sp_streq(a, "--dump-order=all")) return g_dump_order = 2;
  if (sp_streq(a, "--dump-implicit")) return g_dump_implicit = 1;
  return sp_streq(a, "--dump-load-record") ? (g_dump_load_record = 1) : 0;
}
static int lazy_retry_child(void);
/* --rbs: the seed file the extractor wrote, removed however the compile
   ends -- a return from main, or a dump flag's exit from inside the
   analysis (--dump-load-record, --dump-traits, --dump-repr) */
static void rbs_seed_remove(void) {
  if (lazy_retry_child()) return;
  if (g_opt_rbs_seed) remove(g_opt_rbs_seed);
}
static int run_table_mode(const NodeTable *nt, int mode) {
  /* the lowering rows the graph matched on each call's parse, against the
     node's (analyze_util.c); a report on stderr */
  if (getenv("SPINEL_LOWER_ROWS_CHECK")) lower_rows_check(nt);
  if (mode == 1) nt_dump(nt, stdout);
  else if (mode == 2) value_pos_dump(nt, stdout);
  else if (mode == 3) return value_pos_check();
  else if (mode == 5) implied_calls_dump(nt, stdout);
  else if (mode == 6) return value_origin_check();
  return 0;
}

#ifdef SP_WORK_COUNT
static void work_report(void) { fprintf(stderr, "spinel-work: %llu\n", g_nt_work); }
#endif

/* The runtime archive a program links. Thread/Mutex/Queue/... take the
   -DSP_THREADS variant, a C extension the one carrying the bridge, and
   --gc=none (codegen's SPINEL_GC_NONE marker) the one built with
   -DSP_GC_NONE, whose own functions register no root and run no barrier,
   since no collection reads them (#10699). The extension archives have no
   such variant: a program with both links the collecting one, and only the
   program's own TU is without the bookkeeping. */
static const char *runtime_archive(const char *csrc, int threads, int wasi, int abort_exceptions, int *cext, int *gc_none) {
  *cext = strstr(csrc, "/* SPINEL_USES_CEXT */") != NULL;
  *gc_none = strstr(csrc, "/* SPINEL_GC_NONE */") != NULL;
  if (*cext && (wasi || abort_exceptions)) {
    fprintf(stderr, "spinel: C extensions currently require the native exception runtime\n");
    return NULL;
  }
  if (*cext) return threads ? "libspinel_cext_rt_mt.a" : "libspinel_cext_rt.a";
  /* --exceptions=abort on the host: the runtime built without setjmp, whose
     raise prints `Class: message` and traps, or, for a --debug or -g build,
     the full uncaught report first (abort_exceptions 2). The wasm build picks
     its own below. */
  if (abort_exceptions && !wasi) {
    if (threads || *gc_none) {
      fprintf(stderr, "spinel: --exceptions=abort takes neither Thread nor the GC-less runtime on this target yet\n");
      return NULL;
    }
    return abort_exceptions == 2 ? "libspinel_rt_noexc_report.a" : "libspinel_rt_noexc.a";
  }
  if (*gc_none) return threads ? "libspinel_rt_mt_nogc.a" : "libspinel_rt_nogc.a";
  return threads ? "libspinel_rt_mt.a" : "libspinel_rt.a";
}

/* One of the markers that bound spinel's own code in the link (the order
   is in lib/textmark/sp_fiber_text_end.c): lib/<name>.o as a link input,
   when the install has it. The fault handler converts nothing in a
   program linked without all three. Not in the build report: a pack
   travels sources, and these have none of a package's. */
static void link_text_mark(Str *cmd, const char *lib_dir, const char *name, int on) {
  if (!on) return;
  char p[4096], q[4200];
  snprintf(p, sizeof p, "%s%c%s.o", lib_dir, PATH_SEP, name);
  if (access(p, F_OK) != 0) return;
  snprintf(q, sizeof q, "\"%s\" ", p);
  s_add(cmd, q);
}

static void runtime_includes(Str *cmd, Str *bi, const char *lib_dir, int uses_cext) {
  char tmp[8192];
  snprintf(tmp, sizeof tmp, "-I\"%s\" -I\"%s%cregexp\" ", lib_dir, lib_dir, PATH_SEP); s_add(cmd, tmp);
  if (uses_cext) {
    snprintf(tmp, sizeof tmp, "-I\"%s%c..%cinclude\" ", lib_dir, PATH_SEP, PATH_SEP); s_add(cmd, tmp);
    { char ci[4096]; snprintf(ci, sizeof ci, "%s%c..%cinclude", lib_dir, PATH_SEP, PATH_SEP); bi_put(bi, "include", ci); }
  }
  bi_put(bi, "include", lib_dir);
  { char rgi[4096]; snprintf(rgi, sizeof rgi, "%s%cregexp", lib_dir, PATH_SEP); bi_put(bi, "include", rgi); }
}

/* The C compiler is half of what a spinel build is, so name it too: a bug
   report that turns out to be a codegen/compiler interaction is otherwise
   missing the other half. Reports whatever `--cc=` selected, when that
   flag came first; a compiler that cannot be run leaves the line as it
   was rather than saying anything about it. */
static int print_version(const char *cc_cmd) {
  char ccv[512] = {0};
  char ccq[1024];
  /* Ask the preprocessor what the compiler is rather than `--version`,
     whose first word is the name it was invoked by: `cc --version` says
     "cc (Ubuntu ...) 13.3.0" for gcc, which names the symlink, not the
     compiler. __clang_version__ / __GNUC__ say which family and which
     version; the invocation name is added only when it differs. */
  snprintf(ccq, sizeof ccq, "%s -E -dM -x c /dev/null 2>/dev/null", cc_cmd);
  FILE *fp = popen(ccq, "r");
  if (fp) {
    char line[512], clangv[128] = {0};
    int gmaj = -1, gmin = 0, gpat = 0, apple = 0;
    while (fgets(line, sizeof line, fp)) {
      static const char cvk[] = "#define __clang_version__ \"";
      if (!strncmp(line, cvk, sizeof cvk - 1)) {
        char *q = strchr(line + sizeof cvk - 1, '"'); if (q) *q = '\0';
        snprintf(clangv, sizeof clangv, "%s", line + sizeof cvk - 1);
        char *sp = strchr(clangv, ' '); if (sp) *sp = '\0';   /* "18.1.3 (1ubuntu1)" -> "18.1.3" */
      }
      else if (!strncmp(line, "#define __apple_build_version__ ", 32)) apple = 1;
      else if (!strncmp(line, "#define __GNUC__ ", 17)) gmaj = atoi(line + 17);
      else if (!strncmp(line, "#define __GNUC_MINOR__ ", 23)) gmin = atoi(line + 23);
      else if (!strncmp(line, "#define __GNUC_PATCHLEVEL__ ", 28)) gpat = atoi(line + 28);
    }
    pclose(fp);
    const char *family = clangv[0] ? "clang" : gmaj >= 0 ? "gcc" : NULL;
    if (family) {
      const char *base = strrchr(cc_cmd, '/'); base = base ? base + 1 : cc_cmd;
      int named = !strncmp(base, family, strlen(family));
      /* Apple's clang numbers itself differently from LLVM's; say which */
      if (clangv[0]) snprintf(ccv, sizeof ccv, "%s%s %s%s%s%s", apple ? "apple " : "", family, clangv, named ? "" : " (", named ? "" : base, named ? "" : ")");
      else snprintf(ccv, sizeof ccv, "%s %d.%d.%d%s%s%s", family, gmaj, gmin, gpat, named ? "" : " (", named ? "" : base, named ? "" : ")");
    }
  }
  if (!ccv[0]) {   /* a compiler the preprocessor probe cannot read: its own first line */
    snprintf(ccq, sizeof ccq, "%s --version 2>/dev/null", cc_cmd);
    fp = popen(ccq, "r");
    if (fp) {
      if (fgets(ccv, sizeof ccv, fp)) {
        char *nl = strchr(ccv, '\n');
        if (nl) *nl = '\0';
      }
      pclose(fp);
    }
  }
  /* The release name first, since it is what a person reads; the build
     revision in parentheses is what tells two builds of one release
     apart, and tools/spin.rb's spinel_rev reads it from there as the
     toolchain identity for its probe records. */
  if (ccv[0]) printf("spinel %s (%s) [%s]\n", SPINEL_RELEASE, SPINEL_BUILD_REV, ccv);
  else printf("spinel %s (%s)\n", SPINEL_RELEASE, SPINEL_BUILD_REV);
  return 0;
}

/* --incremental and the two flags that only mean something with it. The
   native step reads them where it builds, so they live here rather than in
   main's locals. */
static struct {
  int on, cache_stats;
  size_t unit_bytes;     /* --unit-bytes=N[K|M]: marker-free bytes per unit */
  const char *needs;     /* the companion flag given, for its refusal without --incremental */
  const char *bad;       /* a --unit-bytes= that is not a size */
} inc_flags = { 0, 0, 256 * 1024, NULL, NULL };
/* 1 when a is one of the three (a malformed size is kept for
   incremental_begin to refuse), 0 otherwise */
static int incremental_opt(const char *a) {
  if (sp_streq(a, "--incremental")) inc_flags.on = 1;
  else if (sp_streq(a, "--cache-stats")) { inc_flags.cache_stats = 1; inc_flags.needs = "--cache-stats"; }
  else if (!strncmp(a, "--unit-bytes=", 13)) {
    char *e = NULL;
    unsigned long long v = (a[13] >= '0' && a[13] <= '9') ? strtoull(a + 13, &e, 10) : 0;
    int sh = e && (*e == 'K' || *e == 'k') ? 10 : e && (*e == 'M' || *e == 'm') ? 20 : 0;
    if (e && sh) e++;
    if (!e || *e || v == 0 || v > (1ULL << 40) >> sh) inc_flags.bad = a + 13;
    else inc_flags.unit_bytes = (size_t)(v << sh);
    inc_flags.needs = "--unit-bytes";
  }
  else return 0;
  return 1;
}
/* After option parsing, before the frontend runs, so a refused combination
   leaves nothing half built: the modes that print or emit something other
   than a binary do not combine with --incremental. Otherwise turns the
   unit pragmas on. 1: refused (said why), 0: go on. */
static int incremental_begin(int stdout_mode, int print_build, int emit_rbs, int emit_types, int emit_symbol_map) {
  if (inc_flags.bad) {
    fprintf(stderr, "spinel: --unit-bytes expects a size such as 256K or 1M, got '%s'\n", inc_flags.bad);
    return 1;
  }
  if (!inc_flags.on) {
    if (inc_flags.needs) fprintf(stderr, "spinel: %s needs --incremental\n", inc_flags.needs);
    return inc_flags.needs != NULL;
  }
  const char *with = stdout_mode ? "-S" : print_build ? "--print-build" : emit_rbs ? "--emit-rbs"
                   : emit_types ? "--emit-types" : emit_symbol_map ? "--emit-symbol-map"
                   : g_ext_init_name ? "--ext-init" : g_ext_entries ? "--ext-entry" : g_ext_target ? "--ext"
                   : NULL;
  if (with) {
    fprintf(stderr, "spinel: --incremental cannot be combined with %s\n", with);
    return 1;
  }
  unit_incremental_set(1);
  return 0;
}

static int dir_is_empty(const char *dir) {
  DIR *d = opendir(dir);
  if (!d) return 0;
  struct dirent *e;
  int empty = 1;
  while (empty && (e = readdir(d)) != NULL)
    empty = strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0;
  closedir(d);
  return empty;
}

/* -c --incremental writes a directory, and refuse_overwrite's care applies
   to it: a regular file there, or a directory holding something other than
   a previous unit set (no units.txt of spinel's, and no program.c of
   spinel's, which a declined split leaves), is not written into without
   --force; nor is one whose program.c spinel did not write, since the
   unit set's program.c replaces it. --force replaces a file, but writes
   into a directory beside what is in it.
   A missing directory is created, one level. 1: refused (said why). */
static int units_dir_refused(const char *dir) {
  struct stat st;
  int exists = stat(dir, &st) == 0, ours = 1;
  if (exists && !S_ISDIR(st.st_mode)) ours = 0;
  else if (exists) {
    char m[4200], p[4200];
    snprintf(m, sizeof m, "%s/units.txt", dir);
    snprintf(p, sizeof p, "%s/program.c", dir);
    int prog = spinel_output(p);
    ours = dir_is_empty(dir) || ((c_split_units_manifest(m) || prog == 1) && prog != 0);
  }
  if (!ours && !g_force_overwrite) {
    if (S_ISDIR(st.st_mode))
      fprintf(stderr,
              "spinel: refusing to write into '%s': it is not spinel's output.\n"
              "spinel:   writing the unit set there would mix it with what is in\n"
              "spinel:   it. Choose another -o path, or pass --force if you mean\n"
              "spinel:   to write into it; what is there stays.\n", dir);
    else
      fprintf(stderr,
              "spinel: refusing to overwrite '%s': it is not spinel's output.\n"
              "spinel:   the unit set is a directory and would replace that\n"
              "spinel:   file. Choose another -o path, or pass --force if you\n"
              "spinel:   mean to replace it.\n", dir);
    return 1;
  }
  if (exists && !S_ISDIR(st.st_mode)) { remove(dir); exists = 0; }
  if (!exists && mkdir(dir, 0777) != 0) {
    fprintf(stderr, "spinel: cannot create %s: %s\n", dir, strerror(errno));
    return 1;
  }
  return 0;
}

/* -c --incremental: the generated C went to a temp path and the cc command
   was assembled as for a build, so that the units are preprocessed with the
   build's own flags; the unit set is written to -o DIR (default
   <basename>.units) instead of compiling. main's exit status. */
static int incremental_write_dir(const char *cmd, size_t src_at, size_t src_end, const char *c_path,
                                 const char *output, const char *basename, int want_g, const char *cc_cmd) {
  char dir[4096];
  snprintf(dir, sizeof dir, "%s%s", output ? output : basename, output ? "" : ".units");
  int rc = units_dir_refused(dir);
  if (!rc) {
    IncrementalOpts o = { inc_flags.unit_bytes, inc_flags.cache_stats, want_g, cc_cmd, dir };
    rc = cc_incremental_build(cmd, src_at, src_end, c_path, 0, &o) != 0;
  }
  remove(c_path);
  return rc;
}

/* The precompiled runtime header. Parsing spinel_rt.h is most of what cc
   does for a small program (hello world: 75 of clang's 150 ms), so `make`
   precompiles it (--write-pch) for the flags a default build passes in
   front of the source (not for --debug, and not in an installation), into <lib>/pch/<hash of those flags>/,
   with the flags themselves beside it in `flags`. The generated C opens
   with at most one of the defines below before `#include "spinel_rt.h"`
   (codegen.c), and each is a header of its own. */
static const char *const pch_variants[][2] = {
  { "plain", NULL },
  { "nopoly", "SP_TU_NO_POLY_RENDER" },
  { "novalues", "SP_TU_NO_POLY_VALUES" },
  { "reopen", "SP_TU_REOPENS_BUILTIN_CLASS" },
};
#define PCH_VARIANTS ((int)(sizeof pch_variants / sizeof pch_variants[0]))

/* Which of pch_variants the C's preamble is, or -1: it defines more. */
static int pch_variant_of(const char *csrc) {
  static const char inc[] = "#include \"spinel_rt.h\"\n";
  int v = 0;
  for (const char *p = strchr(csrc, '\n'); p; p = strchr(p, '\n')) {
    p++;
    if (!strncmp(p, inc, sizeof inc - 1)) return v;
    int k = 1;
    for (; !v && k < PCH_VARIANTS; k++) {
      char def[64];
      snprintf(def, sizeof def, "#define %s 1\n", pch_variants[k][1]);
      if (!strncmp(p, def, strlen(def))) break;
    }
    if (v || k == PCH_VARIANTS) return -1;
    v = k;
  }
  return -1;
}

static void pch_dir(const char *lib_dir, const char *flags, size_t n, char *out, size_t outsz) {
  uint64_t h = 1469598103934665603ULL;
  for (size_t i = 0; i < n; i++) { h ^= (unsigned char)flags[i]; h *= 1099511628211ULL; }
  snprintf(out, outsz, "%s%cpch%c%016llx", lib_dir, PATH_SEP, PATH_SEP, (unsigned long long)h);
}

/* --write-pch: each variant's header, precompiled with the flags in front of
   the source (cmd up to src_at), then the flags. */
static int pch_write(const char *cmd, size_t src_at, const char *lib_dir) {
  char dir[4096], path[4300], tmp[4300];
  pch_dir(lib_dir, cmd, src_at, dir, sizeof dir);
  snprintf(path, sizeof path, "%s%cpch", lib_dir, PATH_SEP);
  mkdir(path, 0777);
  mkdir(dir, 0777);
  for (int v = 0; v < PCH_VARIANTS; v++) {
    snprintf(path, sizeof path, "%s%c%s", dir, PATH_SEP, pch_variants[v][0]);
    mkdir(path, 0777);
    snprintf(path, sizeof path, "%s%c%s%cspinel_rt.h.gch", dir, PATH_SEP, pch_variants[v][0], PATH_SEP);
    snprintf(tmp, sizeof tmp, "%s.%d", path, proc_id());
    Str c = {0};
    s_reserve(&c, src_at);
    memcpy(c.p, cmd, src_at); c.len = src_at; c.p[c.len] = '\0';
    if (pch_variants[v][1]) { s_add(&c, "-D"); s_add(&c, pch_variants[v][1]); s_add(&c, "=1 "); }
    s_add(&c, "-x c-header ");
    char hdr[4300];
    snprintf(hdr, sizeof hdr, "%s%cspinel_rt.h", lib_dir, PATH_SEP);
    s_add_arg(&c, hdr);
    s_add(&c, "-o ");
    s_add_arg(&c, tmp);
    int rc = system(c.p);
    free(c.p);
    if (rc != 0 || rename(tmp, path) != 0) { remove(tmp); return 1; }
  }
  snprintf(path, sizeof path, "%s%cflags", dir, PATH_SEP);
  snprintf(tmp, sizeof tmp, "%s.%d", path, proc_id());
  FILE *f = fopen(tmp, "wb");
  if (!f) return 1;
  int ok = fwrite(cmd, 1, src_at, f) == src_at;
  if (fclose(f) != 0 || !ok || rename(tmp, path) != 0) { remove(tmp); return 1; }
  return 0;
}

/* cmd with the precompiled header of `variant` in front of the source, or
   NULL: none was written for exactly these flags. gcc takes it from a
   directory searched before lib/ and passes over one it cannot use; clang
   is handed the file. */
static char *pch_command(const char *cmd, size_t src_at, const char *lib_dir, int variant, const char *cc_cmd) {
#if defined(_WIN32)
  (void)cmd; (void)src_at; (void)lib_dir; (void)variant; (void)cc_cmd;
  return NULL;
#else
  if (variant < 0) return NULL;
  char dir[4096], path[4300];
  pch_dir(lib_dir, cmd, src_at, dir, sizeof dir);
  snprintf(path, sizeof path, "%s%cflags", dir, PATH_SEP);
  struct stat st;
  if (stat(path, &st) != 0 || (size_t)st.st_size != src_at) return NULL;
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  char *flags = sp_xmalloc(src_at + 1);
  int same = fread(flags, 1, src_at, f) == src_at && !memcmp(flags, cmd, src_at);
  fclose(f);
  free(flags);
  snprintf(path, sizeof path, "%s%c%s%cspinel_rt.h.gch", dir, PATH_SEP, pch_variants[variant][0], PATH_SEP);
  if (!same || !file_exists(path)) return NULL;
  size_t cl = strlen(cc_cmd) + 1;   /* cmd opens with "<cc_cmd> " */
  Str c = {0};
  s_reserve(&c, cl);
  memcpy(c.p, cmd, cl); c.len = cl; c.p[c.len] = '\0';
  if (cc_is_clang(cc_cmd)) { s_add(&c, "-include-pch "); s_add_arg(&c, path); }
  else {
    char inc[4300];
    snprintf(inc, sizeof inc, "-I%s%c%s", dir, PATH_SEP, pch_variants[variant][0]);
    s_add_arg(&c, inc);
  }
  s_add(&c, cmd + cl);
  return c.p;
#endif
}

/* The single unit, with the precompiled header when there is one. clang
   fails the compile on a header it cannot use (one changed since it was
   precompiled, or a compiler update); the compile without it is then the
   answer, and only a successful attempt's diagnostics are shown. */
static int cc_single_unit(const char *cmd, const char *pch_cmd) {
#if !defined(_WIN32)
  if (pch_cmd) {
    char errp[4096];
    make_temp_path(errp, sizeof errp, "pch", 0, ".err");
    Str c = {0};
    s_add(&c, pch_cmd);
    s_add(&c, "2>");
    s_add_arg(&c, errp);
    int rc = system(c.p);
    free(c.p);
    if (rc == 0) {
      FILE *f = fopen(errp, "rb");
      if (f) {
        char buf[4096]; size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) fwrite(buf, 1, n, stderr);
        fclose(f);
      }
    }
    remove(errp);
    if (rc == 0) return 0;
  }
#else
  (void)pch_cmd;
#endif
  return system(cmd);
}

/* The native step: the single unit, the --jobs split of a large one, or
   with --incremental the unit cache (unit_cache.c). A split or an
   incremental build that fails leaves the single unit to run, unless its
   STRICT variable says the failure is the answer (for tests of the split
   itself). main's cc status. */
static int cc_native_build(const char *cmd, const char *pch_cmd, size_t src_at, size_t src_end, const char *c_path,
                           int cc_jobs, int target_wasi, int want_g, const char *cc_cmd) {
  int cc_rc = -1;
  if (inc_flags.on) {
    IncrementalOpts o = { inc_flags.unit_bytes, inc_flags.cache_stats, want_g, cc_cmd, NULL };
    cc_rc = cc_incremental_build(cmd, src_at, src_end, c_path, cc_jobs, &o);
    if (cc_rc != 0 && !getenv("SPINEL_INCREMENTAL_STRICT")) cc_rc = system(cmd);
    return cc_rc;
  }
  /* Unasked, only a large unit is split: a part cannot inline what another
     part defines, which cost optcarrot's 0.6 MB unit ~10% of its speed, and
     run time comes before build time. A unit this large is where cc's one
     core is the build (campfire's 10 MB: 77 s whole, 36 s split). A
     wasm32-wasi module splits only when --jobs asks: it was never split
     before, and a module that got slower unasked would say nothing why. */
  int one_job = cc_jobs == 1;
  struct stat cst;
  if (cc_jobs == 0) {
    cc_jobs = 1;
    if (!target_wasi && stat(c_path, &cst) == 0 && cst.st_size >= SPLIT_AUTO_BYTES) {
      cc_jobs = split_auto_jobs();
      if (!g_split_parts) g_split_parts = (int)(cst.st_size / SPLIT_AUTO_BYTES);
    }
  }
  else if (one_job && !g_split_parts && !target_wasi && stat(c_path, &cst) == 0 && cst.st_size >= SPLIT_ONE_JOB_BYTES)
    g_split_parts = (int)(cst.st_size / SPLIT_ONE_JOB_PART);
  int split = cc_jobs > 1 || (one_job && g_split_parts > 1);
  if (split)
    cc_rc = cc_split_build(cmd, src_at, src_end, c_path, cc_jobs);
  if (cc_rc != 0 && !(split && getenv("SPINEL_SPLIT_STRICT")))
    cc_rc = cc_single_unit(cmd, pch_cmd);   /* the single unit, or the fallback */
  return cc_rc;
}

/* A result-cache consumer can recognize a previous run from the C before
   the native build starts. Only its explicit success skips the build: a
   missing script, cache miss or interrupted child leaves cc in charge. */
static int skip_native_build(const char *source, const char *c_path) {
  const char *check = getenv("SPINEL_SKIP_BUILD_IF");
  if (!check || !*check || access(check, R_OK) != 0) return 0;
  extern char **environ;
  /* Pass paths as argv, including on native Windows where CreateProcess
     cannot run a file by its shebang. The runner has a POSIX shell. */
  char *args[] = { "sh", "--", (char *)check, (char *)source, (char *)c_path, NULL };
  pid_t pid;
  if (posix_spawnp(&pid, "sh", NULL, NULL, args, environ) != 0) return 0;
  int status;
  while (waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) return 0;
  }
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* A pointer of the wrong type in generated code is a miscompile, not a style
   question: it reads one struct through another's layout, which segfaults or
   answers garbage (a Symbol key dereferenced as a char *, #3975; an Integer
   element bound to a string handle, #3971). Both showed up only as a warning
   in the build log, easy to scroll past. Fail the build instead, so the
   emitter's own bug surfaces here rather than at run time.
   A call to a function no declaration names is the same miscompile: C
   takes it to return int, so a pointer result loses its upper half on a
   64-bit target. Spinel declares every function it calls itself, so only
   an ffi_source fragment can make one -- calling an ffi_func by its C
   name, which the prologue declares under a private name (docs/FFI.md).
   Under -Wno-all neither cc said so, and the program crashed at run time. */
static void miscompile_errors(Str *cmd) {
  s_add(cmd, "-Werror=incompatible-pointer-types -Werror=int-conversion "
             "-Werror=implicit-function-declaration ");
}

/* The value of an --ext option: the next argument, which is a name and so
   never starts with '-'. A missing one stops the run, where taking the
   next flag as the value lost that flag and failed later for a reason that
   named nothing. */
/* Parse `-D NAME[=VALUE]` / `-DNAME[=VALUE]` into pre_const's table.
   Returns 1 if consumed, 0 if not a -D option, -1 on error (reported). */
static int define_opt(int argc, char **argv, int *i) {
  const char *a = argv[*i], *spec = NULL;
  if (sp_streq(a, "-D")) {
    if (*i + 1 >= argc) { fprintf(stderr, "spinel: -D needs NAME or NAME=VALUE\n"); return -1; }
    spec = argv[++(*i)];
  }
  else if (!strncmp(a, "-D", 2) && a[2]) spec = a + 2;
  else return 0;
  char err[256];
  if (!sp_pre_define_cli(spec, err, sizeof err)) {
    fprintf(stderr, "spinel: %s\n", err);
    return -1;
  }
  (*i)++;
  return 1;
}

static int cc_os_predefine(const char *line) {
  return !strncmp(line, "#define __unix__ ", 17) || !strncmp(line, "#define __APPLE__ ", 18) ||
         !strncmp(line, "#define _WIN32 ", 15) || !strncmp(line, "#define __wasi__ ", 17);
}

/* The null device for a probe's shell command line. popen hands that line
   to cmd.exe on Windows, where it is NUL, unless SPINEL_SHELL names a
   POSIX sh (the shim's own test, lib/win32/sp_win32.c): there NUL is a
   plain file name, and the redirect leaves an empty NUL file behind in the
   current directory, while /dev/null is the device. */
static const char *probe_null_device(void) {
#ifdef _WIN32
  const char *sh = getenv("SPINEL_SHELL");
  if (sh && *sh && access(sh, F_OK) == 0) return "/dev/null";
  return "NUL";
#else
  return "/dev/null";
#endif
}

/* Probe target pointer width, i386 flag, and RUBY_PLATFORM (matching
   lib/spinel_rt.h's SP_RUBY_ARCH "-" SP_RUBY_OS) before sp_parse_file runs. */
static const char *probe_target_platform(const char *cc_cmd, int target_wasi,
                                         int *target_int_bits, int *target_i386, int *target_apple,
                                         int *cc_excludes_newlib) {
  if (target_wasi) {
    *target_int_bits = 32;
    *target_apple = 0;
    sp_pre_set_target_platform("wasm32-wasi");
    return "";
  }
  const char *cc_width_flag = "";
  const char *arch = NULL, *os = NULL;
  int apple = 0;
  if (!sp_streq(cc_cmd, "cc") || sizeof(void *) == 4) {
    int x64 = 0, arm64 = 0, is_i386 = 0, arm = 0, wasm32 = 0;
    int wasi = 0, lin = 0, fbsd = 0, obsd = 0, nbsd = 0, win32 = 0;
    char ccq[1024];
    const char *nul = probe_null_device();
    snprintf(ccq, sizeof ccq, "%s -E -dM -x c %s 2>%s", cc_cmd, nul, nul);
    FILE *fp = popen(ccq, "r");
    int probed = 0;
    if (fp) {
      char line[512];
      int hosted = 0, newlib = 0, gnuc = 0, clang = 0;
      while (fgets(line, sizeof line, fp)) {
        probed = 1;
        if (!hosted && cc_os_predefine(line)) hosted = 1;
        if (!strncmp(line, "#define __NEWLIB__ ", 19)) newlib = 1;
        if (!strncmp(line, "#define __GNUC__ ", 17)) gnuc = atoi(line + 17);
        else if (!strncmp(line, "#define __clang__ ", 18)) clang = 1;
        static const char k[] = "#define __SIZEOF_POINTER__ ";
        if (!strncmp(line, k, sizeof k - 1)) { int b = atoi(line + sizeof k - 1) * 8; if (b == 32 || b == 64) *target_int_bits = b; }
        else if (!strncmp(line, "#define __x86_64__ ", 19) || !strncmp(line, "#define _M_X64 ", 15)) x64 = 1;
        else if (!strncmp(line, "#define __aarch64__ ", 20) || !strncmp(line, "#define _M_ARM64 ", 17)) arm64 = 1;
        else if (!strncmp(line, "#define __i386__ ", 17) || !strncmp(line, "#define _M_IX86 ", 16)) { is_i386 = 1; *target_i386 = 1; }
        else if (!strncmp(line, "#define __arm__ ", 16)) arm = 1;
        else if (!strncmp(line, "#define __wasm32__ ", 19)) wasm32 = 1;
        else if (!strncmp(line, "#define __wasi__ ", 17)) wasi = 1;
        else if (!strncmp(line, "#define __linux__ ", 18)) lin = 1;
        else if (!strncmp(line, "#define __APPLE__ ", 18)) apple = 1;
        else if (!strncmp(line, "#define __FreeBSD__ ", 20)) fbsd = 1;
        else if (!strncmp(line, "#define __OpenBSD__ ", 20)) obsd = 1;
        else if (!strncmp(line, "#define __NetBSD__ ", 19)) nbsd = 1;
        else if (!strncmp(line, "#define _WIN32 ", 15)) win32 = 1;
      }
      if (probed) cc_gnuc = clang ? 0 : gnuc;
      int status = pclose(fp);
      *cc_excludes_newlib = status == 0 && hosted && !newlib;
    }
    if (!probed) {
#if defined(__APPLE__)
      apple = 1;
#endif
    }
    if (sp_streq(cc_cmd, "cc") && *target_int_bits == 64) {
      cc_width_flag = "-m32 ";
      *target_int_bits = 32;
#if defined(__i386__)
      *target_i386 = 1;
#endif
      if (x64) { x64 = 0; is_i386 = 1; }
    }
    arch = (x64 && win32) ? "x64" : x64 ? "x86_64" : arm64 ? "aarch64" : is_i386 ? "i686" : arm ? "arm" : wasm32 ? "wasm32" : "unknown";
    os = wasi ? "wasi" : lin ? "linux" : apple ? "darwin" : fbsd ? "freebsd" : obsd ? "openbsd" : nbsd ? "netbsd" : win32 ? "mingw-ucrt" : "unknown";
  }
  else {
#if defined(__i386__)
    *target_i386 = 1;
#endif
#if (defined(__x86_64__) || defined(_M_X64)) && defined(_WIN32)
    arch = "x64";
#elif defined(__x86_64__) || defined(_M_X64)
    arch = "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
    arch = "aarch64";
#elif defined(__i386__) || defined(_M_IX86)
    arch = "i686";
#elif defined(__arm__)
    arch = "arm";
#elif defined(__wasm32__)
    arch = "wasm32";
#else
    arch = "unknown";
#endif
#if defined(__wasi__)
    os = "wasi";
#elif defined(__linux__)
    os = "linux";
#elif defined(__APPLE__)
    os = "darwin";
    apple = 1;
#elif defined(__FreeBSD__)
    os = "freebsd";
#elif defined(__OpenBSD__)
    os = "openbsd";
#elif defined(__NetBSD__)
    os = "netbsd";
#elif defined(_WIN32)
    os = "mingw-ucrt";
#else
    os = "unknown";
#endif
  }
  *target_apple = apple;
  char plat[64];
  snprintf(plat, sizeof plat, "%s-%s", arch, os);
  sp_pre_set_target_platform(plat);
  return cc_width_flag;
}

static const char *ext_option_value(int argc, char **argv, int *i, const char *flag) {
  if (*i + 1 >= argc || argv[*i + 1][0] == '-') {
    fprintf(stderr, "spinel: %s needs a value\n", flag);
    exit(1);
  }
  *i += 2;
  return argv[*i - 1];
}

typedef struct {
  const char *source;
  const char *output;
  const char **link_extra;
  int n_link_extra;
  const char *cc_cmd;
  const char *opt_level;
  /* --target=wasm32-wasi: the program is a WebAssembly module for a WASI
     host (wasmtime, Node's WASI, a browser shim), built by the wasi-sdk's
     clang against the runtime archive in lib/wasm32-wasi/. */
  int target_wasi;
  /* --target=wasm32-emscripten: the same WebAssembly program (target_wasi
     is set too, for all the two share), built by emcc against the runtime
     archive in lib/wasm32-emscripten/, for a browser page or Node */
  int target_em;
  /* --exceptions=abort: a runtime without setjmp/longjmp, for a host that has
     no exception-handling proposal or no room for the handler stacks (any
     target, -S's C for a bare-metal toolchain too). A raise prints `Class:
     message` and traps, a --debug or -g build giving the full report first;
     the constructs that need a frame to catch it are refused (see
     lib/sp_setjmp.h). */
  int exc_abort;
  const char *int_overflow;
  int no_bigint;
  const char **rbs_dirs;   /* every --rbs, in order */
  int n_rbs_dirs;
  int c_only, stdout_mode, run_mode, dump_ast;
  int print_build;   /* --print-build: emit the build ingredients, run nothing */
  int write_pch;     /* --write-pch: precompile the runtime header for this build's flags (make) */
  int cc_jobs;       /* --jobs=N: compile the C as N units in parallel (#4847); 0 = auto */
  int emit_rbs, emit_types, emit_symbol_map;
  int debug, line_map, want_g, profile, warn_widen, warn_boxed_builtin, warn_conditional_def, check_stores;
  /* Accumulated -e source and the program ARGV after the -E boundary. */
  Str eval_src;
  int eval_used;
  char **run_args;
  int n_run_args;
} CliOpts;

/* A Lazy that no loop takes in (codegen_call_lazy.c's refuse_unfused_lazy) needs builtins/enumerator_lazy.rb, which
   changes the parse. That is known at the end of the compile alone, and the analysis cannot be undone, so a program
   that calls `lazy` is compiled in a child process, as every program is. Where that child meets such a chain ahead of
   any other refusal, this process, which still stands behind the parse, has a second child parse again with the class
   and compile that. The second one's answer is taken when it gets as far as its C; otherwise the first one's is: its
   refusal, in its words, or, where it had only left a raise at the chain, the compile without the class, which this
   process then makes. What a child writes to stderr is kept until its code generation is over, and what is left of it
   when the child ends, however it ends, this process writes. The RBS seed file is this process's to remove. */
#if defined(_WIN32)
static int lazy_retry_child(void) { return 0; }
void lazy_retry_note(int refused, const char *file, int line) { (void)refused; (void)file; (void)line; }
int lazy_retry_placed(const char *file, int line) { (void)file; (void)line; return 0; }
static int lazy_retry_begin(const NodeTable *nt, const CliOpts *o) { (void)nt; (void)o; return 0; }
static void lazy_retry_compiled(int ok) { (void)ok; }
static void lazy_retry_parsed(void) { }
#else
static struct { int child, met, words, keep, tell; } g_lzr = { 0, 0, -1, -1, -1 };
/* The chains the first child met, by the file and the line of their `lazy` (line 0: one it could not tell) */
typedef struct { unsigned file; int line; } LazyRetryAt;
static LazyRetryAt g_lzr_at[64];
static int g_lzr_nat;
static unsigned lazy_retry_file(const char *f) {
  unsigned h = 2166136261u;
  for (; f && *f; f++) h = (h ^ (unsigned char)*f) * 16777619u;
  return h;
}
static int lazy_retry_child(void) { return g_lzr.child; }
/* Write what a child kept, once */
static void lazy_retry_say(int from) {
  char buf[4096];
  ssize_t n;
  if (lseek(from, 0, SEEK_SET) < 0) return;
  while ((n = read(from, buf, sizeof buf)) > 0)
    for (ssize_t at = 0, w; at < n; at += w) if ((w = write(2, buf + at, (size_t)(n - at))) <= 0) return;
  if (ftruncate(from, 0) != 0) return;
}
/* The second parse is over: its warnings are the first one's, which stand */
static void lazy_retry_parsed(void) {
  fflush(stderr);
  if (g_lzr.keep >= 0 && ftruncate(g_lzr.words, 0) == 0) lseek(g_lzr.words, 0, SEEK_SET);
}
static void lazy_retry_tell(const char *file, int line) {
  LazyRetryAt at = { lazy_retry_file(file), line };
  if (g_lzr.tell >= 0 && write(g_lzr.tell, &at, sizeof at) != (ssize_t)sizeof at) return;
}
/* The second child writes the chain of the `lazy` at file and line as a Lazy; NULL: that was the last. Where the first
   child met one that is not among them, this compile would end at it too: it ends ahead of the analysis. 1 where the
   first child met this one. */
int lazy_retry_placed(const char *file, int line) {
  if (g_lzr.child != 2) return 0;
  unsigned h = lazy_retry_file(file);
  int met = 0;
  for (int i = 0; i < g_lzr_nat; i++) {
    if (file && g_lzr_at[i].file == h && g_lzr_at[i].line == line) g_lzr_at[i].line = 0, met = 1;
    if (!file && g_lzr_at[i].line) exit(1);
  }
  return met;
}
/* The code generator met a chain no loop takes in. The second child ends at one: what it would leave there is what
   the first one has. */
void lazy_retry_note(int refused, const char *file, int line) {
  if (g_lzr.child == 1 && (g_lzr.met || !refused)) { g_lzr.met = 1; lazy_retry_tell(file, line); }
  else if (g_lzr.child == 2) exit(1);
}
/* The code generation is over: this child's stderr is stderr again. (The first child gets here after such a chain
   where it leaves a raise at it.) */
static void lazy_retry_compiled(int ok) {
  if (g_lzr.child == 1 && g_lzr.met) exit(ok ? 0 : 1);
  if (g_lzr.child == 2 && ok) lazy_retry_tell(NULL, 0);
  if (!ok || g_lzr.keep < 0) return;
  fflush(stderr);
  dup2(g_lzr.keep, 2);
  close(g_lzr.keep);
  g_lzr.keep = -1;
  lazy_retry_say(g_lzr.words);
}
/* A signal that ends this process ends the child first */
static const int lazy_retry_sigs[] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT };
#define LAZY_RETRY_NSIG ((int)(sizeof lazy_retry_sigs / sizeof lazy_retry_sigs[0]))
static volatile sig_atomic_t g_lzr_pid, g_lzr_sig;
static void lazy_retry_on_signal(int sig) {
  g_lzr_sig = sig;
  if (g_lzr_pid > 0) kill((pid_t)g_lzr_pid, sig);
}
/* End as the child did */
static void lazy_retry_end(int status) {
  rbs_seed_remove();
  int sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
  if (sig) { signal(sig, SIG_DFL); raise(sig); }
  _exit(WIFEXITED(status) ? WEXITSTATUS(status) : 1);
}
/* Child `which`: 0 in it; in this process its pid once it is over, `told` whether it told, or -1 for no child */
static pid_t lazy_retry_fork(int which, int *words, int *told, int *status) {
  int p[2];
  FILE *f = tmpfile();
  *words = f ? fcntl(fileno(f), F_DUPFD_CLOEXEC, 3) : -1;
  if (f) fclose(f);
  if (*words < 0) return -1;
  if (pipe(p) != 0) { close(*words); return -1; }
  fcntl(p[1], F_SETFD, FD_CLOEXEC);
  fflush(stdout);
  fflush(stderr);
  struct sigaction sa, old[LAZY_RETRY_NSIG];
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = lazy_retry_on_signal;
  sa.sa_flags = SA_RESTART;
  g_lzr_pid = 0;
  g_lzr_sig = 0;
  for (int i = 0; i < LAZY_RETRY_NSIG; i++) {
    sigaction(lazy_retry_sigs[i], NULL, &old[i]);
    if (old[i].sa_handler != SIG_IGN) sigaction(lazy_retry_sigs[i], &sa, NULL);
  }
  pid_t self = getpid(), pid = fork();
  if (pid == 0) {
    for (int i = 0; i < LAZY_RETRY_NSIG; i++) sigaction(lazy_retry_sigs[i], &old[i], NULL);
#if defined(__linux__)
    prctl(PR_SET_PDEATHSIG, SIGTERM);   /* (SIGKILL reaches no handler) */
#endif
    if (g_lzr_sig || getppid() != self) _exit(1);
    close(p[0]);
    g_lzr.child = which;
    g_lzr.tell = p[1];
    g_lzr.words = *words;
    g_lzr.keep = fcntl(2, F_DUPFD_CLOEXEC, 3);
    if (g_lzr.keep >= 0) dup2(*words, 2);
    return 0;
  }
  close(p[1]);
  if (pid > 0) {
    LazyRetryAt at;
    ssize_t n;
    g_lzr_pid = pid;
    if (g_lzr_sig) kill(pid, g_lzr_sig);
    g_lzr_nat = 0;
    *told = 0;
    while ((n = read(p[0], &at, sizeof at)) > 0 || (n < 0 && errno == EINTR)) {
      if (n != (ssize_t)sizeof at) continue;
      *told = 1;
      if (g_lzr_nat < (int)(sizeof g_lzr_at / sizeof g_lzr_at[0])) g_lzr_at[g_lzr_nat++] = at;
    }
    while (waitpid(pid, status, 0) < 0 && errno == EINTR) { }
    g_lzr_pid = 0;
  }
  else close(*words);
  close(p[0]);
  for (int i = 0; i < LAZY_RETRY_NSIG; i++) sigaction(lazy_retry_sigs[i], &old[i], NULL);
  if (pid > 0 && g_lzr_sig) {   /* stopped: whatever the child made of it */
    lazy_retry_say(*words);
    lazy_retry_end(WIFSIGNALED(*status) || *told == (which == 2) ? *status : g_lzr_sig);
  }
  return pid;
}
/* Whether this process, a child, is to parse again with the class */
static int lazy_retry_begin(const NodeTable *nt, const CliOpts *o) {
  int words, own, met = 0, made = 0, st = 0, st2 = 0;
  if (o->dump_ast || !lazy_program_calls(nt)) return 0;
  pid_t pid = lazy_retry_fork(1, &words, &met, &st);
  if (pid <= 0) return 0;
  if (!met) {
    lazy_retry_say(words);
    lazy_retry_end(st);
  }
  double t0 = sp_timing_now();
  pid = lazy_retry_fork(2, &own, &made, &st2);
  if (pid == 0) { g_lazy_values = 1; return 1; }
  sp_timing_end(t0, "lazy_retry", made ? " taken=1" : " taken=0");
  if (pid > 0 && (made || WIFSIGNALED(st2))) { lazy_retry_say(own); lazy_retry_end(st2); }
  if (st != 0) { lazy_retry_say(words); lazy_retry_end(st); }
  return 0;
}
#endif

/* `spinel diff FILE.rb ...`, `spinel bisect FILE.rb ...`: the companion
   tool beside the compiler runs it (tools/diff.rb, built to
   bin/spinel-diff; tools/bisect.rb likewise); the arguments pass through
   untouched, its exit status is the answer. */
static int exec_companion_tool(char **argv) {
  char dir[4096];
  exe_dir(argv[0], dir, sizeof dir);
  char tool[4200];
  snprintf(tool, sizeof tool, "%s/spinel-%s", dir, argv[1]);
  char self[4200];
  snprintf(self, sizeof self, "%s/spinel", dir);
  setenv("SPINEL", self, 0);
  argv[1] = tool;
  execv(tool, argv + 1);
  fprintf(stderr, "spinel: cannot run %s (build it with `make tools`)\n", tool);
  return 4;
}

/* `spinel run ARG...`, `spinel irb ARG...`: the interpreter beside the
   compiler runs the program (fluxpinel/, built to bin/fluxpinel by `make
   fluxpinel`). The interpreter picks its behavior by the name it starts
   under (fluxpinel/src/xpin.c): as `ruby` it reads the command line of
   ruby, and as `irb` it starts IRB. Under its own name a first argument
   such as `build` is a subcommand, which `spinel run build` does not mean.
   The arguments pass through untouched, its exit status is the answer. */
static int exec_interpreter(char **argv) {
  char dir[4096];
  exe_dir(argv[0], dir, sizeof dir);
  char bin[4200];
  snprintf(bin, sizeof bin, "%s/fluxpinel", dir);
  argv[1] = sp_streq(argv[1], "irb") ? "irb" : "ruby";
  execv(bin, argv + 1);
  /* the ./spinel of a checkout on Windows: a copy of bin/spinel, as the
     ln -s of MSYS copies, so the interpreter is in bin/ under it */
  char bin2[4200];
  snprintf(bin2, sizeof bin2, "%s/bin/fluxpinel", dir);
  execv(bin2, argv + 1);
  fprintf(stderr, "spinel: cannot run %s (build it with `make fluxpinel`)\n", bin);
  return 4;
}

/* Parse CLI arguments into *o. Returns 0 to continue compilation, or 1 if
   main() should exit immediately with *exit_code. */
static int parse_cli_opts(int argc, char **argv, CliOpts *o, int *exit_code) {
  /* Every --link consumes an argv slot, so argc bounds the list. A fixed
     array dropped the entries past its end without a word: a program whose
     packages carry more than 64 objects linked without the last of them
     (and without the allocator flag spin appends after them). */
  o->link_extra = sp_xmalloc(sizeof(const char *) * (size_t)(argc > 0 ? argc : 1));
  o->rbs_dirs = sp_xmalloc(sizeof(const char *) * (size_t)(argc > 0 ? argc : 1));
  o->cc_cmd = SPINEL_DEFAULT_CC;
  o->opt_level = "2";
  o->int_overflow = "raise";
  o->line_map = 1;

  for (int i = 1; i < argc; ) {
    const char *a = argv[i];
    if (!strncmp(a, "--source=", 9))      { o->source = a + 9; i++; }
    else if (!strncmp(a, "--output=", 9)) { o->output = a + 9; i++; }
    else if (!strncmp(a, "--cc=", 5))     { o->cc_cmd = a + 5; i++; }
    else if (!strncmp(a, "--jobs=", 7))   { o->cc_jobs = atoi(a + 7); i++; }
    else if (!strncmp(a, "--split-parts=", 14)) { g_split_parts = atoi(a + 14); i++; }
    else if (incremental_opt(a))           { i++; }
    else if (!strncmp(a, "--target=", 9)) {
      if (sp_streq(a + 9, "wasm32-wasi")) { o->target_wasi = 1; o->target_em = 0; }
      else if (sp_streq(a + 9, "wasm32-emscripten")) { o->target_wasi = 1; o->target_em = 1; }
      else if (sp_streq(a + 9, "native")) { o->target_wasi = 0; o->target_em = 0; }
      else { fprintf(stderr, "spinel: unknown --target %s (wasm32-wasi, wasm32-emscripten or native)\n", a + 9); *exit_code = 1; return 1; }
      i++;
    }
    else if (!strncmp(a, "--gc=", 5) || sp_streq(a, "--no-gc")) {
      if (sp_streq(a, "--no-gc") || sp_streq(a + 5, "none")) g_gc_none = 1;
      else if (sp_streq(a + 5, "on")) g_gc_none = 0;
      else { fprintf(stderr, "spinel: unknown --gc %s (on or none)\n", a + 5); *exit_code = 1; return 1; }
      i++;
    }
    else if (!strncmp(a, "--exceptions=", 13)) {
      if (sp_streq(a + 13, "abort")) o->exc_abort = 1;
      else if (sp_streq(a + 13, "unwind")) o->exc_abort = 0;
      else { fprintf(stderr, "spinel: unknown --exceptions %s (abort or unwind)\n", a + 13); *exit_code = 1; return 1; }
      i++;
    }
    else if (!strncmp(a, "--rbs=", 6))    { o->rbs_dirs[o->n_rbs_dirs++] = a + 6; i++; }
    else if (sp_streq(a, "--rbs"))         { if (++i < argc) o->rbs_dirs[o->n_rbs_dirs++] = argv[i]; i++; }
    else if (sp_streq(a, "--no-inline-rbs")) { sp_inline_rbs_enabled = 0; i++; }
    else if (sp_streq(a, "--strict-rbs"))  { g_opt_strict_rbs = 1; i++; }
    else if (sp_streq(a, "--disable=frozen-string-literal") ||
             sp_streq(a, "--disable-frozen-string-literal")) {
      fprintf(stderr, "spinel: --disable=frozen-string-literal is not "
                      "supported: string literals are always frozen\n");
      *exit_code = 1; return 1;
    }
    else if (sp_streq(a, "--enable=frozen-string-literal") ||
             sp_streq(a, "--enable-frozen-string-literal")) {
      i++;   /* the default; accepted for CRuby command-line compatibility */
    }
    else if (!strncmp(a, "--int-overflow=", 15)) { o->int_overflow = a + 15; i++; }
    else if (sp_streq(a, "--no-bigint"))   { o->no_bigint = 1; i++; }
    else if (sp_streq(a, "--int-overflow")) { if (++i < argc) o->int_overflow = argv[i]; i++; }
    else if (sp_streq(a, "-o"))            { if (++i < argc) o->output = argv[i]; i++; }
    else if (sp_streq(a, "--link"))        { if (++i < argc) o->link_extra[o->n_link_extra++] = argv[i]; i++; }
    else if (sp_streq(a, "-O"))            { if (++i < argc) o->opt_level = argv[i]; i++; }
    /* `-O2`, the spelling every C compiler takes and the one a build script
       reaches for. Only the separated form was matched, so the joined one
       fell through to the unknown-flag arm below and was DISCARDED: a build
       asking for -O0 silently got the -O2 default, and nothing said so. */
    else if (!strncmp(a, "-O", 2) && a[2])  { o->opt_level = a + 2; i++; }
    else if (sp_streq(a, "--debug"))       { o->debug = 1; o->opt_level = "0"; o->want_g = 1; i++; }
    else if (sp_streq(a, "-g"))            { o->debug = 1; o->want_g = 1; i++; }
    else if (sp_streq(a, "--profile"))     { o->profile = 1; o->want_g = 1; i++; }
    else if (sp_streq(a, "--line-map"))    { o->line_map = 1; i++; }
    else if (sp_streq(a, "--no-line-map")) { o->line_map = 0; i++; }
    else if (sp_streq(a, "--defer-refusals")) { g_opt_defer_refusals = 1; i++; }
    else if (sp_streq(a, "--warn-widen"))  { o->warn_widen = 1; i++; }
    else if (sp_streq(a, "--warn-boxed-builtin")) { o->warn_boxed_builtin = 1; i++; }
    else if (sp_streq(a, "--warn-conditional-def")) { o->warn_conditional_def = 1; i++; }
    else if (sp_streq(a, "-w"))            { g_opt_warn_verbose = 1; i++; }
    else if (sp_streq(a, "--check-stores")) { o->check_stores = 1; i++; }
    /* keep every GC root, so a suspected miscompile can be bisected against
       the same binary rather than against a different build. */
    else if (sp_streq(a, "--no-root-elision")) { g_no_root_elision = 1; i++; }
    /* keep the per-root registration (one cleanup-attribute root per local)
       instead of the per-function root frame: the same bisecting hatch. */
    else if (sp_streq(a, "--no-root-frame")) { g_no_root_frame = 1; i++; }
    else if (sp_streq(a, "--force")) { g_force_overwrite = 1; i++; }
    else if (sp_streq(a, "--inline-hot"))    { g_inline_hot = 1; i++; }
    /* Compile without forcing the small leaf methods inline: a smaller binary
       and a faster C compile, at the cost of a call per hot-loop method. */
    else if (sp_streq(a, "--no-inline-hot")) { g_inline_hot = 0; i++; }
    else if (sp_streq(a, "--no-write-barrier")) { g_no_write_barrier = 1; i++; }
    /* The same bisecting hatch, one decision at a time (src/decide.c): take
       only the listed decisions, or write down the ones taken. They travel
       in the environment so that a compile some other tool starts, `spinel
       diff` or an oracle script, is restricted the same way. */
    else if (!strncmp(a, "--decisions=", 12) || !strncmp(a, "--decisions-log=", 16)) {
      int log = a[11] == '-';
      const char *path = a + (log ? 16 : 12);
      /* no name is not no restriction: it would compile unrestricted and
         be read as the answer under the list */
      if (!*path) { fprintf(stderr, "spinel: %s needs a file\n", log ? "--decisions-log=" : "--decisions="); *exit_code = 1; return 1; }
      set_env(log ? "SPINEL_DECISIONS_LOG" : "SPINEL_DECISIONS", path);
      i++;
    }
    /* Library emission for host extensions (docs/internals/ext-design.md):
       --ext-init names the host-callable init function (emitted in place of
       main), --ext-entry designates the exported methods. */
    else if (sp_streq(a, "--ext-init"))  { g_ext_init_name = ext_option_value(argc, argv, &i, a); }
    else if (sp_streq(a, "--ext-entry")) { g_ext_entries = ext_option_value(argc, argv, &i, a); }
    else if (sp_streq(a, "--ext-class")) { g_ext_classes = ext_option_value(argc, argv, &i, a); }
    else if (sp_streq(a, "--ext") && i + 1 < argc) { g_ext_target = argv[i + 1]; i += 2; }
    else if (!strncmp(a, "--file-prefix-map=", 18) || (sp_streq(a, "--file-prefix-map") && i + 1 < argc)) {
      const char *spec = a[17] == '=' ? a + 18 : argv[i + 1];
      if (!codegen_file_prefix_map(spec)) {
        fprintf(stderr, "spinel: --file-prefix-map %s: needs OLD=NEW\n", spec);
        *exit_code = 1; return 1;
      }
      i += a[17] == '=' ? 1 : 2;
    }
    else if (!strncmp(a, "--embed-file=", 13)) {
      if (!codegen_embed_file(a + 13)) {
        fprintf(stderr, "spinel: --embed-file=%s: needs a readable regular file (absolute path, at most 1 MiB)\n", a + 13);
        *exit_code = 1; return 1;
      }
      i++;
    }
    else if (parse_flag(a))                { i++; }
    else if (sp_streq(a, "-c"))            { o->c_only = 1; i++; }
    else if (sp_streq(a, "--timing"))      { set_env("SP_TIMING", "1"); i++; }
    else if (sp_streq(a, "-I"))            { if (++i < argc) sp_add_feature_root(argv[i]); i++; }
    else if (!strncmp(a, "-I", 2) && a[2]) { sp_add_feature_root(a + 2); i++; }
    else if (a[0] == '-' && a[1] == 'D')   { if (define_opt(argc, argv, &i) < 0) { *exit_code = 1; return 1; } }
    else if (sp_streq(a, "-S"))            { o->stdout_mode = 1; i++; }
    /* every String slot is the handle, the only representation: the
       option that chose it is accepted and ignored */
    else if (sp_streq(a, "--string-repr=handle")) { i++; }
    else if (sp_streq(a, "--print-build")) { o->print_build = 1; i++; }
    else if (sp_streq(a, "--write-pch"))   { o->write_pch = 1; i++; }
    else if (sp_streq(a, "-E"))            { o->run_mode = 1; i++; }
    else if (sp_streq(a, "--emit-rbs"))    { o->emit_rbs = 1; i++; }
    else if (sp_streq(a, "--emit-types"))  { o->emit_types = 1; i++; }
    else if (sp_streq(a, "--plan-check"))  { g_plan_check = 1; i++; }
    else if (sp_streq(a, "--method-table-check")) { g_method_table_check = 1; i++; }
    else if (sp_streq(a, "--arm-check"))   { g_arm_check = 1; i++; }
    else if (sp_streq(a, "--repr-check"))  { g_repr_check = 1; i++; }
    else if (analysis_dump_flag(a))        { i++; }
    else if (sp_streq(a, "--check-traits")) { g_check_traits = 1; i++; }
#ifdef SP_BOP_SHARE_CHECK
    else if (sp_streq(a, "--check-bop-share")) { *exit_code = builtin_ops_share_check() ? 1 : 0; return 1; }
#endif
    else if (sp_streq(a, "--check-bop-arity")) { *exit_code = builtin_ops_arity_check() ? 1 : 0; return 1; }
    else if (sp_streq(a, "--check-bop-callbacks")) { *exit_code = builtin_ops_callbacks_check() ? 1 : 0; return 1; }
    else if (sp_streq(a, "--check-bop-features")) { *exit_code = builtin_ops_features_check() ? 1 : 0; return 1; }
    else if (sp_streq(a, "--dump-traits"))  { g_dump_traits = 1; i++; }
    else if (sp_streq(a, "--emit-symbol-map")) { o->emit_symbol_map = 1; i++; }
    else if (table_mode_of(a))             { o->dump_ast = table_mode_of(a); i++; }
    else if (sp_streq(a, "-h") || sp_streq(a, "--help")) { usage(); *exit_code = 0; return 1; }
    /* `-v` is the `ruby -v` spelling, so a tool that asks every Ruby it
       drives for its version the same way (ruby/ruby-bench does) gets
       an answer instead of the usage text. */
    else if (sp_streq(a, "--version") || sp_streq(a, "-v")) { *exit_code = print_version(o->cc_cmd); return 1; }
    else if (sp_streq(a, "-e")) {
      if (++i < argc) {
        if (o->eval_used) s_add(&o->eval_src, "\n");
        s_add(&o->eval_src, argv[i]);
        o->eval_used = 1;
      }
      i++;
    }
    else if (sp_streq(a, "--")) {
      i++;
      if (!o->source && i < argc) { o->source = argv[i]; i++; }
      if (o->run_mode) { o->run_args = &argv[i]; o->n_run_args = argc - i; }
      break;
    }
    else if (a[0] != '-') {
      /* A positional: the source path. In run mode it ends flag parsing and
         the rest of the line becomes the program's ARGV. */
      if (!o->source) {
        o->source = a;
        i++;
        if (o->run_mode) { o->run_args = &argv[i]; o->n_run_args = argc - i; break; }
      }
      else {
        i++;  /* extra positionals are ignored in compile mode */
      }
    }
    else {
      /* Unknown flag. In run mode it is the ARGV boundary (the program may
         take its own flags, and `--` ends ours); in compile mode it is a
         mistake, and silence about it builds something other than what was
         asked for. A mistyped `--int-overflow=promot` produced a default
         raise build with no diagnostic at all -- the compiler answering a
         question nobody asked. */
      if (o->run_mode) { o->run_args = &argv[i]; o->n_run_args = argc - i; break; }
      fprintf(stderr, "spinel: unknown option '%s'\n", a);
      *exit_code = 1;
      return 1;
    }
  }
  return 0;
}

/* --rbs: extract advisory seeds via the sibling spinel_rbs_extract binary
   and hand them to the analyzer through g_opt_rbs_seed. An empty result is a
   silent no-op; a missing extractor is warned about, since --rbs was asked for
   explicitly and the seeds would otherwise vanish without a trace (#1792), and
   a file the extractor cannot parse stops the build (#11323). Every --rbs
   goes to one extractor run, which is how spin names a project's sidecars
   one by one when the tree also holds an --emit-rbs dump. Under --emit-rbs
   the extractor also lists every member the files declare (--decls), which
   the emitted file leaves out. */
static int extract_rbs_seeds(const char *argv0, const char **rbs_dirs, int n_rbs_dirs, int emit_rbs) {
  if (n_rbs_dirs == 0) return 0;
  Str names; memset(&names, 0, sizeof names);
  for (int ri = 0; ri < n_rbs_dirs; ri++) { if (ri) s_add(&names, " "); s_add(&names, rbs_dirs[ri]); }
  const char *rbs_dir = names.p;
  char dir[4096], extractor[4096], seed_path[4096];
  exe_dir(argv0, dir, sizeof dir);
  snprintf(extractor, sizeof extractor, "%s%cspinel_rbs_extract%s", dir, PATH_SEP, EXE_SUFFIX);
  if (!file_exists(extractor)) {
    fprintf(stderr, "spinel: warning: --rbs %s requested but spinel_rbs_extract "
            "was not found beside the compiler; .rbs type seeds are unavailable "
            "(rebuild with `make deps`, or reinstall a toolchain that ships it)\n", rbs_dir);
    free(names.p);
    return 0;
  }
  make_temp_path(seed_path, sizeof seed_path, "seed", 0, ".txt");
  /* DIR goes to the extractor as an argument, so a `$`, backtick or
     `"` in it is part of the path */
  extern char **environ;
  char **args = sp_xmalloc(sizeof(char *) * (size_t)(n_rbs_dirs + 4));
  int na = 0;
  args[na++] = extractor;
  if (emit_rbs) args[na++] = "--decls";
  /* each seed preceded by its .rbs position, which a disagreement with
     an inline RBS annotation names */
  if (sp_inline_rbs_enabled) args[na++] = "--positions";
  for (int ri = 0; ri < n_rbs_dirs; ri++) args[na++] = (char *)rbs_dirs[ri];
  args[na] = NULL;
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 1, seed_path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  pid_t pid;
  int rc = 1;
  if (posix_spawn(&pid, extractor, &fa, NULL, args, environ) == 0) {
    int status = 0;
    pid_t w;
    while ((w = waitpid(pid, &status, 0)) < 0 && errno == EINTR) { }
    if (w == pid && WIFEXITED(status)) rc = WEXITSTATUS(status);
  }
  posix_spawn_file_actions_destroy(&fa);
  free(args);
  /* a signature file that did not parse (or could not be read) loses
     every signature in it, the ones that would stop the build among
     them: the build stops instead of going on without them (#11323) */
  if (rc != 0) {
    remove(seed_path);
    fprintf(stderr, "spinel: --rbs %s: a signature file above did not parse or could not be read, "
            "so its signatures would be lost; fix it or move it out of %s\n", rbs_dir, rbs_dir);
    free(names.p);
    return 1;
  }
  if (file_exists(seed_path)) {
    g_opt_rbs_seed = sp_xstrdup(seed_path);
    atexit(rbs_seed_remove);
  }
  else {
    remove(seed_path);
  }
  free(names.p);
  return 0;
}

/* Wire source-mapping, decision logging, and analyze-only emit modes. */
static int configure_emit_opts(const CliOpts *o, const char *basename, char *emit_out, size_t emit_out_sz) {
  /* Source mapping: codegen emits #line under --debug or --line-map.
     --debug/-g use the fuller debug path; otherwise line-map (on by
     default) just adds #line. The parser stamps node positions in every
     compile: the analysis reads them, and a node a rewrite made has none
     (cplan_nil's unset temp), so --no-line-map suppresses only the #line
     directives and decides what the default compile decides. The emit
     modes that need positions force the line map below. */
  if (o->debug) g_opt_debug = 1;
  else if (o->line_map) g_opt_line_map = 1;
  /* --warn-widen places each warning at its slot, which needs the parser's
     positions: forced past --no-line-map, as --emit-types forces them. */
  if (o->warn_widen) { g_opt_line_map = 1; g_opt_warn_widen = 1; }
  /* --warn-boxed-builtin places each warning at its call, the same way */
  if (o->warn_boxed_builtin) { g_opt_line_map = 1; g_opt_warn_boxed_builtin = 1; }
  /* --warn-conditional-def places its warnings by the parser's own positions: the C, and --no-line-map, stay as they are */
  if (o->warn_conditional_def) g_opt_warn_conditional_def = 1;
  /* --check-stores reports each store at its Ruby line, so it needs them too */
  if (o->check_stores) { g_opt_line_map = 1; g_opt_check_stores = 1; }
  /* A decision key names its site by position: forced the same way. */
  if (refuse_log_overwrite(getenv("SPINEL_DECISIONS_LOG"))) return 1;
  if (decide_setup()) g_opt_line_map = 1;

  /* Analyze-only emit modes write their artifact from inside codegen_program
     and produce an empty translation unit; the output path goes with them. */
  if (o->emit_rbs) {
    snprintf(emit_out, emit_out_sz, "%s", o->output ? o->output : basename);
    if (!o->output) strncat(emit_out, ".rbs", emit_out_sz - strlen(emit_out) - 1);
    g_opt_emit_rbs = sp_xstrdup(emit_out);
  }
  else if (o->emit_types) {
    snprintf(emit_out, emit_out_sz, "%s", o->output ? o->output : basename);
    if (!o->output) strncat(emit_out, ".types.json", emit_out_sz - strlen(emit_out) - 1);
    /* The positions the JSON carries need the parser's line map, not the
       debug build: --debug also turns codegen's g_debug on, which drops
       `static`/always_inline from every method and switches the backtrace
       substrate on, so the C of `--emit-types -S` was the debug compile's,
       not what -S alone emits. Forced past --no-line-map, since the JSON
       is nothing without positions. */
    g_opt_line_map = 1;
    g_opt_emit_types = sp_xstrdup(emit_out);
    /* `--emit-types -o x.json -S`: the JSON and the C of the same compile,
       in one run rather than two (a consumer showing both, rubys/spinel-ide) */
    if (o->stdout_mode) g_opt_emit_types_keep_c = 1;
  }
  else if (o->emit_symbol_map) {
    snprintf(emit_out, emit_out_sz, "%s", o->output ? o->output : basename);
    if (!o->output) strncat(emit_out, ".symbols.json", emit_out_sz - strlen(emit_out) - 1);
    g_opt_debug = 1;
    g_opt_emit_symbol_map = sp_xstrdup(emit_out);
  }
  if (o->profile) {
    /* --profile also writes the symbol map next to the binary (offline
       symbolization input for perf tooling); codegen falls through to the
       real build after writing it (#1336). */
    char psym[4096];
    snprintf(psym, sizeof psym, "%s.symbols.json", o->output ? o->output : basename);
    g_opt_profile_symbol_map = sp_xstrdup(psym);
  }
  return 0;
}

/* Write the companion .h and _ext.c files for --ext-init builds. */
static int write_ext_artifacts(const char *c_path) {
  if (!g_ext_init_name || !g_ext_header_text) return 0;
  char h_path[4096];
  snprintf(h_path, sizeof h_path, "%s", c_path);
  size_t hl = strlen(h_path);
  if (hl > 2 && sp_streq(h_path + hl - 2, ".c")) h_path[hl - 1] = 'h';
  else strncat(h_path, ".h", sizeof h_path - hl - 1);
  if (!write_text_file(h_path, g_ext_header_text)) return 1;
  fprintf(stderr, "Wrote %s\n", h_path);
  if (g_ext_shim_text) {
    char s_path[4096];
    size_t cl = strlen(c_path);
    snprintf(s_path, sizeof s_path, "%.*s_ext.c",
             (int)(cl > 2 && sp_streq(c_path + cl - 2, ".c") ? cl - 2 : cl), c_path);
    if (!write_text_file(s_path, g_ext_shim_text)) return 1;
    fprintf(stderr, "Wrote %s\n", s_path);
  }
  return 0;
}

enum { CC_NEWLIB = 1, CC_NEWLIB_DIRENT = 2 };
static int probe_newlib(const char *cc_cmd) {
  const char *nul = probe_null_device();
  char q[1024], line[512];
  snprintf(q, sizeof q, "%s -E -dM -include unistd.h -x c %s 2>%s", cc_cmd, nul, nul);
  FILE *fp = popen(q, "r");
  if (!fp) return 0;
  int newlib = 0, os = 0;
  while (fgets(line, sizeof line, fp)) {
    if (!strncmp(line, "#define __NEWLIB__ ", 19)) newlib = 1;
    else if (cc_os_predefine(line)) os = 1;
  }
  pclose(fp);
  if (!newlib || os) return 0;
  snprintf(q, sizeof q, "%s -fsyntax-only -include dirent.h -x c %s >%s 2>&1", cc_cmd, nul, nul);
  return CC_NEWLIB | (system(q) == 0 ? CC_NEWLIB_DIRENT : 0);
}

/* Assemble the cc command line and the parallel --print-build ingredient
   report, recording the [src_at, src_end) byte span of c_path inside *cmd. */
/* A wasm target's package object (`<stem>_wasi.o`, `<stem>_em.o`) that
   build_cc_command did not find: there is no host object to fall back to, so
   the caller refuses the build naming it and the make target that builds it. */
static char g_wasm_missing_obj[4096];

static int cc_has_debug_or_san_flag(const char *cc_cmd) {
  if (!cc_cmd) return 0;
  const char *p = cc_cmd;
  while (*p) {
    while (*p == ' ' || *p == '\t' || *p == '\n') p++;
    if (!*p) break;
    char tok[64];
    size_t len = 0;
    int trunc = 0;
    char q = 0;
    while (*p && (q || (*p != ' ' && *p != '\t' && *p != '\n'))) {
      char ch = *p++;
      if (q) {
        if (ch == q) { q = 0; continue; }
        if (q == '"' && ch == '\\') {
          if (*p == '\n') { p++; continue; }
          if (*p == '"' || *p == '\\' || *p == '$' || *p == '`') ch = *p++;
        }
      } else {
        if (ch == '\'' || ch == '"') { q = ch; continue; }
        if (ch == '\\') {
          if (*p == '\n') { p++; continue; }
          if (*p) ch = *p++;
        }
      }
      if (len < sizeof(tok) - 1) tok[len++] = ch;
      else trunc = 1;
    }
    tok[len] = '\0';
    if (!trunc && len >= 2 && tok[0] == '-' && tok[1] == 'g' &&
        (len == 2 || (len == 3 && tok[2] >= '1' && tok[2] <= '3') ||
         (len >= 7 && memcmp(tok + 2, "dwarf", 5) == 0) ||
         (len >= 5 && memcmp(tok + 2, "gdb", 3) == 0) ||
         strcmp(tok, "-gline-tables-only") == 0 ||
         strcmp(tok, "-glldb") == 0 ||
         strcmp(tok, "-gsplit-dwarf") == 0))
      return 1;
    if (len > 11 && memcmp(tok, "-fsanitize=", 11) == 0) return 1;
  }
  return 0;
}

/* The --link inputs that are objects (archives 0) or archives (archives 1),
   in the order given, with the -L directories among the objects. An archive
   gives ld only the members an input before it asks for, so the archives go
   after the package objects as well as the TU. */
static void add_link_extra(const CliOpts *o, int uses_threads, int archives, Str *cmd, Str *bi) {
  for (int li = 0; li < o->n_link_extra; li++) {
    const char *in = o->link_extra[li];
    if (strncmp(in, "-l", 2) == 0) continue;
    /* --link -L<dir>: where a --link -l library is searched for. It is a
       fact about this host, so the build report does not carry it: a pack
       made from the report holds no host path. */
    if (strncmp(in, "-L", 2) == 0) { if (!archives) s_add_arg(cmd, in); continue; }
    size_t n = strlen(in);
    if ((n > 2 && strcmp(in + n - 2, ".a") == 0) != archives) continue;
    /* A threaded program needs the package's threaded object for the same
       reason the runtime archive has one: an object built without
       -DSP_THREADS reads the runtime's per-worker globals as non-TLS and the
       link fails. A package that carries both variants names the threaded one
       `<stem>_mt.<ext>`; take it when it is there, and the plain one when it
       is not. Without this only the bundled packages -- whose objects arrive
       through native_obj, where the same rule already applied -- could be
       linked into a threaded program (#4032). */
    char mtv[4096]; mtv[0] = 0;
    if (uses_threads) {
      const char *dot = strrchr(in, '.');
      const char *slash = strrchr(in, '/');
      if (dot && (!slash || dot > slash) &&
          (strcmp(dot, ".o") == 0 || strcmp(dot, ".a") == 0)) {
        size_t stem = (size_t)(dot - in);
        if (stem < 6 || strncmp(dot - 3, "_mt", 3) != 0)
          snprintf(mtv, sizeof mtv, "%.*s_mt%s", (int)stem, in, dot);
      }
    }
    const char *chosen = (mtv[0] && access(mtv, F_OK) == 0) ? mtv : in;
    s_add_arg(cmd, chosen);
    bi_put(bi, "link", chosen);
  }
}

static void build_cc_command(const CliOpts *o, const char *lib_dir, const char *rt_lib,
                             const char *ov_define, const char *cc_width_flag, int target_i386,
                             int target_apple, int cc_newlib,
                             const char *c_path, const char *bin_path,
                             int uses_threads, int uses_cext, int gc_none, int uses_crypt,
                             int fiber_frame_guard, const Str *ffi_cflags, const Str *ffi_links,
                             const Str *native_objs, Str *cmd, Str *bi,
                             size_t *cc_src_at, size_t *cc_src_end) {
  char tmp[8192];
  s_add(cmd, o->cc_cmd);
  s_add(cmd, " ");
  s_add(cmd, cc_width_flag);
  snprintf(tmp, sizeof tmp, "-O%s ", o->opt_level); s_add(cmd, tmp);
  s_add(cmd, "-Wno-all -ffunction-sections -fdata-sections ");
  /* A Float `a * b - c` is two IEEE operations in Ruby, each rounded to
     double. clang's default (-ffp-contract=on; gcc's is =fast) fuses the
     pair written in one C expression into a single fused multiply-add
     that rounds once, and the program answers a double a few ULP from
     CRuby's with nothing to say so. common.mk's SEC_FLAGS carries the same
     flag for the runtime and the test harness. */
  s_add(cmd, "-ffp-contract=off ");
  bi_put(bi, "cflag", "-ffp-contract=off");
  /* A read through an @ivar whose value nothing uses is dropped by the C
     compiler, so a nil there does not fault and the program goes on; gcc
     then took the pointer as not NULL from the dropped read on, and a
     later `@o.nil?` or `@o ? 1 : 2` after an inlined `@o.v` answered as if
     @o were set. Keep every NULL test: the generated program only (the
     runtime has no such reads), about 0.6% more instructions on optcarrot.
     Both gcc and clang take the spelling. common.mk's GEN_FLAGS gives the
     test harness the same, and --print-build reports it as a cflag. */
  s_add(cmd, "-fno-delete-null-pointer-checks ");
  bi_put(bi, "cflag", "-fno-delete-null-pointer-checks");
  if (cc_dce_loses_calls(o->cc_cmd)) {
    s_add(cmd, "-fno-tree-sra -fno-tree-dce ");
    bi_put(bi, "cflag", "-fno-tree-sra"); bi_put(bi, "cflag", "-fno-tree-dce");
  }
  /* Functions and loop heads on a cache line. A hot loop's speed otherwise
     depends on where the linker happened to put it, which moves with any
     unrelated change to the program: optcarrot swung ~5% between builds of
     the same C. Aligned, it is +4.7% (1260 -> 1319 fps), the benchmark set
     is 0.8% faster on the geometric mean, campfire's req/s is unchanged,
     and the binary is 2% larger. Both gcc and clang take the spelling; a
     wasm module has no cache line to aim at. */
  if (!o->target_wasi && !cc_newlib) {
    s_add(cmd, "-falign-functions=64 -falign-loops=64 ");
    bi_put(bi, "cflag", "-falign-functions=64"); bi_put(bi, "cflag", "-falign-loops=64");
  }
  /* A 32-bit target gets what common.mk gives the runtime there: 64-bit
     time_t and file offsets, and SSE arithmetic on i386 (the x87 unit rounds
     every intermediate at 80 bits, and 3.7.round(1) came out 3.8). */
  if (cc_width_flag[0]) bi_put(bi, "cflag", "-m32");
  if (sp_target_int_bits == 32 && !o->target_wasi) {
    s_add(cmd, "-D_TIME_BITS=64 -D_FILE_OFFSET_BITS=64 ");
    bi_put(bi, "define", "-D_TIME_BITS=64"); bi_put(bi, "define", "-D_FILE_OFFSET_BITS=64");
    if (target_i386) { s_add(cmd, "-msse2 -mfpmath=sse "); bi_put(bi, "cflag", "-msse2"); bi_put(bi, "cflag", "-mfpmath=sse"); }
  }
  miscompile_errors(cmd);
  /* The error list is spinel's output, not cc's: the same flag assembly
     remaps every location onto the Ruby line and promotes two pointer
     warnings to errors. cc's own default cap (20 for clang) truncated that
     list with a "too many errors" line AFTER twenty had scrolled past, so a
     build's remaining work read 30-40% smaller than it was. Lift the cap --
     0 means unlimited in both -- in each compiler's own spelling; an unknown
     -f flag is an error, not a warning (#4152). */
  int cc_clang = !o->print_build && cc_is_clang(o->cc_cmd);
  if (!o->print_build) s_add(cmd, cc_clang ? "-ferror-limit=0 " : "-fmax-errors=0 ");
  /* gcc's preprocessor keeps where each piece of a system header macro's
     expansion came from, and -E writes that down: every NULL (or stdout, or
     INT64_MAX) a line of the generated C expands gets a line marker into
     the header and back, and the rest of the line is padded with spaces to
     the column it stood in. A whole Ruby statement is one C line, so a
     line holding a few hundred NULLs came out of -E megabytes long, and a
     large program's preprocessed unit for the split build (cc_split_build,
     unit_cache.c) was tens of GB. Asked not to track macro expansions, gcc
     writes the expansion in place, as clang does; only the notes a
     diagnostic adds about the macro an expression came from go with it. The
     flag is gcc's alone (clang refuses it), so it is asked for where the -f
     spellings above are. */
  if (!o->print_build && !cc_clang) s_add(cmd, "-ftrack-macro-expansion=0 ");
  /* clang stops parsing at 256 nested brackets ("bracket nesting level
     exceeded maximum of 256"), a guard of its own stack against
     pathological input. The generated C nests a statement expression per
     operand, arm and root, and six statements of an application with a
     hundred thousand scopes went past it (a JSON encoder's
     `value.as_json(@options) unless @options.empty?`, a delegator's
     `target.send(method, *arguments, &block)`), each ending the build of
     its unit. Lifted, in clang's own spelling; gcc has no such limit. */
  if (cc_clang) s_add(cmd, "-fbracket-depth=4096 ");
  if (cc_clang && target_apple && cc_splits_cold(o->cc_cmd)) s_add(cmd, "-Xclang -fno-split-cold-code ");
  /* With #line on, cc reports against the .rb -- but only the LINE is remapped.
     The column is the C one, and a whole Ruby line is emitted as one C line, so
     it routinely lands hundreds of columns past the end of the source line it
     is printed under. cc then pads its caret line out to that column, so every
     error costs a line of whitespace as wide as the C expression was long.
     Ask for no column at all: `repro.rb:12: error: ...` claims only what is
     true (#4097). The caret goes with it -- cc draws it from the same column,
     so it points at nothing and pads to that width whatever the location says;
     the source-quote line is cc's only way to carry it and goes too, leaving
     the file and line the message already names.

     -fno-show-column is a flag both take. The caret needs asking for
     separately on BOTH, in each one's own spelling: gcc drops the quote line
     with the column only where #line has remapped the location, since it then
     has no file it can read the source line out of, and every other
     diagnostic -- a note from a header, a line of the generated C that no
     #line covers -- still draws one from the generated file, where a line is
     as wide as a whole Ruby statement. The two spellings are not
     interchangeable and an unknown -f flag is an error rather than a warning,
     so which one to pass is a question, and cc_is_clang() is where it is put
     (#4097 passed gcc's to clang and left the build broken for every clang,
     macOS CI included). */
  if (!o->print_build && (o->debug || o->line_map)) {
    s_add(cmd, "-fno-show-column ");
    s_add(cmd, cc_clang ? "-fno-caret-diagnostics " : "-fno-diagnostics-show-caret ");
  }
  if (fiber_frame_guard) s_add(cmd, "-Wframe-larger-than=65536 ");
  runtime_includes(cmd, bi, lib_dir, uses_cext);
  /* wasm32-wasi: what common.mk gives the runtime archive there (see its
     WASI_CFLAGS): lib/wasi's stand-ins for the POSIX headers wasi-libc
     leaves out, wasi-libc's emulations of signals, mmap and process clocks,
     and setjmp/longjmp through the standard exception-handling instructions
     (the C compiler's default is the legacy encoding, which the engines
     refuse). */
  if (o->target_wasi && !o->target_em) {
    snprintf(tmp, sizeof tmp, "-I\"%s%cwasi\" ", lib_dir, PATH_SEP); s_add(cmd, tmp);
    { char wi[4096]; snprintf(wi, sizeof wi, "%s%cwasi", lib_dir, PATH_SEP); bi_put(bi, "include", wi); }
    static const char *const wdefs[] = { "-D_WASI_EMULATED_SIGNAL", "-D_WASI_EMULATED_PROCESS_CLOCKS", "-D_WASI_EMULATED_GETPID", "-D_WASI_EMULATED_MMAN" };
    for (size_t wi = 0; wi < sizeof wdefs / sizeof wdefs[0]; wi++) { s_add(cmd, wdefs[wi]); s_add(cmd, " "); bi_put(bi, "define", wdefs[wi]); }
    static const char *const wcfl[] = { "-mllvm", "-wasm-enable-sjlj", "-mllvm", "-wasm-use-legacy-eh=false" };
    /* --exceptions=abort: no sjlj lowering (it is what needs the host's
       exception handling) and the runtime's abort form of setjmp/longjmp */
    if (!o->exc_abort)
      for (size_t wi = 0; wi < sizeof wcfl / sizeof wcfl[0]; wi++) { s_add(cmd, wcfl[wi]); s_add(cmd, " "); bi_put(bi, "cflag", wcfl[wi]); }
    if (o->exc_abort) { s_add(cmd, "-DSP_EXC_ABORT "); bi_put(bi, "define", "-DSP_EXC_ABORT"); }
    if (o->exc_abort && o->want_g && !gc_none) { s_add(cmd, "-DSP_EXC_ABORT_REPORT "); bi_put(bi, "define", "-DSP_EXC_ABORT_REPORT"); }
  }
  if (cc_newlib) {
    char ni[4096];
    snprintf(ni, sizeof ni, "%s%cnewlib", lib_dir, PATH_SEP);
    snprintf(tmp, sizeof tmp, "-I\"%s\" ", ni); s_add(cmd, tmp);
    bi_put(bi, "include", ni);
    if (!(cc_newlib & CC_NEWLIB_DIRENT)) { s_add(cmd, "-DSP_NO_DIRENT "); bi_put(bi, "define", "-DSP_NO_DIRENT"); }
    snprintf(tmp, sizeof tmp, "-include \"%s%csp_newlib_config.h\" ", ni, PATH_SEP); s_add(cmd, tmp);
    snprintf(tmp, sizeof tmp, "-include %s%csp_newlib_config.h", ni, PATH_SEP); bi_put(bi, "cflag", tmp);
  }
  /* wasm32-emscripten: Emscripten has the POSIX headers lib/wasi stands in
     for; setjmp/longjmp are its JS-based ones, as the runtime archive's
     (mk/emscripten.mk), so the module needs no engine flag to run */
  if (o->target_em) {
    if (!o->exc_abort) { s_add(cmd, "-sSUPPORT_LONGJMP=emscripten "); bi_put(bi, "cflag", "-sSUPPORT_LONGJMP=emscripten"); }
    if (o->exc_abort) { s_add(cmd, "-DSP_EXC_ABORT "); bi_put(bi, "define", "-DSP_EXC_ABORT"); }
    if (o->exc_abort && o->want_g && !gc_none) { s_add(cmd, "-DSP_EXC_ABORT_REPORT "); bi_put(bi, "define", "-DSP_EXC_ABORT_REPORT"); }
  }
  /* --exceptions=abort on the host: the program takes the runtime's abort
     form, and a --debug or -g build its full-report form (runtime_archive) */
  if (o->exc_abort && !o->target_wasi) {
    s_add(cmd, "-DSP_EXC_ABORT "); bi_put(bi, "define", "-DSP_EXC_ABORT");
    if (o->want_g) { s_add(cmd, "-DSP_EXC_ABORT_REPORT "); bi_put(bi, "define", "-DSP_EXC_ABORT_REPORT"); }
  }
#if defined(_WIN32)
  if (!o->target_wasi && !cc_newlib) add_platform_flags(cmd, bi, SPINEL_PLATFORM_CFLAGS, lib_dir);
#endif
  /* Compile the generated TU with the same threading define as the mt runtime
     archive it links, so the per-worker SP_TLS globals (sp_gc_roots, ...) it
     references through the runtime headers get the matching thread-local
     storage class. initial-exec keeps those reads a single segment load. */
  if (uses_threads) {
    s_add(cmd, "-DSP_THREADS -ftls-model=initial-exec ");
    bi_put(bi, "define", "-DSP_THREADS");
    /* Not an optimisation the caller may drop: the generated TU and the mt
       archive have to agree on the storage class of the per-worker globals. */
    bi_put(bi, "cflag", "-ftls-model=initial-exec");
  }
  if (ffi_cflags->p) s_add(cmd, ffi_cflags->p);
  bi_put_toks(bi, "cflag", ffi_cflags->p);
  /* Every flag that changes how the generated C compiles goes before the
     source: a split build (cc_split_build) compiles its parts with the flags
     in front of the source only, and one placed after it reached the link
     alone. The overflow mode there left each part with the runtime header's
     raise-mode Integer arithmetic, so an --int-overflow=promote program of a
     few MB raised RangeError where it should have made a Bignum. */
  s_add(cmd, ov_define); s_add(cmd, " ");
  if (o->want_g) s_add(cmd, "-g ");
  if (o->profile) s_add(cmd, "-fno-omit-frame-pointer ");
  /* --file-prefix-map reaches the C compiler too: the debug info's directories and the headers' __FILE__; and the
     directory of the generated C, a temporary one (g_c_tmp_dir), is "." there, so two builds of a program are the
     same bytes */
  const char *fpm_old, *fpm_new;
  for (int i = 0; codegen_file_prefix_map_at(i, &fpm_old, &fpm_new); i++) {
    Str fa = {0};
    s_add(&fa, "-ffile-prefix-map="); s_add(&fa, fpm_old); s_add(&fa, "="); s_add(&fa, fpm_new);
    s_add_arg(cmd, fa.p);
    bi_put(bi, "cflag", fa.p);
    free(fa.p);
    if (i == 0 && g_c_tmp_dir[0]) {
      Str ca = {0};
      s_add(&ca, "-ffile-prefix-map="); s_add(&ca, g_c_tmp_dir); s_add(&ca, "=.");
      s_add_arg(cmd, ca.p);
      free(ca.p);
    }
  }
  *cc_src_at = cmd->p ? strlen(cmd->p) : 0;   /* the flags before the source */
  s_add_arg(cmd, c_path);
  *cc_src_end = cmd->p ? strlen(cmd->p) : 0;
  bi_put(bi, "source", c_path);
  /* the markers around spinel's own code: native ELF and Mach-O hosts. A
     32-bit spinel's -m32 (cc_width_flag) is its own width, which its
     runtime archive and the markers beside it were built for. */
  int text_marks = !o->target_wasi && !o->target_em && !cc_newlib;
#if defined(_WIN32)
  text_marks = 0;
#endif
  link_text_mark(cmd, lib_dir, "sp_fiber_ext_begin", text_marks);
  /* --link objects sit between the generated TU and the runtime archive:
     they reference sp_ runtime symbols, and ld resolves left to right. --link
     archives follow the package objects below, which may call into them (a
     static libcrypto.a for the openssl package's object). --link -l flags go
     after -lm below, where DSOs belong. */
  add_link_extra(o, uses_threads, 0, cmd, bi);
  /* native_obj carried-C objects: resolve each root-relative path against the
     base dir (lib_dir minus its trailing "/lib", where packages/ also lives)
     and add as a link input, before the runtime archive. Try the dev-tree
     "<base>/../" fallback like the require resolver. Same left-to-right rule:
     they reference sp_ runtime symbols resolved from the archive that follows. */
  if (native_objs->p && native_objs->p[0]) {
    int blen = (int)strlen(lib_dir);
    if (blen >= 4 && strcmp(lib_dir + blen - 4, "/lib") == 0) blen -= 4;
    char *toks = sp_xstrdup(native_objs->p);
    for (char *t = strtok(toks, " "); t; t = strtok(NULL, " ")) {
      /* Dedup against --link inputs: spin links a package's carried C from its
         own cache while the package also declares it via native_obj -- both on
         the link line is a multiple-definition error. The same basename in an
         explicit --link object means it is already covered. */
      const char *tb = strrchr(t, '/'); tb = tb ? tb + 1 : t;
      int dup = 0;
      for (int li = 0; li < o->n_link_extra && !dup; li++) {
        const char *lb = strrchr(o->link_extra[li], '/');
        lb = lb ? lb + 1 : o->link_extra[li];
        /* compare with the `_mt` variant marker removed on both sides: the
           same package object can arrive as sp_x.o here and sp_x_mt.o there,
           and both on the link line is a multiple definition */
        char ab[256], bb[256];
        s_strip_mt(lb, ab, sizeof ab);
        s_strip_mt(tb, bb, sizeof bb);
        if (strcmp(ab, bb) == 0) dup = 1;
      }
      if (dup) continue;
      char op[4096];
      /* A threaded program's TU and runtime archive are built with
         -DSP_THREADS, which makes the runtime's per-worker globals
         thread-local; a package object compiled without it references them as
         non-TLS and the link fails. Prefer the `_mt` variant, falling back to
         the plain one for a package (or an installed tree) that has none. */
      char tmt[4096]; tmt[0] = 0;
      if (uses_threads || o->target_wasi) {
        /* a wasm32-wasi program links the package's wasm object, `<stem>_wasi.o`
           (the Makefile's wasm-rt target builds the bundled ones), a
           wasm32-emscripten one `<stem>_em.o` (emscripten-rt's) */
        size_t tl = strlen(t);
        const char *wsfx = o->target_em ? (o->exc_abort ? "_em_noexc" : "_em") : (o->exc_abort ? "_wasi_noexc" : "_wasi");
        if (tl > 2 && strcmp(t + tl - 2, ".o") == 0)
          snprintf(tmt, sizeof tmt, "%.*s%s.o", (int)(tl - 2), t, uses_threads ? "_mt" : wsfx);
      }
      /* (a wasm target takes its own object only: the plain one is the host's) */
      const char *cands[2] = { tmt[0] ? tmt : t, tmt[0] && !(o->target_wasi && !uses_threads) ? t : NULL };
      int placed = 0;
      for (int ci = 0; ci < 2 && !placed; ci++) {
        if (!cands[ci]) break;
        snprintf(op, sizeof op, "%.*s/%s", blen, lib_dir, cands[ci]);
        if (access(op, F_OK) != 0)
          snprintf(op, sizeof op, "%.*s/../%s", blen, lib_dir, cands[ci]);
        if (access(op, F_OK) == 0) placed = 1;
      }
      if (!placed && o->target_wasi && !uses_threads && tmt[0] && !g_wasm_missing_obj[0])
        snprintf(g_wasm_missing_obj, sizeof g_wasm_missing_obj, "%s", tmt);
      s_add_arg(cmd, op);
      bi_put(bi, "link", op);
    }
    free(toks);
  }
  add_link_extra(o, uses_threads, 1, cmd, bi);
  link_text_mark(cmd, lib_dir, "sp_fiber_ext_end", text_marks);
  /* --no-bigint: the bigint entry points, each raising, ahead of the archive,
     so its sp_bigint.o (the arbitrary-precision code the runtime's Bignum
     branches name) stays out of the link (lib/nobigint/sp_bigint_none.c) */
  if (g_no_bigint && !o->target_wasi) {
    char nb[4096];
    snprintf(nb, sizeof nb, "%s%csp_bigint_none.o", lib_dir, PATH_SEP);
    if (access(nb, F_OK) == 0) { snprintf(tmp, sizeof tmp, "\"%s\" ", nb); s_add(cmd, tmp); }
  }
  snprintf(tmp, sizeof tmp, "\"%s%c%s\" ", lib_dir, PATH_SEP, rt_lib); s_add(cmd, tmp);
  { char rtp[4096]; snprintf(rtp, sizeof rtp, "%s%c%s", lib_dir, PATH_SEP, rt_lib); bi_put(bi, "runtime", rtp); }
  link_text_mark(cmd, lib_dir, "sp_fiber_text_end", text_marks);
  /* -lm AFTER the archive: ld processes inputs left to right and (with the
     GNU default --as-needed) drops a DSO no preceding input references.
     sp_format.o pulls in sqrt/sin/cos, so libm must follow libspinel_rt.a. */
  s_add(cmd, "-lm ");
  bi_put(bi, "lib", "-lm");
  if (o->target_em) {
    /* wasm32-emscripten: the main stack is 8 MB as on wasm32-wasi (the body
       runs on it, sp_main_stack_run), the memory grows as the program
       allocates (the runtime's 64 MB slab comes first, sp_slab_reserve), and
       stdout is flushed when main returns */
    static const char *const elibs[] = { "-sSUPPORT_LONGJMP=emscripten", "-sSTACK_SIZE=8MB", "-sALLOW_MEMORY_GROWTH", "-sEXIT_RUNTIME=1" };
    /* --exceptions=abort leaves out the first */
    for (size_t ei = o->exc_abort ? 1 : 0; ei < sizeof elibs / sizeof elibs[0]; ei++) { s_add(cmd, elibs[ei]); s_add(cmd, " "); bi_put(bi, "lib", elibs[ei]); }
  }
  else if (o->target_wasi) {
    /* The main thread's stack is linear memory too; 8 MB is the native
       default. A linker flag, so it follows the source: a split build
       compiles each part with the flags before it, where clang warns that
       a -Wl is unused. */
    s_add(cmd, "-Wl,-z,stack-size=8388608 "); bi_put(bi, "lib", "-Wl,-z,stack-size=8388608");
    /* the emulations the defines above asked for, and sjlj's runtime */
    static const char *const wlibs[] = { "-lsetjmp", "-lwasi-emulated-signal", "-lwasi-emulated-process-clocks", "-lwasi-emulated-getpid", "-lwasi-emulated-mman" };
    /* --exceptions=abort leaves out the first, -lsetjmp */
    for (size_t wi = o->exc_abort ? 1 : 0; wi < sizeof wlibs / sizeof wlibs[0]; wi++) { s_add(cmd, wlibs[wi]); s_add(cmd, " "); bi_put(bi, "lib", wlibs[wi]); }
  }
  else if (!cc_newlib) add_host_libs(cmd, bi, uses_crypt, strstr(o->cc_cmd, "mingw") != NULL);
  for (int li = 0; li < o->n_link_extra; li++)
    if (strncmp(o->link_extra[li], "-l", 2) == 0) {
      s_add(cmd, o->link_extra[li]); s_add(cmd, " ");
      bi_put(bi, "lib", o->link_extra[li]);
    }
  if (uses_threads) { s_add(cmd, "-lpthread "); bi_put(bi, "lib", "-lpthread"); }
#if defined(_WIN32)
  if (!o->target_wasi && !cc_newlib) add_platform_flags(cmd, bi, SPINEL_PLATFORM_LIBS, lib_dir);
#endif
  bi_put(bi, "define", ov_define);
#if !defined(__APPLE__)
  if (o->debug && !o->target_wasi) s_add(cmd, "-rdynamic ");  /* ELF: name user frames in backtraces */
#endif
  /* An ffi_lib name whose archive already arrived as an explicit --link
     input (spin's [[build]] artifacts) is satisfied: also emitting the -l
     flag would make ld search the system paths for a library that only
     exists in the build cache. A --link basename lib<name>.(a|so) counts as
     providing -l<name>, so one package source serves both worlds -- the
     Makefile's -L via ffi_cflags and spin's absolute --link paths. */
  /* The OpenSSL library directory the build probed on a host whose
     OpenSSL is keg-only (Homebrew): the package's -lssl/-lcrypto resolve
     there, and an ELF binary finds it again at run time (#7191). */
  if (ffi_links->p && SPINEL_OPENSSL_LIBDIR[0] &&
      (strstr(ffi_links->p, "-lssl") || strstr(ffi_links->p, "-lcrypto"))) {
    char ld[1100];
    snprintf(ld, sizeof ld, "-L%s", SPINEL_OPENSSL_LIBDIR);
    s_add_arg(cmd, ld); s_add(cmd, " "); bi_put(bi, "lib", ld);
#if !defined(__APPLE__)
    if (!o->target_wasi) {
      snprintf(ld, sizeof ld, "-Wl,-rpath,%s", SPINEL_OPENSSL_LIBDIR);
      s_add_arg(cmd, ld); s_add(cmd, " "); bi_put(bi, "lib", ld);
    }
#endif
  }
  if (ffi_links->p) {
    char *ltoks = sp_xstrdup(ffi_links->p);
    for (char *t = strtok(ltoks, " "); t; t = strtok(NULL, " ")) {
      int covered = 0;
      if (strncmp(t, "-l", 2) == 0) {
        char want_a[512], want_so[512], want_web[512];
        snprintf(want_a, sizeof want_a, "lib%s.a", t + 2);
        snprintf(want_so, sizeof want_so, "lib%s.so", t + 2);
        /* (wasm32-emscripten: a library's web build is often lib<name>.web.a,
           raylib's PLATFORM_WEB archive among them) */
        snprintf(want_web, sizeof want_web, "lib%s.web.a", t + 2);
        for (int li = 0; li < o->n_link_extra && !covered; li++) {
          const char *lb = strrchr(o->link_extra[li], '/');
          lb = lb ? lb + 1 : o->link_extra[li];
          if (strcmp(lb, want_a) == 0 || strcmp(lb, want_so) == 0 || (o->target_em && strcmp(lb, want_web) == 0)) covered = 1;
        }
      }
      if (!covered) { s_add(cmd, t); s_add(cmd, " "); bi_put(bi, "lib", t); }
    }
    free(ltoks);
  }
  /* The section GC flag is the LINKER's, not the host's: a wasm module is
     linked by wasm-ld whatever the host, and lld takes --gc-sections only
     (ld64's -dead_strip is an unknown argument to it, #4519). */
  if (target_apple) s_add(cmd, "-Wl,-dead_strip ");
  else s_add(cmd, "-Wl,--gc-sections ");
  /* Release builds strip local/debug symbols; --debug, -g, --profile, and
     explicit -g / -fsanitize= flags in --cc keep them unstripped for
     debuggers, backtraces, sanitizers, and sampling profilers. Skip wasm and
     bare-metal newlib targets whose linkers/toolsets manage their own
     stripping. On Darwin targets, ld64 deprecates -s and -no_exported_symbols
     would break Fiddle.dlopen(nil) / dynamic_lookup plugins / -exported_symbol;
     -S -x strips debug info and local symbols inside ld before arm64 ad-hoc
     code signing while keeping exported symbols intact. On ELF/PE linkers, -s
     strips .symtab while preserving .dynsym. */
  if (!o->debug && !o->want_g && !o->profile && !o->target_wasi && !cc_newlib &&
      !cc_has_debug_or_san_flag(o->cc_cmd) &&
      !cc_has_debug_or_san_flag(ffi_cflags ? ffi_cflags->p : NULL)) {
    if (target_apple) s_add(cmd, "-Wl,-S -Wl,-x ");
    else s_add(cmd, "-Wl,-s ");
  }
  s_add(cmd, "-o ");
  s_add_arg(cmd, bin_path);
}

/* Link the emitted C file into a native/WASI binary (or emit --print-build
   ingredients / --incremental unit directory), and run it in -E mode. Takes
   ownership of csrc. */
static int paths_refer_same_file(const char *a, const char *b) {
  if (!a || !b) return 0;
#if !defined(_WIN32)
  struct stat sa, sb;
  if (stat(a, &sa) == 0 && stat(b, &sb) == 0)
    return sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
#endif
  char *ra = realpath(a, NULL), *rb = realpath(b, NULL);
  int same = ra && rb && strcmp(ra, rb) == 0;
  free(ra); free(rb);
  return same;
}

static int build_and_link(const CliOpts *o, const char *argv0, const char *ov_define,
                          const char *cc_width_flag, int target_i386, int target_apple, int cc_excludes_newlib,
                          const char *basename, const char *c_path, int c_is_temp, char *csrc) {
  char lib_dir[4096];
  resolve_lib_dir(argv0, lib_dir, sizeof lib_dir);

  Str ffi_links = {0}, ffi_cflags = {0}, native_objs = {0};
  scrape_ffi_markers(csrc, "/* SPINEL_LINK: ", &ffi_links);
  scrape_ffi_markers(csrc, "/* SPINEL_CFLAGS: ", &ffi_cflags);
  /* native_obj (Path B): root-relative carried-C object paths to link, one
     package's C linked only when its require appeared. Resolved against the
     compiler's base dir (beside lib/ and packages/) at the link step below. */
  scrape_ffi_markers(csrc, "/* SPINEL_LINK_OBJ: ", &native_objs);
  /* A program that uses Thread/Mutex/Queue/... links the -DSP_THREADS runtime
     variant (libspinel_rt_mt.a) plus -lpthread; everything else links the
     byte-identical single-threaded archive. See codegen's SPINEL_USES_THREADS
     marker and the two-variant build in the Makefile. */
  int uses_threads = strstr(csrc, "/* SPINEL_USES_THREADS */") != NULL;
  /* A frame past the fiber stack crashes on the guard page rather than
     overflowing detectably, and always_inline bypasses the C compiler's own
     large-frame brake -- ask for the warning back (#3913). */
  int fiber_frame_guard = strstr(csrc, "/* SPINEL_FIBER_FRAME_GUARD */") != NULL;
  int uses_crypt = strstr(csrc, "sp_str_crypt(") != NULL;  /* String#crypt: link -lcrypt */
  int pch_variant = pch_variant_of(csrc);
  int uses_cext, gc_none;
  const char *rt_lib = runtime_archive(csrc, uses_threads, o->target_wasi, o->exc_abort ? (o->want_g ? 2 : 1) : 0, &uses_cext, &gc_none);
  free(csrc);
  if (!rt_lib) goto fail_early;
  /* wasm has no threads without SharedArrayBuffer and no stack switching
     without asyncify: the runtime archive there is the single-threaded one,
     and a program that reaches for Thread is refused here, where the reason
     can be said, rather than at the link. */
  if (o->target_wasi) {
    const char *tname = o->target_em ? "wasm32-emscripten" : "wasm32-wasi";
    if (uses_threads) {
      fprintf(stderr, "spinel: Thread, Mutex, Queue and ConditionVariable are not available on %s\n", tname);
      goto fail_early;
    }
    /* (a --debug or -g build's abort runtime gives the full uncaught report) */
    static char wrt[128];
    snprintf(wrt, sizeof wrt, "%s/%s", tname,
             o->exc_abort ? (gc_none ? "libspinel_rt_noexc_nogc.a" : o->want_g ? "libspinel_rt_noexc_report.a" : "libspinel_rt_noexc.a")
                          : (gc_none ? "libspinel_rt_nogc.a" : "libspinel_rt.a"));
    rt_lib = wrt;
    if (o->run_mode) {
      if (o->target_em) fprintf(stderr, "spinel: -E cannot run a wasm32-emscripten build; build it and run it with node or a browser\n");
      else fprintf(stderr, "spinel: -E cannot run a wasm32-wasi module; build it and run it with wasmtime\n");
      goto fail_early;
    }
  }
  int cc_newlib = (!o->target_wasi && !cc_excludes_newlib && !sp_streq(o->cc_cmd, "cc")) ? probe_newlib(o->cc_cmd) : 0;
  if (cc_newlib && uses_threads) {
    fprintf(stderr, "spinel: Thread, Mutex, Queue and ConditionVariable are not available on newlib\n");
    goto fail_early;
  }
  goto ready_to_link;
fail_early:
  free(ffi_links.p);
  free(ffi_cflags.p);
  free(native_objs.p);
  if (c_is_temp) remove(c_path);
  return 1;
ready_to_link:;

  /* Output binary path: -E uses a temp so the cwd stays clean. */
  char bin_path[4096];
  int bin_is_temp = 0;
  if (o->run_mode) {
    char rdir[4096];
    snprintf(rdir, sizeof rdir, "run_%s", basename);
    make_temp_path(bin_path, sizeof bin_path, rdir, 0, EXE_SUFFIX);
    bin_is_temp = 1;
  }
  else {
    snprintf(bin_path, sizeof bin_path, "%s%s", o->output ? o->output : basename, o->output ? "" : o->target_em ? ".js" : o->target_wasi ? ".wasm" : EXE_SUFFIX);
    if (!o->eval_used && !o->print_build && !(o->c_only && inc_flags.on) &&
        paths_refer_same_file(o->source, bin_path)) {
      fprintf(stderr, "spinel: %s '%s' would overwrite source '%s' (%s)\n",
              o->output ? "output" : "default output", bin_path, o->source,
              o->output ? "choose another -o path" : "use -o to specify an output path");
      goto fail_early;
    }
  }

  Str cmd = {0};
  /* Filled alongside cmd, one ingredient at a time, so the two cannot say
     different things: a category line is written at the same statement that
     puts the flag on the command line. */
  Str bi = {0};
  size_t cc_src_at = 0, cc_src_end = 0;
  build_cc_command(o, lib_dir, rt_lib, ov_define, cc_width_flag, target_i386, target_apple, cc_newlib,
                   c_path, bin_path, uses_threads, uses_cext, gc_none, uses_crypt,
                   fiber_frame_guard, &ffi_cflags, &ffi_links, &native_objs,
                   &cmd, &bi, &cc_src_at, &cc_src_end);
  free(ffi_links.p);
  free(ffi_cflags.p);
  free(native_objs.p);
  /* a wasm target's runtime archive and package objects are built on demand
     (`make wasm-rt`, `make emscripten-rt`): one that is not there is named
     here, rather than left to a link error that does not say how to get it.
     `--incremental -c` writes the unit directory without linking, so it
     needs neither. The host's --exceptions=abort runtimes are on demand too
     (`make noexc-runtimes`; `make install` ships them) */
  if ((o->target_wasi || o->exc_abort) && !o->print_build && !(o->c_only && inc_flags.on)) {
    char rtp[4096];
    snprintf(rtp, sizeof rtp, "%s%c%s", lib_dir, PATH_SEP, rt_lib);
    const char *missing = !file_exists(rtp) ? rtp : (o->target_wasi && g_wasm_missing_obj[0]) ? g_wasm_missing_obj : NULL;
    if (missing) {
      fprintf(stderr, "spinel: %s is not built: run `make %s` in the spinel tree\n",
              missing, !o->target_wasi ? "noexc-runtimes" : o->target_em ? "emscripten-rt" : "wasm-rt");
      free(cmd.p); free(bi.p);
      if (c_is_temp) remove(c_path);
      return 1;
    }
  }

  /* `--print-build`: say what the program REQUIRES instead of building it. A
     build recipe generated elsewhere -- `spin pack`'s Makefile -- is derived
     from these lines rather than from a second copy of the same knowledge. A
     copy drifts, and a drifted copy breaks only on the machine the pack was
     sent to, which is the least diagnosable place for it. What is deliberately
     NOT here is the compiler and how this build was run: a recipient
     cross-compiling for another target picks their own cc and their own
     optimisation, and the ingredients below are what has to survive that. */
  if (o->print_build) {
    fputs(bi.p ? bi.p : "", stdout); free(cmd.p); free(bi.p);
    if (c_is_temp) remove(c_path);   /* the report was the point; the C was not asked for */
    return 0;
  }
  free(bi.p);
  if (o->write_pch) {
    int rc = pch_write(cmd.p, cc_src_at, lib_dir);
    free(cmd.p);
    if (c_is_temp) remove(c_path);
    return rc;
  }
  int cc_rc = -1;
  /* -c --incremental: the unit set is the output; nothing is compiled */
  if (o->c_only && inc_flags.on) {
    cc_rc = incremental_write_dir(cmd.p, cc_src_at, cc_src_end, c_path, o->output, basename, o->want_g, o->cc_cmd);
    free(cmd.p);
    return cc_rc;
  }
  /* The frontend's state is freed by now; give the pages malloc keeps for it
     back to the system before cc runs beside this process. */
  cc_release_freed_memory();
  double tm_ccall = sp_timing_now();
  char *pch_cmd = o->target_wasi || cc_newlib ? NULL : pch_command(cmd.p, cc_src_at, lib_dir, pch_variant, o->cc_cmd);
  cc_rc = cc_native_build(cmd.p, pch_cmd, cc_src_at, cc_src_end, c_path, o->cc_jobs, o->target_wasi, o->want_g, o->cc_cmd);
  sp_timing_end(tm_ccall, "cc_total", "");
  free(pch_cmd);
  free(cmd.p);
  if (cc_rc != 0) {
    /* Keep the generated C and say where: cc's diagnostic points into that
       file, and the one build where it is the only thing that can explain the
       failure was the one build that threw it away (#4096). */
    fprintf(stderr, "spinel: C compilation failed\n");
    if (c_is_temp)
      fprintf(stderr, "spinel: the generated C is kept at %s\n", c_path);
    if (bin_is_temp) remove(bin_path);
    return 1;
  }
  if (c_is_temp) remove(c_path);

  if (!o->run_mode) {
    fprintf(stderr, "%s -> %s\n", o->source, bin_path);
    return 0;
  }

  /* ---------- run: hand off to the freshly compiled binary ---------- */
  Str run = {0};
  s_add_arg(&run, bin_path);
  for (int k = 0; k < o->n_run_args; k++) s_add_arg(&run, o->run_args[k]);
  int run_rc = system(run.p);
  free(run.p);
  remove(bin_path);
  if (WIFEXITED(run_rc)) return WEXITSTATUS(run_rc);
  return run_rc ? 1 : 0;
}

static char g_eval_cleanup_path[4096];
static void cleanup_eval_temp(void) {
  if (g_eval_cleanup_path[0] &&
      (remove(g_eval_cleanup_path) == 0 || errno == ENOENT)) {
    g_eval_cleanup_path[0] = '\0';
  }
}

int main(int argc, char **argv) {
#ifdef SP_WORK_COUNT
  atexit(work_report);
#endif
#if defined(_WIN32)
  SPINEL_PLATFORM_INIT();
#endif
  if (argc >= 2 && (sp_streq(argv[1], "diff") || sp_streq(argv[1], "bisect")))
    return exec_companion_tool(argv);
  if (argc >= 2 && (sp_streq(argv[1], "run") || sp_streq(argv[1], "irb")))
    return exec_interpreter(argv);

  g_ruby_description = "spinel " SP_RUBY_VERSION " (" SPINEL_RELEASE " revision " SPINEL_BUILD_REV ")";

  CliOpts o = {0};
  int exit_code = 0;
  if (parse_cli_opts(argc, argv, &o, &exit_code)) {
    free(o.eval_src.p);
    free(o.link_extra);
    return exit_code;
  }

  /* -e: materialize the inline source as a temp .rb. */
  char eval_path[4096] = {0};
  char *eval_text = NULL;
  if (o.eval_used) {
    make_temp_path(eval_path, sizeof eval_path, "eval", 0, ".rb");
    if (!write_text_file(eval_path, o.eval_src.p ? o.eval_src.p : "")) return 1;
    eval_text = o.eval_src.p;
    snprintf(g_eval_cleanup_path, sizeof g_eval_cleanup_path, "%s", eval_path);
    atexit(cleanup_eval_temp);
    o.source = eval_path;
    g_opt_eval_path = eval_path;
  }
  else free(o.eval_src.p);

  if (!o.source) { usage(); return 1; }
#if defined(_WIN32)
  o.source = SPINEL_PLATFORM_PATH(o.source);
  if (o.output) o.output = SPINEL_PLATFORM_PATH(o.output);
#endif
  /* -O0 / -O1 (and --debug) build the TU unoptimised: the generated program
     asks for larger fiber stacks (#4496). -Os / -Og and anything else keep
     the -O2 assumption. */
  g_opt_level = (o.opt_level[0] == '0' || o.opt_level[0] == '1') ? o.opt_level[0] - '0' : 2;
  if (!file_exists(o.source)) { fprintf(stderr, "spinel: %s: No such file\n", o.source); return 1; }

  /* Mode-conflict checks mirror the old driver. */
  if (o.run_mode && (o.output || o.c_only || o.stdout_mode)) {
    fprintf(stderr, "spinel: -E (run) cannot be combined with -o/-c/-S\n");
    return 2;
  }
  /* each emit mode writes its own file to the one -o path */
  if (o.emit_rbs + o.emit_types + o.emit_symbol_map > 1) {
    fprintf(stderr, "spinel: --emit-rbs, --emit-types and --emit-symbol-map cannot be combined\n");
    return 2;
  }
  if (incremental_begin(o.stdout_mode, o.print_build, o.emit_rbs, o.emit_types, o.emit_symbol_map)) return 1;

  const char *ov_define = NULL;
  if (sp_streq(o.int_overflow, "raise"))        ov_define = "-DSP_INT_OVERFLOW_MODE_RAISE";
  else if (sp_streq(o.int_overflow, "wrap"))    ov_define = "-DSP_INT_OVERFLOW_MODE_WRAP";
  else if (sp_streq(o.int_overflow, "promote")) ov_define = "-DSP_INT_OVERFLOW_MODE_PROMOTE";
  else { fprintf(stderr, "spinel: --int-overflow expects raise|wrap|promote, got '%s'\n", o.int_overflow); return 2; }
  /* Let the analyzer widen accumulating int locals to bigint more freely in
     promote mode (block-iteration loops, not just `while`). See analyze.h. */
  g_promote_mode = sp_streq(o.int_overflow, "promote");
  g_wrap_mode = sp_streq(o.int_overflow, "wrap");
  if (o.no_bigint && g_promote_mode) {
    fprintf(stderr, "spinel: --no-bigint contradicts --int-overflow=promote (which overflows into Bignum)\n");
    return 2;
  }
  g_no_bigint = o.no_bigint;
  g_traits_promote = g_promote_mode;
  g_exc_abort = o.exc_abort;
  g_target_wasi = o.target_wasi;

  /* Base name for default output paths. */
  char basename[1024];
  if (o.eval_used) {
    strcpy(basename, "a");
  }
  else {
    const char *b = o.source;
    const char *sl = strrchr(o.source, '/');
    if (sl) b = sl + 1;
    strncpy(basename, b, sizeof basename - 1);
    basename[sizeof basename - 1] = '\0';
    size_t bl = strlen(basename);
    if (bl > 3 && strcmp(basename + bl - 3, ".rb") == 0) basename[bl - 3] = '\0';
  }

  if (extract_rbs_seeds(argv[0], o.rbs_dirs, o.n_rbs_dirs, o.emit_rbs)) return 1;

  char emit_out[4096];
  if (configure_emit_opts(&o, basename, emit_out, sizeof emit_out)) return 1;
  if ((o.emit_rbs || o.emit_types || o.emit_symbol_map) && paths_refer_same_file(o.source, emit_out)) {
    fprintf(stderr, "spinel: output '%s' would overwrite source '%s' (choose another -o path)\n", emit_out, o.source);
    return 1;
  }

  /* ---------- pipeline: parse -> AST -> codegen ---------- */
  /* The target's integer width is the pointer width of the C compiler that
     builds the program: this binary's own unless --cc named another (a
     32-bit build on a 64-bit host, `--cc='cc -m32'`), which is asked. */
  int target_i386 = 0;
  /* wasm32-wasi: the C compiler is the wasi-sdk's clang unless --cc named
     one, found through $WASI_SDK (or WASI_SDK_PATH, the sdk's own name for
     it), else /opt/wasi-sdk, where its installer puts it. */
  char wasi_cc[4096];
  /* wasm32-emscripten: emcc, as $EMCC names it, else the one on PATH */
  if (o.target_em && sp_streq(o.cc_cmd, "cc")) {
    const char *em = getenv("EMCC");
    o.cc_cmd = em && *em ? em : "emcc";
  }
  else if (o.target_wasi && sp_streq(o.cc_cmd, "cc")) {
    const char *sdk = getenv("WASI_SDK");
    if (!sdk || !*sdk) sdk = getenv("WASI_SDK_PATH");
    if (!sdk || !*sdk) sdk = "/opt/wasi-sdk";
    snprintf(wasi_cc, sizeof wasi_cc, "%s/bin/clang", sdk);
    if (file_exists(wasi_cc)) o.cc_cmd = wasi_cc;
    else if (!(o.c_only && !o.print_build) && !o.stdout_mode && !o.dump_ast && !o.emit_rbs && !o.emit_types && !o.emit_symbol_map) {
      fprintf(stderr, "spinel: --target=wasm32-wasi needs the wasi-sdk: %s is not there (set WASI_SDK to where it is)\n", wasi_cc);
      return 1;
    }
  }
  int target_apple = 0, cc_excludes_newlib = 0;
  const char *cc_width_flag = probe_target_platform(o.cc_cmd, o.target_wasi, &sp_target_int_bits,
                                                   &target_i386, &target_apple, &cc_excludes_newlib);
  double tm_front = sp_timing_now();
  NodeTable *nt = sp_parse_file(o.source, argv[0]);
  cleanup_eval_temp();
  if (nt && lazy_retry_begin(nt, &o)) {
    nt_free(nt);
    if (o.eval_used && !write_text_file(eval_path, eval_text ? eval_text : "")) return 1;
    nt = sp_parse_file(o.source, argv[0]);
    if (o.eval_used) remove(eval_path);
    lazy_retry_parsed();
  }
  free(eval_text);
  if (!nt) {
    /* an inline RBS error has been reported at the annotation */
    if (!sp_inline_rbs_failed && !sp_parse_reported) fprintf(stderr, "spinel: parse failed for '%s'\n", o.source);
    return 1;
  }

  if (o.dump_ast) { int rc = run_table_mode(nt, o.dump_ast); nt_free(nt); return rc; }
  sp_timing_end(tm_front, "frontend", "");

  /* the CRuby shim's feature name (Init_<feature>, the require name) derives
     from the output basename; codegen needs it while generating the shim */
  char ext_feat[256];
  if (g_ext_target && o.output) {
    const char *bs = strrchr(o.output, '/');
    bs = bs ? bs + 1 : o.output;
    size_t fl = 0;
    for (const char *p = bs; *p && fl < sizeof ext_feat - 1; p++) {
      if (*p == '.') break;
      ext_feat[fl++] = *p;
    }
    ext_feat[fl] = 0;
    if (fl) g_ext_feature = ext_feat;
  }
  double tm_cg = sp_timing_now();
  char *csrc = codegen_program(nt);
  lazy_retry_compiled(csrc != NULL);
  sp_timing_end(tm_cg, "codegen_program", "");
  /* (an emit mode compiles no read: nothing to tell) */
  if (csrc && !o.emit_rbs && !o.emit_types && !o.emit_symbol_map) codegen_embed_report_unused();
  nt_free(nt);
  decide_write_log();
  if (!csrc) { fprintf(stderr, "spinel: codegen failed\n"); return 1; }

  /* Emit modes already wrote their file; codegen returned empty C, unless
     --emit-types was asked for the C on stdout as well. */
  if (o.emit_rbs || o.emit_types || o.emit_symbol_map) {
    fprintf(stderr, "Wrote %s\n", emit_out);
    if (o.emit_types && o.stdout_mode) fputs(csrc, stdout);
    free(csrc);
    return 0;
  }

  if (o.stdout_mode) { fputs(csrc, stdout); free(csrc); return 0; }

  if ((g_ext_init_name || g_ext_entries || g_ext_classes) && !o.c_only) {
    fprintf(stderr, "spinel: --ext-init/--ext-entry emit a LIBRARY: pass -c "
                    "(the host's build compiles and links the result)\n");
    free(csrc);
    return 1;
  }
  if ((g_ext_entries || g_ext_classes) && !g_ext_init_name) {
    fprintf(stderr, "spinel: --ext-entry and --ext-class need --ext-init (the host must "
                    "initialize the runtime before calling an entry)\n");
    free(csrc);
    return 1;
  }
  if (g_ext_target && !sp_streq(g_ext_target, "cruby")) {
    fprintf(stderr, "spinel: --ext %s: only `cruby` is generated in v1 "
                    "(the Layer-1 library serves any other host by hand)\n",
            g_ext_target);
    free(csrc);
    return 1;
  }

  /* --exceptions=abort: what leaves through a frame by longjmp is refused,
     as the analysis refused rescue, retry and catch: a break out of a block
     that is not spliced in, a return out of a proc, a Fiber's switch. The
     runtime's text names each (sp_brk_throw, sp_proc_return, sp_Fiber_).
     Before the C is written: `-c` refuses as the build does. */
  if (o.exc_abort) {
    static const struct { const char *tok, *what; } nl[] = {
      { "sp_brk_throw(", "a break out of a block that is not spliced into its method" },
      { "sp_proc_return(", "a return out of a proc" },
      { "sp_Fiber_", "Fiber" },
    };
    for (size_t k = 0; k < sizeof nl / sizeof nl[0]; k++)
      if (strstr(csrc, nl[k].tok)) {
        fprintf(stderr, "spinel: %s needs exception handling, which --exceptions=abort leaves out\n", nl[k].what);
        free(csrc);
        return 1;
      }
  }
  /* Decide where the generated C goes. */
  char c_path[4096];
  int c_is_temp = 0;
  if (o.c_only && !inc_flags.on) {
    snprintf(c_path, sizeof c_path, "%s", o.output ? o.output : basename);
    if (!o.output) strncat(c_path, ".c", sizeof c_path - strlen(c_path) - 1);
  }
  else {
    make_temp_path(c_path, sizeof c_path, "out", 0, ".c");
    c_is_temp = 1;
    /* (with --file-prefix-map, a directory of its own and the program's name, which the map then makes ".": the
       temporary name is no part of what the C compiler records, as a debug build's line table) */
    const char *fpm_o, *fpm_n;
    if (codegen_file_prefix_map_at(0, &fpm_o, &fpm_n)) {
      snprintf(g_c_tmp_dir, sizeof g_c_tmp_dir, "%s%cspinel_c_XXXXXX", sp_driver_temp_dir(), PATH_SEP);
      if (mkdtemp(g_c_tmp_dir)) {
        snprintf(c_path, sizeof c_path, "%s%c%s.c", g_c_tmp_dir, PATH_SEP, basename);
        atexit(c_tmp_dir_remove);
      }
      else g_c_tmp_dir[0] = 0;
    }
  }
  if (o.c_only && !inc_flags.on && refuse_overwrite(c_path)) { free(csrc); return 1; }
  double tm_wr = sp_timing_now();
  if (!write_text_file(c_path, csrc)) { free(csrc); return 1; }
  sp_timing_end(tm_wr, "write_c", "");

  if (o.c_only && !inc_flags.on) {
    /* With --print-build as well, the C is written and the ingredient report
       follows from this same run: `spin pack` used to invoke the compiler
       twice, once for the C and once for the report, and the second run
       repeated the whole front end (parse, analyze, codegen: minutes on a
       large tree, half of a CI job) to print a few lines that were already
       known at the end of the first (#4456). The cc step below is skipped
       either way, so the fall-through is the report and nothing more. */
    fprintf(stderr, "Wrote %s\n", c_path);
    if (write_ext_artifacts(c_path)) { free(csrc); return 1; }
    if (!o.print_build) { free(csrc); return 0; }
  }

  if (!o.eval_used && !o.run_mode && !o.c_only && !o.print_build && skip_native_build(o.source, c_path)) {
    remove(c_path);
    free(csrc);
    return 0;
  }

  return build_and_link(&o, argv[0], ov_define, cc_width_flag, target_i386, target_apple, cc_excludes_newlib,
                        basename, c_path, c_is_temp, csrc);
}
