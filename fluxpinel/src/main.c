/* main.c -- the Fluxpinel command and the root of the one TU.

   Usage: fluxpinel [options] [--] [FILE.rb | -] [ARG...]
          fluxpinel [options] --irb [ARG...]    IRB, with ARG... as its options
          fluxpinel --console    a console on stdin (console.c)
          fluxpinel COMMAND [ARG...]    a subcommand (xpin.c)

   The name of the command picks the behavior (xpin.c): ruby is the
   interpreter with no subcommand, irb is --irb, and xpin is fluxpinel.

   The options are a part of those of ruby: -c, -e, -I, -r, -v, -w, -W,
   -h and --version (fx_options). With no file and no -e, the program
   comes from stdin. The directories of RUBYLIB follow those of -I in
   $LOAD_PATH, as in ruby.

   IRB and Reline are pure Ruby: FX_GEM_DIRS (build/gem_dirs.h, from
   tools/gem_dirs.rb) names the lib directories of the copies that the
   build fetched (IRB_LIBS), and every program has them at the end of
   $LOAD_PATH, so that `require "reline"` works as under CRuby. -I and
   RUBYLIB come first, so they can name other copies. --irb runs
   `require "irb"; IRB.start` on that load path.

   --irb-port PORT starts the listener of lib/fluxpinel/remote_irb.rb
   before the program: a telnet connection to 127.0.0.1:PORT opens IRB in
   the running program.

   A host build with FX_KERNEL_MAIN (an entry such as "Logq.main") takes
   no FILE.rb: it calls the entry with ARGV, which holds every argument.
   With --irb as the first argument, it opens IRB instead, with the program
   loaded by its init but not run. With --irb-port PORT at any place
   before a "--", it listens and then runs the entry with the other
   arguments.

   With FX_KERNEL_PROGRAM too, the kernel is the whole program: its top
   level runs with ARGV, and the binary calls no entry after it.

   A binary of `xpin compile` has its program inside (FX_PROGRAM, the
   path of the main file in the table of FX_EMBED). It takes no option and
   no FILE.rb: each argument goes to ARGV, as in a binary that spinel
   compiles. FX_PROGRAM_NAME is the path of the main file as the user gave
   it to the compile: $0 and the __FILE__ of that file.

   A binary of `xpin compile --with-irb` has the libraries of IRB in the
   table too. FX_IRB_LIBS names their lib directories in the table, for
   $LOAD_PATH. With --irb as the first argument, the binary requires its
   main file and then opens IRB, as `irb -r ./FILE.rb` does: $0 is "irb",
   and the arguments after --irb are the options of IRB. Any other
   argument goes to ARGV as it is.

   A binary of `xpin compile --select` has its program as the kernel
   (FX_KERNEL_PROGRAM with FX_PROGRAM_NAME, and no FX_PROGRAM). It takes
   no option and no FILE.rb, as the other binaries of `xpin compile`, and
   FX_PROGRAM_NAME is the $0 of the code that the interpreter runs.

   spinel_rt.h declares hooks as static, so all Fluxpinel code that uses the
   runtime is one TU. This file includes the others in order. */

#include "fx_tu.c"
#include "bop_gen_out.c"
#include "fluxpinel.h"
#include "object.c"
#include "walk.c"
#include "builtin.c"
#include "responds.c"
#include "iter.c"
#include "hash.c"
#include "array.c"
#include "string.c"
#include "exc.c"
#include "re.c"
#include "global.c"
#include "struct.c"
#include "marshal.c"
#include "fiber.c"
#include "load.c"
#include "prelude.c"
#include "ffi.c"
#include "process.c"
#include "file.c"
#include "socket.c"
#include "time.c"
#include "random.c"
#include "ostruct.c"
#include "complex.c"
#include "encoding.c"
#include "host.c"
#include "binding.c"
#include "trace.c"
#include "location.c"
#include "console.c"
#include "xpin.c"
#include "gem_dirs.h"

static int fx_irb;   /* --irb */

/* The program of --irb. IRB reads its options from ARGV. IRB.start takes
   the path of the irb executable of the gem whose lib directory answered
   the require, as the executable passes its own: IRB shows its banner
   only when the path ends with exe/irb. lib/fluxpinel/irb_load.rb
   requires irb, and names the gems when the require fails.
   lib/fluxpinel/irb_ri_guard.rb
   keeps the completion dialog alive with no ri driver,
   lib/fluxpinel/irb_did_you_mean.rb loads the did_you_mean gem, and
   lib/fluxpinel/irb_script_lines.rb gives show_source the source of a
   method of the session. */
