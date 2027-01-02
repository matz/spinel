/* ffi.c -- the FFI of spinel at run time.

   spinel reads ffi_func and its kin at compile time and emits a direct C
   call for each function (docs/FFI.md of spinel). Fluxpinel meets the same
   declarations in a module body at run time: it opens each ffi_lib with
   dlopen, finds each function with dlsym at its first call, and calls it
   through libffi with the C types that the declaration names.

   A package of spinel binds a C function of the runtime or of its own
   object with native_func. Fluxpinel calls it the same way: the Makefile links
   the objects of the packages, and keeps each bound function of the
   runtime in the link (tools/native_link.rb).

   A declared function is a singleton method of the module (FX_M_FFI),
   so a call, respond_to? and method lookup find it as they find a def.

   A :ptr is an SP_BUILTIN_FOREIGN_PTR box, which the collector does not
   follow, and NULL is nil, as spinel compares a NULL :ptr equal to nil.

   Built with FX_FFI=0 (no libffi), a declaration is a gap. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))

#if FX_FFI
#include <dlfcn.h>
#include <dirent.h>
#ifndef _WIN32
#include <glob.h>
#endif
/* an older glibc (2.28) declares RTLD_DEFAULT only for _GNU_SOURCE, which
   the TU does not ask for; glibc's value */
#ifndef RTLD_DEFAULT
#define RTLD_DEFAULT ((void *)0)
#endif
/* Prefer <ffi.h> when present (e.g. Linux or a Homebrew/custom prefix),
   and fall back to the macOS SDK's <ffi/ffi.h> when none is on the path. */
#if defined(__has_include)
#  if __has_include(<ffi.h>)
#    include <ffi.h>
#  elif defined(__APPLE__) && __has_include(<ffi/ffi.h>)
#    include <ffi/ffi.h>
#  else
#    include <ffi.h>
#  endif
#else
#  include <ffi.h>
#endif
#include <sys/stat.h>
#include <unistd.h>

typedef enum {
  FX_FT_INT, FX_FT_UINT32, FX_FT_INT32, FX_FT_UINT16, FX_FT_INT16, FX_FT_UINT8, FX_FT_INT8,
  FX_FT_SIZE_T, FX_FT_LONG, FX_FT_INT64, FX_FT_UINT64, FX_FT_FLOAT, FX_FT_DOUBLE, FX_FT_BOOL,
  FX_FT_STR, FX_FT_BINSTR, FX_FT_PTR, FX_FT_FLOAT_ARRAY, FX_FT_INT_ARRAY, FX_FT_VOID, FX_FT_CALLBACK,
  /* the types of native_func only */
  FX_FT_ANY, FX_FT_RTSTR, FX_FT_NRTSTR, FX_FT_CSTR, FX_FT_CBINSTR, FX_FT_SPINT, FX_FT_SPBOOL,
  /* and of native_method */
  FX_FT_TEXT, FX_FT_REGEXP, FX_FT_SELF
} FxFfiType;

/* The type specs of docs/FFI.md, and the names of the ffi gem for them. */
static const struct {
  const char *name;
  FxFfiType type;
} fx_ffi_types[] = {
  { "int", FX_FT_INT }, { "uint32", FX_FT_UINT32 }, { "int32", FX_FT_INT32 },
  { "uint16", FX_FT_UINT16 }, { "int16", FX_FT_INT16 }, { "uint8", FX_FT_UINT8 }, { "int8", FX_FT_INT8 },
  { "size_t", FX_FT_SIZE_T }, { "long", FX_FT_LONG }, { "float", FX_FT_FLOAT }, { "double", FX_FT_DOUBLE },
  { "bool", FX_FT_BOOL }, { "str", FX_FT_STR }, { "binstr", FX_FT_BINSTR }, { "ptr", FX_FT_PTR },
  { "float_array", FX_FT_FLOAT_ARRAY }, { "int_array", FX_FT_INT_ARRAY }, { "void", FX_FT_VOID },
  { "uint", FX_FT_UINT32 }, { "ulong", FX_FT_UINT64 }, { "int64", FX_FT_INT64 }, { "uint64", FX_FT_UINT64 },
  { "short", FX_FT_INT16 }, { "ushort", FX_FT_UINT16 }, { "char", FX_FT_INT8 }, { "uchar", FX_FT_UINT8 },
  { "string", FX_FT_STR }, { "pointer", FX_FT_PTR }, { "buffer_in", FX_FT_PTR },
  { "buffer_out", FX_FT_PTR }, { "buffer_inout", FX_FT_PTR },
};

/* The type specs of native_func, a binding to a C function of the runtime
   or of a package (native_c_type in codegen_util.c of spinel):
   - :any is an sp_RbVal, by value.
   - :string is a String of the runtime, and string? (nstring) is one or
     NULL for nil.
   - A :cstring or :cbinstr return is the buffer of the callee, which the
     caller copies (the bytes of a :cbinstr are sp_ffi_bin_len).
   - :int is an sp_int, :float a double and :bool an sp_bool.
   native_method adds :text (a String, or the #to_s of anything else),
   :regexp (the compiled pattern) and the return :self (the receiver). */
static const struct {
  const char *name;
  FxFfiType type;
} fx_native_types[] = {
  { "any", FX_FT_ANY }, { "string", FX_FT_RTSTR }, { "string?", FX_FT_NRTSTR },
  { "nstring", FX_FT_NRTSTR }, { "cstring", FX_FT_CSTR }, { "cbinstr", FX_FT_CBINSTR },
  { "int", FX_FT_SPINT }, { "float", FX_FT_DOUBLE }, { "bool", FX_FT_SPBOOL },
  { "ptr", FX_FT_PTR }, { "nil", FX_FT_VOID }, { "void", FX_FT_VOID },
  { "text", FX_FT_TEXT }, { "regexp", FX_FT_REGEXP }, { "self", FX_FT_SELF },
};

/* sp_RbVal as libffi passes it: the tag, the class id and the union, which
   holds no member wider than 8 bytes. */
static ffi_type *fx_rbval_elements[] = { &ffi_type_sint32, &ffi_type_sint32, &ffi_type_sint64, NULL };
static ffi_type fx_rbval_type = { 0, 0, FFI_TYPE_STRUCT, fx_rbval_elements };

static ffi_type *fx_ffi_ctype(FxFfiType t) {
  switch (t) {
  case FX_FT_ANY: return &fx_rbval_type;
  case FX_FT_SPINT: return &ffi_type_sint64;
  case FX_FT_SPBOOL: return &ffi_type_uint8;
  case FX_FT_INT: case FX_FT_INT32: case FX_FT_BOOL: return &ffi_type_sint32;
  case FX_FT_UINT32: return &ffi_type_uint32;
  case FX_FT_INT16: return &ffi_type_sint16;
  case FX_FT_UINT16: return &ffi_type_uint16;
  case FX_FT_INT8: return &ffi_type_sint8;
  case FX_FT_UINT8: return &ffi_type_uint8;
  case FX_FT_LONG: return &ffi_type_slong;
  case FX_FT_SIZE_T: return &ffi_type_ulong;
  case FX_FT_INT64: return &ffi_type_sint64;
  case FX_FT_UINT64: return &ffi_type_uint64;
  case FX_FT_FLOAT: return &ffi_type_float;
  case FX_FT_DOUBLE: return &ffi_type_double;
  case FX_FT_VOID: return &ffi_type_void;
  default: return &ffi_type_pointer;
  }
}

enum { FX_FFI_FUNC, FX_FFI_BUFFER, FX_FFI_READ, FX_FFI_WRITE, FX_FFI_NATIVE };

/* A type of ffi_callback: a C function pointer that an argument of an
   ffi_func of the same module takes. The module gives it a Method or a
   Proc, and a closure of libffi calls that (fx_ffi_closure). */
typedef struct FxFfiCallback {
  const FxClass *k;
  const char *name;
  int nargs;
  FxFfiType ret, *args;
  ffi_type **atypes;
  ffi_cif cif;
  struct FxFfiCallback *next;
} FxFfiCallback;

static FxFfiCallback *fx_ffi_callbacks;

static FxFfiCallback *fx_ffi_callback_find(const FxClass *k, const char *name) {
  for (FxFfiCallback *c = fx_ffi_callbacks; c; c = c->next)
    if (c->k == k && !strcmp(c->name, name)) return c;
  return NULL;
}

typedef struct FxFfi {
  int kind;
  int native;             /* declared by native_func, native_new or native_method */
  int rest;               /* a native binding with a trailing :rest */
  int offload;            /* ffi_func offload: true */
  /* FX_FFI_NATIVE: the bindings of one name of a native class, of which
     a call takes the one that fits its arguments */
  struct FxFfi **overloads;
  int noverloads;
  int ctor;               /* native_new: the first C argument is the class id */
  int init;               /* in-place native initialize twin (_new -> _init) */
  sp_sym mname;           /* method name of an FX_FFI_NATIVE set */
  FxClass *cls;
  const char *name;       /* the C symbol of a function */
  void *fn;               /* found at the first call */
  int nargs;
  FxFfiType ret, *args;
  FxFfiCallback **cbs;    /* the type of each FX_FT_CALLBACK argument */
  ffi_cif cif;
  ffi_type **atypes;
  void *buf;              /* FX_FFI_BUFFER */
  long offset;            /* FX_FFI_READ / WRITE */
  int width, sign;        /* the bytes of a field, and whether it sign-extends;
                             width 0 is a pointer */
} FxFfi;

static FxFfiType fx_ffi_type(sp_RbVal v) {
  if (v.tag == SP_TAG_SYM) {
    const char *s = sp_sym_to_s((sp_sym)v.v.i);
    for (size_t i = 0; i < sizeof fx_ffi_types / sizeof fx_ffi_types[0]; i++)
      if (!strcmp(fx_ffi_types[i].name, s)) return fx_ffi_types[i].type;
    fx_gap(sp_sprintf("the FFI type :%s", s));
  }
  sp_raise_cls("TypeError", sp_sprintf("%s is not an FFI type", sp_poly_inspect(v)));
}

static FxFfiType fx_native_type(sp_RbVal v) {
  if (v.tag == SP_TAG_SYM) {
    const char *s = sp_sym_to_s((sp_sym)v.v.i);
    for (size_t i = 0; i < sizeof fx_native_types / sizeof fx_native_types[0]; i++)
      if (!strcmp(fx_native_types[i].name, s)) return fx_native_types[i].type;
    fx_gap(sp_sprintf("the native_func type :%s", s));
  }
  sp_raise_cls("TypeError", sp_sprintf("%s is not a native_func type", sp_poly_inspect(v)));
}

static sp_RbVal fx_ptr_box(void *p) {
  return p ? sp_box_obj(p, SP_BUILTIN_FOREIGN_PTR) : sp_box_nil();
}

