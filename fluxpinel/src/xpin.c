/* xpin.c -- the names of the command and its subcommands.

   The binary has four names, and the last part of argv[0] picks the
   behavior (fx_invoked_as):

     ruby        the interpreter, with the command line of ruby
     irb         IRB: the same as --irb before the arguments
     fluxpinel   the interpreter, and the subcommands
     xpin        a short name for fluxpinel

   Another name is fluxpinel. Under fluxpinel and xpin, a first argument
   that is the name of a subcommand runs the subcommand (fx_xpin). Any
   other first argument is an option or the file of the program, as
   under ruby: `xpin build` is the subcommand, and `xpin ./build` runs the
   file. */

enum { FX_AS_FLUXPINEL, FX_AS_RUBY, FX_AS_IRB };

/* the last part of argv[0], which names the command */
static const char *fx_argv0_base(const char *argv0) {
  const char *slash = strrchr(argv0, '/');
  return slash ? slash + 1 : argv0;
}

static int fx_invoked_as(const char *argv0) {
  const char *base = fx_argv0_base(argv0);
  if (!strcmp(base, "ruby")) return FX_AS_RUBY;
  if (!strcmp(base, "irb")) return FX_AS_IRB;
  return FX_AS_FLUXPINEL;
}

/* the endings of an executable file: Windows runs "cc" as cc.exe, and its
   access(X_OK) takes only these */
#ifdef _WIN32
static const char *const fx_xpin_exts[] = { "", ".exe", ".com", ".bat", ".cmd" };
#else
static const char *const fx_xpin_exts[] = { "" };
#endif

/* 1 when PATH has an executable file with this name */
static int fx_xpin_on_path(const char *name) {
  const char *path = getenv("PATH");
  if (!path) return 0;
  size_t len = strlen(name);
  while (*path) {
    const char *end = strchr(path, FX_PATH_SEP);
    size_t n = end ? (size_t)(end - path) : strlen(path);
    char file[4096];
    if (n > 0 && n + 1 + len + 4 < sizeof file) {   /* + 4: the longest ending */
      memcpy(file, path, n);
      file[n] = '/';
      for (size_t i = 0; i < sizeof fx_xpin_exts / sizeof *fx_xpin_exts; i++) {
        snprintf(file + n + 1, sizeof file - n - 1, "%s%s", name, fx_xpin_exts[i]);
        if (access(file, X_OK) == 0) return 1;
      }
    }
    if (!end) break;
    path = end + 1;
  }
  return 0;
}

/* xpin doctor: what a build of the native part needs on this machine. A
   line for each tool; status 1 when one is missing. */
static int fx_xpin_doctor(const char *prog, int argc, char **argv) {
  (void)prog; (void)argc; (void)argv;
  static const char *const tools[] = { "cc" };
  int missing = 0;
  for (size_t i = 0; i < sizeof tools / sizeof *tools; i++) {
    int found = fx_xpin_on_path(tools[i]);
    printf("%-8s %s\n", found ? "ok" : "missing", tools[i]);
    if (!found) missing = 1;
  }
  /* the build kit of this Fluxpinel (the Makefile, KIT_CONF) */
#ifdef FX_KIT_CONF
  int kit = access(FX_KIT_CONF, R_OK) == 0;
#else
  int kit = 0;
#endif
  printf("%-8s %s\n", kit ? "ok" : "missing", "build kit");
  if (!kit) missing = 1;
  return missing;
}

static int fx_xpin_help(const char *prog, int argc, char **argv);

/* A subcommand that lib/fluxpinel/xpin.rb runs. The function is a mark in
   the table: fx_xpin gives the interpreter the command line
   `xpin.rb PROG KIT_CONF NAME ARG...`, and does not call it. */
static int fx_xpin_ruby(const char *prog, int argc, char **argv) {
  (void)prog; (void)argc; (void)argv;
  return 2;
}

/* The subcommands. A row with no function is a subcommand that Fluxpinel
   does not have yet: its name is taken, and it answers status 2. */
static const struct fx_xpin_cmd {
  const char *name;
  int (*run)(const char *prog, int argc, char **argv);
  const char *help;
} fx_xpin_cmds[] = {
  { "init",    fx_xpin_ruby,   "Write a spin.toml for the project" },
  { "add",     fx_xpin_ruby,   "Add a package to the project" },
  { "bundle",  fx_xpin_ruby,   "Write the file that Bundler.require reads" },
  { "build",   fx_xpin_ruby,   "Build the native part that the settings name" },
  { "compile", fx_xpin_ruby,   "Make one binary from a Ruby file" },
  { "run",     fx_xpin_ruby,   "Run the program the fastest way that is ready" },
  { "check",   fx_xpin_ruby,   "Show the step of the project and what stops the next one" },
  { "status",  fx_xpin_ruby,   "Show the progress of a build in the background" },
  { "console", fx_xpin_ruby,   "Open IRB with the native part loaded" },
  { "doctor",  fx_xpin_doctor, "Check the tools that a build needs" },
  { "help",    fx_xpin_help,   "Print this list" },
};

static int fx_xpin_help(const char *prog, int argc, char **argv) {
  (void)argc; (void)argv;
  printf("Usage: %s COMMAND [arguments]\n", prog);
  printf("       %s [options] [--] [filepath] [arguments]   (%s -h shows the options)\n", prog, prog);
  puts("Commands:");
  for (size_t i = 0; i < sizeof fx_xpin_cmds / sizeof *fx_xpin_cmds; i++)
    printf("  %-8s %s%s\n", fx_xpin_cmds[i].name, fx_xpin_cmds[i].help, fx_xpin_cmds[i].run ? "" : " (not available yet)");
  return 0;
}

/* Runs the subcommand that argv[1] names and answers its exit status, or
   -1 when the interpreter must run the command line: argv[1] is not a
   subcommand, or the subcommand is a Ruby program (fx_xpin_ruby), and the
   command line is then the one of that program. */
static int fx_xpin(int *argcp, char ***argvp) {
  int argc = *argcp;
  char **argv = *argvp;
  if (argc < 2) return -1;
  const char *prog = fx_argv0_base(argv[0]);
  for (size_t i = 0; i < sizeof fx_xpin_cmds / sizeof *fx_xpin_cmds; i++) {
    const struct fx_xpin_cmd *c = &fx_xpin_cmds[i];
    if (strcmp(argv[1], c->name)) continue;
    if (c->run == fx_xpin_ruby) {
#ifdef FX_KIT_CONF
      const char *kit = FX_KIT_CONF;
#else
      /* bundle runs the ruby of PATH, and needs no kit */
      const char *kit = "";
      if (strcmp(c->name, "bundle")) {
        fprintf(stderr, "%s: this build of Fluxpinel has no build kit, so it has no command %s\n", prog, c->name);
        return 2;
      }
#endif
      char **with = malloc(sizeof *with * (size_t)(argc + 4));
      with[0] = argv[0];
      size_t xl = strlen(FX_LIB_DIR) + sizeof "/fluxpinel/xpin.rb";
      with[1] = malloc(xl);
      snprintf(with[1], xl, "%s/fluxpinel/xpin.rb", FX_LIB_DIR);
      with[2] = (char *)prog;
      with[3] = (char *)kit;
      for (int k = 1; k <= argc; k++) with[k + 3] = argv[k];
      *argcp = argc + 3;
      *argvp = with;
      return -1;
    }
    if (c->run) return c->run(prog, argc - 2, argv + 2);
    fprintf(stderr, "%s: the command %s is not available yet\n", prog, c->name);
    return 2;
  }
  return -1;
}