static const char fx_irb_src[] =
    "require \"fluxpinel/irb_load\"\n"
    "require \"fluxpinel/irb_ri_guard\"\n"
    "require \"fluxpinel/irb_did_you_mean\"\n"
    "require \"fluxpinel/irb_script_lines\"\n"
    "IRB.start(File.expand_path(\"../exe/irb\", $LOAD_PATH.find { |d| File.exist?(File.join(d, \"irb.rb\")) }))\n";

/* Puts the directories of a list such as RUBYLIB ("a:b") in $LOAD_PATH at
   index at, or at its end when at is -1, as they are: ruby does not expand
   the directories of RUBYLIB. An empty entry is skipped. */
static void fx_load_path_add(const char *list, int at) {
  if (!list) return;
  for (const char *p = list; *p;) {
    const char *end = strchr(p, FX_PATH_SEP);
    size_t n = end ? (size_t)(end - p) : strlen(p);
    if (n) {
      const char *dir = sp_str_dup(sp_sprintf("%.*s", (int)n, p));
      fx_load_path_put(dir, at);
      if (at >= 0) at++;
    }
    p += n + (end ? 1 : 0);
  }
}

/* The directories of the build, after -I and RUBYLIB: those of the
   packages of the project (FX_XPIN_LOAD_PATH, which `xpin build` writes
   from the -I of `spin flags`), then the gem directories. A binary of
   `xpin compile` (FX_PROGRAM_NAME) has no gem directory of the build:
   they are directories of the machine of the build, and the binary reads
   no file of it. With --with-irb, its gem directories are those of the
   table (FX_IRB_LIBS). */
static void fx_gem_load_path(void) {
#ifdef FX_XPIN_LOAD_PATH
  fx_load_path_add(FX_XPIN_LOAD_PATH, -1);
#endif
#ifdef FX_IRB_LIBS
  fx_load_path_add(FX_IRB_LIBS, -1);
#elif defined(FX_GEM_DIRS) && !defined(FX_PROGRAM_NAME)
  fx_load_path_add(FX_GEM_DIRS, -1);
#endif
}

/* Whether path is a file of those gem directories: IRB gives a Hash of its own an inspect. */
static int fx_irb_library(const char *path) {
#ifdef FX_IRB_LIBS
  const char *p = FX_IRB_LIBS;
#elif defined(FX_GEM_DIRS)
  const char *p = FX_GEM_DIRS;
#else
  const char *p = "";
#endif
  while (path && *p) {
    const char *end = strchr(p, FX_PATH_SEP);
    const size_t n = end ? (size_t)(end - p) : strlen(p);
    if (n && !strncmp(path, p, n) && path[n] == '/') return 1;
    p += n + (end ? 1 : 0);
  }
  return 0;
}

static const char *fx_irb_port;   /* --irb-port PORT, as given */

/* Whether s is a port number. */
static int fx_is_port(const char *s) {
  if (!*s) return 0;
  for (; *s; s++) if (*s < '0' || *s > '9') return 0;
  return 1;
}

/* Starts the listener of --irb-port, as a program of its own before the
   main program. */
static void fx_irb_listen(void) {
  const char *src = sp_sprintf("require \"fluxpinel/remote_irb\"\nFluxpinel::RemoteIRB.listen(%s)\n", fx_irb_port);
  fx_run_source_top(fx_parse_main("(irb-port)", "(irb-port)", strdup(src), strlen(src)), 0);
}

#ifndef FX_KERNEL_MAIN
/* The options of the command line, as ruby takes them. */
static struct {
  int console;            /* --console */
  int check;              /* -c */
  char *code;             /* -e: each code, joined by newlines; NULL for none */
  size_t code_len;
  const char **libs;      /* -r */
  int nlibs;
  const char **dirs;      /* -I */
  int ndirs;
  int verbose;            /* $VERBOSE: -1 as it is, 0 nil, 1 false, 2 true */
  const char *script;     /* the file of the program; "-" or NULL for stdin */
} fx_opt = { .verbose = -1 };

static const char fx_usage[] =
  "Usage: fluxpinel [options] [--] [filepath] [arguments]\n"
  "  -c              Check syntax (no execution)\n"
  "  -e 'code'       Execute given Ruby code; multiple -e allowed\n"
  "  -Idirpath       Prepend specified directory to load paths ($LOAD_PATH)\n"
  "  -rlibrary       Require the given library\n"
  "  -v              Print version; set $VERBOSE to true\n"
  "  -w              Set $VERBOSE to true\n"
  "  -W[level=2]     Set $VERBOSE: 0 nil, 1 false, 2 true\n"
  "  -W:[no-]category  Turn a category of warnings on or off: deprecated,\n"
  "                  experimental, performance, strict_unused_block\n"
  "  -h, --help      Print this help message\n"
  "  --version       Print the version\n"
  "  --irb [arg...]  Start IRB; arg... are its options\n"
  "  --irb-port PORT Open IRB to each telnet connection on 127.0.0.1:PORT\n"
  "  --console       Read Ruby from stdin, one line at a time, as irb does\n"
  "  --enable=list   Turn features on, --disable=list off: gems (Gem and\n"
  "                  RbConfig before the program), did_you_mean,\n"
  "                  frozen_string_literal (on by default); the other\n"
  "                  features of ruby are accepted and change nothing\n";