/* The address that a :ptr argument passes: a pointer, NULL for nil, or an
   Integer as the address itself, as in AOT code (SQLITE_TRANSIENT is -1). */
static void *fx_ptr_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return NULL;
  if (v.tag == SP_TAG_INT) return (void *)(intptr_t)v.v.i;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FOREIGN_PTR) return v.v.p;
  fx_gap(sp_sprintf("a %s as an FFI pointer", sp_poly_class_name(v)));
}

/* ffi_lib "name": the shared library of the platform, libname.so or
   libname.dylib on macOS, or a versioned one when only that exists
   (libname.so.9, libname.9.dylib). A name with a slash or a suffix is a
   path, and opens as it is.

   macOS ends a process that opens its own libcrypto.dylib or libssl.dylib
   with no version, so those two names never open that way: Fluxpinel
   looks for a versioned one, then in the directories of Homebrew, where
   OpenSSL is. The other names look there too, after the search of the
   system, since dlopen does not search /opt/homebrew/lib. */
static void fx_ffi_open(const char *lib) {
  if (strchr(lib, '/') || strstr(lib, ".so") || strstr(lib, ".dylib")) {
    if (dlopen(lib, RTLD_NOW | RTLD_GLOBAL)) return;
  } else {
#ifdef __APPLE__
    static const char *const dirs[] = { "/opt/homebrew/lib/", "/usr/local/lib/", "/opt/homebrew/opt/openssl@3/lib/",
                                        "/usr/local/opt/openssl@3/lib/" };
    int guarded = !strcmp(lib, "crypto") || !strcmp(lib, "ssl");
    if (!guarded && dlopen(sp_sprintf("lib%s.dylib", lib), RTLD_NOW | RTLD_GLOBAL)) return;
    for (int v = 0; v <= 9; v++)
      if (dlopen(sp_sprintf("lib%s.%d.dylib", lib, v), RTLD_NOW | RTLD_GLOBAL)) return;
    for (size_t d = 0; d < sizeof dirs / sizeof dirs[0]; d++) {
      if (dlopen(sp_sprintf("%slib%s.dylib", dirs[d], lib), RTLD_NOW | RTLD_GLOBAL)) return;
      for (int v = 0; v <= 9; v++)
        if (dlopen(sp_sprintf("%slib%s.%d.dylib", dirs[d], lib, v), RTLD_NOW | RTLD_GLOBAL)) return;
    }
#else
    if (dlopen(sp_sprintf("lib%s.so", lib), RTLD_NOW | RTLD_GLOBAL)) return;
    for (int v = 0; v <= 9; v++)
      if (dlopen(sp_sprintf("lib%s.so.%d", lib, v), RTLD_NOW | RTLD_GLOBAL)) return;
#endif
  }
#ifdef FX_LINKED_LIBS
  /* a library linked into the binary (LINK_STATIC in the Makefile): the
     functions of its package are the binary's own, so a system without
     the shared one still runs the package */
  if (strstr(FX_LINKED_LIBS, sp_sprintf(" %s ", lib))) return;
#endif
  sp_raise_cls("LoadError", sp_sprintf("could not open library '%s': %s", lib, dlerror()));
}

/* ffi_source "C": spinel compiles the fragment into the C of the program,
   after spinel_rt.h and before the generated bodies (docs/FFI.md of
   spinel). Fluxpinel keeps each fragment in the order it runs. The first
   call of a function that dlsym does not find compiles the fragments that
   wait, as one file, into a shared object with the C compiler and the
   flags of the kit, and opens it with RTLD_GLOBAL.

   - The object is kept in a cache, named by a hash of the compiler, the
     flags, the revision of spinel and the text, so a later run opens it
     with no compile. FLUXPINEL_CACHE names the directory; else it is
     fluxpinel/ffi_source under XDG_CACHE_HOME or ~/.cache. A directory
     that another user owns, or that the group or others can write, is
     refused: the object runs as native code.
   - The file starts with the headers of the C library that adapters use
     and sp_ffi_bin_len (of a :binstr return), which is the variable of
     the binary: it links with -rdynamic. It does not include spinel_rt.h,
     as the TU of spinel does: the constructors of that header would set
     the hooks of the runtime again, to the copies in the object. A
     fragment that needs a type of the runtime does not compile, and the
     message names the log of the compiler.
   - The flags of each ffi_cflags join the command, as spinel adds them
     to the program.
   - A fragment that comes after the compile goes in the next object. It
     does not see a static function of an earlier one.
   - A binary with no kit (an executable of xpin build on another
     machine) or with no C compiler does not compile: the call raises
     NotImplementedError, and the message tells why. */
typedef struct FxFfiSource {
  char *mod;
  char *src;
  struct FxFfiSource *next;
} FxFfiSource;

static FxFfiSource *fx_ffi_sources;
static FxFfiSource **fx_ffi_sources_tail = &fx_ffi_sources;
static char *fx_ffi_cflags;           /* the flags of each ffi_cflags, malloc'ed */
static char *fx_ffi_source_problem;   /* why the last compile gave nothing */

typedef struct {
  char *p;
  size_t n, cap;
} FxBuf;

static void fx_buf_add(FxBuf *b, const char *s) {
  size_t len = strlen(s);
  if (b->n + len + 1 > b->cap) {
    b->cap = (b->n + len + 1) * 2;
    b->p = realloc(b->p, b->cap);
  }
  memcpy(b->p + b->n, s, len + 1);
  b->n += len;
}

/* dir/name, malloc'ed */
static char *fx_ffi_join(const char *dir, const char *name) {
  FxBuf b = { 0 };
  fx_buf_add(&b, dir);
  fx_buf_add(&b, "/");
  fx_buf_add(&b, name);
  return b.p;
}

/* s in single quotes for /bin/sh */
static void fx_buf_add_quoted(FxBuf *b, const char *s) {
  fx_buf_add(b, "'");
  for (const char *q = s; *q; q++) {
    if (*q == '\'') fx_buf_add(b, "'\\''");
    else {
      char c[2] = { *q, 0 };
      fx_buf_add(b, c);
    }
  }
  fx_buf_add(b, "'");
}

static void fx_ffi_source_add(const char *mod, const char *src) {
  FxFfiSource *s = calloc(1, sizeof *s);
  s->mod = strdup(mod);
  s->src = strdup(src);
  *fx_ffi_sources_tail = s;
  fx_ffi_sources_tail = &s->next;
}

static void fx_ffi_cflags_add(const char *flags) {
  FxBuf b = { fx_ffi_cflags, fx_ffi_cflags ? strlen(fx_ffi_cflags) : 0, fx_ffi_cflags ? strlen(fx_ffi_cflags) + 1 : 0 };
  if (b.n) fx_buf_add(&b, " ");
  fx_buf_add(&b, flags);
  fx_ffi_cflags = b.p;
}

static void fx_ffi_source_fail(char *why) {
  free(fx_ffi_source_problem);
  fx_ffi_source_problem = why;
}

#if defined(FX_KIT_CONF) && defined(FX_RELOCATABLE)
/* The moved tree's root, put where the kit had FX_ROOT, as the shell that
   reads the value takes it: inside single quotes, each ' of it as '\'';
   inside double quotes, its " \ $ ` escaped; unquoted, the whole root in
   single quotes when it has a character the shell gives a meaning to (a
   space: `/tmp/spinel copy`) */
static void fx_kit_root_add(FxBuf *b, const char *root, int sq, int dq) {
  int plain = !sq && !dq;
  for (const char *c = root; plain && *c; c++)
    plain = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || strchr("/._-+@%:,=", *c);
  if (plain || dq) {
    for (const char *c = root; *c; c++) {
      if (dq && strchr("\"\\$`", *c)) fx_buf_add(b, "\\");
      fx_buf_add(b, (char[]){ *c, 0 });
    }
    return;
  }
  if (!sq) fx_buf_add(b, "'");
  for (const char *c = root; *c; c++) fx_buf_add(b, *c == '\'' ? "'\\''" : (char[]){ *c, 0 });
  if (!sq) fx_buf_add(b, "'");
}
#endif

#if defined(FX_KIT_CONF) && defined(FX_RELOCATABLE)
/* Does FX_ROOT, at p in value v, begin a path of the checkout: the root
   itself or a path below it (followed by '/', a quote, a space or the end),
   where a path begins (the start of the value, after a space, a quote or
   `=`, or after -I or -L), and not inside another path that happens to
   hold the same letters (/toolchains/tmp/build/bin/cc for /tmp/build)? */
static int fx_kit_root_at(const char *v, const char *p, size_t rlen) {
  char after = p[rlen];
  if (!(after == '/' || after == '"' || after == '\'' || after == ' ' || after == '\t' || after == 0)) return 0;
  if (p == v) return 1;
  char before = p[-1];
  if (before == ' ' || before == '\t' || before == '\'' || before == '"' || before == '=') return 1;
  /* (-I or -L starting a shell word: /toolchains-I/tmp/build/bin/cc is a path, not a flag) */
  return p - v >= 2 && p[-2] == '-' && (before == 'I' || before == 'L') &&
         (p - v == 2 || p[-3] == ' ' || p[-3] == '\t' || p[-3] == '\'' || p[-3] == '"');
}
#endif

#ifdef FX_KIT_CONF
/* the value of KEY= in the kit file, malloc'ed, or NULL */
static char *fx_kit_value(const char *key) {
  FILE *f = fopen(FX_KIT_CONF, "r");
  if (!f) return NULL;
  char *line = NULL, *r = NULL;
  size_t cap = 0, klen = strlen(key);
  ssize_t n;
  while (!r && (n = getline(&line, &cap, f)) >= 0) {
    if ((size_t)n > klen && !strncmp(line, key, klen) && line[klen] == '=') {
      while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
      r = strdup(line + klen + 1);
    }
  }
  free(line);
  fclose(f);
#ifdef FX_RELOCATABLE
  /* the kit of a binary that moved with its tree, when the tree has it (else
     the kit of the build, whose paths stay as they are): its paths under
     FX_ROOT are the same paths under that tree */
  const char *root = fx_moved_root();
  size_t rlen = strlen(FX_ROOT);
  if (r && root && strcmp(FX_KIT_CONF, fx_kit_conf_built) != 0) {
    FxBuf b = { 0 };
    const char *p = r;
    int sq = 0, dq = 0;   /* (inside single quotes, inside double quotes: the value is read by the shell) */
    while (*p) {
      if (!strncmp(p, FX_ROOT, rlen) && fx_kit_root_at(r, p, rlen)) {
        fx_kit_root_add(&b, root, sq, dq);
        p += rlen;
        continue;
      }
      char ch[3] = { p[0], 0, 0 };
      if (sq) sq = p[0] != '\'';
      else if (p[0] == '\\' && p[1]) ch[1] = p[1];
      else if (dq) dq = p[0] != '"';
      else if (p[0] == '\'') sq = 1;
      else if (p[0] == '"') dq = 1;
      fx_buf_add(&b, ch);
      p += ch[1] ? 2 : 1;
    }
    free(r);
    /* (an empty value, `cflags=`, stays an empty value: NULL is a kit without the name) */
    r = b.p ? b.p : strdup("");
  }
#endif
  return r;
}
#endif