/* A wrong command line ends Fluxpinel, as it ends ruby. fx_options runs
   before the runtime starts, so these use no string of the runtime. */
static __attribute__((noreturn)) void fx_opt_fail(const char *msg, const char *arg, const char *cls) {
  fprintf(stderr, "fluxpinel: %s%s (%s)\n", msg, arg, cls);
  exit(1);
}

static __attribute__((noreturn)) void fx_opt_invalid(const char *dash, const char *opt, int len) {
  fprintf(stderr, "fluxpinel: invalid option %s%.*s  (-h will show valid options) (RuntimeError)\n", dash, len, opt);
  exit(1);
}

static int fx_opt_names(const char *name, const char *s);
/* The features of --enable=list and --disable=list, or of --enable-name:
   the names of ruby, in any case, with - for _ and each word cut short
   (fx_opt_names: gem, did_you), each one in the list that commas
   separate. Fluxpinel has gems, did_you_mean and frozen_string_literal,
   which are on by default; the other names change nothing, and "all"
   names them all.
   A name ruby does not know gets its two warnings, and the program runs. */
static void fx_opt_features(int on, const char *list, const char *opt) {
  static const char *const names[] = { "gems", "error_highlight", "did_you_mean", "syntax_suggest", "rubyopt",
                                       "frozen_string_literal", "yjit", "zjit", "all", "jit", NULL };
  for (const char *p = list; *p; p += *p == ',') {
    size_t n = strcspn(p, ",");
    int which = -1;
    char one[32];
    snprintf(one, sizeof one, "%.*s", (int)n, p);
    for (int i = 0; n < sizeof one && which < 0 && names[i]; i++)
      if (fx_opt_names(names[i], one)) which = i;
    if (which < 0 && n > 0) {
      fprintf(stderr, "fluxpinel: warning: unknown argument for --%s: '%.*s'\n", opt, (int)n, p);
      fprintf(stderr, "fluxpinel: warning: features are [gems, error_highlight, did_you_mean, syntax_suggest, "
                      "rubyopt, frozen_string_literal, yjit, zjit].\n");
    }
    if (which == 0 || which == 8) fx_gems = on;
    if (which == 2 || which == 8) fx_did_you_mean = on;
    if (which == 5 || which == 8) fx_frozen_literals = on;
    p += n;
  }
}

/* The level of -w, -W and -v: 0 turns deprecated and experimental off, 1
   turns deprecated off, and 2 turns both on. A later option wins, as in
   ruby. */
static void fx_opt_level(int level) {
  fx_opt.verbose = level;
  fx_warn_cats[0] = level == 2;
  if (level != 1) fx_warn_cats[1] = level == 2;
}

/* Whether s names the category: ruby takes any case, - for _, and each word
   of the name cut short. */
static int fx_opt_names(const char *name, const char *s) {
  size_t len = strlen(s);
  if (!len || len > strlen(name)) return 0;
  for (;;) {
    while (tolower((unsigned char)*s) == *name) {
      if (!--len) return 1;
      name++, s++;
    }
    if (*s != '-' && *s != '_') return 0;
    while (isalnum((unsigned char)*name)) name++;
    if (*name != '_') return 0;
    name++, s++;
    if (!--len) return 1;
  }
}

/* -W:category and -W:no-category. A name ruby does not know gets its
   warning unless -W0 came first, and the program runs. */
static void fx_opt_category(const char *name) {
  int on = strncmp(name, "no-", 3) != 0;
  if (!on) name += 3;
  for (int i = 0; i < FX_WARN_N; i++)
    if (fx_opt_names(fx_warn_names[i], name)) { fx_warn_cats[i] = on; return; }
  if (fx_opt.verbose != 0) fprintf(stderr, "fluxpinel: warning: unknown warning category: '%s'\n", name);
}

static void fx_opt_code(const char *code) {
  size_t n = strlen(code);
  fx_opt.code = realloc(fx_opt.code, fx_opt.code_len + n + 2);
  memcpy(fx_opt.code + fx_opt.code_len, code, n);
  fx_opt.code_len += n;
  fx_opt.code[fx_opt.code_len++] = '\n';
  fx_opt.code[fx_opt.code_len] = 0;
}

static void fx_opt_push(const char ***list, int *n, const char *s) {
  *list = realloc(*list, sizeof **list * (size_t)(*n + 1));
  (*list)[(*n)++] = s;
}