/* the directory of the cache, made when absent; NULL, with the problem
   set, when it cannot be used */
static char *fx_ffi_source_dir(void) {
  const char *env = sp_env_get("FLUXPINEL_CACHE");
  SP_GC_ROOT_STR(env);
  FxBuf d = { 0 };
  if (env && *env) fx_buf_add(&d, env);
  else {
    const char *xdg = sp_env_get("XDG_CACHE_HOME");
    SP_GC_ROOT_STR(xdg);
    const char *home = sp_env_get("HOME");
    SP_GC_ROOT_STR(home);
    if (xdg && *xdg) fx_buf_add(&d, xdg);
    else if (home && *home) {
      fx_buf_add(&d, home);
      fx_buf_add(&d, "/.cache");
    } else {
      fx_ffi_source_fail(strdup("no cache directory: set FLUXPINEL_CACHE or HOME"));
      return NULL;
    }
    fx_buf_add(&d, "/fluxpinel/ffi_source");
  }
  /* make each missing level, the last one 0700 */
  for (char *s = d.p + 1; ; s++) {
    if (*s == '/' || !*s) {
      char c = *s;
      *s = 0;
      mkdir(d.p, c ? 0755 : 0700);
      *s = c;
      if (!c) break;
    }
  }
  struct stat st;
  if (stat(d.p, &st) || !S_ISDIR(st.st_mode)) {
    fx_ffi_source_fail(strdup(sp_sprintf("no cache directory %s", d.p)));
  } else if (st.st_uid != geteuid() || (st.st_mode & 022)) {
    fx_ffi_source_fail(strdup(sp_sprintf("the cache directory %s is another user's or others can write it", d.p)));
  } else {
    return d.p;
  }
  free(d.p);
  return NULL;
}

/* FNV-1a, 64 bits */
static uint64_t fx_fnv64(uint64_t h, const char *s) {
  for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211ULL;
  return (h ^ 0xff) * 1099511628211ULL;   /* the end of each part */
}

/* Compiles the fragments that wait and opens the object. Answers 1 when
   an object opened. */
static int fx_ffi_sources_build(void) {
  if (!fx_ffi_sources) return 0;
#ifndef FX_KIT_CONF
  fx_ffi_source_fail(strdup("this binary has no kit to compile an ffi_source"));
  return 0;
#else
  char *cc = fx_kit_value("cc"), *cflags = fx_kit_value("cflags");
  if (!cc || !*cc || !cflags) {
    fx_ffi_source_fail(strdup(sp_sprintf("no C compiler in the kit %s to compile an ffi_source", FX_KIT_CONF)));
    free(cc), free(cflags);
    return 0;
  }
  FxBuf text = { 0 };
  fx_buf_add(&text, "/* the ffi_source fragments of a program of Fluxpinel */\n"
                    "#include <stddef.h>\n#include <stdint.h>\n#include <stdbool.h>\n"
                    "#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n#include <time.h>\n"
                    "#include \"sp_types.h\"\nextern SP_TLS int sp_ffi_bin_len;\n");
  for (FxFfiSource *s = fx_ffi_sources; s; s = s->next) {
    fx_buf_add(&text, "\n/* ffi_source: ");
    fx_buf_add(&text, s->mod);
    fx_buf_add(&text, " */\n");
    fx_buf_add(&text, s->src);
    fx_buf_add(&text, "\n/* end ffi_source */\n");
  }
  FxBuf flags = { 0 };
  fx_buf_add(&flags, cflags);
  if (fx_ffi_cflags) {
    fx_buf_add(&flags, " ");
    fx_buf_add(&flags, fx_ffi_cflags);
  }
  /* as spinel does: with no declaration, C takes a call to return int, and
     a pointer loses its upper half */
  fx_buf_add(&flags, " -Werror=implicit-function-declaration");
  /* PIC and a TLS model that a loaded object may use */
  fx_buf_add(&flags, " -fPIC -shared -ftls-model=global-dynamic");
#ifdef __APPLE__
  fx_buf_add(&flags, " -undefined dynamic_lookup");
#endif
  uint64_t h = 14695981039346656037ULL;
  h = fx_fnv64(h, cc);
  h = fx_fnv64(h, flags.p);
#ifdef FX_SPINEL_REV
  h = fx_fnv64(h, FX_SPINEL_REV);
#endif
  h = fx_fnv64(h, text.p);
  int ok = 0;
  char *dir = fx_ffi_source_dir();
  if (dir) {
    char *base = strdup(sp_sprintf("%s/%016llx", dir, (unsigned long long)h));
    char *so = strdup(sp_sprintf("%s.so", base));
    if (access(so, R_OK)) {
      char *c = strdup(sp_sprintf("%s.%d.c", base, (int)getpid()));
      char *tmp = strdup(sp_sprintf("%s.%d.so", base, (int)getpid()));
      char *log = strdup(sp_sprintf("%s.log", base));
      FILE *f = fopen(c, "w");
      if (f) {
        fputs(text.p, f);
        fclose(f);
        FxBuf cmd = { 0 };
        fx_buf_add(&cmd, cc);
        fx_buf_add(&cmd, " ");
        fx_buf_add(&cmd, flags.p);
        fx_buf_add(&cmd, " -o ");
        fx_buf_add_quoted(&cmd, tmp);
        fx_buf_add(&cmd, " ");
        fx_buf_add_quoted(&cmd, c);
        fx_buf_add(&cmd, " > ");
        fx_buf_add_quoted(&cmd, log);
        fx_buf_add(&cmd, " 2>&1");
        int st = system(cmd.p);
        free(cmd.p);
        if (st == 0 && rename(tmp, so) == 0) unlink(log);
        else {
          unlink(tmp);
          fx_ffi_source_fail(strdup(sp_sprintf("an ffi_source did not compile: %s", log)));
        }
        unlink(c);
      } else {
        fx_ffi_source_fail(strdup(sp_sprintf("cannot write %s", c)));
      }
      free(c), free(tmp), free(log);
    }
    if (!access(so, R_OK)) {
      if (dlopen(so, RTLD_NOW | RTLD_GLOBAL)) ok = 1;
      else fx_ffi_source_fail(strdup(sp_sprintf("could not open %s: %s", so, dlerror())));
    }
    free(base), free(so), free(dir);
  }
  /* the fragments are done with, opened or not: a second call does not
     run the compiler again */
  while (fx_ffi_sources) {
    FxFfiSource *n = fx_ffi_sources->next;
    free(fx_ffi_sources->mod), free(fx_ffi_sources->src), free(fx_ffi_sources);
    fx_ffi_sources = n;
  }
  fx_ffi_sources_tail = &fx_ffi_sources;
  free(text.p), free(flags.p), free(cc), free(cflags);
  if (ok) fx_ffi_source_fail(NULL);
  return ok;
#endif
}

/* A package with C of its own: spin compiles the files of `sources` in the
   [package] table of its spin.toml. A declaration in a file of a package
   keeps the directory of its spin.toml. The first call of a function that
   dlsym does not find compiles the files of the packages that wait, each
   package into a shared object of the cache of ffi_source. The name of the
   object is a hash of the command and of the path, the size and the time of
   each .c and .h file of the package. */
typedef struct FxFfiPackage {
  char *dir;
  int built;
  struct FxFfiPackage *next;
} FxFfiPackage;

static FxFfiPackage *fx_ffi_packages;

/* The package of the file that runs, from the nearest spin.toml above it */
static void fx_ffi_package_note(void) {
  static const FxSource *last;
  const FxFrameStack *fs = fx_fs();
  const pm_node_t *n = NULL;
  for (int d = fs->depth - 1; d >= 0 && !n; d--) n = fs->tr[d].at ? fs->tr[d].at : fs->tr[d].body;
  const FxSource *src = n ? fx_source_of(n) : NULL;
  if (!src || src == last || !src->real || !fx_path_abs(src->real)) return;
  last = src;
  char *dir = fx_dirname(src->real);
  for (;;) {
    char *toml = fx_ffi_join(dir, "spin.toml");
    int there = !access(toml, R_OK);
    free(toml);
    if (there) break;
    char *up = fx_dirname(dir);
    int top = !strcmp(up, dir);
    free(dir);
    dir = up;
    if (top) {
      free(dir);
      return;
    }
  }
  for (FxFfiPackage *p = fx_ffi_packages; p; p = p->next)
    if (!strcmp(p->dir, dir)) {
      free(dir);
      return;
    }
  FxFfiPackage *p = calloc(1, sizeof *p);
  p->dir = dir;
  p->next = fx_ffi_packages;
  fx_ffi_packages = p;
}

/* Windows: no glob(3), and a package does not compile to an object that
   the binary opens; its C is linked in (native.flags) or not at all. */
#if defined(FX_KIT_CONF) && !defined(_WIN32)
/* The files of `sources` in the [package] table of dir/spin.toml */
static void fx_ffi_package_sources(const char *dir, glob_t *g) {
  char *toml = fx_ffi_join(dir, "spin.toml");
  FILE *f = fopen(toml, "r");
  free(toml);
  if (!f) return;
  char *line = NULL;
  size_t cap = 0;
  int package = 0, list = 0;
  while (getline(&line, &cap, f) >= 0) {
    char *q = line + strspn(line, " \t");
    if (!list) {
      if (*q == '[') package = !strncmp(q, "[package]", 9);
      if (!package || strncmp(q, "sources", 7)) continue;
      q += 7 + strspn(q + 7, " \t");
      if (*q++ != '=') continue;
      list = 1;
    }
    for (; *q && *q != '#' && *q != ']'; q++) {
      if (*q != '"' && *q != '\'') continue;
      char *end = strchr(q + 1, *q);
      if (!end) break;
      *end = 0;
      char *pattern = fx_ffi_join(dir, q + 1);
      glob(pattern, g->gl_pathc ? GLOB_APPEND : 0, NULL, g);
      free(pattern);
      q = end;
    }
    if (*q == ']') break;
  }
  free(line);
  fclose(f);
}