/* Reads the options in argv. Answers the index of the first argument
   after them: the file of the program, unless -e gave the code. A short
   option takes its argument from the rest of its word or from the next
   word (-Ilib, -I lib), and the options of no argument join (-ve). */
static int fx_options(int argc, char **argv) {
  int i = 1;
  for (; i < argc; i++) {
    const char *a = argv[i];
    if (a[0] != '-' || !a[1]) break;   /* the file, or "-" for stdin */
    if (!strcmp(a, "--")) { i++; break; }
    /* the arguments after --irb are the options of IRB */
    if (!strcmp(a, "--irb")) { fx_irb = 1; i++; break; }
    if (a[1] == '-') {
      if (!strcmp(a, "--irb-port")) {
        if (i + 1 >= argc || !fx_is_port(argv[i + 1])) fx_opt_fail("--irb-port needs a port number", "", "ArgumentError");
        fx_irb_port = argv[++i];
      }
      else if (!strcmp(a, "--console")) fx_opt.console = 1;
      else if (!strncmp(a, "--enable", 8) || !strncmp(a, "--disable", 9)) {
        /* --enable=list, --enable-name, or --enable and the next word */
        const char *opt = a[2] == 'e' ? "enable" : "disable", *rest = a + 2 + strlen(opt), *list;
        if (*rest == '=' || *rest == '-') list = rest + 1;
        else if (!*rest) list = i + 1 < argc ? argv[++i] : "";
        else fx_opt_invalid("", a, (int)strlen(a));
        if (!*list) fx_opt_fail("missing argument for --", opt, "RuntimeError");
        fx_opt_features(a[2] == 'e', list, opt);
      }
      else if (!strcmp(a, "--help")) { fputs(fx_usage, stdout); exit(0); }
      else if (!strcmp(a, "--version")) { puts(FX_DESCRIPTION); exit(0); }
      else fx_opt_invalid("", a, (int)strlen(a));
      continue;
    }
    for (const char *p = a + 1; *p; p++) {
      char c = *p;
      if (c == 'c') fx_opt.check = 1;
      else if (c == 'h') { fputs(fx_usage, stdout); exit(0); }
      else if (c == 'v') { puts(FX_DESCRIPTION); fx_opt_level(2); if (!p[1] && i == argc - 1) exit(0); }
      else if (c == 'w') fx_opt_level(2);
      else if (c == 'W') {
        if (p[1] == ':') { fx_opt_category(p + 2); break; }
        /* -W, -W2 and up: true; -W1: false; -W0: nil */
        int level = p[1] >= '0' && p[1] <= '9' ? p[1] - '0' : 2;
        if (p[1] >= '0' && p[1] <= '9') p++;
        fx_opt_level(level >= 2 ? 2 : level);
      } else if (c == 'e' || c == 'I' || c == 'r') {
        const char *arg = p[1] ? p + 1 : i + 1 < argc ? argv[++i] : NULL;
        if (c == 'e') {
          if (!arg) fx_opt_fail("no code specified for -e", "", "RuntimeError");
          fx_opt_code(arg);
        } else if (arg) {
          /* ruby takes a -I or an -r with no argument as nothing */
          if (c == 'I') fx_opt_push(&fx_opt.dirs, &fx_opt.ndirs, arg);
          else fx_opt_push(&fx_opt.libs, &fx_opt.nlibs, arg);
        }
        break;
      } else {
        fx_opt_invalid("-", p, 1);
      }
    }
  }
  return i;
}

/* fgets for the program on stdin: an error of a read is not its end. A
   read that would block waits for the data, as in CRuby, and the bytes of
   the line that came before stay. Another error ends the command, except
   with a closed stdin, which CRuby reads as empty. */
static char *fx_stream_gets(char *s, int size, void *fp) {
  int n = 0, c = 0;
  while (n < size - 1 && c != '\n') {
    c = getc((FILE *)fp);
    if (c != EOF) { s[n++] = (char)c; continue; }
    if (!ferror((FILE *)fp)) break;
    int e = errno;
    if (e == EBADF && fcntl(fileno((FILE *)fp), F_GETFD) < 0) break;
    if (e != EINTR && e != EAGAIN && e != EWOULDBLOCK) {
      fprintf(stderr, "-: %s @ io_fillbuf - fd:0 <STDIN> (%s)\n", strerror(e), sp_errno_class_name(e));
      exit(1);
    }
    clearerr((FILE *)fp);
    struct pollfd p = { .fd = fileno((FILE *)fp), .events = POLLIN };
    if (e != EINTR) poll(&p, 1, -1);
    c = 0;
  }
  if (!n) return NULL;
  s[n] = 0;
  return s;
}
static int fx_stream_eof(void *fp) { return feof((FILE *)fp); }

/* SIGINT and SIGTERM while the program is read: nothing of it runs, and
   the status is 1 with no signal, as in CRuby, which prints the Interrupt
   only */
static void fx_read_signal(int no) {
  if (no == SIGINT) {
    ssize_t w = write(2, "-: Interrupt\n", 13);
    (void)w;
  }
  _exit(1);
}

/* Whether a signal has the default handler of the runtime, and whether one
   that came before waits for a poll of the walker */
#ifdef FX_KERNEL
static int fx_read_default(int no, const struct sigaction *sa) {
  extern int sp_sig_is_thr_dflt(int no);
  extern void sp_sig_c_handler(int no);
  return sa->sa_handler == sp_sig_c_handler && sp_sig_is_thr_dflt(no);
}
static int fx_read_waits(int no) { return sp_sig_dflt_waits(no); }
#else
static int fx_read_default(int no, const struct sigaction *sa) {
  (void)no;
  return sa->sa_handler == sp_sig_default_handler;
}
static int fx_read_waits(int no) { return sp_sig_default_pending[no == SIGTERM]; }
#endif

/* Sets fx_read_signal for the signals that have the default handler of the
   runtime; old holds what fx_read_signals_end puts back. An ignored signal
   stays ignored, and a host build keeps the trap of its kernel. */
static void fx_read_signals_begin(struct sigaction old[2]) {
  static const int sigs[] = { SIGINT, SIGTERM };
  for (int i = 0; i < 2; i++) {
    if (sigaction(sigs[i], NULL, &old[i]) != 0 || !fx_read_default(sigs[i], &old[i])) continue;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = fx_read_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(sigs[i], &sa, NULL);
    if (fx_read_waits(sigs[i])) fx_read_signal(sigs[i]);
  }
}

static void fx_read_signals_end(const struct sigaction old[2]) {
  sigaction(SIGINT, &old[0], NULL);
  sigaction(SIGTERM, &old[1], NULL);
}

/* The program that stdin has, as a new C string: up to the end of the
   stream or a line of __END__. What follows __END__ stays in the stream,
   and the program reads it from STDIN. prism finds the __END__ that ends
   the program: one inside a heredoc is a line of text. */
static char *fx_read_stream(FILE *fp, size_t *len) {
  pm_parser_t parser;
  pm_buffer_t b;
  struct sigaction old[2];
  fx_read_signals_begin(old);
  pm_node_t *root = pm_parse_stream(&parser, &b, fp, fx_stream_gets, fx_stream_eof, NULL);
  fx_read_signals_end(old);
  *len = pm_buffer_length(&b);
  char *buf = malloc(*len + 1);
  memcpy(buf, pm_buffer_value(&b), *len);
  buf[*len] = 0;
  pm_node_destroy(&parser, root);
  pm_parser_free(&parser);
  pm_buffer_free(&b);
  return buf;
}

/* A directory of -I as an absolute path, as ruby expands it: "~" is the
   home directory, and a relative path starts at the current one. */
static const char *fx_opt_dir(const char *dir) {
  const char *home = getenv("HOME");
  if (home && dir[0] == '~' && (!dir[1] || dir[1] == '/')) return fx_path_clean(sp_sprintf("%s%s", home, dir + 1));
  if (fx_path_abs(dir)) return fx_path_clean(dir);
  char *cwd = getcwd(NULL, 0);
  const char *abs = fx_path_clean(sp_sprintf("%s/%s", cwd ? cwd : ".", dir));
  free(cwd);
  return abs;
}

/* What loads before the main program, in its frame (fx_before_main of
   load.c): the libraries of -r, then with --irb the main file of a binary
   with IRB, then the port of --irb-port opens. The main file loads by its
   path in the table as it is, so its name needs no .rb. */
static void fx_main_requires(void) {
  for (int i = 0; i < fx_opt.nlibs; i++) {
    fx_require_option(fx_opt.libs[i]);
    if (L.ctl != FX_CTL_NONE) return;
  }
#ifdef FX_PROGRAM
  if (fx_irb) {
    fx_require_exact(FX_PROGRAM);
    if (L.ctl != FX_CTL_NONE) return;
  }
#endif
  if (fx_irb_port) fx_irb_listen();
}

/* The main program, as the command line names it: the code of -e, the
   file, or stdin. Then -c checks it, or the libraries of -r load and the
   program runs. With --irb, the libraries of -r load and IRB starts. */