/* h with the .c and .h files under dir, whatever their order in it */
static uint64_t fx_ffi_package_hash(uint64_t h, const char *dir) {
  DIR *d = opendir(dir);
  uint64_t sum = 0;
  struct dirent *e;
  while (d && (e = readdir(d))) {
    if (e->d_name[0] == '.') continue;
    char *path = fx_ffi_join(dir, e->d_name);
    struct stat st;
    size_t n = strlen(path);
    if (!lstat(path, &st)) {
      if (S_ISDIR(st.st_mode)) sum += fx_ffi_package_hash(h, path);
      else if (n > 2 && path[n - 2] == '.' && (path[n - 1] == 'c' || path[n - 1] == 'h')) {
#ifdef __APPLE__
        const long nsec = st.st_mtimespec.tv_nsec;
#else
        const long nsec = st.st_mtim.tv_nsec;
#endif
        sum += fx_fnv64(fx_fnv64(h, path), sp_sprintf("%lld %lld.%09ld", (long long)st.st_size, (long long)st.st_mtime, nsec));
      }
    }
    free(path);
  }
  if (d) closedir(d);
  return h ^ sum;
}

/* Whether the file i of g is one of those before it, as with `"one.c", "*.c"`. */
static int fx_ffi_source_again(const glob_t *g, size_t i) {
  struct stat a, b;
  if (stat(g->gl_pathv[i], &a)) return 0;
  for (size_t j = 0; j < i; j++)
    if (!stat(g->gl_pathv[j], &b) && a.st_dev == b.st_dev && a.st_ino == b.st_ino) return 1;
  return 0;
}

/* Runs cmd with its output in log. */
static int fx_ffi_run(const char *cmd, const char *log) {
  FxBuf b = { 0 };
  fx_buf_add(&b, "{ ");
  fx_buf_add(&b, cmd);
  fx_buf_add(&b, "\n} > ");
  fx_buf_add_quoted(&b, log);
  fx_buf_add(&b, " 2>&1");
  int st = system(b.p);
  free(b.p);
  return st == 0;
}

/* Compiles the package in dir and opens the object. Answers 1 when it opened. */
static int fx_ffi_package_build(const char *dir) {
  glob_t g = { 0 };
  fx_ffi_package_sources(dir, &g);
  if (!g.gl_pathc) {
    globfree(&g);
    return 0;
  }
  int ok = 0;
  char *cc = fx_kit_value("cc"), *cflags = fx_kit_value("cflags"), *cache = NULL;
  if (!cc || !*cc || !cflags) fx_ffi_source_fail(strdup(sp_sprintf("no C compiler in the kit %s to compile %s", FX_KIT_CONF, dir)));
  else cache = fx_ffi_source_dir();
  if (cache) {
    FxBuf cmd = { 0 };
    fx_buf_add(&cmd, cc);
    fx_buf_add(&cmd, " -I");
    fx_buf_add_quoted(&cmd, dir);
    fx_buf_add(&cmd, " ");
    fx_buf_add(&cmd, cflags);
    fx_buf_add(&cmd, " -fPIC -ftls-model=global-dynamic");
    uint64_t h = fx_fnv64(14695981039346656037ULL, cmd.p);
#ifdef FX_SPINEL_REV
    h = fx_fnv64(h, FX_SPINEL_REV);
#endif
    for (size_t i = 0; i < g.gl_pathc; i++) h = fx_fnv64(h, g.gl_pathv[i]);
    h = fx_ffi_package_hash(h, dir);
    char *base = strdup(sp_sprintf("%s/%016llx", cache, (unsigned long long)h));
    char *so = strdup(sp_sprintf("%s.so", base)), *log = strdup(sp_sprintf("%s.log", base));
    if (access(so, R_OK)) {
      char *tmp = strdup(sp_sprintf("%s.%d.so", base, (int)getpid()));
      FxBuf all = { 0 }, link = { 0 }, rm = { 0 };
      fx_buf_add(&link, cc);
      fx_buf_add(&link, " -shared -o ");
      fx_buf_add_quoted(&link, tmp);
#ifdef __APPLE__
      fx_buf_add(&link, " -undefined dynamic_lookup");
#endif
      /* eight compilers at a time; the link fails when an object is not there */
      for (size_t i = 0; i < g.gl_pathc; i++) {
        if (fx_ffi_source_again(&g, i)) continue;
        char *o = strdup(sp_sprintf("%s.%d.%d.o", base, (int)getpid(), (int)i));
        fx_buf_add(&all, cmd.p);
        fx_buf_add(&all, " -c ");
        fx_buf_add_quoted(&all, g.gl_pathv[i]);
        fx_buf_add(&all, " -o ");
        fx_buf_add_quoted(&all, o);
        fx_buf_add(&all, i % 8 == 7 ? " & wait\n" : " &\n");
        fx_buf_add(&link, " ");
        fx_buf_add_quoted(&link, o);
        fx_buf_add(&rm, " ");
        fx_buf_add_quoted(&rm, o);
        free(o);
      }
      fx_buf_add(&all, "wait\n");
      fx_buf_add(&all, link.p);
      fx_buf_add(&all, "\nst=$?\nrm -f");
      fx_buf_add(&all, rm.p);
      fx_buf_add(&all, "\n(exit $st)");
      if (fx_ffi_run(all.p, log) && !rename(tmp, so)) unlink(log);
      else {
        unlink(tmp);
        fx_ffi_source_fail(strdup(sp_sprintf("the C of %s did not compile: %s", dir, log)));
      }
      free(all.p), free(link.p), free(rm.p), free(tmp);
    }
    if (!access(so, R_OK)) {
      if (dlopen(so, RTLD_NOW | RTLD_GLOBAL)) ok = 1;
      else fx_ffi_source_fail(strdup(sp_sprintf("could not open %s: %s", so, dlerror())));
    }
    free(cmd.p), free(base), free(so), free(log), free(cache);
  }
  free(cc), free(cflags);
  globfree(&g);
  if (ok) fx_ffi_source_fail(NULL);
  return ok;
}
#endif

/* Compiles the packages that wait. Answers 1 when an object opened. */
static int fx_ffi_packages_build(void) {
  int ok = 0;
  for (FxFfiPackage *p = fx_ffi_packages; p; p = p->next) {
    if (p->built) continue;
    p->built = 1;
#if defined(FX_KIT_CONF) && !defined(_WIN32)
    ok |= fx_ffi_package_build(p->dir);
#elif defined(_WIN32)
    fx_ffi_source_fail(strdup("Fluxpinel on Windows does not compile the C of a package at run time"));
#else
    fx_ffi_source_fail(strdup("this binary has no kit to compile the C of a package"));
#endif
  }
  return ok;
}

/* dlsym, after the fragments and the packages that wait are compiled when
   the symbol is not there yet */
static void *fx_ffi_find(const char *name) {
  void *fn = dlsym(RTLD_DEFAULT, name);
  if (!fn && fx_ffi_sources && fx_ffi_sources_build()) fn = dlsym(RTLD_DEFAULT, name);
  if (!fn && fx_ffi_packages_build()) fn = dlsym(RTLD_DEFAULT, name);
  return fn;
}

/* the message of a function that is not there */
static const char *fx_ffi_missing(const char *what, const char *name) {
  if (fx_ffi_source_problem) return sp_sprintf("%s %s not found (%s)", what, name, fx_ffi_source_problem);
  return sp_sprintf("%s %s not found", what, name);
}

static FxFfi *fx_ffi_new(int kind) {
  FxFfi *x = calloc(1, sizeof *x);
  x->kind = kind;
  return x;
}

static void fx_ffi_define(FxClass *k, const char *name, FxFfi *x) {
  FxMethod *m = fx_method_new(FX_M_FFI, sp_sym_intern(name), NULL, 0, k);
  m->ffi = x;
  fx_define_method(k, m, 1);
}

/* ffi_read_u32 and its kin: the width and the sign of the suffix. */
static int fx_ffi_width(const char *suffix, int *width, int *sign) {
  if (!strcmp(suffix, "ptr")) { *width = 0; *sign = 0; return 1; }
  if ((suffix[0] != 'u' && suffix[0] != 'i') || !suffix[1]) return 0;
  int bits = atoi(suffix + 1);
  if (bits != 8 && bits != 16 && bits != 32 && bits != 64) return 0;
  *width = bits / 8;
  *sign = suffix[0] == 'i';
  return 1;
}

/* ---- native classes ----
   A package binds a C struct as a class (native_struct). Its C functions
   make an instance (native_new, given the class id first) and answer its
   methods (native_method, given the struct first). The struct starts with
   the class id, so an instance is an object of the class for the dispatch
   of Fluxpinel. The bindings of one name form one method (FX_FFI_NATIVE),
   and a call takes the binding that fits its arguments. */

/* The class that the declarations after native_struct bind. */
static FxClass *fx_native_cur;

/* The class of native_struct "A::B": the path from Object. A missing
   segment is made, a module but for the last. */
static FxClass *fx_native_class(const char *path) {
  FxClass *scope = L.object;
  for (const char *p = path;;) {
    const char *sep = strstr(p, "::");
    size_t n = sep ? (size_t)(sep - p) : strlen(p);
    sp_sym s = fx_sym_intern_n(p, n);
    sp_RbVal v;
    FxClass *c = NULL;
    if (fx_const_scoped(scope, s, &v) && !(c = fx_class_value(v)))
      sp_raise_cls("TypeError", sp_sprintf("%.*s is not a class/module", (int)n, p));
    if (!c) {
      const char *full = scope == L.object ? sp_sprintf("%.*s", (int)n, p)
                                           : sp_sprintf("%s::%.*s", scope->name, (int)n, p);
      c = fx_class_new(fx_name_dup(full), sep != NULL, sep ? NULL : L.object, scope);
      fx_const_set(scope, s, fx_class_box(c));
    }
    if (!sep) return c;
    scope = c;
    p = sep + 2;
  }
}

/* A binding of native_new [specs], "csym" (ctor), its in-place _init twin
   for subclass super in initialize (init), or native_method :name, [specs],
   ret, "csym". A trailing :rest takes every further argument: the C
   function gets their count and an sp_RbVal array. */
static FxFfi *fx_native_binding(int ctor, int init, sp_RbVal specs, sp_RbVal ret, const char *csym) {
  FxFfi *x = fx_ffi_new(FX_FFI_FUNC);
  x->native = 1;
  x->ctor = ctor;
  x->init = init;
  x->name = strdup(csym);
  int n = (int)sp_poly_length(specs);
  sp_RbVal last = n ? sp_poly_arr_get(specs, n - 1) : sp_box_nil();
  x->rest = last.tag == SP_TAG_SYM && !strcmp(sp_sym_to_s((sp_sym)last.v.i), "rest");
  x->nargs = n - x->rest;
  int lead = init ? 2 : 1;   /* ctor: cls_id; init: self, cls_id; method: self */
  int nc = lead + x->nargs + 2 * x->rest;
  x->args = calloc((size_t)x->nargs + 1, sizeof *x->args);
  x->atypes = calloc((size_t)nc + 1, sizeof *x->atypes);
  if (ctor) {
    x->atypes[0] = &ffi_type_sint64;
  } else if (init) {
    x->atypes[0] = &ffi_type_pointer;
    x->atypes[1] = &ffi_type_sint64;
  } else {
    x->atypes[0] = &ffi_type_pointer;
  }
  for (int i = 0; i < x->nargs; i++) {
    x->args[i] = fx_native_type(sp_poly_arr_get(specs, i));
    x->atypes[lead + i] = fx_ffi_ctype(x->args[i]);
  }
  if (x->rest) {
    x->atypes[lead + x->nargs] = &ffi_type_sint64;
    x->atypes[lead + x->nargs + 1] = &ffi_type_pointer;
  }
  x->ret = ctor ? FX_FT_PTR : init ? FX_FT_VOID : fx_native_type(ret);
  ffi_type *rt = x->ret == FX_FT_SELF ? &ffi_type_pointer : fx_ffi_ctype(x->ret);
  if (ffi_prep_cif(&x->cif, FFI_DEFAULT_ABI, (unsigned)nc, rt, x->atypes) != FFI_OK)
    sp_raise_cls("ArgumentError", sp_sprintf("%s: no call interface for its types", csym));
  return x;
}

/* Adds a binding to the method of its name: an instance method, or the
   singleton new for a constructor. */
static void fx_native_add(FxClass *k, sp_sym name, FxFfi *b) {
  FxMethodTable *t = b->ctor ? &k->smethods : &k->methods;
  FxMethod *m = fx_table_get(t, name);
  FxFfi *set = m && m->kind == FX_M_FFI && m->ffi->kind == FX_FFI_NATIVE && m->ffi->cls == k ? m->ffi : NULL;
  if (!set) {
    set = fx_ffi_new(FX_FFI_NATIVE);
    set->ctor = b->ctor;
    set->init = b->init;
    set->mname = name;
    set->cls = k;
    m = fx_method_new(FX_M_FFI, name, NULL, 0, k);
    m->ffi = set;
    if (b->ctor) k->native_ctor = set;
    fx_define_method(k, m, b->ctor);
  }
  set->overloads = realloc(set->overloads, sizeof *set->overloads * (size_t)(set->noverloads + 1));
  set->overloads[set->noverloads++] = b;
}

/* native_struct, native_new, native_method and their kin. Answers 1 when
   it handles the call. */
static int fx_native_decl(const char *name, int argc, sp_RbVal *argv) {
  if (FX_IS("native_struct") && argc >= 1 && fx_is_string(argv[0])) {
    /* one argument: the class that a .share.rb declares for */
    fx_native_cur = fx_native_class(sp_poly_recv_s(argv[0], name));
    fx_native_cur->native = 1;
    return 1;
  }
  if (FX_IS("native_subclass")) {
    if (fx_native_cur) fx_native_cur->native_sub = 1;
    return 1;
  }
  /* the share declarations matter only to the analysis of spinel */
  if (FX_IS("native_share")) return 1;
  if (!fx_native_cur) return 0;
  if (FX_IS("native_new") && argc == 2 && fx_is_array(argv[0]) && fx_is_string(argv[1])) {
    const char *csym = sp_poly_recv_s(argv[1], name);
    fx_native_add(fx_native_cur, sp_sym_intern("new"),
                    fx_native_binding(1, 0, argv[0], sp_box_nil(), csym));
    if (fx_native_cur->native_sub) {
      const char *p = strstr(csym, "_new");
      if (p) {
        const char *isym = sp_sprintf("%.*s_init%s", (int)(p - csym), csym, p + 4);
        fx_native_add(fx_native_cur, sp_sym_intern("initialize"),
                        fx_native_binding(0, 1, argv[0], sp_box_nil(), isym));
      }
    }
    return 1;
  }
  if (FX_IS("native_method") && argc == 4 && argv[0].tag == SP_TAG_SYM && fx_is_array(argv[1]) &&
      fx_is_string(argv[3])) {
    fx_native_add(fx_native_cur, (sp_sym)argv[0].v.i,
                    fx_native_binding(0, 0, argv[1], argv[2], sp_poly_recv_s(argv[3], name)));
    return 1;
  }
  return 0;
}

/* The declarations of a module body. Answers 1 and sets *out when it
   handles the call. */
static int fx_ffi_class(FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (strncmp(name, "ffi_", 4) && strncmp(name, "native_", 7)) return 0;
  *out = sp_box_nil();
  if (FX_IS("ffi_func") || FX_IS("native_func") || FX_IS("native_struct")) fx_ffi_package_note();
  if (FX_IS("ffi_lib")) {
    for (int i = 0; i < argc; i++) fx_ffi_open(sp_poly_recv_s(argv[i], name));
    return 1;
  }
  /* what the build of spinel reads: the flags of the C compiler, and the
     objects of a package, which the Makefile links into Fluxpinel */
  if (FX_IS("ffi_cflags")) {
    for (int i = 0; i < argc; i++) fx_ffi_cflags_add(sp_poly_recv_s(argv[i], name));
    return 1;
  }
  if (FX_IS("native_lib") || FX_IS("native_obj") || FX_IS("native_obj_reflect"))
    return 1;
  if (FX_IS("ffi_const") && argc == 2 && argv[0].tag == SP_TAG_SYM) {
    fx_const_set(k, (sp_sym)argv[0].v.i, argv[1]);
    return 1;
  }
  /* ffi_func :csym, [types], ret and native_func :name, [types], ret, "csym" */
  int native = FX_IS("native_func");
  if ((native || FX_IS("ffi_func")) && argc >= 3 && argv[0].tag == SP_TAG_SYM && fx_is_array(argv[1])) {
    if (native ? argc != 4 || !fx_is_string(argv[3]) : argc == 4 && !fx_is_kwhash(argv[3]))
      return 0;   /* the blocking: of ffi_func has no effect on one worker */
    int offload = 0;
    if (!native && argc == 4) {
      sp_PolyPolyHash *kw = sp_poly_as_poly_poly_hash(argv[3]);
      sp_RbVal ok = sp_box_sym(sp_sym_intern("offload"));
      offload = sp_PolyPolyHash_has_key(kw, ok) && sp_PolyPolyHash_get(kw, ok).tag == SP_TAG_BOOL &&
                sp_PolyPolyHash_get(kw, ok).v.b;
    }
    FxFfiType (*type)(sp_RbVal) = native ? fx_native_type : fx_ffi_type;
    FxFfi *x = fx_ffi_new(FX_FFI_FUNC);
    x->native = native;
    x->offload = offload;
    x->name = native ? strdup(sp_poly_recv_s(argv[3], name)) : sp_sym_to_s((sp_sym)argv[0].v.i);
    x->nargs = (int)sp_poly_length(argv[1]);
    x->args = calloc((size_t)x->nargs + 1, sizeof *x->args);
    x->cbs = calloc((size_t)x->nargs + 1, sizeof *x->cbs);
    x->atypes = calloc((size_t)x->nargs + 1, sizeof *x->atypes);
    for (int i = 0; i < x->nargs; i++) {
      sp_RbVal t = sp_poly_arr_get(argv[1], i);
      if (t.tag == SP_TAG_SYM && !strcmp(sp_sym_to_s((sp_sym)t.v.i), "..."))
        fx_gap("a variadic FFI function");
      /* a type of ffi_callback of this module */
      FxFfiCallback *cb = !native && t.tag == SP_TAG_SYM ? fx_ffi_callback_find(k, sp_sym_to_s((sp_sym)t.v.i)) : NULL;
      x->cbs[i] = cb;
      x->args[i] = cb ? FX_FT_CALLBACK : type(t);
      x->atypes[i] = fx_ffi_ctype(x->args[i]);
    }
    x->ret = type(argv[2]);
    if (ffi_prep_cif(&x->cif, FFI_DEFAULT_ABI, (unsigned)x->nargs, fx_ffi_ctype(x->ret), x->atypes) != FFI_OK)
      sp_raise_cls("ArgumentError", sp_sprintf("%s :%s: no call interface for its types", name, x->name));
    /* a native function is in the link: found now, so that no dlsym runs
       at its first call. A dlsym then would free the text of dlerror()
       that the ffi package keeps between its dlopen and its dlerror. */
    if (native) x->fn = dlsym(RTLD_DEFAULT, x->name);
    fx_ffi_define(k, sp_sym_to_s((sp_sym)argv[0].v.i), x);
    *out = argv[0];
    return 1;
  }
  if (FX_IS("ffi_buffer") && argc == 2 && argv[0].tag == SP_TAG_SYM && argv[1].tag == SP_TAG_INT) {
    FxFfi *x = fx_ffi_new(FX_FFI_BUFFER);
    x->buf = calloc(1, argv[1].v.i > 0 ? (size_t)argv[1].v.i : 1);
    fx_ffi_define(k, sp_sym_to_s((sp_sym)argv[0].v.i), x);
    *out = argv[0];
    return 1;
  }
  int write = !strncmp(name, "ffi_write_", 10);
  if ((write || !strncmp(name, "ffi_read_", 9)) && argc == 2 && argv[0].tag == SP_TAG_SYM &&
      argv[1].tag == SP_TAG_INT) {
    FxFfi *x = fx_ffi_new(write ? FX_FFI_WRITE : FX_FFI_READ);
    if (!fx_ffi_width(name + (write ? 10 : 9), &x->width, &x->sign))
      sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for module %s", name, k->name));
    x->offset = (long)argv[1].v.i;
    fx_ffi_define(k, sp_sym_to_s((sp_sym)argv[0].v.i), x);
    *out = argv[0];
    return 1;
  }
  /* ffi_callback :name, [types], ret: a type for the arguments of the
     ffi_funcs of this module. A trailing package_only: has no effect here:
     it tells spinel which offload: true to refuse at compile time. */
  if (FX_IS("ffi_callback") && (argc == 3 || (argc == 4 && fx_is_kwhash(argv[3]))) && argv[0].tag == SP_TAG_SYM &&
      fx_is_array(argv[1])) {
    FxFfiCallback *cb = calloc(1, sizeof *cb);
    cb->k = k;
    cb->name = sp_sym_to_s((sp_sym)argv[0].v.i);
    cb->nargs = (int)sp_poly_length(argv[1]);
    cb->args = calloc((size_t)cb->nargs + 1, sizeof *cb->args);
    cb->atypes = calloc((size_t)cb->nargs + 1, sizeof *cb->atypes);
    for (int i = 0; i < cb->nargs; i++) {
      cb->args[i] = fx_ffi_type(sp_poly_arr_get(argv[1], i));
      cb->atypes[i] = fx_ffi_ctype(cb->args[i]);
    }
    cb->ret = fx_ffi_type(argv[2]);
    if (ffi_prep_cif(&cb->cif, FFI_DEFAULT_ABI, (unsigned)cb->nargs, fx_ffi_ctype(cb->ret), cb->atypes) != FFI_OK)
      sp_raise_cls("ArgumentError", sp_sprintf("ffi_callback :%s: no call interface for its types", cb->name));
    cb->next = fx_ffi_callbacks;
    fx_ffi_callbacks = cb;
    *out = argv[0];
    return 1;
  }
  /* ffi_source "C": kept until a call needs it (fx_ffi_sources_build) */
  if (FX_IS("ffi_source")) {
    if (argc == 1 && fx_is_string(argv[0])) fx_ffi_source_add(k->name, sp_poly_recv_s(argv[0], name));
    return 1;
  }
  if (fx_native_decl(name, argc, argv)) return 1;
  if (FX_IS("ffi_struct") || FX_IS("native_new") || FX_IS("native_method")) fx_gap(sp_sprintf("%s", name));
  return 0;
}