static void fx_run_main(void) {
  SP_GC_SAVE();
  for (int i = 0; i < fx_opt.ndirs; i++) fx_load_path_put(sp_str_dup(fx_opt_dir(fx_opt.dirs[i])), i);
#ifndef FX_PROGRAM
  /* (a binary of `xpin compile` is no ruby command: it reads no RUBYLIB) */
  fx_load_path_add(getenv("RUBYLIB"), fx_opt.ndirs);
#endif
  fx_gem_load_path();
  if (fx_opt.verbose >= 0)
    fx_gvar_set("$VERBOSE", fx_opt.verbose == 0 ? sp_box_nil() : sp_box_bool(fx_opt.verbose == 2));
  char *buf;
  size_t len;
  const char *real = L.path;
  int file = 0;   /* the program is a file, not -e, stdin or --irb */
#ifdef FX_PROGRAM
  if (fx_irb) {
    /* --irb of a binary with IRB (FX_IRB_LIBS): the main program is the
       start of IRB, and the main file of the binary loads before it */
    buf = strdup(fx_irb_src);
    len = sizeof fx_irb_src - 1;
  } else {
    /* the main file of the binary: its real path is the one in the table,
       so a require_relative finds the other files of the program there */
    buf = fx_read_file(FX_PROGRAM, &len);
    if (!buf) fx_opt_fail("the binary has no file ", FX_PROGRAM, "LoadError");
    real = FX_PROGRAM;
    file = 1;
  }
#else
  if (fx_irb) {
    buf = strdup(fx_irb_src);
    len = sizeof fx_irb_src - 1;
  } else if (fx_opt.code) {
    buf = fx_opt.code;
    len = fx_opt.code_len;
  } else if (!strcmp(L.path, "-")) {
    buf = fx_read_stream(stdin, &len);
  } else {
    buf = fx_read_file(L.path, &len);
    if (!buf) fx_opt_fail(errno == EISDIR ? "Is a directory -- " : "No such file or directory -- ", L.path, "LoadError");
    char *r = realpath(L.path, NULL);
    if (r) real = r;
    file = 1;
  }
#endif
  FxSource *s = fx_parse_main(L.path, real, buf, len);
  s->file = (uint8_t)file;
  if (fx_opt.check) {
    puts("Syntax OK");
    return;
  }
  fx_before_main = fx_main_requires;
  fx_run_main_source(s);
}
#endif

static int fx_main_rc;   /* the exit status of a program that ends at its last line */

/* The start of Fluxpinel, once. fx_body runs it after the init of the
   kernel. A call of the kernel into Fluxpinel from its top level
   (fx_api_check) runs it first, in the middle of that init: the kernel has
   set its tables and hooks by then (sp_tu_init is the first step of its
   init). The roots that stay are those of fx_body, not of this function: a
   frame of the kernel drops the roots above it at its return.

   Two threads of the kernel can come here at the same time. The first
   runs the start. Another waits for its end and gives its turn away
   meanwhile, at a safepoint: a collection of the first thread can then stop
   it.

   An exception can leave the start: a SystemStackError, when the first
   call comes near the limit of the stack. The start has failed then, for
   good: a second run would repeat the steps that ran. The exception goes on
   to the caller, and each later call raises a RuntimeError. */
static void fx_start_steps(void);

static void fx_start(void) {
  enum { FX_START_NONE, FX_START_RUNS, FX_START_DONE, FX_START_FAILED };
  static int state;
  /* set on the OS thread that runs the steps, which stays on that thread
     until their end */
  static SP_TLS int here;
  if (SP_ATOMIC_LOAD(&state, __ATOMIC_ACQUIRE) == FX_START_DONE) return;
  /* A call of the API from the steps themselves: an allocation with no room
     in the heap collects and runs the finalizers that wait, and a finalizer
     of the kernel can call the API. A wait here would wait for itself. */
  if (here) sp_raise_cls("RuntimeError", "Fluxpinel has not started: a call of Fluxpinel from its start");
  int none = FX_START_NONE;
  if (SP_ATOMIC_CAS(&state, &none, FX_START_RUNS, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
    /* the frame of an ensure, as the runtime writes it */
    sp_exc_check_depth();
    sp_exc_rootmark[sp_exc_top] = sp_gc_nroots;
    sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
    sp_exc_msg[sp_exc_top] = 0;
    sp_exc_obj[sp_exc_top] = 0;
    sp_exc_top++;
    here = 1;
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      fx_start_steps();
      here = 0;
      sp_exc_top--;
      SP_ATOMIC_STORE(&state, FX_START_DONE, __ATOMIC_RELEASE);
      return;
    }
    here = 0;
    sp_exc_top--;
    sp_gc_nroots = sp_exc_rootmark[sp_exc_top];
    sp_rescue_sp = sp_rescue_mark[sp_exc_top];
    SP_ATOMIC_STORE(&state, FX_START_FAILED, __ATOMIC_RELEASE);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    sp_pending_exc_obj = sp_exc_obj[sp_exc_top];
    sp_reraise_continues = 1;
    sp_raise_cls(sp_exc_cls[sp_exc_top], sp_exc_msg[sp_exc_top]);
  }
  for (;;) {
    int now = SP_ATOMIC_LOAD(&state, __ATOMIC_ACQUIRE);
    if (now == FX_START_DONE) return;
    if (now == FX_START_FAILED) sp_raise_cls("RuntimeError", "Fluxpinel did not start: an exception ended its start");
    if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint();
    sp_Thread_pass();
  }
}