/* The integer that an argument of an integer type passes. */
static int64_t fx_ffi_int(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  if (v.tag == SP_TAG_FLT) return (int64_t)v.v.f;   /* truncates, as NUM2LONG does */
  if (v.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer",
                                       v.tag == SP_TAG_BOOL ? (v.v.b ? "true" : "false") : sp_poly_class_name(v)));
}

/* One argument as libffi reads it. A slot is wide enough for any of them;
   an array argument keeps its C copy in *heap until the call ends. */
typedef union {
  int8_t i8;
  uint8_t u8;
  int16_t i16;
  uint16_t u16;
  int32_t i32;
  uint32_t u32;
  int64_t i64;
  uint64_t u64;
  long l;
  unsigned long ul;
  float f;
  double d;
  const void *p;
  bool b;
  sp_RbVal v;
} FxFfiSlot;

/* The String that a :string argument of native_func passes. */
static const char *fx_native_str(sp_RbVal v) {
  if (!fx_is_string(v))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String",
                                         v.tag == SP_TAG_NIL ? "nil" : sp_poly_class_name(v)));
  return sp_poly_recv_s(v, "native_func");
}

static void fx_ffi_arg(FxFfiType t, sp_RbVal v, FxFfiSlot *s, void **heap) {
  switch (t) {
  case FX_FT_INT: case FX_FT_INT32: s->i32 = (int32_t)fx_ffi_int(v); break;
  case FX_FT_UINT32: s->u32 = (uint32_t)fx_ffi_int(v); break;
  case FX_FT_INT16: s->i16 = (int16_t)fx_ffi_int(v); break;
  case FX_FT_UINT16: s->u16 = (uint16_t)fx_ffi_int(v); break;
  case FX_FT_INT8: s->i8 = (int8_t)fx_ffi_int(v); break;
  case FX_FT_UINT8: s->u8 = (uint8_t)fx_ffi_int(v); break;
  case FX_FT_LONG: s->l = (long)fx_ffi_int(v); break;
  case FX_FT_SIZE_T: s->ul = (unsigned long)fx_ffi_int(v); break;
  case FX_FT_INT64: s->i64 = fx_ffi_int(v); break;
  case FX_FT_UINT64: s->u64 = (uint64_t)fx_ffi_int(v); break;
  case FX_FT_BOOL: s->i32 = sp_poly_truthy(v) ? 1 : 0; break;
  case FX_FT_FLOAT: s->f = (float)sp_poly_to_f(v); break;
  case FX_FT_DOUBLE: s->d = sp_poly_to_f(v); break;
  case FX_FT_STR: case FX_FT_BINSTR:
    if (v.tag == SP_TAG_NIL) { s->p = NULL; break; }
    if (!fx_is_string(v))
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", sp_poly_class_name(v)));
    s->p = sp_poly_recv_s(v, "ffi");
    break;
  case FX_FT_PTR: s->p = fx_ptr_arg(v); break;
  case FX_FT_ANY: s->v = v; break;
  case FX_FT_RTSTR: s->p = fx_native_str(v); break;
  case FX_FT_NRTSTR: s->p = v.tag == SP_TAG_NIL ? NULL : fx_native_str(v); break;
  case FX_FT_SPINT: s->i64 = fx_ffi_int(v); break;
  case FX_FT_SPBOOL: s->b = sp_poly_truthy(v); break;
  case FX_FT_TEXT: s->p = fx_native_str(v); break;   /* the caller took #to_s of a non-String */
  case FX_FT_REGEXP:
    if (!fx_is_regexp(v))
      sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Regexp)", sp_poly_class_name(v)));
    s->p = v.v.p;
    break;
  case FX_FT_INT_ARRAY: case FX_FT_FLOAT_ARRAY: {
    if (!fx_is_array(v)) sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array",
                                                                sp_poly_class_name(v)));
    sp_int n = sp_poly_length(v);
    /* the elements in C order; the C side reads them during the call only */
    if (t == FX_FT_INT_ARRAY) {
      int64_t *a = malloc(sizeof *a * (size_t)(n ? n : 1));
      for (sp_int i = 0; i < n; i++) a[i] = fx_ffi_int(sp_poly_arr_get(v, i));
      *heap = a;
    } else {
      double *a = malloc(sizeof *a * (size_t)(n ? n : 1));
      for (sp_int i = 0; i < n; i++) a[i] = sp_poly_to_f(sp_poly_arr_get(v, i));
      *heap = a;
    }
    s->p = *heap;
    break;
  }
  default: s->p = NULL; break;
  }
}

/* The value of a return of type t, which libffi wrote into r. */
static sp_RbVal fx_ffi_ret(FxFfiType t, const void *r) {
  const ffi_arg w = *(const ffi_arg *)r;
  switch (t) {
  case FX_FT_INT: case FX_FT_INT32: return sp_box_int((int32_t)w);
  case FX_FT_UINT32: return sp_box_int((uint32_t)w);
  case FX_FT_INT16: return sp_box_int((int16_t)w);
  case FX_FT_UINT16: return sp_box_int((uint16_t)w);
  case FX_FT_INT8: return sp_box_int((int8_t)w);
  case FX_FT_UINT8: return sp_box_int((uint8_t)w);
  case FX_FT_LONG: case FX_FT_INT64: return sp_box_int((int64_t)w);
  case FX_FT_SIZE_T: case FX_FT_UINT64: return sp_box_int((sp_int)(uint64_t)w);
  case FX_FT_BOOL: return sp_box_bool((int32_t)w != 0);
  case FX_FT_FLOAT: return sp_box_float(*(const float *)r);
  case FX_FT_DOUBLE: return sp_box_float(*(const double *)r);
  case FX_FT_STR: {
    const char *s = *(const char *const *)r;
    return s ? fx_new_string((const uint8_t *)s, strlen(s)) : sp_box_nil();
  }
  case FX_FT_BINSTR: {
    /* the callee set the byte count just before it returned; the String
       is binary, as spinel makes it */
    const char *s = *(const char *const *)r;
    return s ? sp_box_str_new(sp_str_as_binary(sp_str_from_bytes(s, (size_t)(sp_ffi_bin_len < 0 ? 0 : sp_ffi_bin_len))))
             : sp_box_nil();
  }
  case FX_FT_PTR: return fx_ptr_box(*(void *const *)r);
  case FX_FT_ANY: return *(const sp_RbVal *)r;
  case FX_FT_SPINT: return sp_box_int((sp_int)w);
  case FX_FT_SPBOOL: return sp_box_bool((uint8_t)w != 0);
  /* a String of the runtime, which the callee made */
  case FX_FT_RTSTR: case FX_FT_NRTSTR: return sp_box_str_new(*(const char *const *)r);
  case FX_FT_CSTR: return sp_box_str_new(sp_str_dup_external(*(const char *const *)r));
  case FX_FT_CBINSTR: {
    const char *s = *(const char *const *)r;
    return sp_box_str_new(sp_str_as_binary(sp_str_from_bytes(s, (size_t)(sp_ffi_bin_len < 0 ? 0 : sp_ffi_bin_len))));
  }
  default: return sp_box_nil();
  }
}

/* The value of a C argument of type t at p, for a callback. */
static sp_RbVal fx_ffi_c_value(FxFfiType t, const void *p) {
  switch (t) {
  case FX_FT_INT: case FX_FT_INT32: return sp_box_int(*(const int32_t *)p);
  case FX_FT_UINT32: return sp_box_int(*(const uint32_t *)p);
  case FX_FT_INT16: return sp_box_int(*(const int16_t *)p);
  case FX_FT_UINT16: return sp_box_int(*(const uint16_t *)p);
  case FX_FT_INT8: return sp_box_int(*(const int8_t *)p);
  case FX_FT_UINT8: return sp_box_int(*(const uint8_t *)p);
  case FX_FT_BOOL: return sp_box_bool(*(const int32_t *)p != 0);
  case FX_FT_LONG: return sp_box_int(*(const long *)p);
  case FX_FT_SIZE_T: return sp_box_int((sp_int) * (const unsigned long *)p);
  case FX_FT_INT64: return sp_box_int(*(const int64_t *)p);
  case FX_FT_UINT64: return sp_box_int((sp_int) * (const uint64_t *)p);
  case FX_FT_FLOAT: return sp_box_float(*(const float *)p);
  case FX_FT_DOUBLE: return sp_box_float(*(const double *)p);
  case FX_FT_STR: case FX_FT_BINSTR: {
    const char *s = *(const char *const *)p;
    return s ? fx_new_string((const uint8_t *)s, strlen(s)) : sp_box_nil();
  }
  default: return fx_ptr_box(*(void *const *)p);
  }
}

/* A Method or a Proc given for an argument of a type of ffi_callback, and
   the closure of libffi that calls it. C keeps the function pointer, so
   the closure and its value stay for the run. */
typedef struct FxFfiClosure {
  const FxFfiCallback *cb;
  sp_RbVal fn;
  struct FxFfiClosure *next;
} FxFfiClosure;

/* The closures made so far: the mark hook (fx_hook_mark) marks their
   values, as a root pushed inside a call would be popped with its scope. */
static FxFfiClosure *fx_ffi_closures;

static void fx_ffi_mark(void) {
  for (const FxFfiClosure *c = fx_ffi_closures; c; c = c->next) sp_mark_rbval(c->fn);
}

/* The closure: the C arguments become values, the value answers call,
   and the result goes back as the return. The call takes the walker lock,
   as the ffi_call that led here gave it up. */
static void fx_ffi_closure_fn(ffi_cif *cif, void *ret, void **args, void *ud) {
  (void)cif;
  const FxFfiClosure *c = (const FxFfiClosure *)ud;
  const FxFfiCallback *cb = c->cb;
  sp_RbVal r = sp_box_nil();
  FX_HOOKED({
    SP_GC_SAVE();
    sp_RbVal argv[cb->nargs ? cb->nargs : 1];
    for (int i = 0; i < cb->nargs; i++) {
      argv[i] = sp_box_nil();
      _sp_gc_root_push((void **)((uintptr_t)&argv[i] | (uintptr_t)1));
    }
    for (int i = 0; i < cb->nargs; i++) argv[i] = fx_ffi_c_value(cb->args[i], args[i]);
    r = fx_send(c->fn, "call", cb->nargs, argv);
    if (cb->ret != FX_FT_VOID) {
      FxFfiSlot s;
      void *heap = NULL;
      fx_ffi_arg(cb->ret, r, &s, &heap);
      free(heap);
      switch (cb->ret) {
      case FX_FT_FLOAT: *(float *)ret = s.f; break;
      case FX_FT_DOUBLE: *(double *)ret = s.d; break;
      case FX_FT_BINSTR: {
        size_t len = s.p ? sp_str_byte_len((const char *)s.p) : 0;
        if (len > INT_MAX) sp_raise_cls("RangeError", "binary callback result too large");
        sp_ffi_bin_len = (int)len;
        *(void **)ret = (void *)s.p;
        break;
      }
      case FX_FT_PTR: case FX_FT_STR: *(void **)ret = (void *)s.p; break;
      /* libffi takes an integer narrower than ffi_arg widened to it */
      case FX_FT_INT: case FX_FT_INT32: case FX_FT_BOOL: *(ffi_arg *)ret = (ffi_arg)s.i32; break;
      case FX_FT_UINT32: *(ffi_arg *)ret = s.u32; break;
      case FX_FT_INT16: *(ffi_arg *)ret = (ffi_arg)s.i16; break;
      case FX_FT_UINT16: *(ffi_arg *)ret = s.u16; break;
      case FX_FT_INT8: *(ffi_arg *)ret = (ffi_arg)s.i8; break;
      case FX_FT_UINT8: *(ffi_arg *)ret = s.u8; break;
      default: *(ffi_arg *)ret = (ffi_arg)s.i64; break;
      }
    }
  });
}

static void *fx_ffi_closure(const FxFfiCallback *cb, sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return NULL;
  if (!fx_is_method_value(v) && !(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_PROC))
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Proc/Method for :%s)",
                                         sp_poly_class_name(v), cb->name));
  void *code;
  ffi_closure *cl = ffi_closure_alloc(sizeof *cl, &code);
  if (!cl) sp_raise_cls("NoMemoryError", "ffi_closure_alloc");
  FxFfiClosure *c = calloc(1, sizeof *c);
  c->cb = cb;
  c->fn = v;
  c->next = fx_ffi_closures;
  fx_ffi_closures = c;
  if (ffi_prep_closure_loc(cl, (ffi_cif *)&cb->cif, fx_ffi_closure_fn, c, code) != FFI_OK)
    sp_raise_cls("ArgumentError", sp_sprintf("ffi_callback :%s: no closure for its types", cb->name));
  return code;
}

typedef struct FxFfiOffload {
  FxFfi *x;
  void *ret;
  void **values;
  int bin_len;   /* sp_ffi_bin_len of the offload thread (thread-local) */
  int err;       /* its errno */
} FxFfiOffload;

static void fx_ffi_offload_run(void *arg) {
  FxFfiOffload *j = arg;
  sp_ffi_bin_len = 0;
  ffi_call(&j->x->cif, FFI_FN(j->x->fn), j->ret, j->values);
  j->bin_len = sp_ffi_bin_len;
  j->err = errno;
}

static sp_RbVal fx_ffi_call(FxFfi *x, int argc, sp_RbVal *argv) {
  /* AOT code passes the declared arguments of a native_func and drops the
     rest. The options of JSON.parse are no case here: the package reads
     them in Ruby (JSON::Parser) and gives the C parser its flags. */
  if (x->native && argc > x->nargs) argc = x->nargs;
  if (argc != x->nargs)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %d)", argc, x->nargs));
  if (!x->fn) {
    x->fn = fx_ffi_find(x->name);
    if (!x->fn) sp_raise_cls("NotImplementedError", fx_ffi_missing("FFI function", x->name));
  }
  FxFfiSlot slots[x->nargs ? x->nargs : 1];
  void *values[x->nargs ? x->nargs : 1];
  void *heap[x->nargs ? x->nargs : 1];
  for (int i = 0; i < x->nargs; i++) {
    heap[i] = NULL;
    if (x->args[i] == FX_FT_CALLBACK) slots[i].p = fx_ffi_closure(x->cbs[i], argv[i]);
    else fx_ffi_arg(x->args[i], argv[i], &slots[i], &heap[i]);
    values[i] = &slots[i];
  }
  union { ffi_arg w; float f; double d; void *p; sp_RbVal v; } r;
  sp_ffi_bin_len = 0;
  /* a C function can wait (a connect, a read of a socket): the walker lock
     is given up for the call */
  int callback = 0;
  for (int i = 0; i < x->nargs; i++) callback |= x->args[i] == FX_FT_CALLBACK;
  if (x->offload && !callback) {
    /* offload: true: the call runs on an offload OS thread and this green
       thread waits as for I/O, so the one worker serves the other threads.
       A callback cannot run Ruby there, so such a call stays in place. */
    FxFfiOffload job = { x, &r, values, 0, 0 };
    FX_UNLOCKED(sp_offload_call(fx_ffi_offload_run, &job));
    sp_ffi_bin_len = job.bin_len;   /* the callee set the offload thread's copies */
    errno = job.err;
  } else {
    FX_UNLOCKED(ffi_call(&x->cif, FFI_FN(x->fn), &r, values));
  }
  for (int i = 0; i < x->nargs; i++) free(heap[i]);
  return fx_ffi_ret(x->ret, &r);
}

/* Module.name(buf) of ffi_read_*, and Module.name(buf, v) of ffi_write_*. */
static sp_RbVal fx_ffi_field(FxFfi *x, int argc, sp_RbVal *argv) {
  int write = x->kind == FX_FFI_WRITE;
  if (argc != 1 + write)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %d)", argc, 1 + write));
  char *base = fx_ptr_arg(argv[0]);
  if (!base) sp_raise_cls("ArgumentError", "NULL pointer");
  char *at = base + x->offset;
  if (x->width == 0) {
    if (write) { void *p = fx_ptr_arg(argv[1]); memcpy(at, &p, sizeof p); return argv[1]; }
    void *p;
    memcpy(&p, at, sizeof p);
    return fx_ptr_box(p);
  }
  if (write) {
    int64_t v = fx_ffi_int(argv[1]);
    memcpy(at, &v, (size_t)x->width);   /* the low bytes, on a little-endian host */
    return argv[1];
  }
  uint64_t u = 0;
  memcpy(&u, at, (size_t)x->width);
  if (x->sign && x->width < 8 && (u >> (x->width * 8 - 1) & 1)) u |= ~(uint64_t)0 << (x->width * 8);
  return sp_box_int((sp_int)u);
}

/* Whether v is of the type t as is, with no conversion. */
static int fx_native_fits(FxFfiType t, sp_RbVal v) {
  switch (t) {
  case FX_FT_ANY: return 1;
  case FX_FT_RTSTR: case FX_FT_TEXT: return fx_is_string(v);
  case FX_FT_NRTSTR: return v.tag == SP_TAG_NIL || fx_is_string(v);
  case FX_FT_SPINT: return fx_is_integer(v);
  case FX_FT_DOUBLE: return v.tag == SP_TAG_FLT;
  case FX_FT_SPBOOL: return v.tag == SP_TAG_BOOL;
  case FX_FT_REGEXP: return fx_is_regexp(v);
  default: return 0;
  }
}

/* The binding of a native name that a call takes, as spinel picks it at
   compile time (comp_native_method_find_typed): of the bindings of the
   arity, the first that takes each argument as is, else the first of the
   arity, else one with a :rest that takes the count. NULL for none. */
static FxFfi *fx_native_pick(const FxFfi *set, int argc, const sp_RbVal *argv) {
  FxFfi *arity = NULL, *rest = NULL;
  for (int i = 0; i < set->noverloads; i++) {
    FxFfi *o = set->overloads[i];
    if (o->rest) {
      if (argc >= o->nargs && !rest) rest = o;
      continue;
    }
    if (o->nargs != argc) continue;
    int fits = 1;
    for (int a = 0; a < argc && fits; a++) fits = fx_native_fits(o->args[a], argv[a]);
    if (fits) return o;
    if (!arity) arity = o;
  }
  return arity ? arity : rest;
}

/* Allocates a blank instance of rc (a native_subclass class or its
   subclass) via the lowest-arity constructor of set, before a Ruby
   initialize runs or for Class#allocate. */
static sp_RbVal fx_native_alloc(const FxFfi *set, FxClass *rc) {
  FxFfi *x = NULL;
  for (int i = 0; i < set->noverloads; i++) {
    FxFfi *o = set->overloads[i];
    if (o->rest) continue;
    int ok = 1;
    for (int a = 0; a < o->nargs && ok; a++) {
      switch (o->args[a]) {
      case FX_FT_RTSTR: case FX_FT_NRTSTR: case FX_FT_TEXT:
      case FX_FT_SPINT: case FX_FT_SPBOOL: case FX_FT_DOUBLE:
      case FX_FT_ANY: case FX_FT_PTR: break;
      default: ok = 0; break;
      }
    }
    if (ok && (!x || o->nargs < x->nargs)) x = o;
  }
  if (!x) fx_gap(sp_sprintf("allocate of the native class %s", rc->name));
  if (!x->fn) {
    x->fn = fx_ffi_find(x->name);
    if (!x->fn) sp_raise_cls("NotImplementedError", fx_ffi_missing("native function", x->name));
  }
  int nc = 1 + x->nargs;
  FxFfiSlot slots[nc];
  void *values[nc];
  memset(slots, 0, sizeof slots);
  for (int i = 0; i < nc; i++) values[i] = &slots[i];
  slots[0].i64 = rc->inst_id;
  for (int i = 0; i < x->nargs; i++) {
    switch (x->args[i]) {
    case FX_FT_RTSTR: case FX_FT_TEXT: slots[1 + i].p = (void *)sp_str_empty; break;
    case FX_FT_NRTSTR: case FX_FT_PTR: slots[1 + i].p = NULL; break;
    case FX_FT_ANY: slots[1 + i].v = sp_box_nil(); break;
    default: break;
    }
  }
  union { ffi_arg w; float f; double d; void *p; sp_RbVal v; } r;
  sp_RbVal obj = sp_box_nil();
  FX_UNLOCKED_ROOT((ffi_call(&x->cif, FFI_FN(x->fn), &r, values), obj = sp_box_obj(r.p, (int)rc->inst_id)),
                   SP_GC_ROOT_RBVAL(obj));
  return obj;
}