static void fx_start_steps(void) {
  fx_tu_hooks();
  fx_bop_init();
  fx_object_init();
  fx_host_init();
  fx_hash_init();
  fx_array_init();
  sp_builtin_cmp_fn = fx_hook_builtin_cmp;
  fx_exc_hooks();
  fx_re_init();
  fx_global_init();
  fx_sock_init();
  fx_binding_init();
  fx_location_init();
  fx_marshal_init();
  /* Recursive calls through a block keep several walker frames live.
     Keep the smaller reservation on a 32-bit address space. */
  sp_fiber_stack_hint(sizeof(void *) >= 8 ? (size_t)8 << 20 : (size_t)1 << 20);
#ifndef FX_KERNEL
  /* The fewest workers, also for a thread of the runtime itself (see
     Thread.new in fiber.c). */
  setenv("SPINEL_WORKERS", "1", 1);
#endif
  /* the threaded runtime needs its root fiber before any fiber runs */
  fx_sched_start();
#ifndef FX_KERNEL
  /* SIGINT and SIGTERM with no trap raise Interrupt and SignalException,
     as CRuby's default does, in a wait of the runtime or at the next poll
     of the walker (fx_poll). */
  sp_sig_install_defaults();
#else
  /* A kernel can run more than one OS thread: the same raises, handed to the
     main thread, with a watch for a raise that does not get there (walk.c). */
  fx_sig_defaults_host();
#endif
  fx_fs_init();
  fx_lock_init();
#ifdef FX_KERNEL_MAIN
  /* The directories of the build go in $LOAD_PATH here, and not after the
     top level of the kernel: a call of the API from that top level starts
     Fluxpinel, and a file that the interpreter runs there requires by
     these directories. They do not go in before the kernel either: the
     kernel gives the runtime its own directories first
     (sp_load_path_seed), and the runtime takes them only when it makes
     $LOAD_PATH. */
#ifndef FX_PROGRAM_NAME
  /* (a binary of `xpin compile` is no ruby command: it reads no RUBYLIB) */
  fx_load_path_add(getenv("RUBYLIB"), 0);
#endif
  fx_gem_load_path();
#endif
}

static void fx_body(void) {
  SP_GC_SAVE();
  L.ctl_val = sp_box_nil();
  _sp_gc_root_push((void **)((uintptr_t)&L.ctl_val | (uintptr_t)1));
  L.console = sp_box_nil();
  _sp_gc_root_push((void **)((uintptr_t)&L.console | (uintptr_t)1));
  L.popens = sp_box_nil();
  _sp_gc_root_push((void **)((uintptr_t)&L.popens | (uintptr_t)1));
  L.main = sp_box_nil();
  _sp_gc_root_push((void **)((uintptr_t)&L.main | (uintptr_t)1));
#ifdef FX_KERNEL_PROGRAM
  /* the ARGV of the kernel, which the main of a program of spinel sets: a
     copy of each argument as a String of the runtime, which ARGV freezes.
     The slots start as NULL: a copy can collect, and the collector reads
     each slot */
  sp_argv.len = L.nargs;
  sp_argv.data = (const char **)calloc((size_t)(L.nargs > 0 ? L.nargs : 1), sizeof(const char *));
  for (int i = 0; i < L.nargs; i++) sp_argv.data[i] = sp_str_retained(sp_str_dup_external(L.args[i]));
#endif
  /* the top level of the kernel runs here, with no walker lock, as an
     entry of the kernel does */
  fx_tu_init();
  fx_start();
  /* main holds the walker lock until the program ends (fx_tu.c) */
  fx_lock();

#ifdef FX_KERNEL_MAIN
  if (fx_irb) {
    fx_load_main_src(L.path, L.path, strdup(fx_irb_src), sizeof fx_irb_src - 1);
  } else {
    if (fx_irb_port) fx_irb_listen();
#ifdef FX_KERNEL_PROGRAM
    const char *src = "";   /* the top level of the kernel was the program */
#else
    const char *src = FX_KERNEL_MAIN "(ARGV)";
#endif
    if (L.ctl == FX_CTL_NONE) fx_load_main_src(L.path, L.path, strdup(src), strlen(src));
  }
#else
  if (fx_opt.console) {
    /* an empty main program starts the constant pool of the sources */
    fx_load_main_src(L.path, L.path, strdup(""), 0);
    fx_console_stdin();
  } else {
    fx_run_main();
  }
#endif
  /* a break of a Proc whose call has returned reaches the top */
  if (L.ctl == FX_CTL_BREAK_BLOCK) fx_gap("break from a block whose call has returned");
  /* the at_exit hooks, then the finalizers: a hook that exits or raises
     decides the status, as in the main of AOT code. The hooks run before
     the drain of the scheduler, as on the paths of exit and of an uncaught
     raise: Fluxpinel always runs the threaded runtime, and a collection in
     a hook after the drain waits for the workers that the drain stopped */
  fx_main_rc = sp_at_exit_run(0);
  /* the threads that still run need the lock to finish */
  fx_lock_set_depth(0);
  fx_sched_end();
}