static sp_RbVal fx_native_allocate(FxClass *k) {
  for (const FxClass *c = k; c; c = c->super)
    if (c->native_ctor) return fx_native_alloc((const FxFfi *)c->native_ctor, k);
  fx_gap(sp_sprintf("allocate of the native class %s", k->name));
}

/* A call of a native name: Name.new(...) for a constructor, Name#initialize
   for an in-place super from a subclass, or a method of the instance self. */
static sp_RbVal fx_native_call(const FxFfi *set, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  SP_GC_ROOT_RBVAL(self);
  FxClass *rc = set->ctor ? fx_class_value(self) : NULL;
  if (set->ctor) {
    if (rc != set->cls && !(set->cls->native_sub && rc && fx_class_inherits(rc, set->cls)))
      fx_gap(sp_sprintf("a subclass of the native class %s", set->cls->name));
    /* a Ruby initialize (on a subclass, or a reopened/prepended one) runs on
       a blank allocated struct and can take any arguments */
    if (fx_undef_hit(rc, sp_sym_intern("initialize")))
      sp_raise_cls("NoMethodError", sp_sprintf("undefined method 'initialize' for an instance of %s", rc->name));
    FxMethod *init = fx_find_method(rc, sp_sym_intern("initialize"));
    if (init && !(init->kind == FX_M_FFI && init->ffi->kind == FX_FFI_NATIVE && init->ffi->init &&
                  init->ffi->cls == set->cls)) {
      const void *kwp = L.kwhash;
      sp_RbVal obj = fx_native_alloc(set, rc);
      SP_GC_ROOT_RBVAL(obj);
      L.kwhash = kwp;
      fx_invoke_b(init, obj, argc, argv, blk);
      return obj;
    }
  } else {
    int ok = self.tag == SP_TAG_OBJ &&
             (self.cls_id == set->cls->inst_id ||
              (set->cls->native_sub && fx_class_inherits(fx_class_of(self), set->cls)));
    if (!ok) fx_gap(sp_sprintf("a subclass of the native class %s", set->cls->name));
  }
  /* clone(freeze: v) on a native class whose clone binds a 0-arg C copier */
  int is_clone = !set->ctor && !set->init && set->mname == sp_sym_intern("clone");
  int ckw = is_clone && argc == 1 && fx_is_hash(argv[0]) && argv[0].v.p == L.kwhash;
  sp_RbVal fz = ckw ? fx_clone_kwargs(argv[0]) : sp_box_nil();
  SP_GC_ROOT_RBVAL(fz);
  int pargc = ckw ? 0 : argc;
  FxFfi *x = fx_native_pick(set, pargc, argv);
  if (!x)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %d)", pargc,
                                             set->overloads[0]->nargs));
  if (!x->fn) {
    x->fn = fx_ffi_find(x->name);
    if (!x->fn) sp_raise_cls("NotImplementedError", fx_ffi_missing("native function", x->name));
  }
  /* a :text argument that is no String passes its #to_s, kept here */
  sp_PolyArray *keep = sp_PolyArray_new();
  SP_GC_ROOT(keep);
  int lead = set->init ? 2 : 1;
  int nc = lead + x->nargs + 2 * x->rest;
  FxFfiSlot slots[nc];
  void *values[nc];
  void *heap[nc];
  for (int i = 0; i < nc; i++) {
    heap[i] = NULL;
    values[i] = &slots[i];
  }
  if (set->ctor) {
    slots[0].i64 = rc->inst_id;
  } else if (set->init) {
    slots[0].p = self.v.p;
    slots[1].i64 = self.cls_id;
  } else {
    slots[0].p = self.v.p;
  }
  for (int i = 0; i < x->nargs; i++) {
    sp_RbVal v = argv[i];
    if (x->args[i] == FX_FT_TEXT && !fx_is_string(v)) {
      v = fx_send(v, "to_s", 0, NULL);
      sp_PolyArray_push(keep, v);
    }
    fx_ffi_arg(x->args[i], v, &slots[lead + i], &heap[lead + i]);
  }
  if (x->rest) {
    slots[lead + x->nargs].i64 = pargc - x->nargs;
    slots[lead + x->nargs + 1].p = argv + x->nargs;
  }
  union { ffi_arg w; float f; double d; void *p; sp_RbVal v; } r;
  sp_ffi_bin_len = 0;
  /* a C function can wait (a connect, a read of a socket): the walker lock
     is given up for the call */
  /* (a constructed or copied object is boxed and rooted before the lock is taken again) */
  sp_RbVal made = sp_box_nil();
  SP_GC_ROOT_RBVAL(made);
  if (set->ctor || (!set->init && x->ret == FX_FT_SELF)) {
    FX_UNLOCKED_ROOT((ffi_call(&x->cif, FFI_FN(x->fn), &r, values),
                      made = set->ctor ? sp_box_obj(r.p, (int)rc->inst_id)
                                       : !r.p || r.p == self.v.p ? self : sp_box_obj(r.p, self.cls_id)),
                     SP_GC_ROOT_RBVAL(made));
  } else {
    FX_UNLOCKED(ffi_call(&x->cif, FFI_FN(x->fn), &r, values));
  }
  for (int i = 0; i < nc; i++) free(heap[i]);
  if (set->ctor) return made;
  if (set->init) {
    /* an in-place init may store young references into an older receiver */
    sp_gc_wb(self.v.p);
    return self;
  }
  if (x->ret == FX_FT_SELF) {
    if (!r.p || r.p == self.v.p) return self;
    sp_RbVal res = made;
    sp_bivar_copy(self, res);
    if (is_clone) fx_singleton_copy(self, res);
    FxClass *lk = fx_lookup_class(res);
    const char *hook = is_clone ? "initialize_clone" : "initialize_dup";
    if (fx_find_method(lk, sp_sym_intern(hook))) {
      sp_RbVal av[2] = { self, ckw ? argv[0] : sp_box_nil() };
      if (fz.tag != SP_TAG_NIL) L.kwhash = argv[0].v.p;
      fx_send(res, hook, fz.tag != SP_TAG_NIL ? 2 : 1, av);
    } else if (fx_find_method(lk, sp_sym_intern("initialize_copy"))) {
      fx_send(res, "initialize_copy", 1, &self);
    }
    if (is_clone && (fz.tag == SP_TAG_NIL ? sp_gc_is_frozen(self.v.p) : fz.v.b)) sp_gc_freeze(res.v.p);
    return res;
  }
  return fx_ffi_ret(x->ret, &r);
}

static sp_RbVal fx_ffi_invoke(const FxFfi *cx, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  FxFfi *x = (FxFfi *)cx;
  switch (x->kind) {
  case FX_FFI_NATIVE: return fx_native_call(x, self, argc, argv, blk);
  case FX_FFI_FUNC: return fx_ffi_call(x, argc, argv);
  case FX_FFI_BUFFER:
    if (argc != 0) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
    return fx_ptr_box(x->buf);
  default: return fx_ffi_field(x, argc, argv);
  }
}

/* PBKDF2 (RFC 8018) over the HMAC of the runtime, for
   OpenSSL::KDF.pbkdf2_hmac (lib/fluxpinel/openssl.rb binds it with
   native_func). The openssl package of spinel has the loop in Ruby, which
   AOT compiles; under the walker 100,000 iterations take seconds. sha1 0
   is HMAC-SHA256 (32 bytes a block), another value HMAC-SHA1 (20). The
   caller checks iterations and length. The answer is a binary String. */
const char *sp_crypto_hmac_sha256_bin(const char *key, const char *msg);   /* lib/sp_crypto.h of spinel */
const char *sp_crypto_hmac_sha1_bin(const char *key, const char *msg);
__attribute__((used)) const char *fx_pbkdf2_hmac(const char *pass, const char *salt, sp_int iterations, sp_int length, sp_int sha1) {
  SP_GC_SAVE();
  SP_GC_ROOT_STR(pass);
  SP_GC_ROOT_STR(salt);
  const char *(*hmac)(const char *, const char *) = sha1 ? sp_crypto_hmac_sha1_bin : sp_crypto_hmac_sha256_bin;
  size_t hlen = sha1 ? 20 : 32, want = length > 0 ? (size_t)length : 0, have = 0, slen = sp_str_byte_len(salt);
  unsigned char *out = malloc(want + hlen), t[32], u[32];
  /* the message of the first round of a block: the salt and the number of
     the block, 4 bytes, the high byte first */
  char *first = malloc(slen + 4);
  const char *msg = NULL;
  SP_GC_ROOT_STR(msg);
  memcpy(first, salt, slen);
  for (uint32_t block = 1; have < want; block++) {
    first[slen] = (char)(block >> 24);
    first[slen + 1] = (char)(block >> 16);
    first[slen + 2] = (char)(block >> 8);
    first[slen + 3] = (char)block;
    msg = sp_str_from_bytes(first, slen + 4);
    /* the answer of the runtime is in a buffer of its thread, with no
       length: it is copied at once, before an allocation can let another
       thread of the program use the buffer, and the next round reads the
       copy as a String */
    memcpy(u, hmac(pass, msg), hlen);
    memcpy(t, u, hlen);
    for (sp_int i = 1; i < iterations; i++) {
      msg = sp_str_from_bytes((const char *)u, hlen);
      memcpy(u, hmac(pass, msg), hlen);
      for (size_t k = 0; k < hlen; k++) t[k] ^= u[k];
    }
    memcpy(out + have, t, hlen);
    have += hlen;
  }
  const char *r = sp_str_as_binary(sp_str_from_bytes((const char *)out, want));
  free(first);
  free(out);
  return r;
}

#else

struct FxFfi { int unused; };

static int fx_ffi_class(FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  (void)k, (void)argc, (void)argv, (void)out;
  if (!strncmp(name, "ffi_", 4) || !strncmp(name, "native_", 7))
    fx_gap(sp_sprintf("%s in a build with no FFI", name));
  return 0;
}

static sp_RbVal fx_ffi_invoke(const struct FxFfi *x, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  (void)x, (void)self, (void)argc, (void)argv, (void)blk;
  fx_gap("an FFI call in a build with no FFI");
}

static sp_RbVal fx_native_allocate(FxClass *k) {
  fx_gap(sp_sprintf("allocate of the native class %s in a build with no FFI", k->name));
}

/* no closure to mark */
static void fx_ffi_mark(void) {}

#endif

#undef FX_IS