#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

/* The real path of this binary, which RbConfig.ruby answers: the executable
   of the process, as the system names it, else argv[0]; links followed.
   argv[0] itself when nothing resolves (a binary that moved). */
static const char *fx_exe_path(const char *argv0) {
  char buf[4096] = "";
#ifdef __APPLE__
  uint32_t n = sizeof buf;
  if (_NSGetExecutablePath(buf, &n) != 0) buf[0] = 0;
#else
  ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
  if (n > 0) buf[n] = 0; else buf[0] = 0;
#endif
  char *real = realpath(buf[0] ? buf : argv0, NULL);
  return real ? real : argv0;
}

int main(int argc, char **argv) {
  fx_proctitle_init(argc, argv);
  fx_exe_real = fx_exe_path(argv[0]);
#if defined(FX_KERNEL_PROGRAM) && defined(FX_PROGRAM_NAME)
  /* the program is the kernel of the binary: no option, as below for a
     program that is in the table */
  L.path = FX_PROGRAM_NAME;
  L.args = argv + 1;
  L.nargs = argc - 1;
#elif defined(FX_KERNEL_MAIN)
  L.path = argv[0];
  int skip = 0;
  if (argc > 1 && !strcmp(argv[1], "--irb")) { fx_irb = 1; skip = 1; }
  /* --irb-port PORT at any place before a "--": the two arguments go, and
     the entry gets the others in their order */
  for (int i = 1; !fx_irb && i < argc && strcmp(argv[i], "--"); i++) {
    if (strcmp(argv[i], "--irb-port")) continue;
    if (i + 1 >= argc || !fx_is_port(argv[i + 1])) {
      fprintf(stderr, "%s: --irb-port needs a port number (ArgumentError)\n", argv[0]);
      return 1;
    }
    fx_irb_port = argv[i + 1];
    for (int j = i; j + 2 <= argc; j++) argv[j] = argv[j + 2];
    argc -= 2;
    break;
  }
  L.args = argv + 1 + skip;
  L.nargs = argc - 1 - skip;
#elif defined(FX_PROGRAM)
  /* the program is in the binary: no option, no subcommand, and no name
     of the command to read */
  L.path = FX_PROGRAM_NAME;
  L.args = argv + 1;
  L.nargs = argc - 1;
#ifdef FX_IRB_LIBS
  /* a binary with IRB: --irb ARG... opens IRB with ARG... as its options */
  if (argc > 1 && !strcmp(argv[1], "--irb")) {
    fx_irb = 1;
    L.path = "irb";
    L.args++;
    L.nargs--;
  }
#endif
#else
  /* the name of the command picks the behavior (xpin.c) */
  int as = fx_invoked_as(argv[0]);
  if (as == FX_AS_FLUXPINEL) {
    int rc = fx_xpin(&argc, &argv);
    if (rc >= 0) return rc;
  }
  if (as == FX_AS_IRB) {
    /* irb ARG...: the same as --irb ARG... */
    char **with = malloc(sizeof *with * (size_t)(argc + 2));
    with[0] = argv[0];
    with[1] = "--irb";
    for (int k = 1; k <= argc; k++) with[k + 1] = argv[k];
    argv = with;
    argc++;
  }
  int i = fx_options(argc, argv);
  /* $0: "-e" for the code of -e, "-" for stdin, "irb" for --irb, else the file */
  if (fx_opt.console) L.path = "(console)";
  else if (fx_irb) L.path = "irb";
  else if (fx_opt.code) L.path = "-e";
  else if (i < argc) {
    L.path = argv[i++];
#ifdef _WIN32
    /* with slashes, as CRuby spells $0 and __FILE__ there: "X:\a.rb" is "X:/a.rb" */
    char *s = strdup(L.path);
    for (char *c = s; *c; c++) if (*c == '\\') *c = '/';
    L.path = s;
#endif
  }
  else L.path = "-";
  L.args = argv + i;
  L.nargs = argc - i;
#endif
  fx_argv0 = L.path;
  sp_main_stack_run(fx_body);
  return fx_main_rc;
}
