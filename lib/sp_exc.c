/* sp_exc.c -- cold sp_Exception ops (see sp_exc.h). 0 optcarrot uses. */
#include "sp_exc.h"
#include "sp_string.h"
#include "sp_array.h"   /* sp_StrArray: a backtrace, full_message and the raise point's frame */
#include <stdarg.h>
#include "sp_exc_ctx.h"
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include <unistd.h>   /* isatty: full_message highlights for a terminal */
#include "sp_compat.h"
#if defined(__NetBSD__)
#include <ucontext.h>   /* _UC_CLRSTACK, for leaving the signal stack */
#endif

/* (here, not in sp_poly_cold.c: the table is written on its first lookup,
   and sp_poly_cold.c holds no writable static, tools/poly_cold_check.rb) */
/* The class list's names by hash: sp_bcls_slot[h] is 1 + the index of the row
   whose name hashes to slot h (open addressing), 0 for an empty slot. Built on
   the first lookup from the rows that have an id, so it cannot drift from the
   list; a lookup is one hash of the name and, for a hit, one compare. */
/* the names are packed into one struct of exact-size char arrays and a row
   holds its name's offset there, so the table needs no load-time relocation
   and carries no padding (fixed-width name rows were ~6 KB, four times the
   names: that matters on a 64 KB-flash part) */
#define X(k, nm, id, flags) char k[sizeof(nm)];
struct sp_bcls_names_t { SP_BUILTIN_CLASSES(X) };
#undef X
#define X(k, nm, id, flags) nm,
static const struct sp_bcls_names_t sp_bcls_names = { SP_BUILTIN_CLASSES(X) };
#undef X
#define X(k, nm, id, flags) _Static_assert(offsetof(struct sp_bcls_names_t, k) <= 0xffff && (id) >= -32768 && (id) <= 32767, "widen sp_bcls_rows");
SP_BUILTIN_CLASSES(X)
#undef X
#define X(k, nm, id, flags) {offsetof(struct sp_bcls_names_t, k), id},
static const struct { unsigned short off; short id; } sp_bcls_rows[] = { SP_BUILTIN_CLASSES(X) };
#undef X
#define SP_BCLS_NAME(i) ((const char *)&sp_bcls_names + sp_bcls_rows[i].off)
#define SP_BCLS_NROWS ((int)(sizeof sp_bcls_rows / sizeof sp_bcls_rows[0]))
#define SP_BCLS_SLOTS 512   /* a power of two, over twice the rows */
_Static_assert(SP_BCLS_SLOTS >= 2 * (int)(sizeof sp_bcls_rows / sizeof sp_bcls_rows[0]), "raise SP_BCLS_SLOTS");
static unsigned char sp_bcls_slot[SP_BCLS_SLOTS];
static int sp_bcls_state;   /* 0 not built, 1 a thread is building it, 2 built */
static inline unsigned sp_bcls_hash(const char *n) {
  unsigned h = 2166136261u;
  for (; *n; n++) h = (h ^ (unsigned char)*n) * 16777619u;
  return h & (SP_BCLS_SLOTS - 1);
}
static void sp_bcls_build(void) {
  int none = 0;
  if (!SP_ATOMIC_CAS(&sp_bcls_state, &none, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
    while (SP_ATOMIC_LOAD(&sp_bcls_state, __ATOMIC_ACQUIRE) != 2) {}
    return;
  }
  for (int i = 0; i < SP_BCLS_NROWS; i++) {
    if (!sp_bcls_rows[i].id) continue;
    unsigned h = sp_bcls_hash(SP_BCLS_NAME(i));
    while (sp_bcls_slot[h]) h = (h + 1) & (SP_BCLS_SLOTS - 1);
    sp_bcls_slot[h] = (unsigned char)(i + 1);
  }
  SP_ATOMIC_STORE(&sp_bcls_state, 2, __ATOMIC_RELEASE);
}
int sp_builtin_class_id_of(const char *n) {
  if (SP_ATOMIC_LOAD(&sp_bcls_state, __ATOMIC_ACQUIRE) != 2) sp_bcls_build();
  for (unsigned h = sp_bcls_hash(n); sp_bcls_slot[h]; h = (h + 1) & (SP_BCLS_SLOTS - 1))
    if (!strcmp(n, SP_BCLS_NAME(sp_bcls_slot[h] - 1))) return sp_bcls_rows[sp_bcls_slot[h] - 1].id;
  return -1;
}
/* The table's own copy of builtin name n, one with no class id included (File::Constants), NULL for none */
const char *sp_builtin_class_name_of(const char *n) {
  for (int i = 0; i < SP_BCLS_NROWS; i++)
    if (!strcmp(n, SP_BCLS_NAME(i))) return SP_BCLS_NAME(i);
  return NULL;
}

/* Check if exception class name `raised` is the same as or a subclass of
   `target`, using both the built-in hierarchy and the user hierarchy callback. */
const char *const *(*sp_user_exc_modules_fn)(const char *) = 0;
int (*sp_user_exc_mod_match_fn)(const char *, const char *) = 0;

/* Errno::EWOULDBLOCK and Errno::EAGAIN are the same class in CRuby, as are the
   IO::EWOULDBLOCKWait* and IO::EAGAINWait* pairs; a name-keyed hierarchy has to
   fold them together or `rescue Errno::EWOULDBLOCK` would miss an EAGAIN. */
const char *sp_exc_canonical_name(const char *cls) {
  if (!cls || (cls[0] != 'E' && cls[0] != 'I')) return cls;
  if (!strcmp(cls, "Errno::EWOULDBLOCK")) return SPL("Errno::EAGAIN");
  if (!strcmp(cls, "IO::EWOULDBLOCKWaitReadable")) return SPL("IO::EAGAINWaitReadable");
  if (!strcmp(cls, "IO::EWOULDBLOCKWaitWritable")) return SPL("IO::EAGAINWaitWritable");
  return cls;
}

/* The builtin classes that include a module. Only the exception side needs
   this: class VALUES already walk the module-aware sp_class_ancestors. */
const char *const *sp_exc_modules_of_name(const char *cls) {
  if (!cls) return 0;
  static const char *const WAIT_R[] = { "IO::WaitReadable", 0 };
  static const char *const WAIT_W[] = { "IO::WaitWritable", 0 };
  if (!strcmp(cls, "IO::EAGAINWaitReadable") ||
      !strcmp(cls, "IO::EINPROGRESSWaitReadable")) return WAIT_R;
  if (!strcmp(cls, "IO::EAGAINWaitWritable") ||
      !strcmp(cls, "IO::EINPROGRESSWaitWritable")) return WAIT_W;
  return 0;
}

/* The builtin exception hierarchy, as {class, direct superclass} pairs: the
   one source of the name walk (sp_exc_parent_of_name, shared by
   Exception#is_a? and the by-name #superclass lookup, #3031) and of the id
   hierarchy below. */
static const char *const SP_EXC_HIER[][2] = {
  {"RuntimeError",          "StandardError"},
  {"ArgumentError",         "StandardError"},
  {"TypeError",             "StandardError"},
  {"NameError",             "StandardError"},
  {"NoMethodError",         "NameError"},
  {"IndexError",            "StandardError"},
  {"KeyError",              "IndexError"},
  {"RangeError",            "StandardError"},
  {"IOError",               "StandardError"},
  {"IO::TimeoutError",      "IOError"},
  /* the socket library's: a lookup that fails is the subclass */
  {"SocketError",           "StandardError"},
  {"Socket::ResolutionError", "SocketError"},
  {"EOFError",              "IOError"},
  {"ZeroDivisionError",     "StandardError"},
  {"NotImplementedError",   "ScriptError"},
  {"StopIteration",         "IndexError"},
  {"FloatDomainError",      "RangeError"},
  {"Math::DomainError",      "StandardError"},
  {"FrozenError",           "RuntimeError"},
  {"EncodingError",         "StandardError"},
  {"Encoding::UndefinedConversionError", "EncodingError"},
  {"Encoding::InvalidByteSequenceError", "EncodingError"},
  {"Encoding::CompatibilityError",       "EncodingError"},
  {"Encoding::ConverterNotFoundError",   "EncodingError"},
  /* a LoadError is a ScriptError: `rescue StandardError` and `rescue => e`
     let it through, as sp_exc_is_standard_error already said */
  {"LoadError",             "ScriptError"},
  {"RegexpError",           "StandardError"},
  {"StringScanner::Error",  "StandardError"},
  /* the json package raises these by name; NestingError is what a document
     too deep to serialize raises, and `rescue JSON::ParserError` catches it
     in CRuby because it is a ParserError */
  {"JSON::NestingError",    "JSON::ParserError"},
  /* the json package's errors descend from StandardError through JSONError, as
     CRuby's do: an explicit `rescue StandardError` and `is_a?(StandardError)` say so (#7797) */
  {"JSON::JSONError",       "StandardError"},
  {"JSON::ParserError",     "JSON::JSONError"},
  /* a Float JSON has no spelling for (Infinity, NaN) is refused with it */
  {"JSON::GeneratorError",  "JSON::JSONError"},
  /* IO::Buffer's errors (lib/sp_iobuffer.c raises them by name): all
     RuntimeError subclasses in CRuby, except MaskError < ArgumentError */
  {"IO::Buffer::AccessError",      "RuntimeError"},
  {"IO::Buffer::LockedError",      "RuntimeError"},
  {"IO::Buffer::AllocationError",  "RuntimeError"},
  {"IO::Buffer::InvalidatedError", "RuntimeError"},
  {"IO::Buffer::MaskError",        "ArgumentError"},
  {"FiberError",            "StandardError"},
  {"UncaughtThrowError",    "ArgumentError"},
  {"SyntaxError",           "ScriptError"},
  {"ScriptError",           "Exception"},
  {"StandardError",         "Exception"},
  {"SecurityError",         "Exception"},
  {"SignalException",       "Exception"},
  {"Interrupt",             "SignalException"},
  {"ThreadError",           "StandardError"},
  {"ClosedQueueError",      "StopIteration"},
  {"NoMatchingPatternError", "StandardError"},
  {"NoMatchingPatternKeyError", "NoMatchingPatternError"},
  {"LocalJumpError",        "StandardError"},   /* (#3025) */
  {"SystemExit",            "Exception"},
  {"SystemStackError",      "Exception"},
  {"NoMemoryError",         "Exception"},
  {"SystemCallError",       "StandardError"},
  /* The non-blocking readiness exceptions. Each is an Errno subclass that
     also includes IO::WaitReadable / IO::WaitWritable (see
     sp_exc_modules_of_name) -- the module is why a single-parent chain could
     not express them: WaitWritable is included by classes under two
     different Errno parents. */
  {"IO::EAGAINWaitReadable",      "Errno::EAGAIN"},
  {"IO::EAGAINWaitWritable",      "Errno::EAGAIN"},
  {"IO::EINPROGRESSWaitReadable", "Errno::EINPROGRESS"},
  {"IO::EINPROGRESSWaitWritable", "Errno::EINPROGRESS"},
  {NULL, NULL}
};

/* The same hierarchy by class id. sp_exc_parent_id[SP_EXC_IX(id)] is the id of the
   parent of the builtin exception class `id` (SP_BCLS_*), 0 for an id that is
   no exception class or whose parent has no id, the class's own id for
   Exception. Generated on first use from SP_EXC_HIER and the class list
   (sp_builtin_classes.h): every pair whose two ends both have an id. A chain
   through a class without an id stops at a 0 entry, which answers "not known"
   and sends the question to the name walk, so an id answer is never a guess. */
/* indexed by -id - SP_EXC_ID_LO: the class ids start at -100, so the tables
   hold only the span the ids use (half the RAM of indexing by -id) */
#define SP_EXC_ID_LO   SP_BUILTIN_CLASS_ID_LO
#define SP_EXC_ID_SPAN SP_BUILTIN_CLASS_ID_SPAN
#define X(k, n, id, flags) _Static_assert((id) == 0 || ((id) <= -SP_EXC_ID_LO && (id) > -SP_EXC_ID_LO - SP_EXC_ID_SPAN), "move SP_EXC_ID_LO or raise SP_EXC_ID_SPAN");
SP_BUILTIN_CLASSES(X)
#undef X
#define SP_EXC_IX(id) (-(id) - SP_EXC_ID_LO)
#define SP_EXC_IX_OK(id) ((id) <= -SP_EXC_ID_LO && SP_EXC_IX(id) < SP_EXC_ID_SPAN)
/* The name each builtin class id prints as, by the same ids: its row's, and
   for an id two rows share the later row's, the qualified form CRuby's #name
   answers (Thread::Mutex, not Mutex). C gives a later designated initializer
   of an element precedence over an earlier one, which picks that row; a row
   with no id writes the spare last element. A literal with its marker byte
   (SPL), as the collector expects of a name a root holds. */
#define SP_BUILTIN_CLASS_FLAGS
#include "sp_builtin_classes.h"
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winitializer-overrides"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"
#endif
static const char *const sp_bcls_id_name[SP_EXC_ID_SPAN + 1] = {
#define X(k, nm, id, flags) [(id) ? SP_EXC_IX(id) : SP_EXC_ID_SPAN] = (id) ? SPL(nm) : NULL,
  SP_BUILTIN_CLASSES(X)
#undef X
};
/* 1 for the id of a builtin module (BC_MODULE, the compiler's flag: see
   sp_builtin_classes.h), by the same ids; any other row writes the spare
   last element */
static const unsigned char sp_bcls_id_module[SP_EXC_ID_SPAN + 1] = {
#define X(k, nm, id, flags) [(id) && ((flags) & BC_MODULE) ? SP_EXC_IX(id) : SP_EXC_ID_SPAN] = 1,
  SP_BUILTIN_CLASSES(X)
#undef X
};
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
/* by row: 1 for a builtin module with no id, which a class value carries by name */
static const unsigned char sp_bcls_row_module[] = {
#define X(k, nm, id, flags) !(id) && ((flags) & BC_MODULE),
  SP_BUILTIN_CLASSES(X)
#undef X
};
const char *sp_builtin_class_to_s(sp_int id) {
  const char *n = SP_EXC_IX_OK(id) ? sp_bcls_id_name[SP_EXC_IX(id)] : NULL;
  return n ? n : sp_str_empty;
}
/* The id whose printed name is n (sp_builtin_class_to_s), SP_CLASS_NIL_ID for
   none: Thread::Mutex has one, Mutex none. The rows' names differ, so the
   row named n is the only candidate. */
sp_int sp_builtin_id_of_name(const char *n) {
  if (!n || !n[0]) return SP_CLASS_NIL_ID;
  int id = sp_builtin_class_id_of(n);
  return SP_EXC_IX_OK(id) && sp_bcls_id_name[SP_EXC_IX(id)] && !strcmp(sp_bcls_id_name[SP_EXC_IX(id)], n)
         ? id : SP_CLASS_NIL_ID;
}
/* Is c a builtin module (Comparable, Kernel, Math, ...), by its id or, for
   a module with none (GC, Process, ObjectSpace), by the name it carries?
   The generated sp_class_is_module_val answers the program's own classes and
   asks this for the rest. */
int sp_builtin_class_is_module(sp_Class c) {
  if (SP_EXC_IX_OK(c.cls_id) && sp_bcls_id_module[SP_EXC_IX(c.cls_id)]) return 1;
  if (c.cls_id < 0 && c.name)
    for (int i = 0; i < SP_BCLS_NROWS; i++)
      if (sp_bcls_row_module[i] && !strcmp(c.name, SP_BCLS_NAME(i))) return 1;
  return 0;
}
static short sp_exc_parent_id[SP_EXC_ID_SPAN];
/* The kept name (sp_exc_class_name) of each builtin exception class, by the
   same ids, filled on first use: a class name question about a builtin
   exception then costs a load, not a locked table walk. */
static const char *sp_exc_id_name[SP_EXC_ID_SPAN];
static int sp_exc_hier_state;   /* 0 not built, 1 a thread is building it, 2 built */
/* Built on the first question that reads it, so a program that never raises
   pays nothing at start; one thread builds, the others wait for it. */
static void sp_exc_id_hier_build(void) {
  int none = 0;
  if (!SP_ATOMIC_CAS(&sp_exc_hier_state, &none, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
    while (SP_ATOMIC_LOAD(&sp_exc_hier_state, __ATOMIC_ACQUIRE) != 2) {}
    return;
  }
  sp_exc_parent_id[SP_EXC_IX(SP_BCLS_EXCEPTION)] = SP_BCLS_EXCEPTION;
  for (int i = 0; SP_EXC_HIER[i][0]; i++) {
    int c = sp_builtin_class_id_of(SP_EXC_HIER[i][0]), p = sp_builtin_class_id_of(SP_EXC_HIER[i][1]);
    if (SP_EXC_IX_OK(c) && SP_EXC_IX_OK(p)) sp_exc_parent_id[SP_EXC_IX(c)] = (short)p;
  }
  SP_ATOMIC_STORE(&sp_exc_hier_state, 2, __ATOMIC_RELEASE);
}
static inline void sp_exc_id_hier(void) {
  if (SP_ATOMIC_LOAD(&sp_exc_hier_state, __ATOMIC_ACQUIRE) != 2) sp_exc_id_hier_build();
}
int sp_exc_id_is_a(int cid, int tid) {
  sp_exc_id_hier();
  if (!SP_EXC_IX_OK(tid) || !sp_exc_parent_id[SP_EXC_IX(tid)]) return -1;
  for (int depth = 0; depth < 30 && SP_EXC_IX_OK(cid); depth++) {
    int p = sp_exc_parent_id[SP_EXC_IX(cid)];
    if (!p) return -1;
    if (cid == tid) return 1;
    if (p == cid) return 0;
    cid = p;
  }
  return -1;
}
/* e's cls_id for its cls_name: the builtin exception class's id, 0 for any
   other name (a class of the program's, an Errno:: family member) */
static void sp_exc_set_cls_id(sp_Exception *e) {
  sp_exc_id_hier();
  int id = e->cls_name ? sp_builtin_class_id_of(e->cls_name) : -1;
  e->cls_id = SP_EXC_IX_OK(id) && sp_exc_parent_id[SP_EXC_IX(id)] ? id : 0;
}

/* Does `cls` itself, through any module it includes, answer to `target`? */
static int sp_exc_level_matches(const char *cls, const char *target) {
  if (!strcmp(cls, target)) return 1;
  const char *const *mods = sp_exc_modules_of_name(cls);
  if (!mods && sp_user_exc_modules_fn) mods = sp_user_exc_modules_fn(cls);
  for (int i = 0; mods && mods[i]; i++)
    if (!strcmp(mods[i], target)) return 1;
  if (sp_user_exc_mod_match_fn && sp_user_exc_mod_match_fn(cls, target)) return 1;
  return 0;
}

/* Class names are rodata by contract -- every caller passes a bare literal and
   sp_exc_gc_scan never marks them -- so they take no string root here or in
   the raise path. Rooting one had the collector read its marker byte, which
   for a bare literal is the byte before the object, an out-of-bounds read. */
int sp_exc_cls_matches(const char *raised, const char *target) {
  if (!raised || !target) return 0;
#ifdef SP_CEXT
  if (raised[0] == 'f' && !strcmp(raised, "fatal")) return 0; /* rb_fatal runs ensures, bypasses rescues */
#endif
  if (raised == target) return 1;
  if (raised[0] == 'E' || raised[0] == 'I') raised = sp_exc_canonical_name(raised);
  if (target[0] == 'E' || target[0] == 'I') target = sp_exc_canonical_name(target);
  if (!strcmp(raised, target)) return 1;
  /* O(1) builtin exception hierarchy check by class id; returns -1 for
     non-exception classes, modules (IO::WaitReadable/WaitWritable), or
     user classes/modules so the name/module walk below handles them. */
  int rid = sp_builtin_class_id_of(raised);
  if (SP_EXC_IX_OK(rid)) {
    int tid = sp_builtin_class_id_of(target);
    if (SP_EXC_IX_OK(tid)) {
      int r = sp_exc_id_is_a(rid, tid);
      if (r >= 0) return r;
    }
  }
  /* The builtin hierarchy lives in sp_exc_parent_of_name -- there used to be a
     second copy here, and the two drifted (Errno::* / SystemCallError reached
     only one of them, so `rescue SystemCallError` missed what #is_a? matched). */
  const char *cls = raised;
  /* (a class's ancestry ends: no depth to cap) */
  while (cls) {
    if (sp_exc_level_matches(cls, target)) return 1;
    const char *parent = NULL;
    /* user hierarchy first */
    if (sp_user_exc_parent_fn) parent = sp_user_exc_parent_fn(cls);
    if (!parent) parent = sp_exc_parent_of_name(cls);
    if (!parent) {
      if (!strcmp(target, "Exception") || !strcmp(target, "Object") || !strcmp(target, "BasicObject")) return 1;
      break;
    }
    cls = parent;
  }
  if (!strcmp(target, "Object") || !strcmp(target, "BasicObject") || !strcmp(target, "Kernel")) return 1;
  return 0;
}
/* Which of n class names `raised` reaches first going up its ancestry (the
   class itself first, then its user and builtin parents): the index of that
   name, or -1 when none is an ancestor. Picks the most-derived reopening of
   a builtin exception class that defines a method, the way Ruby's lookup
   does, whatever order the reopenings were written in. */
int sp_exc_nearest_cls(const char *raised, const char *const *targets, int n) {
  if (!raised) return -1;
  const char *cls = sp_exc_canonical_name(raised);
  while (cls) {
    for (int i = 0; i < n; i++)
      if (sp_exc_level_matches(cls, sp_exc_canonical_name(targets[i]))) return i;
    const char *parent = NULL;
    if (sp_user_exc_parent_fn) parent = sp_user_exc_parent_fn(cls);
    if (!parent) parent = sp_exc_parent_of_name(cls);
    cls = parent;
  }
  for (int i = 0; i < n; i++)
    if (!strcmp(targets[i], "Exception")) return i;
  return -1;
}
/* Class-gated introspection accessors (#2753-#2756, #2770): each answers only
   on its CRuby-defining class (walking the name-carried hierarchy) and raises
   NoMethodError elsewhere, matching per-class method definitions. */
SP_COLD void sp_exc_acc_gate_slow(sp_Exception *e, int tid, const char *cls, const char *acc) {SP_GC_ROOT(e);
  if (e && sp_exc_is_cls(e, tid, cls)) return;
  /* Preserve the failed call's receiver and empty argument list before
     formatting/raising allocates. The staged values are GC roots. */
  sp_exc_stage_recv(sp_box_nullable_obj(e, SP_BUILTIN_EXCEPTION));
  sp_pending_exc_key = sp_box_poly_array(sp_PolyArray_new());
  sp_pending_exc_flags |= 2;
  sp_raise_cls("NoMethodError",
               sp_sprintf("undefined method '%s' for %s", acc,
                          e ? sp_sprintf("an instance of %s", e->cls_name) : "nil"));
}
/* Does `raised` descend from StandardError? Used by a bare `rescue` (no class),
   which catches StandardError and its subclasses only. CRuby's non-StandardError
   branch is a small fixed set of system exceptions; EVERY other exception -- all
   library and user classes -- descends from StandardError. So an unknown class
   (a C-raised package error like JSON::ParserError, or a user class with no
   registered parent) defaults to StandardError; only the listed roots and their
   subclasses answer false. */
int sp_exc_is_standard_error(const char *raised) {
  if (!raised) return 0;
  int id = sp_builtin_class_id_of(raised);
  if (SP_EXC_IX_OK(id)) {
    int r = sp_exc_id_is_a(id, SP_BCLS_STANDARDERROR);
    if (r >= 0) return r;
  }
  static const char *const NONSTD[] = {
    "Exception", "NoMemoryError", "ScriptError", "LoadError",
    "NotImplementedError", "SyntaxError", "SecurityError", "SignalException",
    "Interrupt", "SystemExit", "SystemStackError", "fatal", NULL
  };
  const char *cls = raised;
  while (cls) {
    if (!strcmp(cls, "StandardError")) return 1;
    for (int i = 0; NONSTD[i]; i++)
      if (!strcmp(cls, NONSTD[i])) return 0;
    /* walk user subclasses toward their declared parent; a builtin StandardError
       subclass has no user parent and terminates here, defaulting to true. */
    const char *parent = sp_user_exc_parent_fn ? sp_user_exc_parent_fn(cls) : NULL;
    if (!parent) return 1;
    cls = parent;
  }
  return 1;
}
/* the 0xff byte is the frozen-literal marker sp_exc_gc_scan reads at msg[-1];
   the string itself is the empty one that follows it */
static const char sp_exc_no_msg_storage[] = "\xff" "\0" "\xff" "\0" "\xff";
const char *const sp_exc_no_msg = sp_exc_no_msg_storage + 1;
/* the frozen empty sentinel: the second "" of the same storage, behind a
   marker byte of its own (sp_exc_no_msg's NUL, then 0xff) */
const char *const sp_exc_no_msg_frozen = sp_exc_no_msg_storage + 3;
/* the deferred message (sp_exc_msg_built_on_read): the third "", behind its own marker */
const char *const sp_exc_msg_deferred = sp_exc_no_msg_storage + 5;
const char *(*sp_exc_super_text_fn)(sp_RbVal recv, sp_RbVal name) = NULL;
/* See sp_exc.h. */
const char *sp_exc_msg_resolve(const char *m, const void *o) {
  const sp_Exception *e = (const sp_Exception *)o;
  if (!sp_exc_msg_built_on_read(m) || !e || !sp_exc_super_text_fn) return m;
  return sp_exc_super_text_fn(e->xrecv, e->xname);
}

/* SystemCallError#errno reads what SystemCallError#initialize stored: the
   number of the Errno class the exception descends from. An exception built
   under a class of that family gets it here, at construction -- the runtime's
   own raises, a rescue binding rebuilt from a raised class and message, and
   `.new` with no initialize of the program's own in between. (A program's
   initialize that never calls super leaves it nil, as in CRuby: its
   constructor clears it, and the super call sets it.) */
void sp_exc_syserr_init(sp_Exception *e) {
  sp_int num = 0;
  if (e && sp_syserr_kind(e->cls_name, &num) == SP_SYSERR_NUM) e->xkey = sp_box_int(num);
}
/* Create an exception for a `rescue => e` binding: like sp_exc_new but
   also looks up the parent class via the user hierarchy callback. */
/* The exception's own copy of its message. The length is strlen's: what arrives
   is a bare C string as often as a String (see sp_msg_heapify). */
const char *sp_exc_msg_counted(const char *m, size_t n) {
  SP_GC_ROOT_STR(m);
  char *r = sp_str_alloc(SP_CMSG_HDR + n);
  memcpy(r, "\xff\xfe" "CM" "\xfd\x01", 6);
  uint32_t n32 = (uint32_t)n;
  memcpy(r + 6, &n32, sizeof n32);
  memcpy(r + SP_CMSG_HDR, m, n);
  return r;
}
const char *sp_exc_msg_counted_frozen(const char *m, size_t n) {
  char *r = (char *)sp_exc_msg_counted(m, n);
  r[5] = 0x02;
  return r;
}
/* How an exception's class prints. A Class.new class is keyed by the name the
   compiler gave it, which is not the name Ruby shows (#<Class:0x...> until a
   constant names it); a program that has one installs sp_class_display_fn, and
   every other program prints the key. */
extern const char *(*sp_class_display_fn)(sp_Class);
const char *sp_exc_cls_display(const char *cn) {
  if (!sp_class_display_fn || !cn) return cn;
  sp_Class c = {-1, cn};
  const char *d = sp_class_display_fn(c);
  return d ? d : cn;
}
/* An unnamed Class.new class prints in the address form, and CRuby adds no
   "(Class)" suffix for it. */
sp_bool sp_exc_cls_unnamed(const char *shown) {
  return shown && strncmp(shown, "#<Class:", 8) == 0;
}
/* One representation (string-one-repr-design.md): a message given as the
   bytes of a live String handle (a payload view, marker 0xfd) is that String,
   which #message and #to_s answer themselves, as CRuby's do: the exception
   keeps the handle (msg_h), the payload's owner, beside the copy in msg that
   the text readers take. */
static inline sp_String *sp_exc_one_owner(const char *m) {
  if (m && ((const unsigned char *)m)[-1] == SP_STR_MARKER_PAYLOAD)
    return (sp_String *)(void *)((sp_str_hdr *)((char *)m - sizeof(sp_str_hdr) - 1))->next;
  return NULL;
}
/* (a constructor reads the message's owner, `_one_h`, before the message is
   copied to the heap, and roots it. For a message with no caller-supplied
   handle, msg_h stays NULL and sp_exc_message allocates and caches the
   handle lazily on first read.) */
static inline void sp_exc_one_attach(sp_Exception *e, sp_String *h) {
  if (e && h) { sp_gc_wb((void *)e); e->msg_h = h; }
}
static const char *sp_exc_msg_copy(const char *m) {
  if (sp_cmsg_p(m)) {   /* the counted message decodes to its payload, a NUL kept */
    size_t cn = sp_cmsg_len(m);
    char *r = sp_str_alloc(cn);
    memcpy(r, m + SP_CMSG_HDR, cn);
    /* a frozen String's message is frozen (0xfa: a frozen heap String that
       is collected) */
    if (sp_cmsg_frozen(m)) ((unsigned char *)r)[-1] = SP_STR_MARKER_HEAP_FROZEN;
    return sp_str_retained(r);
  }
  size_t n = strlen(m);
  char *r = sp_str_alloc(n);
  memcpy(r, m, n);
  return sp_str_retained(r);   /* (the exception keeps it: #message answers it again) */
}
/* A raise's frozen message, counted (sp_exc_msg_given) and with no NUL in
   it, as plain text that is frozen (0xfa): what sp_raise_cls carries in
   the handler stack, so every reader of the raw message (the uncaught
   report, a thread's or fiber's re-raise, the name recovery) reads its
   text, and the rescue's exception keeps the mark (sp_exc_new_for_catch).
   Allocated without a collection's turn, as sp_msg_heapify's copy is. */
const char *sp_exc_msg_plain(const char *m) {
  if (!sp_cmsg_p(m) || !sp_cmsg_frozen(m)) return m;
  size_t n = sp_cmsg_len(m);
  /* an empty message is the explicit-empty sentinel, as sp_exc_msg_given
     makes it for an unfrozen "" */
  if (n == 0) return sp_exc_no_msg_frozen;
  if (memchr(m + SP_CMSG_HDR, 0, n)) return m;
  char *r = sp_str_alloc_nogc(n);
  memcpy(r, m + SP_CMSG_HDR, n);
  ((unsigned char *)r)[-1] = SP_STR_MARKER_HEAP_FROZEN;
  return r;
}
/* A zeroed exception of at least `sz` bytes for the class named cls_name.
   A class of the program's with ivars of its own is its whole struct, of
   the class the name says (a rescue arm sizes for its own class, and a
   subclass with more ivars may arrive), with the scan that marks its ivars
   and those ivars unset (an Integer slot's nil byte, a boxed slot's nil),
   as its constructor leaves them. Seeded before anything can allocate. */
static sp_Exception *sp_exc_alloc_named(size_t sz, const char *cls_name) {
  void (*scan)(void *) = NULL;
  size_t usz = cls_name && sp_user_exc_layout_fn ? sp_user_exc_layout_fn(cls_name, &scan) : 0;
  if (usz > sz) sz = usz;
  /* sp_gc_alloc guarantees zero-filled memory on every path (slab and malloc) */
  sp_Exception *e = (sp_Exception *)sp_gc_alloc(sz, NULL, usz ? scan : sp_exc_gc_scan);
  if (usz) {
    e->cls_name = cls_name;
    if (sp_user_exc_ivinit_fn) sp_user_exc_ivinit_fn(e);
  }
  return e;
}
/* A method name can already be interned and contain embedded NULs.
   Its numeric id needs no additional GC root. */
enum { SP_PENDING_SYMBOL_ID = 32, SP_PENDING_NAME_BYTES = 64 };
sp_RbVal (*sp_missing_name_fn)(sp_int) = NULL;
static SP_TLS sp_int sp_pending_exc_name_id;
void sp_exc_stage_name_id(sp_int id) {
  sp_pending_exc_name_id = id;
  sp_pending_exc_flags |= SP_PENDING_SYMBOL_ID;
}
/* Stage the raise's receiver, key, carried value or NameError#name (its text,
   a C literal the collector never sees, interned when the carried exception
   is built); the program's raisers and the cold lib units call these. */
SP_COLD void sp_exc_stage_recv(sp_RbVal v) { sp_pending_exc_recv = v; sp_pending_exc_flags |= 1; }
SP_COLD void sp_exc_stage_key(sp_RbVal v)  { sp_pending_exc_key = v;  sp_pending_exc_flags |= 2; }
SP_COLD void sp_exc_stage_val(sp_RbVal v)  { sp_pending_exc_val = v;  sp_pending_exc_flags |= 4; }
SP_COLD void sp_exc_stage_name(const char *nm) { sp_pending_exc_name = nm; sp_pending_exc_flags |= 8; }
/* ...and a NameError#name given as a String (`const_set("zz", 1)`), which
   #name answers as that String */
SP_COLD void sp_exc_stage_name_str(const char *nm) { sp_pending_exc_name = nm; sp_pending_exc_flags |= 16; }
SP_COLD void sp_exc_stage_name_bytes(const char *nm) { sp_exc_stage_name_str(nm); sp_pending_exc_flags |= SP_PENDING_NAME_BYTES; }
SP_COLD void sp_exc_stage_name_counted(const char *nm) { sp_exc_stage_name(nm); sp_pending_exc_flags |= SP_PENDING_NAME_BYTES; }

static sp_Exception *sp_exc_new_impl(const char *cls_name, const char *msg,
                                     sp_String *_one_h, int msg_owned);
sp_Exception *sp_exc_new_for_catch(const char *cls, const char *msg) {
  /* every caller hands a message with a marker byte (a raise's, from the
     handler stack, or sp_exc_msg_given's): a frozen one (0xfa) stays frozen.
     A non-counted 0xfe/0xfa heap string from sp_raise_cls is already owned
     and GC-rooted in sp_exc_new_impl, avoiding redundant copies. */
  unsigned char mk = (msg && !sp_exc_msg_empty_given(msg)) ? ((const unsigned char *)msg)[-1] : 0;
  int already_heap = (mk == SP_STR_MARKER_HEAP || mk == SP_STR_MARKER_HEAP_FROZEN) && !sp_cmsg_p(msg);
  sp_String *_one_h = already_heap ? NULL : sp_exc_one_owner(msg);
  SP_GC_ROOT(_one_h);
  if (!already_heap && !sp_exc_msg_empty_given(msg) && !sp_cmsg_p(msg))
    msg = sp_msg_heapify(msg);
  sp_Exception *e = sp_exc_new_impl(cls, msg, _one_h, 1);
  if (sp_user_exc_parent_fn) {
    const char *par = sp_user_exc_parent_fn(cls);
    if (par) {
      e->parent_cls_name = par;
      sp_exc_syserr_init(e);
      /* the runtime raises no class of the program, so nothing recorded a
         key or a receiver: KeyError#key raises for one, as in CRuby */
      e->has_key = 0; e->has_recv = 0;
    }
  }
  return e;
}

/* An ensure that an exception passes through makes it its in-flight cause.
   A raise of a String carries no object, only its message in the ensure's C
   local, which nothing roots: the object made here holds the message, and
   the local is pointed at the object's copy, so the re-raise after the
   ensure body (which may collect) reads a live String (#8323). */
void *sp_exc_ensure_obj(void **obj, const char **msg, const char *cls) {
  if (*obj) return *obj;
  sp_Exception *e = sp_exc_new_for_catch(cls, *msg);
  *obj = e;
  if (*msg && !sp_exc_msg_empty_given(*msg) && e->msg) *msg = e->msg;
  return e;
}
/* Allocate a zeroed exception-subclass struct of `sz` bytes with the base
   {cls_name, parent_cls_name, msg} prefix set, for the degenerate catch path
   where a user subclass with ivars was raised without a carried object
   (#1415). The class the name says decides the size, the scan and the
   ivars' unset state (sp_exc_alloc_named). */
void *sp_exc_new_sub_sized(size_t sz, const char *cls_name, const char *msg) {
  sp_String *_one_h = sp_exc_one_owner(msg); SP_GC_ROOT(_one_h);
  if (!sp_exc_msg_empty_given(msg) && !sp_cmsg_p(msg)) msg = sp_msg_heapify(msg);
  SP_GC_ROOT_STR(msg);
  sp_Exception *e = sp_exc_alloc_named(sz, cls_name);
  e->cls_name = cls_name ? cls_name : "RuntimeError";
  sp_exc_set_cls_id(e);
  e->result = sp_box_nil();   /* zero-fill left tag 0 (int 0); StopIteration#result wants nil */
  e->xname = sp_box_nil();
  e->xkey = sp_box_nil();
  e->xrecv = sp_box_nil();
  if (sp_user_exc_parent_fn) e->parent_cls_name = sp_user_exc_parent_fn(e->cls_name);
  if (e->parent_cls_name) sp_exc_syserr_init(e);
  /* heap-launder the message (see sp_exc_new); zero-fill left msg NULL, so a GC
     during the copy scans a consistent struct */
  SP_GC_ROOT(e);
  /* an explicitly given message stays, even empty (#3713); none given leaves
     msg NULL, and #message answers the class name when it is asked */
  if ((msg && msg[0]) || sp_exc_msg_empty_given(msg)) {
    if (msg && msg[0] && !sp_cmsg_p(msg)) {
      e->msg = sp_str_retained(msg);
    } else {
      e->msg = sp_exc_msg_copy(msg && msg[0] ? msg : "");
      if (msg == sp_exc_no_msg_frozen) ((unsigned char *)e->msg)[-1] = SP_STR_MARKER_HEAP_FROZEN;   /* `raise C, ""` */
    }
    sp_gc_wb((void *)e);
    sp_exc_one_attach(e, (sp_String *)_one_h);
  }
  return e;
}
void sp_exc_gc_scan(void *p) {
  sp_Exception *e = (sp_Exception *)p;
  if (e->msg) sp_mark_string(e->msg);
  if (e->msg_h) sp_gc_mark(e->msg_h);
  if (e->cause) sp_gc_mark(e->cause);
  sp_mark_rbval(e->result);
  sp_mark_rbval(e->xname);
  sp_mark_rbval(e->xkey);
  sp_mark_rbval(e->xrecv);
  if (e->has_bt_locs) sp_mark_rbval(e->bt_locs);
  /* backtrace storage: the base sp_Exception's `backtrace` field is
   * mirrored by every user exception subclass struct (codegen emits
   * it in the struct definition for ivar-bearing classes; nivars==0
   * subclasses are typedef'd to sp_Exception). So `e->backtrace` is
   * valid for both shapes and the GC can mark it directly. */
  if (e->backtrace) sp_gc_mark(e->backtrace);
  if (e->bt_frames) sp_gc_mark(e->bt_frames);
  /* cls_name/parent_cls_name point into rodata -- not GC-managed strings */
}

/* Exception#set_backtrace: replace the stored backtrace with `bt`.
 * The base sp_Exception's `backtrace` field is mirrored by every
 * user exception subclass struct (codegen emits it in the struct
 * definition for ivar-bearing classes; nivars==0 subclasses are
 * typedef'd to sp_Exception). So `e->backtrace` is valid for both
 * shapes, no offset arithmetic needed.
 *
 * The codegen gate at src/codegen_call.c stands down for any user
 * class that defines its own #set_backtrace, so this builtin only
 * runs for the base sp_Exception and for user subclasses that did
 * NOT define their own.
 *
 * CRuby returns the array; the AOT codegen reads the receiver from
 * this return value (the sp_RbVal of the stored array) to satisfy
 * `e.set_backtrace(bt)` in a chain. */
sp_RbVal sp_Exception_set_backtrace(sp_Exception *e, sp_StrArray *bt) {
  int from_locs = sp_exc_bt_arg_locations;
  void *locs = sp_exc_bt_arg_locs;
  sp_exc_bt_arg_locations = 0;
  sp_exc_bt_arg_locs = NULL;
  SP_GC_ROOT(e);
  SP_GC_ROOT(bt);
  SP_GC_ROOT(locs);
  sp_gc_wb((void *)e);   /* the receiver may be old; bt is not */
  e->backtrace = bt;
  e->bt_frames = NULL;
  if (bt && from_locs) {
    e->raise_site = &sp_raise_site_none;
    e->has_bt_locs = locs != NULL;
    e->bt_locs = locs ? sp_box_obj(locs, SP_BUILTIN_POLY_ARRAY) : sp_box_nil();
    return locs ? e->bt_locs : sp_box_obj(bt, SP_BUILTIN_STR_ARRAY);
  }
  e->raise_site = NULL;
  if (bt) {
    e->has_bt_locs = 0;
    e->bt_locs = sp_box_nil();
  }
  return bt ? sp_box_obj(bt, SP_BUILTIN_STR_ARRAY) : sp_box_nil();
}
/* cls_name is rodata -- every caller passes a bare literal, and the scan below
   says so and never marks it. Rooting it as a STRING had the collector read
   its marker byte, which for a bare literal is outside the object. */
/* The message is copied into a String object first, then rooted. The caller's
   pointer cannot be rooted as it stands: a bare C literal -- which every raise
   the runtime and the generated code issue passes -- has no marker byte, so
   sp_mark_string would read outside the object. The copy runs with no
   collection in between (sp_msg_heapify), so an unrooted heap message cannot
   be swept out from under it either. The no-message sentinel keeps its
   identity: it is what tells an empty message apart from none at all. */
static sp_Exception *sp_exc_new_impl(const char *cls_name, const char *msg,
                                     sp_String *_one_h, int msg_owned) {
  SP_GC_ROOT(_one_h);
  if (!msg_owned && !sp_exc_msg_empty_given(msg) && !sp_cmsg_p(msg))
    msg = sp_msg_heapify(msg);
  SP_GC_ROOT_STR(msg);
  sp_Exception *e = sp_exc_alloc_named(sizeof(sp_Exception), cls_name);
  e->cls_name = cls_name ? cls_name : "RuntimeError";
  sp_exc_set_cls_id(e);
  /* sp_exc_alloc_named zero-fills e (parent_cls_name, msg, cause, msg_h are NULL) */
  e->result = sp_box_nil();
  e->xname = sp_box_nil();
  /* An Interrupt carries SIGINT as its #signo however it was constructed --
     including the bare `raise Interrupt` class form (#3039). */
  e->xkey = (e->cls_name && !strcmp(e->cls_name, "Interrupt"))
              ? sp_box_int((sp_int)SIGINT) : sp_box_nil();
  e->xrecv = sp_box_nil();
  /* an Errno class's number (#errno); a class of the program reaches its
     Errno ancestor through sp_exc_new_sub / sp_exc_new_for_catch instead */
  if (!strncmp(e->cls_name, "Errno::", 7) || !strncmp(e->cls_name, "IO::E", 5))
    sp_exc_syserr_init(e);
  e->has_recv = 1;   /* cleared by the explicit .new emits that record neither */
  e->has_key = 1;
  /* Launder the message into a GC-heap string: sp_exc_gc_scan marks it via
     the tag byte at msg[-1], which only heap strings carry -- keeping a
     raise site's rodata literal would under-read one byte before it. */
  SP_GC_ROOT(e);
  if ((msg && msg[0]) || sp_exc_msg_empty_given(msg)) {
    if (msg_owned && msg && msg[0] && !sp_cmsg_p(msg)) {
      e->msg = sp_str_retained(msg);
    } else {
      e->msg = sp_exc_msg_copy(msg && msg[0] ? msg : "");
      if (msg == sp_exc_no_msg_frozen) ((unsigned char *)e->msg)[-1] = SP_STR_MARKER_HEAP_FROZEN;   /* `raise C, ""` */
    }
    sp_gc_wb((void *)e);
    sp_exc_one_attach(e, _one_h);
  }
  return e;
}
sp_Exception *sp_exc_new(const char *cls_name, const char *msg) {
  sp_String *_one_h = sp_exc_one_owner(msg); SP_GC_ROOT(_one_h);
  if (!sp_exc_msg_empty_given(msg) && !sp_cmsg_p(msg)) msg = sp_msg_heapify(msg);
  return sp_exc_new_impl(cls_name, msg, _one_h, 1);
}
/* Exception#==: same class, message and backtrace (CRuby value equality);
   #equal? stays pointer identity at the emit site. */
sp_bool sp_exc_eq(sp_Exception *a, sp_Exception *b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  if (strcmp(a->cls_name ? a->cls_name : "", b->cls_name ? b->cls_name : "") != 0) return 0;
  /* Exception#== compares class, the STORED message and the backtrace.
     UncaughtThrowError alone leaves its stored message nil and renders
     "uncaught throw :tag" lazily, so Ruby sees two of them as equal whatever
     the tag. We keep the rendered text in ->msg, so skip it for that class
     (#3098). */
  /* the backtraces as #backtrace answers them (one set by #set_backtrace,
     a raised one's frame, none): CRuby compares them with ==, so an
     exception given a backtrace differs from one given none, and two
     raised at different lines differ; compared by class and message alone,
     `one.set_backtrace [..]; one == two` was true */
  { SP_GC_ROOT(a); SP_GC_ROOT(b);
    sp_StrArray *ab = sp_exc_backtrace(a); SP_GC_ROOT(ab);
    sp_StrArray *bb = sp_exc_backtrace(b);
    if (!sp_StrArray_eq(ab, bb)) return 0; }
  if (a->cls_name && strcmp(a->cls_name, "UncaughtThrowError") == 0) return 1;
  /* a deferred message is CRuby's NameError::message, equal to another for the
     same receiver and name, without building either text */
  if (sp_exc_msg_built_on_read(a->msg) || sp_exc_msg_built_on_read(b->msg))
    return a->msg == b->msg && a->xrecv.tag == b->xrecv.tag && a->xrecv.v.i == b->xrecv.v.i && a->xname.v.i == b->xname.v.i;
  { const char *am = sp_exc_msg_text(a), *bm = sp_exc_msg_text(b);
    /* a message never given is nil in CRuby, which equals only another nil:
       not an empty message, not the class name #message shows */
    if (!am || !bm) return !am && !bm;
    size_t al = sp_str_byte_len(am), bl = sp_str_byte_len(bm);
    return al == bl && memcmp(am, bm, al) == 0; }
}
sp_Exception *sp_exc_new_sub(const char *cls_name, const char *parent_cls, const char *msg) {
  sp_String *_one_h = sp_exc_one_owner(msg); SP_GC_ROOT(_one_h);
  if (!sp_exc_msg_empty_given(msg) && !sp_cmsg_p(msg)) msg = sp_msg_heapify(msg);
  sp_Exception *e = sp_exc_new_impl(cls_name, msg, _one_h, 1);   /* empty msg already fell back to cls_name */
  e->parent_cls_name = parent_cls;
  /* an instance of the SystemExit family that `new` builds has no status
     until SystemExit#initialize stores one: a program's own initialize may
     never reach it. false in the status slot marks that (sp_exc_status_acc);
     an exception the runtime builds for `raise K` leaves the slot nil, and
     its status is 0 */
  if (parent_cls && !strcmp(parent_cls, "SystemExit")) e->result = sp_box_bool(0);
  sp_exc_syserr_init(e);
  /* `.new` records no key or receiver (KeyError#key raises for it) */
  e->has_key = 0; e->has_recv = 0;
  return e;
}
/* Exception#dup / #clone: a fresh allocation of the receiver's full
   (subclass-sized) payload -- the GC header carries the size, so subclass
   ivar fields copy along (as references, matching Object#dup). */
sp_Exception *sp_exc_dup(sp_Exception *e) {
  if (!e) return e;
  SP_GC_ROOT(e);
  /* Materialize msg_h before copying so dup shares the same message String
     handle with the receiver (matching CRuby's e.message.equal?(e.dup.message)). */
  if (!e->msg_h && e->msg && !sp_exc_msg_absent(e)) {
    sp_String *mh = sp_String_new_shared(e->msg);
    sp_exc_attach_msg(e, mh);
  }
  /* ...and one backtrace Array, made now of the frame a raise left: another raise there leaves the same frame, and only
     the Array tells the copy from it (sp_exc_eq_known). A debug build's frames are not named for it. */
  if (!e->bt_frames) sp_exc_backtrace(e);
  sp_gc_hdr *h = (sp_gc_hdr *)((char *)e - sizeof(sp_gc_hdr));
  size_t payload = h->size - sizeof(sp_gc_hdr);
  sp_Exception *n = (sp_Exception *)sp_gc_alloc(payload, h->finalize, h->scan);
  memcpy(n, e, payload);
  return n;
}
/* Exception#clone: a dup that keeps the receiver frozen when it is */
sp_Exception *sp_exc_clone(sp_Exception *e) {
  sp_Exception *n = sp_exc_dup(e);
  if (n && ((sp_gc_hdr *)((char *)e - sizeof(sp_gc_hdr)))->frozen)
    ((sp_gc_hdr *)((char *)n - sizeof(sp_gc_hdr)))->frozen = 1;
  return n;
}
/* Exception#clone(freeze: true) or (freeze: false): a dup, frozen or not whatever the receiver is (freeze -1: nil) */
sp_Exception *sp_exc_clone_freeze(sp_Exception *e, int freeze) {
  if (freeze < 0) return sp_exc_clone(e);
  sp_Exception *n = sp_exc_dup(e);
  if (n && freeze) ((sp_gc_hdr *)((char *)n - sizeof(sp_gc_hdr)))->frozen = 1;
  return n;
}
static SP_NORETURN void sp_raise_method_name_error(sp_RbVal recv, const char *name, int string_name, const char *msg) {
  sp_exc_stage_recv(recv);
  sp_pending_exc_name = name;
  sp_pending_exc_flags |= string_name ? 16 : 8;
  sp_raise_cls("NameError", msg);
}
/* A failed removal reports the actual method table and its key. A
   String with no corresponding ID remains a String. */
SP_NORETURN void sp_raise_remove_absent(sp_int cls, int sg, const char *name, const char *owner, int string_name) {
  const char *msg = sp_sprintf(sg ? "method '%s' not defined in #<Class:%s>" : "method '%s' not defined in %s", name, owner);
  sp_raise_method_name_error(sp_box_class((sp_Class){sg ? sp_sclass_id(cls) : cls}), name, string_name, msg);
}
SP_NORETURN void sp_raise_lookup_absent(sp_RbVal recv, const char *name, int string_name, const char *kind, const char *owner) {
  const char *msg = sp_sprintf("undefined method '%s' for %s '%s'", name, kind, owner);
  sp_raise_method_name_error(recv, name, string_name, msg);
}
/* Unlike a failed call, undef reports a frozen String as its name. */
SP_NORETURN void sp_raise_undef_absent(sp_RbVal recv, const char *name, const char *kind, const char *owner) {
  sp_raise_lookup_absent(recv, name, 1, kind, owner);
}
/* Write the staged introspection values (receiver/key/value) into the carried
   exception, creating one when the raise had none (see sp_raise_cls). */
void *sp_exc_apply_staged(const char *cls, const char *msg, void *obj) {
  sp_Exception *e = (sp_Exception *)obj;
  if (!e) {
    sp_String *_one_h = sp_exc_one_owner(msg); SP_GC_ROOT(_one_h);
    if (!sp_exc_msg_empty_given(msg) && !sp_cmsg_p(msg)) msg = sp_msg_heapify(msg);
    e = sp_exc_new_impl(cls, msg, _one_h, 1);
  }
  /* `obj` is a caller-supplied exception that may have been promoted long ago
     (`raise SomeError` on a constant instance, a re-raised one), and the three
     stores below put young values into it. */
  sp_gc_wb((void *)e);
  if (sp_pending_exc_flags & 1) { e->xrecv = sp_pending_exc_recv; e->has_recv = 1; }
  if (sp_pending_exc_flags & 2) { e->xkey = sp_pending_exc_key; e->has_key = 1; }
  if (sp_pending_exc_flags & 4) e->result = sp_pending_exc_val;
  /* NameError#name, staged as its text. A program that never reads a Symbol
     has no interner installed (sp_json_sym_intern_fn stays NULL): nothing in it
     can ask for #name, so the name is left unset there. */
  if (sp_pending_exc_flags & SP_PENDING_SYMBOL_ID) {
    SP_GC_ROOT(e);
    sp_int id = sp_pending_exc_name_id;
    e->xname = sp_missing_name_fn ? sp_missing_name_fn(id) : sp_box_sym(id);
    sp_gc_wb((void *)e);
  }
  else if (sp_pending_exc_flags & 16) {
    SP_GC_ROOT(e);
    const char *nm = sp_pending_exc_name;
    sp_String *name = (sp_pending_exc_flags & SP_PENDING_NAME_BYTES) ? sp_String_new_len(nm, sp_str_byte_len(nm)) : sp_String_new(nm);
    SP_GC_ROOT(name);
    e->xname = sp_box_nullable_obj(sp_String_freeze(name), SP_BUILTIN_STRBUF);
    sp_gc_wb(e);
  } else if ((sp_pending_exc_flags & 8) && sp_json_sym_intern_fn) {
    SP_GC_ROOT(e);
    const char *nm = sp_pending_exc_name;   /* the program's interner */
    e->xname = sp_box_sym((sp_pending_exc_flags & SP_PENDING_NAME_BYTES) && sp_sym_intern_n_fn
                            ? sp_sym_intern_n_fn(nm, sp_str_byte_len(nm)) : sp_json_sym_intern_fn(nm));
  }
  return e;
}
/* SystemExit#status carried in the result slot; 0 when unset. */
int sp_exc_exit_status(void *obj) {
  sp_Exception *e = (sp_Exception *)obj;
  return (e && e->result.tag == SP_TAG_INT) ? (int)e->result.v.i : 0;
}
/* Exception#exception(msg): a copy of the receiver carrying the new message. */
/* e's message, as sp_exc_new takes it, in place of the one before: a copy on
   the heap, with the String it is a view of as the handle. NULL clears it. */
void sp_exc_set_msg(sp_Exception *e, const char *msg) {
  SP_GC_ROOT(e);
  sp_String *_one_h = sp_exc_one_owner(msg); SP_GC_ROOT(_one_h);
  if (!sp_exc_msg_empty_given(msg) && !sp_cmsg_p(msg)) msg = sp_msg_heapify(msg);
  SP_GC_ROOT_STR(msg);
  e->msg = NULL;
  e->msg_h = NULL;
  if ((msg && msg[0]) || sp_exc_msg_empty_given(msg)) {
    if (msg && msg[0] && !sp_cmsg_p(msg)) {
      e->msg = sp_str_retained(msg);
    } else {
      e->msg = sp_exc_msg_copy(msg && msg[0] ? msg : "");
      if (msg == sp_exc_no_msg_frozen) ((unsigned char *)e->msg)[-1] = SP_STR_MARKER_HEAP_FROZEN;
    }
    sp_gc_wb((void *)e);
    sp_exc_one_attach(e, (sp_String *)_one_h);
  }
  sp_gc_wb((void *)e);
}
sp_Exception *sp_exc_exception(sp_Exception *e, const char *msg) {
  SP_GC_ROOT(e);
  sp_String *_one_h = sp_exc_one_owner(msg); SP_GC_ROOT(_one_h);
  if (!sp_exc_msg_empty_given(msg) && !sp_cmsg_p(msg)) msg = sp_msg_heapify(msg);
  SP_GC_ROOT_STR(msg);
  sp_Exception *n = sp_exc_dup(e);
  SP_GC_ROOT(n);
  /* an explicitly given empty message stays empty, frozen for a literal's,
     as sp_exc_new keeps it; none given (exception(nil)) clears the message */
  n->msg = NULL;
  if ((msg && msg[0]) || sp_exc_msg_empty_given(msg)) {
    if (msg && msg[0] && !sp_cmsg_p(msg)) {
      n->msg = sp_str_retained(msg);
    } else {
      n->msg = sp_exc_msg_copy(msg && msg[0] ? msg : "");
      if (msg == sp_exc_no_msg_frozen) ((unsigned char *)n->msg)[-1] = SP_STR_MARKER_HEAP_FROZEN;
    }
    sp_gc_wb((void *)n);
  }
  n->msg_h = NULL;   /* the new message, not the receiver's handle */
  sp_gc_wb((void *)n);   /* for the message: the ivar copy below can allocate and promote n first */
  if (sp_exc_bivar_copy_fn) sp_exc_bivar_copy_fn(e, n);   /* a copy takes the receiver's ivars */
  sp_gc_wb((void *)n);   /* same reason as sp_exc_new_sub_sized */
  return n;
}
/* Accept `volatile` pointers: LV slots holding sp_Exception * are
   declared volatile when they live across setjmp, so callers may
   pass volatile-qualified pointers in. The pointee itself isn't
   volatile (cls_name/msg are stable post-construction), so we
   strip volatile internally for one access. */
const char *sp_exc_class_name(volatile sp_Exception *ve) {
  sp_Exception *e = (sp_Exception *)ve;
  /* cls_name points into rodata (see sp_exc_gc_scan) and it comes from the
     raise site's bare literal, so it carries no marker byte. This name reaches
     Ruby as `e.class.to_s`, where the caller roots it and the collector reads
     that byte -- hand back a marked copy instead. One copy is made for a name
     and kept, as a literal is. A Class value carries its name in a plain
     struct that no root and no scan knows (`k = e.class` held in a local, a
     parameter or an instance variable), so a managed copy was
     collected under it and `k.to_s` answered the String that took its place. */
  struct kept_name { const char *key, *copy; };
  static struct kept_name *kept = NULL;   /* guarded by the heap lock */
  static size_t n = 0, cap = 0;           /* cap is a power of two; open addressing */
  const char *name, *r = NULL;
  if (!e) return SPL("NilClass");   /* a slot that holds nil (the callers that print it test the pointer first) */
  if (!e->cls_name) return SPL("RuntimeError");
  /* a builtin class's kept name, found by its id once the table below has it */
  int idx = SP_EXC_IX_OK(e->cls_id) ? SP_EXC_IX(e->cls_id) : -1;
  if (idx >= 0) {
    const char *k = SP_ATOMIC_LOAD(&sp_exc_id_name[idx], __ATOMIC_ACQUIRE);
    if (k) return k;
  }
  name = e->cls_name;
  /* A name with no header is a literal, or a copy kept here: its address
     names it, and the table is keyed by address. A heap name (a class
     raised across threads) is found by its text. */
  int by_addr = !sp_str_has_hdr(name);
#define SP_KEPT_SLOT(p) ((size_t)(((uint64_t)(uintptr_t)(p) * 0x9E3779B97F4A7C15ull) >> 40) & (cap - 1))
  SP_HEAP_LOCK();
  if (by_addr && cap)
    for (size_t h = SP_KEPT_SLOT(name); kept[h].key && !r; h = (h + 1) & (cap - 1))
      if (kept[h].key == name) r = kept[h].copy;
  if (!r) {
    /* The first sight of this address. Room for it first, so that a copy
       made is a copy kept. */
    if ((n + 1) * 2 > cap) {
      size_t oc = cap, nc = cap ? cap * 2 : 16;
      struct kept_name *ok = kept, *nk = (struct kept_name *)calloc(nc, sizeof *nk);
      if (nk) {
        kept = nk; cap = nc;
        for (size_t i = 0; i < oc; i++) if (ok[i].key) {
          size_t h = SP_KEPT_SLOT(ok[i].key);
          while (kept[h].key) h = (h + 1) & (cap - 1);
          kept[h] = ok[i];
        }
        free(ok);
      }
    }
    if ((n + 1) * 2 <= cap) {
      /* the same name may be kept already, written at another address */
      const char *copy = NULL;
      for (size_t i = 0; i < cap && !copy; i++)
        if (kept[i].key && !strcmp(kept[i].copy, name)) copy = kept[i].copy;
      int made = 0;
      if (!copy) {
        size_t len = strlen(name);
        char *m = (char *)malloc(len + 2);
        if (m) { m[0] = (char)SP_STR_MARKER_STATIC; memcpy(m + 1, name, len + 1); copy = m + 1; made = 1; }
      }
      /* keyed by this address from now on; a heap name's address is no key,
         so a copy made for one is keyed by itself (`raise k` hands it back) */
      if (copy && (by_addr || made)) {
        size_t h = SP_KEPT_SLOT(by_addr ? name : copy);
        while (kept[h].key) h = (h + 1) & (cap - 1);
        kept[h].key = by_addr ? name : copy; kept[h].copy = copy; n++;
      }
      r = copy;
    }
  }
  SP_HEAP_UNLOCK();
#undef SP_KEPT_SLOT
  /* the kept copy is the name's one copy, so every thread stores the same pointer */
  if (r && idx >= 0) SP_ATOMIC_STORE(&sp_exc_id_name[idx], r, __ATOMIC_RELEASE);
  return r ? r : sp_str_dup_external(e->cls_name);   /* out of memory */
}
const char *sp_exc_msg_text(volatile sp_Exception *ve) {
  sp_Exception *e = (sp_Exception *)ve;
  if (!e) return NULL;
  return e->msg_h ? sp_String_cstr((sp_String *)e->msg_h) : sp_exc_msg_resolve(e->msg, e);
}
void *sp_exc_attach_msg(void *p, void *h) {
  sp_Exception *e = (sp_Exception *)p;
  if (e && h) { e->msg_h = h; sp_gc_wb((void *)e); }
  return p;
}
/* See sp_exc.h. */
const char *sp_exc_raise_msg(volatile sp_Exception *ve) {
  sp_Exception *e = (sp_Exception *)ve;
  return e->msg && !e->msg_h ? e->msg : sp_exc_message(e);
}
const char *sp_exc_message(volatile sp_Exception *ve) {
  sp_Exception *e = (sp_Exception *)ve;
  /* a message never set (super(nil), Exception.new) defaults to the class
     name, as CRuby's Exception#message does */
  if (!e) return sp_str_empty;
  /* (one representation: the message String itself, its bytes face) */
  if (e->msg_h) return sp_String_cstr((sp_String *)e->msg_h);
  if (e->msg && !sp_exc_msg_absent(e)) {
    SP_GC_ROOT(e);
    sp_String *h = sp_String_new_shared(e->msg);
    sp_exc_attach_msg(e, h);
    return sp_String_cstr(h);
  }
  if (e->msg) return sp_exc_msg_resolve(e->msg, e);
  /* none given: the class name as it shows now, read when it is asked, so a
     class named after the exception was built answers its new name */
  return e->cls_name ? sp_str_dup_external(sp_exc_cls_display(e->cls_name)) : sp_str_empty;
}
/* Exception#cause: the exception active when this one was raised, or NULL. */
sp_Exception *sp_exc_cause(volatile sp_Exception *ve) {
  sp_Exception *e = (sp_Exception *)ve;
  return e ? e->cause : NULL;
}
/* StopIteration#result: the value the finished iteration returned (nil for a
   non-StopIteration exception or a past-the-end materialized enumerator). */
sp_RbVal sp_exc_result(volatile sp_Exception *ve) {
  sp_Exception *e = (sp_Exception *)ve;
  return e ? e->result : sp_box_nil();
}
/* The Errno:: family by number. One table both ways: a raise site picks the
   class for the errno it read, and SystemCallError#errno recovers the number
   from the class name the exception carries -- no field on the exception, as
   in CRuby the class determines the number (#4560). The rows are CRuby's
   names in CRuby's order after Errno::NOERROR (0): where two names share a
   number, the first is the class an errno raises and the other is the same
   class (the compiler writes it the first way, errno_canonical_name), and a
   name this platform lacks has number 0, Errno::NOERROR's. An errno with no
   row raises the parent SystemCallError. */
static const struct { const char *name; int num; } SP_ERRNO_TAB[] = {
  { "Errno::NOERROR", 0 },
#define SP_ERRNO(n) { "Errno::" #n, n },
#define SP_ERRNO_0(n) { "Errno::" #n, 0 },
#include "sp_errno_names.h"
#undef SP_ERRNO
#undef SP_ERRNO_0
};
const char *sp_errno_class_name(int e) {
  for (size_t i = 0; i < sizeof SP_ERRNO_TAB / sizeof SP_ERRNO_TAB[0]; i++)
    if (SP_ERRNO_TAB[i].num == e) return SP_ERRNO_TAB[i].name;
  return "SystemCallError";
}
/* The i-th Errno constant name ("NOERROR", "E2BIG", ...), NULL past the
   last: Errno.constants */
const char *sp_errno_const_name(int i) {
  return i >= 0 && (size_t)i < sizeof SP_ERRNO_TAB / sizeof SP_ERRNO_TAB[0] ? SP_ERRNO_TAB[i].name + 7 : NULL;
}
/* Errno::ENOENT::Errno: the number the class name stands for */
sp_int sp_errno_num(const char *cls) {
  for (size_t i = 0; i < sizeof SP_ERRNO_TAB / sizeof SP_ERRNO_TAB[0]; i++)
    if (!strcmp(SP_ERRNO_TAB[i].name, cls)) return SP_ERRNO_TAB[i].num;
  /* a name the platform has no number for is CRuby's Errno 0 class */
  return strncmp(cls, "Errno::", 7) ? -1 : 0;
}
/* `klass::Errno` on a Class value: the number of the Errno class it is or
   descends from (sp_syserr_kind), as CRuby reads the class's own or
   inherited constant; NameError off the family, where CRuby finds no
   constant Errno of the class (the top-level module is none of a class's,
   and SystemCallError itself defines none). `plain` lists, ending in -1,
   the program's classes named into Errno that are no exceptions (`class
   Errno::Mine; end`), whose names alone would read as Errno classes'. */
sp_int sp_class_errno_const(sp_Class k, const char *(*to_s)(sp_Class), const int *plain) {
  const char *cn = to_s(k);
  sp_int num = 0;
  int off = 0;
  for (; plain && *plain >= 0; plain++) off |= *plain == k.cls_id;
  if (!off && cn && sp_syserr_kind(cn, &num) == SP_SYSERR_NUM) return num;
  sp_exc_stage_recv(sp_box_class(k));   /* (NameError#receiver: the class asked) */
  sp_raise_cls("NameError", sp_sprintf("uninitialized constant %s::Errno", cn ? sp_exc_cls_display(cn) : ""));
}
/* Where class `cls` stands in the SystemCallError family, walking its user
   and builtin parents: SP_SYSERR_NUM when it is (or descends from) an Errno
   class, whose number goes to *num; SP_SYSERR_BASE for SystemCallError
   itself; SP_SYSERR_BARE for a class of the program directly under
   SystemCallError, which has no Errno constant of its own -- CRuby's
   SystemCallError#initialize reads the constant through the class, finds the
   Errno MODULE and raises TypeError converting it; SP_SYSERR_NONE off the
   family. */
int sp_syserr_kind(const char *cls, sp_int *num) {
  const char *cn = sp_exc_canonical_name(cls);
  /* (a class's ancestry ends: no depth to cap) */
  for (int depth = 0; cn; depth++) {
    /* a class of the program named into Errno (`class Errno::Mine <
       Errno::ENOENT`) reads its parent's number, as CRuby reads the
       inherited Errno constant */
    const char *uparent = sp_user_exc_parent_fn ? sp_user_exc_parent_fn(cn) : NULL;
    if (!strncmp(cn, "Errno::", 7) && !uparent) {
      /* a name this platform has no number for: CRuby still defines the
         class, with Errno 0 */
      sp_int n = sp_errno_num(cn);
      if (num) *num = n < 0 ? 0 : n;
      return SP_SYSERR_NUM;
    }
    if (!strcmp(cn, "SystemCallError")) return depth == 0 ? SP_SYSERR_BASE : SP_SYSERR_BARE;
    cn = sp_exc_canonical_name(uparent ? uparent : sp_exc_parent_of_name(cn));
  }
  return SP_SYSERR_NONE;
}
/* SystemCallError#message as CRuby's rb_syserr_initialize builds it: the
   C library's text for the number ("unknown error" without one), then
   " @ func" and " - msg" for the arguments given. strerror is what CRuby
   asks too, so the text is the platform's own. `msg` is NULL when none was
   given (nil) -- an empty one is given, and keeps its " - ". */
const char *sp_syserr_text(int has_num, sp_int num, const char *func, const char *msg) {
  /* one allocation: the caller holds func and msg */
  return sp_sprintf("%s%s%s%s%s", has_num ? strerror((int)num) : "unknown error",
                    func ? " @ " : "", func ? func : "", msg ? " - " : "", msg ? msg : "");
}
/* SystemCallError#errno: what SystemCallError#initialize stored -- the
   number of the Errno class the exception descends from (sp_exc_syserr_init),
   or what a plain SystemCallError.new(msg, n) was given -- nil when it never
   ran; NoMethodError off the family, as CRuby defines the reader on
   SystemCallError alone. */
sp_RbVal sp_exc_errno_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_SYSTEMCALLERROR, "SystemCallError", "errno");
  return e->xkey;
}
/* Socket::ResolutionError, raised for a name getaddrinfo could not resolve,
   with the resolver's EAI_* code as #error_code. The code rides the xkey
   slot, which no other accessor reads on this class. */
SP_NORETURN void sp_raise_resolution_error(int code, const char *msg) {
  sp_pending_exc_key = sp_box_int((sp_int)code);
  sp_pending_exc_flags |= 2;
  sp_raise_cls("Socket::ResolutionError", msg);
}
/* Socket::ResolutionError#error_code: the EAI_* code, nil on one the
   program made itself, as CRuby's. */
sp_RbVal sp_exc_error_code_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_SOCKET_RESOLUTIONERROR, "Socket::ResolutionError", "error_code");
  return e->xkey;
}
/* A parse error that knows where it is: JSON::ParserError, raised by the
   json package's reader with the line and column its message names, which
   #line and #column answer. They ride the xkey and result slots, which no
   other accessor reads on that class. */
SP_NORETURN void sp_raise_parse_error(const char *cls, const char *msg, sp_int line, sp_int column) {
  sp_pending_exc_key = sp_box_int(line);
  sp_pending_exc_val = sp_box_int(column);
  sp_pending_exc_flags |= 2 | 4;
  sp_raise_cls(cls, msg);
}
/* JSON::ParserError#line / #column (NestingError inherits them): what the
   parser recorded, nil on one the program made itself or a NestingError, as
   in json, whose reader sets @line and @column only on the errors it
   positions. */
sp_RbVal sp_exc_parse_line_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_JSON_PARSERERROR, "JSON::ParserError", "line");
  return e->has_key ? e->xkey : sp_box_nil();
}
sp_RbVal sp_exc_parse_column_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_JSON_PARSERERROR, "JSON::ParserError", "column");
  return e->has_key ? e->result : sp_box_nil();
}
/* Find `n` among `keys` (one every `stride` pointers) through an
   open-addressed table of `mask + 1` slots, each 0 or a key's index plus one,
   filled from sp_exc_name_hash. -1 when it is not there. The generated
   sp_user_exc_parent asks it with slots the compiler filled. */
int sp_exc_name_slot(const char *n, const char *const *keys, int stride,
                     const unsigned short *slots, unsigned mask) {
  for (unsigned h = sp_exc_name_hash(n) & mask; slots[h]; h = (h + 1) & mask)
    if (!strcmp(n, keys[(slots[h] - 1) * stride])) return slots[h] - 1;
  return -1;
}
/* SP_EXC_HIER by name: the walks of rescue and is_a? ask it at every level
   of a chain, so a scan of the whole table each time was most of their cost. */
#define SP_EXC_HIER_SLOTS 128   /* a power of two, over twice the rows */
_Static_assert(SP_EXC_HIER_SLOTS >= 2 * (int)(sizeof SP_EXC_HIER / sizeof SP_EXC_HIER[0]), "raise SP_EXC_HIER_SLOTS");
static unsigned short sp_exc_hier_slot[SP_EXC_HIER_SLOTS];
static int sp_exc_hier_slot_state;   /* 0 not built, 1 a thread is building it, 2 built */
static void sp_exc_hier_slot_build(void) {
  int none = 0;
  if (!SP_ATOMIC_CAS(&sp_exc_hier_slot_state, &none, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
    while (SP_ATOMIC_LOAD(&sp_exc_hier_slot_state, __ATOMIC_ACQUIRE) != 2) {}
    return;
  }
  for (int i = 0; SP_EXC_HIER[i][0]; i++) {
    /* the first row of a name wins, as the scan this replaced did */
    if (sp_exc_name_slot(SP_EXC_HIER[i][0], &SP_EXC_HIER[0][0], 2, sp_exc_hier_slot,
                         SP_EXC_HIER_SLOTS - 1) >= 0) continue;
    unsigned h = sp_exc_name_hash(SP_EXC_HIER[i][0]) & (SP_EXC_HIER_SLOTS - 1);
    while (sp_exc_hier_slot[h]) h = (h + 1) & (SP_EXC_HIER_SLOTS - 1);
    sp_exc_hier_slot[h] = (unsigned short)(i + 1);
  }
  SP_ATOMIC_STORE(&sp_exc_hier_slot_state, 2, __ATOMIC_RELEASE);
}
/* A builtin class's direct superclass by name (SP_EXC_HIER, above). */
const char *sp_exc_parent_of_name(const char *cls) {
  if (!cls) return NULL;
  if (SP_ATOMIC_LOAD(&sp_exc_hier_slot_state, __ATOMIC_ACQUIRE) != 2) sp_exc_hier_slot_build();
  int i = sp_exc_name_slot(cls, &SP_EXC_HIER[0][0], 2, sp_exc_hier_slot, SP_EXC_HIER_SLOTS - 1);
  if (i >= 0) return SP_EXC_HIER[i][1];
  /* Every Errno::* is a SystemCallError, as in CRuby. The names are open --
     sp_file_raise_errno picks one from errno at run time -- so this is a
     prefix rule rather than a table row, and `rescue SystemCallError` catches
     the whole family. */
  if (!strncmp(cls, "Errno::", 7)) return SPL("SystemCallError");
  return NULL;
}
/* Does the exception's class have the class-gated accessor `acc` at all?
   The same classes the accessors' own gates admit. A program that adds a
   method of that name to Object reaches it on every other exception, as
   CRuby's lookup does. */
static const char *const SP_EXC_ACC_OWN[][2] = {
  {"key", "KeyError"}, {"key", "NoMatchingPatternKeyError"}, {"matchee", "NoMatchingPatternKeyError"},
  {"args", "NoMethodError"}, {"private_call?", "NoMethodError"},
  {"reason", "LocalJumpError"}, {"exit_value", "LocalJumpError"},
  {"tag", "UncaughtThrowError"}, {"value", "UncaughtThrowError"},
  {"status", "SystemExit"}, {"success?", "SystemExit"},
  {"signo", "SignalException"}, {"signm", "SignalException"},
  {"name", "NameError"}, {"errno", "SystemCallError"}, {"result", "StopIteration"},
  {"error_code", "Socket::ResolutionError"},
  {"line", "JSON::ParserError"}, {"column", "JSON::ParserError"},
  {"path", "LoadError"}, {"path", "SyntaxError"},
  {"error_char", "Encoding::UndefinedConversionError"},
  {"error_bytes", "Encoding::InvalidByteSequenceError"},
  {"readagain_bytes", "Encoding::InvalidByteSequenceError"},
  {"incomplete_input?", "Encoding::InvalidByteSequenceError"},
  {"source_encoding_name", "Encoding::UndefinedConversionError"},
  {"source_encoding_name", "Encoding::InvalidByteSequenceError"},
  {"destination_encoding_name", "Encoding::UndefinedConversionError"},
  {"destination_encoding_name", "Encoding::InvalidByteSequenceError"},
  {"source_encoding", "Encoding::UndefinedConversionError"},
  {"source_encoding", "Encoding::InvalidByteSequenceError"},
  {"destination_encoding", "Encoding::UndefinedConversionError"},
  {"destination_encoding", "Encoding::InvalidByteSequenceError"},
};
/* Is acc the name of a class-gated accessor (the names of sp_exc_has_acc)? */
sp_bool sp_exc_acc_gated_name(const char *acc) {
  if (!acc) return 0;
  if (!strcmp(acc, "receiver")) return 1;
  for (size_t i = 0; i < sizeof SP_EXC_ACC_OWN / sizeof SP_EXC_ACC_OWN[0]; i++)
    if (!strcmp(acc, SP_EXC_ACC_OWN[i][0])) return 1;
  return 0;
}
sp_bool sp_exc_has_acc(sp_Exception *e, const char *acc) {
  if (!e || !acc) return 0;
  const char *c = e->cls_name;
  if (!strcmp(acc, "receiver"))
    return sp_exc_cls_matches(c, "NameError") || sp_exc_cls_matches(c, "KeyError") ||
           sp_exc_cls_matches(c, "FrozenError");
  for (size_t i = 0; i < sizeof SP_EXC_ACC_OWN / sizeof SP_EXC_ACC_OWN[0]; i++)
    if (!strcmp(acc, SP_EXC_ACC_OWN[i][0]) && sp_exc_cls_matches(c, SP_EXC_ACC_OWN[i][1])) return 1;
  return 0;
}
/* NameError#name (NoMethodError inherits it): the carried missing name.
   Any other exception class raises CRuby's NoMethodError -- the receiver
   type is class-erased at compile time, so the check is a runtime one. */
sp_RbVal sp_exc_name_acc(sp_Exception *e) {SP_GC_ROOT(e);
  if (!e) return sp_box_nil();
  sp_exc_acc_gate(e, SP_BCLS_NAMEERROR, "NameError", "name");
  return e->xname;
}
/* Exception accessors on a POLY receiver (an exception rescued into a
   union-typed local): unbox and delegate; a non-exception value is CRuby's
   NoMethodError (#3120, #3122). */
sp_RbVal sp_exc_key_acc(sp_Exception *e) {SP_GC_ROOT(e);
  if (!(e && sp_exc_is_cls(e, SP_BCLS_NOMATCHINGPATTERNKEYERROR, "NoMatchingPatternKeyError")))
    sp_exc_acc_gate(e, SP_BCLS_KEYERROR, "KeyError", "key");
  /* KeyError.new("m") records no key, and CRuby raises rather than
     answering nil -- nil is a legal key (#3030) */
  if (e && !e->has_key) sp_raise_cls("ArgumentError", "no key is available");
  return e->xkey;
}
/* NoMatchingPatternKeyError#matchee: the hash the missing key was looked
   up in, kept where a KeyError keeps its receiver */
sp_RbVal sp_exc_matchee_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_NOMATCHINGPATTERNKEYERROR, "NoMatchingPatternKeyError", "matchee");
  if (e && !e->has_recv) sp_raise_cls("ArgumentError", "no matchee is available");
  return e->xrecv;
}
sp_RbVal sp_exc_receiver_acc(sp_Exception *e) {SP_GC_ROOT(e);
  if (!(e && (sp_exc_is_cls(e, SP_BCLS_NAMEERROR, "NameError") ||
              sp_exc_is_cls(e, SP_BCLS_KEYERROR, "KeyError") ||
              sp_exc_is_cls(e, SP_BCLS_FROZENERROR, "FrozenError"))))
    sp_exc_acc_gate(e, SP_BCLS_NAMEERROR, "NameError", "receiver");
  /* an explicitly built NameError.new(msg, name) never recorded one, and
     CRuby raises rather than answering nil -- nil is a legal receiver (#3036) */
  if (e && !e->has_recv) sp_raise_cls("ArgumentError", "no receiver is available");
  return e->xrecv;
}
/* LoadError#path and SyntaxError#path: the feature a require that loaded nothing was given
   (sp_raise_load_error); nil for one raised by hand, as in CRuby, unless
   the program set its @path, which CRuby's reader answers */
sp_RbVal sp_exc_path_acc(sp_Exception *e) {SP_GC_ROOT(e);
  if (!(e && sp_exc_cls_matches(e->cls_name, "SyntaxError"))) sp_exc_acc_gate(e, SP_BCLS_LOADERROR, "LoadError", "path");
  sp_RbVal v;
  if (e && sp_exc_ivar_get_fn && sp_exc_ivar_get_fn(e, "@path", &v)) return v;
  return e->has_key ? e->xkey : sp_box_nil();
}
sp_RbVal sp_exc_result_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_STOPITERATION, "StopIteration", "result");
  return e->result;
}
sp_RbVal sp_exc_args_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_NOMETHODERROR, "NoMethodError", "args");
  return e->xkey;
}
sp_bool sp_exc_private_call_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_NOMETHODERROR, "NoMethodError", "private_call?");
  return e ? e->priv_call : 0;   /* set only by the explicit .new (#3042) */
}
sp_RbVal sp_exc_exit_value_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_LOCALJUMPERROR, "LocalJumpError", "exit_value");
  return e->result;
}
sp_RbVal sp_exc_throw_value_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_UNCAUGHTTHROWERROR, "UncaughtThrowError", "value");
  return e->result;
}
/* nil for an instance whose initialize never reached SystemExit's (see
   sp_exc_new_sub), as CRuby answers */
sp_RbVal sp_exc_status_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_SYSTEMEXIT, "SystemExit", "status");
  if (e->result.tag == SP_TAG_BOOL) return sp_box_nil();
  return sp_box_int((sp_int)sp_exc_exit_status(e));
}
sp_bool sp_exc_success_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_SYSTEMEXIT, "SystemExit", "success?");
  return sp_exc_exit_status(e) == 0;
}
sp_int sp_exc_signo_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_SIGNALEXCEPTION, "SignalException", "signo");
  return (e->xkey.tag == SP_TAG_INT) ? e->xkey.v.i : 0;
}
const char *sp_exc_signm_acc(sp_Exception *e) {SP_GC_ROOT(e);
  sp_exc_acc_gate(e, SP_BCLS_SIGNALEXCEPTION, "SignalException", "signm");
  return sp_exc_message(e);
}

/* `p e` on an exception instance: the same string #inspect answers, for the
   dispatch a container read or a `p` of a user subclass goes through (#3813). */
/* The parts joined by their byte lengths, a NUL in one kept: the message of an exception
   can hold one (#7556), which a %s would cut. Each part is a Spinel String. The copy is
   made with no collection, so the parts need no root (as sp_msg_heapify). */
const char *sp_exc_cat(int n, ...) {
  const char *parts[8]; size_t lens[8]; size_t total = 0;
  va_list ap; va_start(ap, n);
  for (int i = 0; i < n && i < 8; i++) { parts[i] = va_arg(ap, const char *); lens[i] = sp_str_byte_len(parts[i]); total += lens[i]; }
  va_end(ap);
  char *r = sp_str_alloc_nogc(total), *w = r;
  for (int i = 0; i < n && i < 8; i++) { memcpy(w, parts[i], lens[i]); w += lens[i]; }
  return r;
}
/* "<Class>: <msg>" and "<msg> (<Class>)": the class display can allocate.
   Keep the message bytes the caller computed live until the copy. */
/* The message an exception renders with: the program's #message where it has
   one (sp_user_exc_message_fn), else the runtime's; the hook answers NULL
   for a class that overrides nothing */
static const char *sp_exc_cause_message(sp_Exception *c) {
  const char *m = sp_user_exc_message_fn ? sp_user_exc_message_fn(c) : NULL;
  return m ? m : sp_exc_message(c);
}
/* The exception's own line of a full_message: what the program's
   detailed_message answers, else the message with its class. */
static const char *sp_exc_render_detail(sp_Exception *e, int highlight, sp_RbVal opts) {
  if (e && sp_user_exc_detailed_fn) return sp_user_exc_detailed_fn(e, highlight, opts);
  const char *msg = sp_exc_cause_message(e);
  SP_GC_ROOT_STR(msg);
  return highlight ? sp_exc_detailed_highlight(e, msg) : sp_exc_detailed_text(e, msg);
}
/* One exception's own part of a full_message: the first frame, the
   detailed message (bold where highlighted) and a `from` line for each
   frame after it (a release build's backtrace is its raise point's frame
   alone). An exception never raised has no frame, and the first line is the
   place the call stands, `site` (`file:line:in 'full_message'`), where there
   is one. bottom lists the frames first, last first and numbered, and the
   message line after them. */
static const char *sp_exc_render_one(sp_Exception *e, const sp_raise_site_t *site,
                                     int highlight, int bottom, sp_RbVal opts) {
  SP_GC_ROOT(e); SP_GC_ROOT_RBVAL(opts);
  const char *d = sp_exc_render_detail(e, highlight, opts);
  SP_GC_ROOT_STR(d);
  sp_StrArray *bt = e ? sp_exc_backtrace(e) : NULL;
  SP_GC_ROOT(bt);
  const char *head = NULL;
  if (bt && bt->len > 0 && sp_StrArray_get(bt, 0)) head = sp_StrArray_get(bt, 0);
  else if (site && site->line > 0 && site->file)
    head = sp_sprintf("%s:%d:in '%s'", site->file, site->line, site->label ? site->label : "full_message");
  SP_GC_ROOT_STR(head);
  sp_int nf = head && bt && bt->len > 0 && sp_StrArray_get(bt, 0) ? bt->len : 0;
  const char *r = head ? sp_exc_cat(4, head, SPL(": "), d, SPL("\n")) : sp_exc_cat(2, d, SPL("\n"));
  SP_GC_ROOT_STR(r);
  /* the frame lines, counted then copied once as sp_exc_cat copies, so a
     long backtrace costs its length: "\tfrom F\n" each in order after the
     message line, or numbered last-first before it in :bottom */
  int width = 1;
  if (bottom) for (sp_int n = nf - 1; n >= 10; n /= 10) width++;
  char num[32];
  size_t rl = sp_str_byte_len(r), total = rl;
  for (sp_int i = 1; i < nf; i++) {
    const char *f = sp_StrArray_get(bt, i);
    if (!f) continue;
    size_t pl = bottom ? (size_t)snprintf(num, sizeof num, "\t%*lld: from ", width, (long long)i) : 6;
    total += pl + sp_str_byte_len(f) + 1;
  }
  char *out = sp_str_alloc_nogc(total), *w = out;
  if (!bottom) { memcpy(w, r, rl); w += rl; }
  for (sp_int k = 1; k < nf; k++) {
    sp_int i = bottom ? nf - k : k;
    const char *f = sp_StrArray_get(bt, i);
    if (!f) continue;
    if (bottom) { int pl = snprintf(num, sizeof num, "\t%*lld: from ", width, (long long)i); memcpy(w, num, (size_t)pl); w += pl; }
    else { memcpy(w, "\tfrom ", 6); w += 6; }
    size_t fl = sp_str_byte_len(f);
    memcpy(w, f, fl); w += fl;
    *w++ = '\n';
  }
  if (bottom) { memcpy(w, r, rl); w += rl; }
  return out;
}
/* The exceptions shown so far, the exception itself first, CRuby's
   shown_causes set, each with its rendered part: a GC object that marks its
   members, since a cause's #message runs between steps and may relink the
   chain, so neither the links nor the members' liveness can be relied on
   from one step to the next. The parts are joined once at the end, so a
   long chain costs its output's length, not its square. */
typedef struct { sp_Exception *e; const char *part; } sp_exc_shown_entry;
typedef struct { sp_int n, cap; sp_exc_shown_entry v[]; } sp_exc_shown_t;
static void sp_exc_shown_scan(void *p) {
  sp_exc_shown_t *s = (sp_exc_shown_t *)p;
  for (sp_int i = 0; i < s->n; i++) {
    if (s->v[i].e) sp_gc_mark(s->v[i].e);
    if (s->v[i].part) sp_mark_string(s->v[i].part);
  }
}
static sp_exc_shown_t *sp_exc_shown_new(sp_int cap) {
  sp_exc_shown_t *s = (sp_exc_shown_t *)sp_gc_alloc(sizeof *s + (size_t)cap * sizeof(sp_exc_shown_entry), NULL, sp_exc_shown_scan);
  s->cap = cap;
  return s;
}
static int sp_exc_shown_has(const sp_exc_shown_t *s, const sp_Exception *c) {
  for (sp_int i = 0; i < s->n; i++) if (s->v[i].e == c) return 1;
  return 0;
}
/* s and c are the caller's roots; the set may be old (it is rooted across
   collections) and what it stores is not, so each store takes the barrier */
static sp_exc_shown_t *sp_exc_shown_add(sp_exc_shown_t *s, sp_Exception *c) {
  if (s->n == s->cap) {
    sp_exc_shown_t *g = sp_exc_shown_new(s->cap * 2);
    g->n = s->n;
    memcpy(g->v, s->v, (size_t)s->n * sizeof(sp_exc_shown_entry));
    s = g;
  }
  sp_gc_wb((void *)s);
  s->v[s->n].e = c;
  s->v[s->n].part = NULL;
  s->n++;
  return s;
}
static void sp_exc_shown_set_part(sp_exc_shown_t *s, sp_int i, const char *part) {
  sp_gc_wb((void *)s);
  s->v[i].part = part;
}
/* The parts joined once, after head: in the normal order the exception's
   own first, then the causes nearest-first; in :bottom the causes
   deepest-first, then the exception's own. As sp_exc_cat, by byte length
   with no collection between the count and the copy. */
static const char *sp_exc_shown_join(const sp_exc_shown_t *s, const char *head, int bottom) {
  size_t total = head ? sp_str_byte_len(head) : 0;
  for (sp_int i = 0; i < s->n; i++) total += sp_str_byte_len(s->v[i].part);
  char *r = sp_str_alloc_nogc(total), *w = r;
  if (head) { size_t l = sp_str_byte_len(head); memcpy(w, head, l); w += l; }
  for (sp_int k = 0; k < s->n; k++) {
    sp_int i = !bottom ? k : (k + 1 < s->n ? s->n - 1 - k : 0);
    size_t l = sp_str_byte_len(s->v[i].part);
    memcpy(w, s->v[i].part, l); w += l;
  }
  return r;
}
/* Exception#full_message, as CRuby's error printer writes it: the
   exception's own part (sp_exc_render_one), then each cause of its chain
   the same way, the nearest first, as CRuby's show_cause lists them; a cause
   met before ends the chain, as its shown_causes set does, and nothing else
   does. order :bottom puts a Traceback heading first and reverses the whole:
   the deepest cause's frames and message first, the exception's own last.
   The exception's own part is rendered first and the causes' messages
   asked for nearest-first, as CRuby reads them before it recurses, so a
   #message that counts its calls, or that changes the exception, has the
   same effect in either order. highlight < 0 is CRuby's default: whether
   stderr is a terminal. */
const char *sp_exc_full_render(volatile sp_Exception *ve, const sp_raise_site_t *site,
                               int highlight, int bottom, sp_RbVal opts) {
  sp_Exception *e = (sp_Exception *)ve;   /* NULL for a nil $! */
  SP_GC_ROOT(e); SP_GC_ROOT_RBVAL(opts);
  if (highlight < 0) highlight = isatty(2) ? 1 : 0;
  sp_exc_shown_t *shown = sp_exc_shown_new(8);
  SP_GC_ROOT(shown);
  shown = sp_exc_shown_add(shown, e);
  /* the exception's own part, rendered before any cause's #message runs,
     as CRuby reads its message and backtrace first */
  sp_exc_shown_set_part(shown, 0, sp_exc_render_one(e, site, highlight, bottom, opts));
  sp_Exception *c = e ? e->cause : NULL;
  SP_GC_ROOT(c);
  for (; c && !sp_exc_shown_has(shown, c); c = c->cause) {
    shown = sp_exc_shown_add(shown, c);
    sp_exc_shown_set_part(shown, shown->n - 1, sp_exc_render_one(c, site, highlight, bottom, opts));
  }
  if (!bottom) return sp_exc_shown_join(shown, NULL, 0);
  return sp_exc_shown_join(shown, highlight ? SPL("\033[1mTraceback\033[m (most recent call last):\n")
                                            : SPL("Traceback (most recent call last):\n"), 1);
}
const char *sp_exc_full_text(volatile sp_Exception *ve) {
  return sp_exc_full_render(ve, NULL, -1, 0, sp_box_nil());
}
const char *sp_exc_detailed_text(volatile sp_Exception *ve, const char *msg) {
  sp_Exception *e = (sp_Exception *)ve;
  SP_GC_ROOT_STR(msg);
  const char *cn = sp_exc_cls_display(e && e->cls_name ? e->cls_name : "RuntimeError");
  size_t lc = strlen(cn), lm = sp_str_byte_len(msg);
  /* An empty message names the class, except RuntimeError's default text.
     The class annotation belongs on the first line; a lone final newline
     is replaced by it, while subsequent lines keep their bytes. */
  if (!lm) {
    const char *text = strcmp(cn, "RuntimeError") == 0 ? "unhandled exception" : cn;
    size_t len = strlen(text);
    char *r = sp_str_alloc_nogc(len);
    memcpy(r, text, len);
    return r;
  }
  /* no class annotation for an unnamed Class.new class */
  if (sp_exc_cls_unnamed(cn)) {
    char *r = sp_str_alloc_nogc(lm);
    memcpy(r, msg, lm);
    return r;
  }
  const char *nl = memchr(msg, '\n', lm);
  size_t first = nl ? (size_t)(nl - msg) : lm;
  size_t tail = lm - first;
  if (tail == 1) tail = 0;
  char *r = sp_str_alloc_nogc(first + 2 + lc + 1 + tail);
  memcpy(r, msg, first); memcpy(r + first, " (", 2); memcpy(r + first + 2, cn, lc); r[first + 2 + lc] = ')';
  if (tail) memcpy(r + first + 2 + lc + 1, msg + first, tail);
  return r;
}
/* CRuby bolds message lines and underlines the class on the first line.
   Counted copies preserve embedded NULs and existing escape sequences. */
const char *sp_exc_detailed_highlight(volatile sp_Exception *ve, const char *msg) {
  sp_Exception *e = (sp_Exception *)ve; SP_GC_ROOT(e); SP_GC_ROOT_STR(msg);
  const char *cn = sp_exc_cls_display(e && e->cls_name ? e->cls_name : "RuntimeError");
  /* rooted: an unnamed class prints as a String the display builds, and
     the copies below allocate before it is read */
  SP_GC_ROOT_STR(cn);
  size_t lm = sp_str_byte_len(msg);
  if (!lm) return sp_exc_cat(3, SPL("\033[1;4m"),
      !strcmp(cn, "RuntimeError") ? SPL("unhandled exception") : cn, SPL("\033[m"));
  sp_String *s = sp_String_new("\033[1m"); SP_GC_ROOT(s);
  const char *nl = memchr(msg, '\n', lm);
  size_t first = nl ? (size_t)(nl - msg) : lm;
  sp_String_append_n(s, msg, first);
  /* an unnamed Class.new class leaves the first line's bold open, as CRuby does */
  if (!sp_exc_cls_unnamed(cn)) {
    sp_String_append(s, " (\033[1;4m"); sp_String_append(s, cn);
    sp_String_append(s, "\033[m\033[1m)\033[m");
  }
  size_t pos = first + 1;
  if (nl && pos < lm) {
    sp_String_append(s, "\n");
    while (pos < lm) {
      nl = memchr(msg + pos, '\n', lm - pos);
      size_t n = nl ? (size_t)(nl - msg - pos) : lm - pos;
      if (n) {
        sp_String_append(s, "\033[1m"); sp_String_append_n(s, msg + pos, n);
        sp_String_append(s, "\033[m");
      }
      if (nl) sp_String_append(s, "\n");
      pos += n + 1;
    }
  }
  char *r = sp_str_alloc_nogc((size_t)s->len);
  memcpy(r, s->data, (size_t)s->len);
  return r;
}
const char *sp_exc_inspect(void *p) {
  sp_Exception *e = (sp_Exception *)p;
  if (!e) return SPL("nil");
  SP_GC_ROOT(e);
  const char *msg = sp_exc_to_s_text(e);
  SP_GC_ROOT(msg);
  const char *cn = sp_exc_class_name(e);
  SP_GC_ROOT(cn);
  cn = sp_exc_cls_display(cn);
  SP_GC_ROOT(cn);
  size_t ml = sp_str_byte_len(msg);
  if (!ml) return cn;
  if (memchr(msg, '\n', ml)) {
    const char *q = sp_str_inspect(msg);
    SP_GC_ROOT(q);
    return sp_exc_cat(5, SPL("#<"), cn, SPL(":"), q, SPL(">"));
  }
  return sp_exc_cat(5, SPL("#<"), cn, SPL(": "), msg, SPL(">"));
}

const char *(*sp_user_exc_inspect_fn)(sp_Exception *) = NULL;
const char *sp_exc_inspect_v(void *p) {
  const char *s = p && sp_user_exc_inspect_fn ? sp_user_exc_inspect_fn((sp_Exception *)p) : NULL;
  return s ? s : sp_exc_inspect(p);
}
const char *(*sp_user_exc_to_s_fn)(sp_Exception *) = NULL;
const char *(*sp_user_exc_message_fn)(sp_Exception *) = NULL;
const char *(*sp_user_exc_detailed_fn)(sp_Exception *, int, sp_RbVal) = NULL;
void *(*sp_user_exc_reinit_fn)(const char *cls, const char *msg, void *obj) = NULL;
void *(*sp_user_exc_new_fn)(const char *cls, sp_int argc, const sp_RbVal *av) = NULL;
#ifndef SP_TLS_GROUP
SP_TLS int sp_exc_user_raise = 0;
#endif
/* The raise point's frame (sp_alloc.h): stored by the point, taken by the
   raise, and kept as the last raise's for the rescue that lands and the
   report of one nothing rescues. A raise that keeps the frames it had (a
   re-raise, an ensure resuming) keeps the last one too. */
#ifndef SP_TLS_GROUP
SP_TLS const sp_raise_site_t *sp_raise_site = NULL;
SP_TLS const sp_raise_site_t *sp_raise_last_site = NULL;
#endif
const sp_raise_site_t sp_raise_site_none = { NULL, 0, NULL };
SP_TLS int sp_exc_bt_arg_locations = 0;
SP_TLS void *sp_exc_bt_arg_locs = NULL;
SP_NORETURN SP_COLD void sp_raise_zerodiv_at(const sp_raise_site_t *s) {
  sp_raise_site = s;
  sp_raise_cls("ZeroDivisionError", "divided by 0");
}
/* Is file the program's? A site written in the runtime's own C (a helper
   that raises for another helper, not for a line of the program) is not. */
static int sp_raise_site_program_file(const char *file) {
  size_t l = file ? strlen(file) : 0;
  if (!l || file[0] == '<') return 0;
  return !(l > 2 && file[l - 2] == '.' && (file[l - 1] == 'c' || file[l - 1] == 'h'));
}
/* The backtrace of raise point s: its frame, `file:line:in 'label'` as
   CRuby's first line reads, or none */
static sp_StrArray *sp_raise_site_format(const sp_raise_site_t *s) {
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  if (s && s->line > 0 && sp_raise_site_program_file(s->file))
    sp_StrArray_push_e(a, sp_String_new_shared(sp_sprintf("%s:%d:in '%s'", s->file, s->line, s->label ? s->label : "<main>")));
  return a;
}
/* A release build's backtrace of the last raise */
sp_StrArray *sp_raise_site_trace(void) { return sp_raise_site_format(sp_raise_last_site); }
static void sp_exc_bt_from_frames(sp_Exception *e);
sp_StrArray *sp_exc_backtrace(sp_Exception *e) {
  if (!e) return NULL;
  if (!e->backtrace && e->bt_frames) sp_exc_bt_from_frames(e);
  if (!e->backtrace && e->raise_site) {
    SP_GC_ROOT(e);
    sp_StrArray *bt = sp_raise_site_format(e->raise_site);
    sp_gc_wb((void *)e);
    e->backtrace = bt;
  }
  return e->backtrace;
}
const char *sp_exc_to_s_fallback(sp_Exception *e) {
  SP_GC_ROOT(e);
  /* Ruby formats the receiver itself when its #to_s returned a non-String. */
  const char *cn = sp_exc_cls_display(sp_exc_class_name(e));
  return sp_sprintf("#<%s:0x%016llx>", cn, (unsigned long long)(uintptr_t)e);
}
const char *sp_exc_to_s_text(sp_Exception *e) {
  SP_GC_ROOT(e);
  const char *text = sp_user_exc_to_s_fn ? sp_user_exc_to_s_fn(e) : sp_exc_message(e);
  return text ? text : sp_exc_to_s_fallback(e);
}

/* CRuby's arity ArgumentError (sp_exc.h): the message is built once here for
   every count only the run time knows, as arity_message builds it for the
   counts the compiler sees. */
SP_NORETURN void sp_raise_arity(sp_int given, sp_int min, sp_int max, const char *kw) {
  const char *msg;
  if (!kw) kw = "";
  if (min == max)
    msg = sp_sprintf("wrong number of arguments (given %lld, expected %lld%s)",
                     (long long)given, (long long)min, kw);
  else if (max < 0)
    msg = sp_sprintf("wrong number of arguments (given %lld, expected %lld+%s)",
                     (long long)given, (long long)min, kw);
  else
    msg = sp_sprintf("wrong number of arguments (given %lld, expected %lld..%lld%s)",
                     (long long)given, (long long)min, (long long)max, kw);
  /* the message lives on the collected heap and the raise allocates */
  SP_GC_ROOT_STR(msg);
  sp_raise_cls("ArgumentError", msg);
}
/* The keyword ArgumentErrors (sp_exc.h), as kw_error_message spells them
   for the lists the compiler sees. */
SP_NORETURN void sp_raise_kw_error(const char *kind, sp_int count, const char *names) {
  const char *msg = sp_sprintf("%s keyword%s: %s", kind, count > 1 ? "s" : "", names);
  SP_GC_ROOT_STR(msg);
  sp_raise_cls("ArgumentError", msg);
}

/* Exception#is_a?(ClassName): checks class name and known hierarchy. */
sp_int sp_exc_is_a(volatile sp_Exception *ve, const char *cn) {
  sp_Exception *e = (sp_Exception *)ve;
  if (!cn) return 0;
  /* a slot that holds nil (a NULL pointer) is a NilClass and an Object, a
     BasicObject and a Kernel, and answers no other class */
  if (!e)
    return !strcmp(cn, "NilClass") || !strcmp(cn, "Object") || !strcmp(cn, "BasicObject") || !strcmp(cn, "Kernel");
  /* one authority for "does this level answer to cn", modules included: the
     matcher rescue arms use. Without it #is_a?(SomeModule) said false where
     `rescue SomeModule` said yes (#3366 follow-up). */
  cn = sp_exc_canonical_name(cn);
  /* a builtin exception asked about a builtin exception class: the ids answer */
  if (e->cls_id) {
    int r = sp_exc_id_is_a(e->cls_id, sp_builtin_class_id_of(cn));
    if (r >= 0) return r;
  }
  if (sp_exc_cls_matches(e->cls_name, cn)) return 1;
  /* sp_exc_cls_matches already walked both user and builtin hierarchies plus
     Object/BasicObject/Kernel; only an explicit parent_cls_name fallback (or
     NULL/fatal cls_name) needs the secondary walk below. */
#ifdef SP_CEXT
  if (!e->parent_cls_name && e->cls_name && strcmp(e->cls_name, "fatal") != 0) return 0;
#else
  if (!e->parent_cls_name && e->cls_name) return 0;
#endif
  /* find the exception's class chain and check if cn appears in it */
  const char *cls = e->cls_name;
  int used_parent = 0;
  while (cls) {
    if (!strcmp(cls, cn)) return 1;
    const char *parent = sp_exc_parent_of_name(cls);
    if (!parent) {
      /* unknown (user) class: try user hierarchy first */
      if (sp_user_exc_parent_fn) { parent = sp_user_exc_parent_fn(cls); }
      if (!parent) {
        if (!used_parent && e->parent_cls_name) {
          cls = e->parent_cls_name;
          used_parent = 1;
          continue;
        }
        if (!strcmp(cn, "Exception")) return 1;
        if (!strcmp(cn, "Object") || !strcmp(cn, "BasicObject")) return 1;
        break;
      }
    }
    cls = parent;
  }
  if (!strcmp(cn, "Object") || !strcmp(cn, "BasicObject") || !strcmp(cn, "Kernel")) return 1;
  return 0;
}

/* Each of the fixed-depth handler stacks in spinel_rt.h comes here when a
   program nests deeper than its array holds; see the comment there. The
   check runs before the push, so the frame on top is armed and whole, and
   the raise lands in it as a raise of a C stack that ran out does
   (sp_raise_stack_overflow): the frames that filled the stack unwind, their
   ensures run, and a rescue of SystemStackError among them takes it, as
   CRuby's does. With no frame armed the message stands and the process
   ends, as before. */
void sp_raise_stack_overflow(void);   /* below */
SP_NORETURN SP_COLD void sp_stack_too_deep(void) {
  sp_raise_stack_overflow();   /* returns only with nothing armed */
  fputs("stack level too deep (SystemStackError)\n", stderr);
  exit(1);
}

/* The per-fiber handler context (lib/sp_exc_ctx.h): the operations that touch
   only the context itself. */
void *sp_exc_ctx_new(void) {
  sp_exc_ctx_t *ctx = (sp_exc_ctx_t *)calloc(1, sizeof(sp_exc_ctx_t));
  if (!ctx) sp_oom_die();
  return ctx;
}
/* An iteration belongs to the Hash, even while its Fiber is stopped.
   Index only saved contexts carrying iteration frames. This is a weak
   list: a discarded Fiber unlinks on disposal and retains no GC roots.
   Do not allocate, raise or enter a safepoint while holding the lock. */
static sp_exc_ctx_t *hash_contexts;
static int hash_context_lock, hash_context_count;

/* Discarding a Fiber suspended inside Hash iteration never runs the
   iteration's ensure in CRuby. Keep one weak guard per such Hash until
   its finalizer forgets it, without retaining the Fiber or its stack. */
typedef struct sp_hash_guard {
  const void *hash;
  struct sp_hash_guard *next;
} sp_hash_guard;
static sp_hash_guard *abandoned_hashes[256];

static void hash_context_lock_take(void) {
  while (SP_ATOMIC_EXCHANGE(&hash_context_lock, 1, __ATOMIC_ACQUIRE)) {}
}
static void hash_context_lock_drop(void) {
  SP_ATOMIC_STORE(&hash_context_lock, 0, __ATOMIC_RELEASE);
}
static sp_hash_guard **hash_guard_slot(const void *h) {
  sp_hash_guard **p = &abandoned_hashes[((uintptr_t)h >> 4) & 255];
  while (*p && (*p)->hash != h) p = &(*p)->next;
  return p;
}
static void hash_context_abandon(sp_exc_ctx_t *x) {
  if (!x->hash_linked) return;
  for (int i = 0; i < x->rrn; i++) {
    if (x->rrf[i].kind != SP_POLY_RECUR_HASH_ITER) continue;
    sp_hash_guard *g = malloc(sizeof *g);
    if (!g) sp_oom_die();
    hash_context_lock_take();
    const void *h = x->rrf[i].a;  /* already NULL if the Hash was swept first */
    sp_hash_guard **slot = hash_guard_slot(h);
    if (h && !*slot) {
      g->hash = h;
      g->next = NULL;
      *slot = g;
      SP_ATOMIC_ADD_FETCH(&hash_context_count, 1, __ATOMIC_RELEASE);
      g = NULL;
    }
    hash_context_lock_drop();
    free(g);
  }
}
static void hash_context_remove(sp_exc_ctx_t *x) {
  if (!x->hash_linked) return;
  hash_context_lock_take();
  sp_exc_ctx_t **cursor = &hash_contexts;
  while (*cursor != x) cursor = &(*cursor)->hash_next;
  *cursor = x->hash_next;
  x->hash_linked = 0;
  x->hash_next = NULL;
  SP_ATOMIC_ADD_FETCH(&hash_context_count, -1, __ATOMIC_RELEASE);
  hash_context_lock_drop();
}
static void hash_context_add(sp_exc_ctx_t *x) {
  hash_context_lock_take();
  x->hash_next = hash_contexts;
  hash_contexts = x;
  x->hash_linked = 1;
  SP_ATOMIC_ADD_FETCH(&hash_context_count, 1, __ATOMIC_RELEASE);
  hash_context_lock_drop();
}
/* A dead Hash can be swept before the suspended Fiber referring to it.
   Invalidate every such weak reference before the allocator reuses its
   address. A live Fiber roots its receiver independently of this index. */
static int hash_context_visit(const void *h, int forget, sp_int (*next)(sp_int, const void *), const void *arg) {
  if (!SP_ATOMIC_LOAD(&hash_context_count, __ATOMIC_ACQUIRE)) return 0;
  hash_context_lock_take();
  int found = 0;
  sp_hash_guard *removed = NULL;
  if (!next) {
    sp_hash_guard **slot = hash_guard_slot(h);
    if (*slot) {
      found = 1;
      if (!forget) goto done;
      removed = *slot;
      *slot = removed->next;
      SP_ATOMIC_ADD_FETCH(&hash_context_count, -1, __ATOMIC_RELEASE);
    }
  }
  for (sp_exc_ctx_t *x = hash_contexts; x; x = x->hash_next) {
    for (int i = 0; i < x->rrn; i++) {
      if (x->rrf[i].kind != SP_POLY_RECUR_HASH_ITER || x->rrf[i].a != h) continue;
      found = 1;
      if (next) x->rrf[i].hash_next = next(x->rrf[i].hash_next, arg);
      else if (forget) x->rrf[i].a = NULL;
      else goto done;
    }
  }
done:
  hash_context_lock_drop();
  free(removed);
  return found;
}
int sp_hash_iter_suspended(const void *h) { return hash_context_visit(h, 0, NULL, NULL); }
void sp_hash_iter_forget(const void *h) { hash_context_visit(h, 1, NULL, NULL); }
void sp_hash_iter_relocate(const void *h, sp_int (*next)(sp_int, const void *), const void *arg) {
  for (int i = sp_poly_recur_top; i-- > 0;) {
    sp_poly_recur_frame *f = &sp_poly_recur_stack[i];
    if (f->kind == SP_POLY_RECUR_HASH_ITER && f->a == h) f->hash_next = next(f->hash_next, arg);
  }
  hash_context_visit(h, 0, next, arg);
}

void sp_exc_ctx_free(void *p) {
  sp_exc_ctx_t *x = (sp_exc_ctx_t *)p;
  if (!x) return;
  hash_context_abandon(x);
  hash_context_remove(x);
#ifdef SP_CEXT
  sp_cext_arena_context_dispose(&x->cext_arena);
#endif
  free(x->ef);
  free(x->cf);
  free(x->bf);
  free(x->shand);
  free(x->rrf);
  free(x);
}
/* A park's snapshot, once loaded: its arena is the thread's live one again,
   so only the context goes. */
void sp_exc_ctx_free_loaded(void *p) {
  sp_exc_ctx_t *x = (sp_exc_ctx_t *)p;
  if (!x) return;
#ifdef SP_CEXT
  memset(&x->cext_arena, 0, sizeof x->cext_arena);
#endif
  sp_exc_ctx_free(x);
}
void sp_exc_ctx_mark(void *p) {            /* GC: mark a suspended fiber's carried exc objects */
  sp_exc_ctx_t *x = (sp_exc_ctx_t *)p;
  /* a running fiber's context is a stale copy (see `live`): its live
     handler state is the worker's, published when the worker parked */
  if (!x || x->live) return;
  for (int i = 0; i < x->en; i++) if (x->ef[i].obj) sp_gc_mark(x->ef[i].obj);
  /* a suspended fiber's proc-return chain (nodes on its preserved C stack) may
     carry an in-flight return value; mark each so it survives a GC during yield. */
  for (sp_proc_home *h = x->prhead; h; h = h->prev) sp_mark_rbval(h->val);
  for (int i = 0; i < x->bn; i++) sp_mark_rbval(x->bf[i].val);   /* carried break scopes */
  for (int i = 0; i < x->cn; i++) sp_mark_rbval(x->cf[i].val);   /* and catch values */
  for (int i = 0; i < x->rn; i++) if (x->shand[i]) sp_gc_mark(x->shand[i]);  /* handled excs */
  if (x->icause) sp_gc_mark(x->icause);   /* the one a suspended ensure body runs for */
}

#ifdef SP_EXC_ABORT
/* --exceptions=abort: an unwind that needed a frame to catch it (see
   sp_setjmp.h). sp_raise_cls has reported the exception by then; what is
   left is the host's failure, a trap. */
SP_NORETURN void sp_exc_abort_trap(void) {
  fflush(stdout);
  fflush(stderr);
  __builtin_trap();
}
#endif

/* The handler stacks a generated program pushes and pops (begin/rescue/
   ensure, catch/throw, break scopes, proc-return homes) and the unwind in
   flight, declared and documented in spinel_rt.h. Defined here, once, so the
   runtime functions that walk them can live in this archive rather than be
   compiled into every program. Per worker (SP_TLS) in the threaded build. */
#include "sp_alloc.h"   /* sp_str_empty */
const int SP_EXC_DEPTHS_SYM(SP_EXC_STACK_MAX, SP_CATCH_STACK_MAX) = 1;
#ifndef SP_TLS_GROUP
SP_TLS_BIG jmp_buf sp_exc_stack[SP_EXC_STACK_MAX];
SP_TLS const char *sp_exc_msg[SP_EXC_STACK_MAX];
SP_TLS int sp_exc_rootmark[SP_EXC_STACK_MAX];
#endif
#ifdef SP_CEXT
SP_TLS sp_cext_arena_mark sp_exc_cextmark[SP_EXC_STACK_MAX];
#endif
#ifndef SP_TLS_GROUP
SP_TLS volatile int sp_exc_top = 0;
#endif
SP_TLS int sp_exc_mm_why;
#ifndef SP_TLS_GROUP
SP_TLS const char *sp_exc_cls[SP_EXC_STACK_MAX];
#endif
SP_TLS volatile const char *sp_last_exc_cls = sp_str_empty;
#ifndef SP_TLS_GROUP
SP_TLS void *sp_exc_obj[SP_EXC_STACK_MAX];
SP_TLS void *sp_pending_exc_obj = NULL;
SP_TLS void *sp_pending_cause = NULL;
SP_TLS void *sp_inflight_cause = NULL;
SP_TLS int sp_bt_keep = 0;
SP_TLS void *sp_explicit_cause = NULL;
SP_TLS int sp_explicit_cause_set = 0;
SP_TLS int sp_reraise_continues = 0;
SP_TLS void *sp_exc_handling[SP_EXC_STACK_MAX];
#endif
/* Set while the bottom of the handler stack is the exception an at_exit hook
   or END block started with, not one it handles. It belongs to the fiber
   running the hook, so it travels with the handler stack: a thread or fiber
   that runs during the hook starts without it. */
#ifndef SP_TLS_GROUP
SP_TLS int sp_at_exit_inherited = 0;
SP_TLS int sp_rescue_sp = 0;
SP_TLS int sp_rescue_mark[SP_EXC_STACK_MAX];
SP_TLS int sp_poly_recur_mark[SP_EXC_STACK_MAX];
SP_TLS void *sp_re_frame_top = NULL;
SP_TLS void (*sp_re_unwind_hook)(int to_catch, int idx) = NULL;
SP_TLS void (*sp_re_unwind_to_hook)(void *top) = NULL;
SP_TLS int sp_unwind_kind = SP_UNWIND_NONE;
#endif
SP_TLS int sp_unwind_target = -1;
#ifndef SP_TLS_GROUP
SP_TLS int sp_unwind_exc_top = 0;
SP_TLS struct sp_proc_home *sp_unwind_home = NULL;
SP_TLS_BIG jmp_buf sp_catch_stack[SP_CATCH_STACK_MAX];
SP_TLS const char *sp_catch_tag[SP_CATCH_STACK_MAX];
SP_TLS unsigned char sp_catch_tag_kind[SP_CATCH_STACK_MAX];
#endif
SP_TLS_BIG sp_RbVal sp_catch_val[SP_CATCH_STACK_MAX];
#ifndef SP_TLS_GROUP
SP_TLS int sp_catch_exc_top[SP_CATCH_STACK_MAX];
SP_TLS int sp_catch_rootmark[SP_CATCH_STACK_MAX];
SP_TLS int sp_catch_recur_mark[SP_CATCH_STACK_MAX];
SP_TLS int sp_catch_brk_top[SP_CATCH_STACK_MAX];
SP_TLS volatile int sp_catch_top = 0;
SP_TLS jmp_buf *sp_brk_stack;
#endif
SP_TLS sp_RbVal *sp_brk_val;
#ifndef SP_TLS_GROUP
SP_TLS sp_int *sp_brk_serial;
SP_TLS int *sp_brk_exc_top;
SP_TLS int *sp_brk_recur_mark;
SP_TLS void **sp_brk_re_top;
SP_TLS volatile int sp_brk_top = 0;
SP_TLS sp_proc_home *sp_proc_ret_head = NULL;
#endif
/* Shared counters (not SP_TLS) and singleton catch-tag sentinels so serials,
   home ids, autotags, and nil/true/false catch tags stay globally unique and
   identical across translation units (--incremental / --jobs=N) and workers. */
sp_int sp_catch_seq = 0;
const char sp_catch_nil_tag = 0, sp_catch_true_tag = 0, sp_catch_false_tag = 0;
sp_int sp_brk_seq = 1;
sp_int sp_proc_home_seq = 0;

/* Grow a per-fiber snapshot buffer to hold at least `need` elements.
   The first allocation sizes to `need` (a fiber typically holds a single
   trampoline frame); further growths double so deep nesting stays O(n). */
static void *sp_exc_grow(void *buf, int *cap, int need, size_t elem) {
  if (need <= *cap) return buf;
  int nc = *cap ? *cap : need;
  while (nc < need) {
    if (nc > INT_MAX / 2) { nc = need; break; }
    nc *= 2;
  }
  if ((size_t)nc > SIZE_MAX / elem) sp_oom_die();
  void *p = realloc(buf, (size_t)nc * elem);
  if (!p) sp_oom_die();
  *cap = nc;
  return p;
}

/* The per-fiber handler context's save and load (spinel_rt.h describes the
   context): the live prefix of every handler array into the outgoing fiber's
   context and out of the incoming one's. */
void sp_exc_ctx_save(void *p) {            /* current globals -> ctx */
  sp_exc_ctx_t *x = (sp_exc_ctx_t *)p;
  hash_context_remove(x);
  x->live = 0;
  int n = sp_exc_top;
  x->ef = (sp_exc_saved_frame *)sp_exc_grow(x->ef, &x->ecap, n, sizeof(*x->ef));
#ifdef SP_CEXT
  sp_cext_arena_context_save(&x->cext_arena);
#endif
  for (int i = 0; i < n; i++) {
    sp_exc_saved_frame *f = &x->ef[i];
    memcpy(&f->jb, &sp_exc_stack[i], sizeof(jmp_buf));
    f->msg = sp_exc_msg[i]; f->cls = sp_exc_cls[i]; f->obj = sp_exc_obj[i];
    f->root_mark = sp_exc_rootmark[i]; f->rescue_mark = sp_rescue_mark[i];
    /* the arm's walk-path depth travels with the arm: two green threads whose
       handlers sit at the same index would otherwise share one slot, and a
       raise in one would restore the other's depth -- a HIGHER one resurrects
       frames that belong to the other context (see sp_poly_recur_mark) */
    f->recur_mark = sp_poly_recur_mark[i];
#ifdef SP_CEXT
    f->cext_mark = sp_exc_cextmark[i];
#endif
  }
  x->en = n;
  int m = sp_catch_top;
  x->cf = (sp_catch_saved_frame *)sp_exc_grow(x->cf, &x->ccap, m, sizeof(*x->cf));
  for (int i = 0; i < m; i++) {
    sp_catch_saved_frame *f = &x->cf[i];
    memcpy(&f->jb, &sp_catch_stack[i], sizeof(jmp_buf));
    f->tag = sp_catch_tag[i]; f->tag_kind = sp_catch_tag_kind[i];
    f->val = sp_catch_val[i]; f->exc_top = sp_catch_exc_top[i];
    f->recur_mark = sp_catch_recur_mark[i]; f->root_mark = sp_catch_rootmark[i];
    f->brk_top = sp_catch_brk_top[i];
  }
  x->cn = m;
  int bn = sp_brk_top;
  x->bf = (sp_brk_saved_frame *)sp_exc_grow(x->bf, &x->bcap, bn, sizeof(*x->bf));
  for (int i = 0; i < bn; i++) {
    sp_brk_saved_frame *f = &x->bf[i];
    memcpy(&f->jb, &sp_brk_stack[i], sizeof(jmp_buf));
    f->val = sp_brk_val[i]; f->serial = sp_brk_serial[i];
    f->exc_top = sp_brk_exc_top[i]; f->recur_mark = sp_brk_recur_mark[i];
    f->re_top = sp_brk_re_top[i];
  }
  x->bn = bn;
  x->prhead = sp_proc_ret_head;
  x->uk = sp_unwind_kind; x->ut = sp_unwind_target; x->ue = sp_unwind_exc_top; x->uh = sp_unwind_home;
  int rn = sp_rescue_sp;
  x->shand = (void **)sp_exc_grow(x->shand, &x->rcap, rn, sizeof(*x->shand));
  for (int i = 0; i < rn; i++) x->shand[i] = sp_exc_handling[i];
  x->rn = rn; x->hooked = sp_at_exit_inherited; x->pcause = sp_pending_cause; x->icause = sp_inflight_cause;
  x->mmw = sp_exc_mm_why;
  x->retop = sp_re_frame_top;
  x->reunwind = sp_re_unwind_hook; x->reunwind_to = sp_re_unwind_to_hook;
  /* The container-walk path travels with the green thread, like the handler
     stack above it: a fiber suspended in the middle of an #inspect resumes
     still knowing what it was inside, and the fiber that runs meanwhile starts
     from an empty path rather than reading this one's frames. Almost always
     nothing to copy -- a yield lands between walks, not inside one. */
  int rrn = sp_poly_recur_top;
  x->rrf = (sp_poly_recur_frame *)sp_exc_grow(x->rrf, &x->rrcap, rrn, sizeof(*x->rrf));
  for (int i = 0; i < rrn; i++) x->rrf[i] = sp_poly_recur_stack[i];
  x->rrn = rrn;
  for (int i = 0; i < rrn; i++)
    if (x->rrf[i].kind == SP_POLY_RECUR_HASH_ITER) { hash_context_add(x); break; }
}
/* The final transfer skips the usual context save. Keep the arena
   with the finished fiber so context disposal can release its storage. */
void sp_exc_ctx_keep_cext(void *p) {
#ifdef SP_CEXT
  sp_cext_arena_context_save(&((sp_exc_ctx_t *)p)->cext_arena);
#else
  (void)p;
#endif
}
void sp_exc_ctx_load(void *p) {            /* ctx -> current globals */
  sp_exc_ctx_t *x = (sp_exc_ctx_t *)p;
  hash_context_remove(x);
  x->live = 1;
#ifdef SP_CEXT
  sp_cext_arena_context_load(&x->cext_arena);
#endif
  for (int i = 0; i < x->en; i++) {
    const sp_exc_saved_frame *f = &x->ef[i];
    memcpy(&sp_exc_stack[i], &f->jb, sizeof(jmp_buf));
    sp_exc_msg[i] = f->msg; sp_exc_cls[i] = f->cls; sp_exc_obj[i] = f->obj;
    sp_poly_recur_mark[i] = f->recur_mark;
    sp_exc_rootmark[i] = f->root_mark; sp_rescue_mark[i] = f->rescue_mark;
#ifdef SP_CEXT
    sp_exc_cextmark[i] = f->cext_mark;
#endif
  }
  sp_exc_top = x->en;
  /* the marker covers one slot past top (handler consumption window); zero
     it so a stale entry from another fiber's context is never chased */
  if (x->en < SP_EXC_STACK_MAX) { sp_exc_msg[x->en] = 0; sp_exc_obj[x->en] = 0; }
  for (int i = 0; i < x->cn; i++) {
    const sp_catch_saved_frame *f = &x->cf[i];
    memcpy(&sp_catch_stack[i], &f->jb, sizeof(jmp_buf));
    sp_catch_tag[i] = f->tag; sp_catch_tag_kind[i] = f->tag_kind;
    sp_catch_val[i] = f->val; sp_catch_exc_top[i] = f->exc_top;
    sp_catch_recur_mark[i] = f->recur_mark; sp_catch_rootmark[i] = f->root_mark;
    sp_catch_brk_top[i] = f->brk_top;
  }
  sp_catch_top = x->cn;
  for (int i = 0; i < x->bn; i++) {
    const sp_brk_saved_frame *f = &x->bf[i];
    memcpy(&sp_brk_stack[i], &f->jb, sizeof(jmp_buf));
    sp_brk_val[i] = f->val; sp_brk_serial[i] = f->serial;
    sp_brk_exc_top[i] = f->exc_top; sp_brk_recur_mark[i] = f->recur_mark;
    sp_brk_re_top[i] = f->re_top;
  }
  sp_brk_top = x->bn;
  sp_proc_ret_head = x->prhead;
  sp_unwind_kind = x->uk; sp_unwind_target = x->ut; sp_unwind_exc_top = x->ue; sp_unwind_home = x->uh;
  for (int i = 0; i < x->rn; i++) sp_exc_handling[i] = x->shand[i];
  sp_rescue_sp = x->rn; sp_at_exit_inherited = x->hooked; sp_pending_cause = x->pcause; sp_inflight_cause = x->icause;
  sp_exc_mm_why = x->mmw;
  sp_re_frame_top = x->retop;
  sp_re_unwind_hook = x->reunwind; sp_re_unwind_to_hook = x->reunwind_to;
  if (x->rrn > sp_poly_recur_cap) sp_poly_recur_grow(x->rrn);
  for (int i = 0; i < x->rrn; i++) sp_poly_recur_stack[i] = x->rrf[i];
  sp_poly_recur_top = x->rrn;
  sp_poly_recur_ixtop = 0;   /* the index described the other context's frames */
}

/* ---- Raising: sp_raise_cls and what it calls ---------------------------
   Moved from spinel_rt.h beside the handler stacks it walks, so that a
   program does not compile them. The at_exit table and drain (sp_at_exit_push,
   sp_at_exit_run) live here too; the symbol interner stays in the TU
   (sp_json_sym_intern_fn, set by its sp_tu_init). */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sp_bt.h"      /* the --debug backtrace a raise snapshots */
#include "sp_array.h"
/* A debug build's rescued exception: its backtrace, named from the frames
   its raise kept (sp_exc_take_backtrace), on its first read */
static void sp_exc_bt_from_frames(sp_Exception *e) {
  SP_GC_ROOT(e);
  sp_IntArray *f = (sp_IntArray *)e->bt_frames;
  void *buf[256];
  int n = f->len < 256 ? (int)f->len : 256;
  for (int i = 0; i < n; i++) buf[i] = (void *)(uintptr_t)f->data[f->start + i];
#if SP_BT_AVAILABLE
  sp_StrArray *bt = sp_bt_format(buf, n);
#else
  sp_StrArray *bt = sp_StrArray_new();
#endif
  sp_gc_wb((void *)e);
  e->backtrace = bt;
  e->bt_frames = NULL;
}
/* A rescue's exception takes the backtrace of the raise it lands from, unless
   it has one: the frames a --debug build captured, or in a release build the
   raise point's frame alone, kept as the site and made into its backtrace
   when that is read (sp_exc_backtrace), so a rescue allocates nothing for it */
void sp_exc_take_backtrace(sp_Exception *e) {
  /* (a frozen one takes none, as CRuby leaves its backtrace nil: one given
     it by set_backtrace is raised as a copy, sp_raise_exc) */
  if (e->backtrace || e->raise_site || sp_gc_is_frozen((void *)e)) return;
  e->has_bt_locs = 0;   /* (those kept over a set_backtrace(nil) are an earlier raise's) */
  e->bt_locs = sp_box_nil();
#if SP_BT_AVAILABLE
  /* (a debug build's: the frames, kept as they are and named when the
     backtrace is read, sp_exc_backtrace: naming them starts atos or
     addr2line, which a rescue that never reads it waited for) */
  if (sp_bt_enabled) {
    SP_GC_ROOT(e);
    sp_IntArray *f = sp_IntArray_new_cap(sp_bt_n > 0 ? sp_bt_n : 1);
    for (int i = 0; i < sp_bt_n; i++) f->data[i] = (sp_int)(uintptr_t)sp_bt_buf[i];
    f->len = sp_bt_n;
    /* the barrier after the allocation */
    sp_gc_wb((void *)e);
    e->bt_frames = f;
    e->raise_site = &sp_raise_site_none;   /* (a raise's frames) */
    return;
  }
#endif
  e->raise_site = sp_raise_last_site ? sp_raise_last_site : &sp_raise_site_none;
}
int sp_exc_signal_of(const char *cls, const char *msg, void *ending);   /* lib/sp_cold.c */
void sp_exc_resignal(int no);   /* lib/sp_cold.c */
/* lib/sp_sched.c: kills the other threads at an exit, once the hooks have run */
void (*sp_exc_kill_threads_fn)(void) = NULL;
/* the program's at_exit drain, which answers the status to exit with; then
   the threads still alive are killed and their ensure clauses run, as
   CRuby's are when the program ends by an exit or an uncaught raise */
static int sp_exc_at_exit(int status) {
  int st = sp_at_exit_run(status);
  if (sp_exc_kill_threads_fn) sp_exc_kill_threads_fn();
  return st;
}
/* The scheduler's look at main's pending interrupts as the program ends
   (sp_sched_end_check); sp_at_exit_run calls it ahead of the hooks. */
void (*sp_exit_check_ints_fn)(void) = NULL;
/* Set once a hook is registered: a raise nothing takes then ends the program
   with an exception its hooks can read. A program without hooks reaches its
   end allocating nothing for it. */
static int sp_at_exit_armed = 0;
int sp_at_exit_is_armed(void) {
  return SP_ATOMIC_LOAD(&sp_at_exit_armed, __ATOMIC_ACQUIRE);
}
static struct sp_Proc **sp_at_exit_hooks = NULL;
static size_t sp_at_exit_count = 0;
static size_t sp_at_exit_cap = 0;
#ifdef SP_THREADS
static pthread_mutex_t sp_at_exit_lock = PTHREAD_MUTEX_INITIALIZER;
#define SP_AT_EXIT_LOCK()   sp_mutex_rt_lock(&sp_at_exit_lock)
#define SP_AT_EXIT_UNLOCK() sp_mutex_rt_unlock(&sp_at_exit_lock)
#else
#define SP_AT_EXIT_LOCK()   ((void)0)
#define SP_AT_EXIT_UNLOCK() ((void)0)
#endif
struct sp_Proc *sp_at_exit_push(struct sp_Proc *p) {
  SP_AT_EXIT_LOCK();
  if (sp_at_exit_count >= sp_at_exit_cap) {
    if (sp_at_exit_cap > (SIZE_MAX / sizeof(*sp_at_exit_hooks)) / 2) {
      SP_AT_EXIT_UNLOCK();
      sp_oom_die();
    }
    size_t nc = sp_at_exit_cap ? sp_at_exit_cap * 2 : 16;
    struct sp_Proc **nb = (struct sp_Proc **)realloc(sp_at_exit_hooks, nc * sizeof(*sp_at_exit_hooks));
    if (!nb) {
      SP_AT_EXIT_UNLOCK();
      sp_oom_die();
    }
    sp_at_exit_hooks = nb;
    sp_at_exit_cap = nc;
  }
  sp_at_exit_hooks[sp_at_exit_count++] = p;
  SP_ATOMIC_STORE(&sp_at_exit_armed, 1, __ATOMIC_RELEASE);
  SP_AT_EXIT_UNLOCK();
  return p;
}
/* What the hooks read as `$!`: the exception ending the program, and after a
   hook that raises or exits, that hook's. */
void *sp_at_exit_errinfo = NULL;
void *sp_exc_detailed_proc = NULL;   /* the block packages/detailed_message installed */
/* GC: the roots a raise keeps between its throw and the handler that takes
   it. Here rather than in the header, every program compiled its own copy of
   these markers. The window of the exception stack is [0, sp_exc_top]; the
   slots above it are cleared, since a slot that leaves the window keeps its
   pointer, and pushing back over it would cover a dangling one (#3404). The
   collecting worker clears its own here, and a worker that parks for another's
   collection clears its own when it publishes (sp_publish_worker_roots), since
   only the owner may write its thread-local window. */
void sp_exc_clear_above_window(void) {
  for (int i = sp_exc_top + 1; i < SP_EXC_STACK_MAX; i++) {
    sp_exc_obj[i] = NULL;
    sp_exc_msg[i] = NULL;
  }
}
/* Most raises pass string literals (rodata, marker byte not 0xfe: a no-op for
   sp_mark_string), but a message built by sp_sprintf is a heap string; unmarked,
   a collection between the raise and the handler reading it would sweep it and
   leave sp_exc_msg[i] dangling. */
void sp_mark_in_flight_exceptions(void) {
  /* <=: a rescue arm pops its frame (sp_exc_top--) BEFORE materializing the
     exception from the popped slot, and that materialization allocates -- the
     just-consumed message/object at [sp_exc_top] must survive it. */
  for (int i = 0; i <= sp_exc_top && i < SP_EXC_STACK_MAX; i++) {
    sp_mark_string(sp_exc_msg[i]);
    if (sp_exc_obj[i]) sp_gc_mark(sp_exc_obj[i]);  /* carried subclass object + its ivars */
  }
  sp_exc_clear_above_window();
  if (sp_pending_exc_obj) sp_gc_mark(sp_pending_exc_obj);
  if (sp_pending_cause) sp_gc_mark(sp_pending_cause);
  if (sp_inflight_cause) sp_gc_mark(sp_inflight_cause);
  for (int i = 0; i < sp_rescue_sp; i++)
    if (sp_exc_handling[i]) sp_gc_mark(sp_exc_handling[i]);  /* handled exceptions */
  if (sp_at_exit_errinfo) sp_gc_mark(sp_at_exit_errinfo);
  if (sp_exc_detailed_proc) sp_gc_mark(sp_exc_detailed_proc);
}
/* The in-flight break values -- ensures between the throw and the landing can
   allocate and collect. */
extern struct sp_Proc *sp_trap_proc[SP_SIG_MAX];   /* the program's Signal.trap table */
void sp_mark_brk_vals(void) {
  for (int i = 0; i < sp_brk_top; i++) sp_mark_rbval(sp_brk_val[i]);
  /* in-flight catch/throw values: same throw-to-landing lifetime story
     (slots are nil-initialized at catch entry, so every entry is valid) */
  for (int i = 0; i < sp_catch_top; i++) sp_mark_rbval(sp_catch_val[i]);
  /* cause chain in flight between a raise and its handler */
  if (sp_pending_cause) sp_gc_mark(sp_pending_cause);
  if (sp_inflight_cause) sp_gc_mark(sp_inflight_cause);
  if (sp_explicit_cause) sp_gc_mark(sp_explicit_cause);
  /* introspection values staged between a raise and its handler */
  if (sp_pending_exc_flags & 1) sp_mark_rbval(sp_pending_exc_recv);
  if (sp_pending_exc_flags & 2) sp_mark_rbval(sp_pending_exc_key);
  if (sp_pending_exc_flags & 4) sp_mark_rbval(sp_pending_exc_val);
  /* installed Signal.trap proc handlers stay live */
  for (int si = 0; si < SP_SIG_MAX; si++)
    if (sp_trap_proc[si]) sp_gc_mark(sp_trap_proc[si]);
}
/* The current fiber's chain of in-flight return values (suspended fibers are
   handled by sp_exc_ctx_mark). Each node's val is sp_box_nil() until a return
   is delivered, so this is cheap and safe when no return is in flight. */
void sp_mark_proc_homes(void) {
  for (sp_proc_home *h = sp_proc_ret_head; h; h = h->prev) sp_mark_rbval(h->val);
}
/* The roots the generated unit's sp_re_mark_globals hands the collector.
   The unit passes what is its own: its frozen-string table, its Symbol names,
   `$0` and `$\`. The rest are the archive's, or one definition the archive and
   the program share (`$-i`, `$/`). Compiled here, no program compiles the walk
   or a verify-phase test per group.

   The sub-markers inline away, so a fault in one of them reports as this frame
   with nothing to distinguish them. Under verify, name the group being walked:
   `phase=globals` alone cannot say whether the bad pointer came from the regex
   registers, the exception stack, a proc-return home, a break value or fiber
   storage (#3404). Costs a store per group and only when verify is on. */
void sp_mark_rt_roots(void);   /* lib/sp_cold.c */
void sp_mark_fiber_root_storage(void);   /* lib/sp_fiber.c */
extern const char *sp_argf_inplace;      /* lib/sp_cold.c */
void sp_mark_rt_globals(sp_fstr_table *fstr, sp_sym_name_cache *syms,
                        const char *program_name, const char *ors) {
#define SP_GLB_PHASE(x) do { if (sp_gc_verify_on()) sp_gc_dbg_phase = (x); } while (0)
  /* the regex registers, ARGV and ARGF, the top-level self and the proc
     calling convention's side channel */
  sp_mark_rt_roots();
  SP_GLB_PHASE("globals:fstrings");
  sp_fstr_mark(fstr);
  SP_GLB_PHASE("globals:symbol-names");
  sp_sym_name_cache_mark(syms);
  SP_GLB_PHASE("globals:exceptions");
  sp_mark_in_flight_exceptions();
  SP_GLB_PHASE("globals:proc-homes");
  sp_mark_proc_homes();
  SP_GLB_PHASE("globals:break-values");
  sp_mark_brk_vals();
  SP_GLB_PHASE("globals:fiber-storage");
  sp_mark_fiber_root_storage();
  /* $0 is a heap string held by the unit's static and by nothing the program
     can name (a full string sweep freed it once, and later reads came from
     whatever the slot held next); sp_str_empty and the literal it starts as
     are not heap strings, and sp_mark_string skips those. */
  SP_GLB_PHASE("globals:program-name");
  sp_mark_string(program_name);
  sp_mark_string(sp_rs);
  sp_mark_string(sp_argf_inplace);
  sp_mark_string(ors);
  SP_GLB_PHASE("globals:at-exit");
  for (size_t i = 0; i < sp_at_exit_count; i++)
    if (sp_at_exit_hooks[i]) sp_gc_mark(sp_at_exit_hooks[i]);
  SP_GLB_PHASE("globals");
#undef SP_GLB_PHASE
}
/* A raise nothing takes as a rescue arm would have it: the object it carries,
   or one made for it, with the cause it was raised with. */
void *sp_exc_ending_obj(const char *cls, const char *msg, void *obj, void *cause) {
  sp_Exception *e = obj ? (sp_Exception *)obj : sp_exc_new_for_catch(cls, msg);
  if (!e->cause) { sp_gc_wb((void *)e); e->cause = (sp_Exception *)cause; }
  return e;
}
/* Drop the catch entries, break scopes and proc-return homes a jump unwinds
   past before entering sp_exc_stack[sp_exc_top - 1]. Entries opened inside
   that handler die with the C frames the longjmp skips over.

   Each of the three records the exception depth at its own entry, so "opened
   inside the landing frame" reads the same on all of them: the landing frame
   was armed at sp_exc_top-1, so anything entered after it recorded sp_exc_top
   or more, and anything entered before it recorded less.

   A transfer may cross several handlers. Each jump drops only the scopes
   crossed on that leg, so an ensure can still use targets outside its
   landing frame. */
static void sp_handler_stacks_unwind(void) {
  /* a dead catch entry is worse than a leak: sp_catch_top has a fixed bound, so
     a raise out of a catch in a loop walks it off the end -- and a later `throw`
     that matches one longjmps into a finished frame */
  while (sp_catch_top > 0 && sp_catch_exc_top[sp_catch_top - 1] >= sp_exc_top)
    sp_catch_top--;
  /* a home node whose method the raise unwinds past: a later proc-return to it
     must miss and raise LocalJumpError, not longjmp into a freed C frame */
  while (sp_proc_ret_head && sp_proc_ret_head->exc_top >= sp_exc_top)
    sp_proc_ret_head = sp_proc_ret_head->prev;
  /* and a break scope, addressed by serial, for the same reason */
  while (sp_brk_top > 0 && sp_brk_exc_top[sp_brk_top - 1] >= sp_exc_top)
    sp_brk_top--;
}
/* The quote closing the method name that opens at q1. A method name may hold
   a quote (:"a'b"), so in a "... method 'NAME' for ..." message it is the last
   one before " for " (" called for "), not the next one; elsewhere the next. */
static const char *sp_exc_name_close(const char *msg, const char *q1) {
  const char *close = NULL;
  if (q1 - msg >= 7 && memcmp(q1 - 7, "method ", 7) == 0)
    for (const char *p = q1 + 1; (p = strchr(p, '\'')); p++)
      if (strncmp(p + 1, " for ", 5) == 0 || strncmp(p + 1, " called for ", 12) == 0) close = p;
  return close ? close : strchr(q1 + 1, '\'');
}
/* Build the carried NameError/NoMethodError with #name recovered from the
   message's quoted method name (see sp_raise_cls, #2758). */
static void *sp_exc_recover_named(const char *cls, const char *msg) {
  /* the name as a span of the message, of whatever length it has: a name
     past a fixed buffer's size is still the name #name answers */
  const char *np = NULL;
  size_t n = 0;
  const char *q1 = strchr(msg, '\'');
  const char *q2 = q1 ? sp_exc_name_close(msg, q1) : NULL;
  if (q2 && q2 > q1 + 1) {
    np = q1 + 1;
    n = (size_t)(q2 - q1 - 1);
  }
  else if (strncmp(msg, "instance variable ", 18) == 0) {
    /* "instance variable @v not defined": the name is the unquoted token
       after the prefix, the ivar remove_instance_variable could not find */
    np = msg + 18;
    while (np[n] && np[n] != ' ') n++;
    if (n == 0) return NULL;
  }
  else {
    /* "uninitialized constant NAME": the name is the unquoted trailing token,
       the constant the message reports as missing (#3034) */
    /* ("private constant K::NAME referenced" names it the same way) */
    const char *pfx = "uninitialized constant ";
    const char *p;
    if (strncmp(msg, pfx, 23) == 0) p = msg + 23;
    else if (strncmp(msg, "private constant ", 17) == 0) p = msg + 17;
    else return NULL;
    /* (of `Q::NAME` the segment after the last `::`: the message names the
       scope too, which may print as no constant does, `#<Class:0x...>`) */
    for (const char *q = p; (q = strstr(q, "::")); q += 2) p = q + 2;
    while (p[n] && (isalnum((unsigned char)p[n]) || p[n] == '_')) n++;
    if (n == 0) return NULL;
    np = p;
  }
  sp_Exception *e = sp_exc_new_impl(cls, msg, NULL, 1);   /* msg already heapified by sp_raise_cls */
  SP_GC_ROOT(e);
  /* (the program's interner, which its TU installs; one with no Symbol has
     none, and nothing there reads the name) */
  if (sp_json_sym_intern_fn) {
    char stack_nb[128];
    char *nb = stack_nb;
    if (n >= sizeof stack_nb) {
      nb = (char *)malloc(n + 1);
      if (!nb) return e;
    }
    memcpy(nb, np, n); nb[n] = 0;
    e->xname = sp_box_sym(sp_json_sym_intern_fn(nb));
    if (nb != stack_nb) free(nb);
  }
  return e;
}
/* CRuby's tail format "<message> (<ClassName>)", prefixed by the raising frame
   and followed by its callers when the backtrace substrate is live (a --debug
   build). Without it there is no location to print, and an uncaught raise in a
   multi-file program said only what went wrong, never where (#3974). Frames
   are method-granularity, so there is no `:line:`. */
/* The text of the report: the message (the class's name when it has none) and
   the class in parentheses. The class is shown as it prints: an unnamed
   Class.new class prints its #<Class:0x...> form, and CRuby adds no
   "(Class)" suffix for it. */
/* The class goes after the first line of the message, and the other lines
   follow it, as CRuby reports and as sp_exc_detailed_text writes: a lone
   final newline is replaced by the class, and the other lines keep their
   bytes, and the report ends with a newline of its own. */
static void sp_exc_print_uncaught_text(const char *cls, const char *msg, int class_only) {
  const char *shown = sp_exc_cls_display(cls);
  const char *text = (!class_only && msg && *msg) ? msg : shown;
  if (class_only || sp_exc_cls_unnamed(shown)) { fprintf(stderr, "%s\n", text); return; }
  const char *nl = strchr(text, '\n');
  if (!nl) { fprintf(stderr, "%s (%s)\n", text, shown); return; }
  fprintf(stderr, "%.*s (%s)\n", (int)(nl - text), text, shown);
  if (nl[1]) fprintf(stderr, "%s\n", nl + 1);
}
static void sp_exc_print_uncaught_detail(const char *cls, const char *msg, int class_only, const char *detail) {
  if (!detail) { sp_exc_print_uncaught_text(cls, msg, class_only); return; }
  fwrite(detail, 1, sp_str_byte_len(detail), stderr);
  fputc('\n', stderr);
}
/* detail: the whole text a program's detailed_message answered, or NULL */
static void sp_exc_write_uncaught(const char *cls, const char *msg, sp_StrArray *bt, int class_only, const char *detail) {
#if SP_BT_AVAILABLE
  if (sp_bt_enabled && !bt && sp_bt_n > 0) bt = sp_bt_format(sp_bt_buf, sp_bt_n);
#endif
  /* (a release build's: its raise point's frame, or the backtrace the
     exception was given) */
  if (bt && bt->len > 0) {
    fprintf(stderr, "%s: ", sp_StrArray_get(bt, 0));
    sp_exc_print_uncaught_detail(cls, msg, class_only, detail);
    for (sp_int _i = 1; _i < bt->len; _i++)
      fprintf(stderr, "\tfrom %s\n", sp_StrArray_get(bt, _i));
    return;
  }
  sp_exc_print_uncaught_detail(cls, msg, class_only, detail);
}
/* (an embedder's own at_exit loop reports with it) */
void sp_exc_print_uncaught(const char *cls, const char *msg, sp_StrArray *bt) {
  sp_exc_write_uncaught(cls, msg, bt, 0, NULL);
}
/* The C stack ran out, or a handler stack did (sp_stack_too_deep). Either
   one CAN be rescued: the frames that filled the stack are about to be
   unwound, and the handler that catches it sits in one of them.
   Called from the SIGSEGV handler, on the alternate signal stack, so nothing
   here may allocate or take a lock -- sp_raise_cls does both. These are the
   three plain stores sp_raise_cls ends with, and the same longjmp: the
   landing pad reads the class and message from the slots, and restores the
   root watermark itself. With no handler armed there is nothing to jump to,
   so the caller's report stands and the process dies as before. */
static void sp_raise_from_fault(const char *cls, const char *msg) {
  if (sp_exc_top <= 0) return;   /* nothing armed: let the handler report */
  sp_ivtbl_tables_abandon();
  sp_exc_msg[sp_exc_top-1] = msg;
  sp_exc_cls[sp_exc_top-1] = cls;
  sp_exc_obj[sp_exc_top-1] = NULL;
  sp_pending_exc_obj = NULL;
  sp_pending_cause = NULL;
  sp_raise_site = NULL; sp_raise_last_site = NULL;   /* no raise point of the program's */
  sp_inflight_cause = NULL;
  sp_explicit_cause = NULL;
  sp_explicit_cause_set = 0;
  sp_last_exc_cls = cls;
  sp_unwind_kind = SP_UNWIND_NONE;
  sp_handler_stacks_unwind();
  sp_poly_recur_unwind();
#if defined(__NetBSD__)
  /* NetBSD keeps "on the signal stack" as a flag that only a context
     switch clears, and longjmp is none: the next overflow found the flag
     set, had nowhere to put its frame, and died of SIGILL */
  {
    volatile int left = 0;
    ucontext_t uc;
    getcontext(&uc);
    if (!left) { left = 1; uc.uc_flags = (uc.uc_flags & ~(_UC_STACK | _UC_SETSTACK)) | _UC_CLRSTACK; setcontext(&uc); }
  }
#endif
  longjmp(sp_exc_stack[sp_exc_top-1], 1);
}
void sp_raise_stack_overflow(void) {
  sp_raise_from_fault("SystemStackError", (&("\xff" "stack level too deep")[1]));
}
/* A release build read or wrote through nil's NULL in the program's or the
   runtime's own code (the fault handler in sp_fiber.c decides that): the
   call on nil CRuby rejects with NoMethodError. The handler knows neither
   the method nor the receiver's expression, so the message names neither;
   a --debug build checks the receiver before the call and names it. */
void sp_raise_null_fault(void) {
  sp_raise_from_fault("NoMethodError", (&("\xff" SP_NULL_FAULT_MSG)[1]));
}
/* Whether `obj` is on the cause chain that starts at `c` (c itself
   included). The walk stops at a cycle that does not pass through `obj`. */
static int sp_exc_cause_chain_reaches(sp_Exception *c, void *obj) {
  sp_Exception *slow = c;
  while (c) {
    if ((void *)c == obj) return 1;
    c = c->cause;
    if (!c) return 0;
    if ((void *)c == obj) return 1;
    c = c->cause;
    slow = slow->cause;
    if (c == slow) return 0;
  }
  return 0;
}
/* The cause a raise takes when none is named is `c`: the exception being
   handled, else the one an ensure body has in flight. An object raised again
   while one of its own effects is that exception (an exception whose cause
   chain leads back to it) keeps the cause it had: the other would close a
   ring, or make it its own cause. Every raise passes here, so the raised
   object comes in as a local and `c` is tested first: a raise made with
   nothing handled and nothing in flight goes on at that test. */
/* A frozen exception takes no implicit cause, as in CRuby: one first raised
   with `cause: nil` kept nil when raised again inside a rescue (#8276) */
static SP_INLINE void *sp_exc_implicit_cause(void *c, void *obj) {
  if (obj && sp_gc_is_frozen(obj)) return ((sp_Exception *)obj)->cause;
  if (c && obj && sp_exc_cause_chain_reaches((sp_Exception *)c, obj)) return ((sp_Exception *)obj)->cause;
  return c;
}
/* --exceptions=abort has no frame to jump to: every raise is reported as
   uncaught and traps (sp_setjmp.h) */
#ifdef SP_EXC_ABORT
# define SP_EXC_UNWINDS 0
static SP_TLS const char *sp_exc_reporting_class;
#else
# define SP_EXC_UNWINDS 1
#endif
/* The cause a raise leaves for what takes it. The implicit cause is the
   exception being handled, unless that is the very object raised: re-raised
   from its own rescue (a bare `raise`, `raise e`, or through an ensure), it
   keeps the cause it had instead of becoming its own -- the pending cause is
   that cause, so a rescue that stores the pending cause outright (a modifier
   rescue) keeps it too. An exception passing on (`pass`: no clause of the
   rescue it landed in matches it) is no new raise: its cause is the one on
   the object, or the one its raise left pending, nil among them. */
static void *sp_exc_raise_cause(int cont, int pass, void *raised) {
  if (cont && raised) return ((sp_Exception *)raised)->cause;
  if (sp_explicit_cause_set) return sp_explicit_cause;
  if (pass) return raised && ((sp_Exception *)raised)->cause ? (void *)((sp_Exception *)raised)->cause : sp_pending_cause;
  void *h = sp_cur_handled();
  if (h) return h == raised ? (void *)((sp_Exception *)raised)->cause : sp_exc_implicit_cause(h, raised);
  return sp_exc_implicit_cause(sp_inflight_cause, raised);
}

typedef struct {
  sp_Exception *exception;
  const char *text;     /* its #message */
  const char *detail;   /* or the program's detailed_message, in place of it */
  void *errinfo;        /* what `$!` is in it; NULL for the exception */
} sp_ExcReport;

int sp_exc_protect(void (*fn)(void *), void *ctx);

static void sp_exc_report_message(void *data) {
  sp_ExcReport *report = data;
  if (sp_user_exc_detailed_fn) {
    /* `$!` is the error that ends the program, or the last one an at_exit
       block raised (sp_exc_protect drops it when the method raises) */
    int depth = sp_rescue_sp;
    if (depth < SP_EXC_STACK_MAX) sp_exc_handling[sp_rescue_sp++] = report->errinfo ? report->errinfo : (void *)report->exception;
    report->detail = sp_user_exc_detailed_fn(report->exception, isatty(2) ? 1 : 0, sp_box_nil());
    sp_rescue_sp = depth;
  }
  else report->text = sp_user_exc_message_fn(report->exception);
}

/* Ask the program for the report's text; 1 when its method raised. */
static int sp_exc_run_report(const char *cls, sp_ExcReport *report) {
#ifdef SP_EXC_ABORT
  sp_exc_reporting_class = cls;
  sp_exc_report_message(report);
  sp_exc_reporting_class = NULL;
  return 0;
#else
  (void)cls;
  return sp_exc_protect(sp_exc_report_message, report);
#endif
}

SP_NORETURN SP_COLD void sp_raise_cls(const char *cls, const char *msg) {
#if defined(SP_EXC_ABORT) && !defined(SP_EXC_ABORT_REPORT)
  /* --exceptions=abort: nothing can rescue, so no exception object,
     hierarchy, backtrace or at_exit run. Report "Class: message" and trap
     (sp_exc_abort_trap flushes the streams); everything below becomes
     unreachable and the linker drops what only it used. A deferred or
     absent message prints the class alone. A --debug build's runtime
     (SP_EXC_ABORT_REPORT) gives the full uncaught report instead. What the
     program wrote to stdout goes out first, as it would ahead of an exit.
     Kernel#exit raises SystemExit only with an at_exit hook armed: it exits
     with its status and runs the hooks, as the full path does (by exact
     name, so the hierarchy tables stay out). A counted message prints its
     payload. */
  if (cls && !strcmp(cls, "SystemExit"))
    exit(sp_exc_at_exit(sp_exc_exit_status(sp_pending_exc_obj)));
  fflush(stdout);
  fputs(cls ? cls : "RuntimeError", stderr);
  if (msg && !sp_exc_msg_sentinel(msg)) {
    fputs(": ", stderr);
    if (sp_cmsg_p(msg)) fwrite(msg + SP_CMSG_HDR, 1, sp_cmsg_len(msg), stderr);
    else fputs(msg, stderr);
  }
  fputc('\n', stderr);
  sp_exc_abort_trap();
#endif
#ifdef SP_EXC_ABORT
  if (sp_exc_reporting_class) {
    sp_exc_print_uncaught_text(sp_exc_reporting_class, NULL, 1);
    sp_exc_abort_trap();
  }
#endif
  /* a raise leaves any region a signal may be raised in at once (#9222):
     what follows allocates */
  sp_sig_async_ok = 0;
  sp_ivtbl_tables_abandon();
  /* Launder the message into a String object and root the copy before anything
     below allocates. `msg` is the caller's own pointer and comes in one of two
     shapes, neither of which survives a collection here. A raiser that formats
     its text -- sp_sprintf, as sp_raise_poly_nomethod and its kin do -- hands
     over a heap string nothing roots, so the sweep inside sp_exc_recover_named,
     inside sp_exc_apply_staged, or inside the slot store below freed it under
     the reads that follow. A bare C literal, the other shape and by far the commoner one, cannot simply
     be rooted instead: it has no marker byte, so sp_mark_string would read -- and sometimes write -- the
     byte in front of it. Copying first and rooting the copy is the idiom
     lib/sp_exc.c documents above sp_exc_new; sp_msg_heapify allocates without
     giving the collector a turn, so there is no window between the two. The
     no-message sentinel keeps its identity: that identity is what tells an
     empty message apart from no message at all (#3711); the deferred one
     keeps it too, as what builds its text when it is read.
     The root is never popped, because this function longjmps -- and that costs
     nothing: every exception landing restores sp_gc_nroots to the watermark it
     recorded before its own setjmp (sp_exc_rootmark, or a C local in the
     Kernel#loop and enumerator landings), which discards this entry, and a
     fiber's trampoline hands the whole root stack back to its resumer. */
  /* a `raise` the program wrote (sp_raise_cls_u) is built by its own site's
     initialize version, or by none: the reopened initialize is not run again */
  int user_raise = sp_exc_user_raise;
  sp_exc_user_raise = 0;
  int cont = sp_reraise_continues;   /* an ensure resuming its exception (see there) */
  sp_reraise_continues = 0;
  if (msg && !sp_exc_msg_sentinel(msg)) {
    /* A counted message (sp_exc_msg_counted*) is already a fresh GC-heap
       string; unwrap a NUL-free frozen one to plain 0xfa text directly
       without an intermediate sp_msg_heapify copy. */
    if (sp_cmsg_p(msg)) msg = sp_exc_msg_plain(msg);
    else msg = sp_msg_heapify(msg);
  }
  SP_GC_ROOT_STR(msg);
#if SP_BT_AVAILABLE
  /* A pass-through or an ensure resuming its saved exception
     keeps the frames of the raise that made it, as CRuby does. */
  if (sp_bt_enabled && !sp_bt_keep && !cont) sp_bt_n = sp_bt_capture(sp_bt_buf, 256);
#endif
  /* ...and so its raise point's frame: this raise's own (none for a point
     that stores none), recorded just before it is delivered, as a raise
     inside the steps below records its own */
  const sp_raise_site_t *site = sp_raise_site;
  int pass = sp_bt_keep;   /* the exception goes on from a landing (sp_exc_raise_cause) */
  int site_fresh = !pass && !cont;
  sp_raise_site = NULL;
  sp_bt_keep = 0;
  /* A real exception supersedes any non-local unwind in flight (e.g. raised from
     inside an `ensure` running during a proc-return / throw): clear the unwind so
     an outer handler treats this as an exception, not a continued unwind. */
  sp_unwind_kind = SP_UNWIND_NONE;
  /* an object pending here belongs to a raise already made (a re-raise); one
     the steps below make for this raise is this raise's */
  int reinit_fresh = !sp_pending_exc_obj;
  /* the steps below build the object a rescue, an at_exit hook or the report
     reads; with none of them to read it the raise skips them. The report reads
     it only through a #message or #to_s the program defines: one reading #key
     on an uncaught `{}.fetch(:a)` gets :a, as in CRuby */
  int carried = sp_exc_top > 0 || sp_at_exit_is_armed() || sp_user_exc_message_fn != NULL || sp_user_exc_detailed_fn != NULL;
  /* NameError/NoMethodError#name: the runtime raisers' messages carry the
     offending name as the first quoted token ("undefined method 'foo' for
     ..."); materialize the carried object with #name set so a rescue binding
     reads it (#2758). Keyed on the exact runtime message shapes. A raise the
     program wrote (`raise NameError, :"undefined method 'x'"`, a message
     whose to_s gives that text) records no name or receiver, as in CRuby. */
  if (!user_raise && !sp_pending_exc_obj && msg && cls && carried &&
      (strcmp(cls, "NoMethodError") == 0 || strcmp(cls, "NameError") == 0) &&
      (strncmp(msg, "undefined method '", 18) == 0 ||
       strncmp(msg, "undefined local variable or method '", 36) == 0 ||   /* 36 = prefix len; 37 compared the NUL too (#3121) */
       strncmp(msg, "private method '", 16) == 0 ||      /* visibility refusals carry the name too */
       strncmp(msg, "protected method '", 18) == 0 ||
       strncmp(msg, "instance variable ", 18) == 0 ||   /* remove_instance_variable of an absent ivar */
       strncmp(msg, "uninitialized constant ", 23) == 0 ||   /* const_get / bad const (#3034) */
       strncmp(msg, "private constant ", 17) == 0))          /* a private constant read through its scope */
    sp_pending_exc_obj = sp_exc_recover_named(cls, msg);
  /* `raise KeyError, msg` (NameError, FrozenError) the program wrote records
     no key or receiver, where the runtime's raisers do: #key and #receiver
     raise ArgumentError on it, as in CRuby */
  if (user_raise && !sp_pending_exc_obj && msg && cls && carried &&
      (sp_exc_cls_matches(cls, "KeyError") || sp_exc_cls_matches(cls, "NameError") || sp_exc_cls_matches(cls, "FrozenError"))) {
    sp_Exception *ue = sp_exc_new_for_catch(cls, msg);
    ue->has_key = 0; ue->has_recv = 0;
    sp_pending_exc_obj = ue;
  }
  /* the introspection staging (receiver/key/value) rides the carried object */
  if (sp_pending_exc_flags && msg && cls && carried)
    sp_pending_exc_obj = sp_exc_apply_staged(cls, msg, sp_pending_exc_obj);
  sp_pending_exc_flags = 0;
  /* An error the runtime raises is built in CRuby by the class's #initialize,
     so a program's reopening of a builtin exception that defines one runs on
     it here (the compiled `raise` and `.new` run it themselves and raise the
     object, which is pending already). What it makes of the message is what
     the rescue and the report read. FiberKillSignal is the runtime's own. */
  /* (CRuby's NameError and KeyError raisers allocate the exception and fill its
     name, receiver and key themselves, without running #initialize) */
  if (sp_user_exc_reinit_fn && reinit_fresh && !user_raise && !cont && msg && cls && strcmp(cls, "FiberKillSignal") != 0 &&
      !sp_exc_cls_matches(cls, "NameError") && !sp_exc_cls_matches(cls, "KeyError")) {
#if SP_BT_AVAILABLE
    /* the initialize may raise and rescue inside itself, which overwrites the
       capture of this raise: it is put back when the hook returns (one that
       raises out of it leaves the new raise's own) */
    void *bt_keep[256];
    int bt_keep_n = sp_bt_n > 0 ? sp_bt_n : 0;
    if (bt_keep_n > 256) bt_keep_n = 256;
    if (bt_keep_n > 0) memcpy(bt_keep, sp_bt_buf, sizeof(void *) * (size_t)bt_keep_n);
#endif
    void *made = sp_user_exc_reinit_fn(cls, msg, sp_pending_exc_obj);
#if SP_BT_AVAILABLE
    if (bt_keep_n > 0) { memcpy(sp_bt_buf, bt_keep, sizeof(void *) * (size_t)bt_keep_n); sp_bt_n = bt_keep_n; }
#endif
    if (made) {
      sp_pending_exc_obj = made;
      msg = sp_msg_heapify(sp_exc_message((sp_Exception *)made));
      SP_GC_ROOT_STR(msg);
    }
  }
  /* An explicit `cause:` replaces the cause the raised object already
     carries, as CRuby's does: a rescue clause fills only an empty cause, so
     it never saw the new one. A frozen exception is raised as a copy that
     takes the cause, as in CRuby. A cause whose chain leads back to the
     object would close a cycle: CRuby raises ArgumentError instead. The
     object named as its own cause leaves its cause as it is. */
  if (carried && sp_explicit_cause_set && sp_explicit_cause && sp_pending_exc_obj) {
    if (sp_explicit_cause == sp_pending_exc_obj) {
      sp_explicit_cause = ((sp_Exception *)sp_pending_exc_obj)->cause;
    }
    else if (sp_exc_cause_chain_reaches((sp_Exception *)sp_explicit_cause, sp_pending_exc_obj)) {
      sp_explicit_cause = NULL; sp_explicit_cause_set = 0; sp_pending_exc_obj = NULL;
      sp_raise_cls("ArgumentError", "circular causes");
    }
    else {
      if (sp_gc_is_frozen(sp_pending_exc_obj)) sp_pending_exc_obj = sp_exc_dup((sp_Exception *)sp_pending_exc_obj);
      sp_gc_wb(sp_pending_exc_obj);
      ((sp_Exception *)sp_pending_exc_obj)->cause = (sp_Exception *)sp_explicit_cause;
    }
  }
  /* The slot takes the laundered copy made at the top of this function (or the
     bare-raise sentinel, or NULL) as it stands: it is already a managed
     one with a marker byte, so sp_mark_in_flight_exceptions can mark it from
     here to the landing, and copying it a second time would only reintroduce
     an allocation between the last read of the caller's pointer and this
     store. */
  /* Uncaught: CRuby's tail format "<message> (<ClassName>)", prefixed by the
     raising frame and followed by its callers when the backtrace substrate is
     live (a --debug build). Without it there is no location to print, and an
     uncaught raise in a multi-file program said only what went wrong, never
     where (#3974). Frames are method-granularity, so there is no `:line:`. */
  if (site_fresh) sp_raise_last_site = site;
  if (SP_EXC_UNWINDS && sp_exc_top > 0) { sp_exc_msg[sp_exc_top-1] = msg; sp_exc_cls[sp_exc_top-1] = cls; void *raised = sp_pending_exc_obj; sp_exc_obj[sp_exc_top-1] = raised; sp_pending_exc_obj = NULL; sp_pending_cause = sp_exc_raise_cause(cont, pass, raised); sp_inflight_cause = NULL; sp_explicit_cause = NULL; sp_explicit_cause_set = 0; sp_last_exc_cls = cls; sp_handler_stacks_unwind(); sp_poly_recur_unwind(); longjmp(sp_exc_stack[sp_exc_top-1], 1); }
  /* Nothing takes it, so it ends the program, and the at_exit hooks read it as `$!` */
  if (sp_at_exit_is_armed() && strcmp(cls, "FiberKillSignal") != 0) {
    sp_pending_cause = sp_exc_raise_cause(cont, pass, sp_pending_exc_obj);   /* the marker's, across the allocation */
    sp_at_exit_errinfo = sp_exc_ending_obj(cls, msg, sp_pending_exc_obj, sp_pending_cause);
  }
  /* Uncaught SystemExit terminates silently with its status (Kernel#exit).
     Read the status BEFORE the hooks run: it lives in the pending exception
     object, which nothing roots once the hooks start allocating. */
  if (sp_exc_cls_matches(cls, "SystemExit")) exit(sp_exc_at_exit(sp_exc_exit_status(sp_pending_exc_obj)));
  /* A killed main fiber (Fiber#kill, lib/sp_fiber.c) ends the program with
     status 1 after the at_exit hooks, as CRuby does. */
  if (strcmp(cls, "FiberKillSignal") == 0) exit(sp_exc_at_exit(1));
  /* An uncaught exception prints its text AFTER the hooks have run, which is
     the order CRuby prints them in, and the status is theirs to change (a hook
     that calls `exit 5` makes an uncaught raise exit 5, still printing the
     error). `msg` survives the hooks because it was laundered onto the string
     heap and rooted at the top of this function and that root is never popped;
     `cls` is a codegen-emitted literal the collector never touches. The
     backtrace substrate is not so lucky: a hook that raises overwrites it, so
     a debug build keeps its own copy across the drain. */
#if SP_BT_AVAILABLE
  /* The object may have kept its original trace across a bare raise inside
     ensure. Hooks clear the pending object, so root its trace before draining. */
  sp_StrArray *_bt_obj = sp_pending_exc_obj ? sp_exc_backtrace((sp_Exception *)sp_pending_exc_obj) : NULL;
  /* a release build names its raise point's frame, taken before the hooks
     raise their own */
  if (!_bt_obj && !sp_bt_enabled) _bt_obj = sp_raise_site_trace();
  if (_bt_obj) _sp_gc_root_push((void **)&_bt_obj);
  void *_bt_keep[256];
  int _bt_keep_n = (sp_bt_enabled && sp_bt_n > 0) ? sp_bt_n : 0;
  if (_bt_keep_n > 0) memcpy(_bt_keep, sp_bt_buf, sizeof(void *) * (size_t)_bt_keep_n);
#endif
  /* A reporting callback can itself raise. Keep the original exception
     and report its class when its message cannot be rendered. */
  int report_failed = 0;
  /* what a program's detailed_message is asked of, once the hooks have run */
  sp_Exception *detailed = NULL; SP_GC_ROOT(detailed);
  if (sp_user_exc_message_fn || sp_user_exc_detailed_fn) {
    sp_Exception *pending = sp_pending_exc_obj;
    SP_GC_ROOT(pending);
    sp_Exception *e = pending ? pending : sp_exc_new_impl(cls, msg, NULL, 1);
    SP_GC_ROOT(e);
    /* the cause it was raised with (an explicit `cause:`, the exception a
       rescue was handling, or the one in flight through an ensure), as a
       rescue arm that took it would see it */
    if (!e->cause) {
      void *c = sp_exc_raise_cause(cont, pass, e);
      if (c && c != (void *)e) { sp_gc_wb((void *)e); e->cause = (sp_Exception *)c; }
    }
    /* (an uncaught raise the program wrote records no key or receiver either, for a reopened #message) */
    if (!pending && user_raise && cls &&
        (sp_exc_cls_matches(cls, "KeyError") || sp_exc_cls_matches(cls, "NameError") || sp_exc_cls_matches(cls, "FrozenError"))) {
      e->has_key = 0; e->has_recv = 0;
    }
    if (sp_user_exc_detailed_fn) detailed = e;
    else {
      sp_ExcReport report = { e, NULL, NULL, NULL };
      sp_pending_exc_obj = NULL;
      report_failed = sp_exc_run_report(cls, &report);
      sp_pending_exc_obj = pending;
      if (report.text) msg = sp_msg_heapify(report.text);
    }
  }
#if SP_BT_AVAILABLE
  if (_bt_keep_n > 0) memcpy(sp_bt_buf, _bt_keep, sizeof(void *) * (size_t)_bt_keep_n);
  sp_bt_n = _bt_keep_n;
#endif
  /* (a deferred message is built after the hooks, when the report reads it) */
  void *ending = sp_pending_exc_obj; SP_GC_ROOT(ending);
  { int status = sp_exc_at_exit(1);
    msg = sp_exc_msg_resolve(msg, ending); SP_GC_ROOT_STR(msg);
    /* No message when exiting by a signal, as CRuby's error_handle prints
       none for a SignalException itself, nor for the Errno::EPIPE a write
       to STDOUT raised (sp_exc_signal_of); an Interrupt, a class of its own,
       and a SIGSEGV keep theirs. The process then ends by the signal. */
    int signo = sp_exc_signal_of(cls, msg, ending);
    int quiet = signo && signo != SIGSEGV && (!strcmp(cls, "SignalException") || signo == SIGPIPE);
    sp_ExcReport shown = { detailed, NULL, NULL, sp_at_exit_errinfo };
    if (detailed && !quiet) {
      sp_pending_exc_obj = NULL;
      report_failed = sp_exc_run_report(cls, &shown);
    }
    SP_GC_ROOT_STR(shown.detail);
#if SP_BT_AVAILABLE
    if (_bt_keep_n > 0) { memcpy(sp_bt_buf, _bt_keep, sizeof(void *) * (size_t)_bt_keep_n); sp_bt_n = _bt_keep_n; }
    if (!quiet) sp_exc_write_uncaught(cls, msg, _bt_obj, report_failed, shown.detail);
#else
    if (!quiet) sp_exc_write_uncaught(cls, msg, NULL, report_failed, shown.detail);
#endif
    sp_exc_resignal(signo);
#ifdef SP_EXC_ABORT
    (void)status;
    sp_exc_abort_trap();   /* --exceptions=abort: the host's failure (sp_setjmp.h) */
#else
    exit(status);
#endif
  } }

/* The TypeError a raise makes when its operands are not an exception: it is
   not the exception the raise names, so an explicit `cause:` the raise
   staged is not its cause. Its cause is the exception being handled, as in
   CRuby. */
SP_NORETURN SP_COLD void sp_raise_operand_type(const char *msg) {
  sp_explicit_cause = NULL; sp_explicit_cause_set = 0;
  sp_raise_cls("TypeError", msg);
}
SP_NORETURN void sp_raise_exc(volatile sp_Exception *ve) {
  sp_sig_async_ok = 0;   /* see sp_raise_cls */
  sp_Exception *e = (sp_Exception *)ve;
  /* `raise nil`, or a raise of an Exception slot that holds nil */
  if (!e) sp_raise_operand_type("exception class/object expected");
  /* A frozen exception given a backtrace (set_backtrace) is raised as an
     unfrozen copy, which takes the cause, as CRuby raises it; one with no
     backtrace is raised itself and takes none */
  if ((e->backtrace || e->raise_site) && sp_gc_is_frozen(e)) {
    sp_Exception *src = e; SP_GC_ROOT(src);
    sp_Exception *cp = sp_exc_dup(src); SP_GC_ROOT(cp);
    /* the ivars kept in a table beside the object (instance_variable_set
       by a computed name) go with the copy, as sp_exc_exception's do */
    if (sp_exc_bivar_copy_fn) sp_exc_bivar_copy_fn(src, cp);
    sp_gc_wb((void *)cp);
    e = cp;
  }
  /* Carry the object so a user subclass keeps its ivars across the
     longjmp; sp_raise_cls moves it into the current frame's slot. */
  sp_pending_exc_obj = (void *)e;
  /* a message never given is the class name, as #message answers it */
  sp_raise_cls(e->cls_name, sp_exc_raise_msg(e));
}

/* Raise StopIteration carrying the iteration's return value as #result. Built as
   a carried object so a `rescue StopIteration => e` binding reads e.result; a
   generator supplies the value, a plain past-the-end #next raises with nil. */
SP_NORETURN void sp_raise_stop_iteration(sp_RbVal result) {
  /* Marker-prefixed message: sp_mark_string reads msg[-1] as the GC marker, so a
     bare rodata literal would be an out-of-bounds read at a section edge. */
  const char *msg = (&("\xff" "iteration reached an end")[1]);
  /* The caller can hand us a freshly built #result. Both exception
     allocation and a reopened initialize can collect. */
  SP_GC_ROOT_RBVAL(result);
  sp_Exception *e = sp_exc_new("StopIteration", msg);
  SP_GC_ROOT(e);
  /* this object is made here, so a program's reopened initialize runs on it
     now (sp_raise_cls does it for the objects it makes) */
  if (sp_user_exc_reinit_fn && sp_user_exc_reinit_fn("StopIteration", msg, e)) {
    msg = sp_msg_heapify(sp_exc_message(e));
    SP_GC_ROOT_STR(msg);
  }
  sp_gc_wb(e);
  e->result = result;
  sp_pending_exc_obj = (void *)e;
  sp_raise_cls("StopIteration", msg);
}

/* Cold raise, exit, abort, cause-staging, and backtrace helpers moved out of
   lib/spinel_rt.h so every generated unit does not compile its own copies. */
SP_COLD void sp_raise_frozen_hash(void) {
  sp_raise_cls("FrozenError", &("\xff" "can't modify frozen Hash")[1]);
}
SP_NORETURN SP_COLD void sp_ffi_nil_int_raise(void) {
  sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
}
SP_NORETURN SP_COLD void sp_ffi_nil_dbl_raise(void) {
  sp_raise_cls("TypeError", "no implicit conversion to float from nil");
}
SP_NORETURN SP_COLD void sp_ffi_nil_bool_raise(void) {
  sp_raise_cls("TypeError", "wrong argument type nil (expected a boolean parameter)");
}
SP_NORETURN SP_COLD void sp_range_nil_begin_raise(void) {
  sp_raise_cls("TypeError", "can't iterate from NilClass");
}
SP_NORETURN SP_COLD void sp_range_fend_int_raise(const char *m) {
  sp_raise_cls("NotImplementedError",
               sp_sprintf("Range#%s: this Range's end is a Float, which spinel reads here as an Integer", m));
}
SP_NORETURN SP_COLD void sp_poly_nil_nomethod(const char *op) {
  sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for nil", op));
}
SP_COLD void *sp_exc_caught_obj_make(void) {
  sp_Exception *e = sp_exc_new_for_catch(sp_exc_cls[sp_exc_top], sp_exc_msg[sp_exc_top]);
  sp_gc_wb((void *)e);
  e->cause = (sp_Exception *)sp_pending_cause;
  sp_exc_obj[sp_exc_top] = e;
  return e;
}
sp_StrArray *sp_caller_now(void) {
#if SP_BT_AVAILABLE
  if (!sp_bt_enabled) return sp_StrArray_new();
  void *buf[256];
  int n = sp_bt_capture(buf, 256);
  return sp_bt_format(buf, n);
#else
  return sp_StrArray_new();
#endif
}
sp_StrArray *sp_caller(sp_int start, sp_bool have_len, sp_int len) {
  sp_StrArray *full = sp_caller_now();
  SP_GC_ROOT(full);
  sp_StrArray *r = sp_StrArray_new();
  SP_GC_ROOT(r);
  sp_int from = start < 0 ? 0 : start;
  sp_int to = have_len ? from + (len < 0 ? 0 : len) : full->len;
  for (sp_int i = from; i < to && i < full->len; i++) sp_StrArray_push_e(r, full->data[i]);
  return r;
}
static SP_INLINE SP_NORETURN void sp_exit_raise_impl(int status, const char *msg) {
  if (sp_exc_top > 0 || sp_at_exit_is_armed()) {
    sp_Exception *e = sp_exc_new("SystemExit", msg);
    SP_GC_ROOT(e);
    e->result = sp_box_int((sp_int)status);
    sp_raise_exc((volatile sp_Exception *)e);
  }
  exit(sp_exc_at_exit(status));
}
SP_NORETURN SP_COLD void sp_exit_raise(int status) {
  sp_exit_raise_impl(status, "exit");
}
SP_NORETURN SP_COLD void sp_abort_raise_written(const char *msg) {
  sp_exit_raise_impl(1, msg ? msg : "exit");
}
SP_NORETURN SP_COLD void sp_abort_raise(const char *msg) {
  if (msg) { fputs(msg, stderr); fputc('\n', stderr); }
  sp_abort_raise_written(msg);
}
SP_NORETURN SP_COLD void sp_raise_bare(void) {
  sp_Exception *e = sp_cur_handled();
  if (!e) sp_raise_cls("RuntimeError", sp_exc_no_msg);
  sp_raise_exc(e);
}
SP_NORETURN SP_COLD void sp_raise_cls_cz(void *cz, const char *cls, const char *msg) {
  sp_explicit_cause = cz; sp_explicit_cause_set = 1;
  sp_raise_cls(cls, msg);
}
SP_NORETURN SP_COLD void sp_raise_cz(void *cz, const char *msg) {
  sp_raise_cls_cz(cz, "RuntimeError", msg);
}
SP_NORETURN SP_COLD void sp_raise_cls_u(const char *cls, const char *msg) {
  sp_exc_user_raise = 1;
  sp_raise_cls(cls, msg);
}
SP_NORETURN SP_COLD void sp_raise_cls_u_cz(void *cz, const char *cls, const char *msg) {
  sp_explicit_cause = cz; sp_explicit_cause_set = 1;
  sp_exc_user_raise = 1;
  sp_raise_cls(cls, msg);
}
SP_NORETURN SP_COLD void sp_raise_u(const char *msg) {
  sp_raise_cls_u("RuntimeError", msg);
}
SP_NORETURN SP_COLD void sp_raise_u_cz(void *cz, const char *msg) {
  sp_raise_cls_u_cz(cz, "RuntimeError", msg);
}
SP_NORETURN SP_COLD void sp_raise_exc_cz(void *cz, volatile sp_Exception *e) {
  sp_explicit_cause = cz; sp_explicit_cause_set = 1;
  sp_raise_exc(e);
}

/* ---- Arming, protecting and resuming: the rest of the handler-stack
   operations a program used to compile (the fiber trampoline's base frame,
   rb_protect, a fiber's re-raise into its resumer, the unwind through
   ensures, Signal.trap's call). require's loader stays in the program:
   a --debug backtrace names its frame Kernel#require, and the archive's
   -O2 build leaves no frame there. */
#include "sp_proc.h"
sp_unwind_state sp_unwind_pause(void) {
  sp_unwind_state state = {
    sp_unwind_kind, sp_unwind_target, sp_unwind_exc_top, sp_unwind_home,
    { .tag = SP_TAG_NIL }
  };
  if (state.kind == SP_UNWIND_BREAK) state.value = sp_brk_val[state.target];
  if (state.kind == SP_UNWIND_PROCRET) state.value = state.home->val;
  if (state.kind == SP_UNWIND_WALK) state.value = sp_fiber_current->thrown;
  sp_unwind_kind = SP_UNWIND_NONE;
  return state;
}

void sp_unwind_restore(const sp_unwind_state *state) {
  sp_unwind_kind = state->kind;
  sp_unwind_target = state->target;
  sp_unwind_exc_top = state->exc_top;
  sp_unwind_home = state->home;
  if (state->kind == SP_UNWIND_BREAK) sp_brk_val[state->target] = state->value;
  if (state->kind == SP_UNWIND_PROCRET) state->home->val = state->value;
  if (state->kind == SP_UNWIND_WALK) { sp_gc_wb(sp_fiber_current); sp_fiber_current->thrown = state->value; }
  /* A throw delivers the most recent value written to its catch slot, even
     if that later throw was canceled before reaching the catch. */
}

#ifdef SP_CEXT
void sp_unwind_restore_jump(const sp_cext_jump *jump) {
  sp_unwind_kind = jump->kind;
  sp_unwind_target = jump->target;
  sp_unwind_exc_top = jump->exc_top;
  sp_unwind_home = (sp_proc_home *)jump->home;
}
#endif

/* Continue a non-local unwind after a handler has run its ensure: if more ensure
   handlers lie between here and the target, longjmp to the next; otherwise
   deliver to the target (the proc-return home node, or the matched catch slot). */
void sp_unwind_resume(void) {
  if (sp_exc_top > sp_unwind_exc_top) {
    sp_handler_stacks_unwind();
    sp_poly_recur_unwind();
    longjmp(sp_exc_stack[sp_exc_top - 1], 1);
  }
  int kind = sp_unwind_kind;
  sp_unwind_kind = SP_UNWIND_NONE;
  if (kind == SP_UNWIND_EXIT) exit(sp_exc_at_exit(0));
  /* the ensures are done; deliver, giving the walk path back the depth the
     target arm recorded (the intervening exception frames restored their own on
     the way here) */
  if (kind == SP_UNWIND_PROCRET) {
    sp_poly_recur_pop(sp_unwind_home->recur_mark);
    sp_re_unwind_to(sp_unwind_home->re_top);
    longjmp(sp_unwind_home->jb, 1);
  }
  if (kind == SP_UNWIND_BREAK) {
    sp_brk_top = sp_unwind_target + 1;
    sp_poly_recur_pop(sp_brk_recur_mark[sp_unwind_target]);
    sp_re_unwind_to(sp_brk_re_top[sp_unwind_target]);
    longjmp(sp_brk_stack[sp_unwind_target], 1);
  }
  sp_catch_top = sp_unwind_target + 1;
  sp_brk_top = sp_catch_brk_top[sp_unwind_target];
  sp_poly_recur_pop(sp_catch_recur_mark[sp_unwind_target]);
  if (sp_re_frame_top) sp_re_unwind_hook(1, sp_unwind_target);
  longjmp(sp_catch_stack[sp_unwind_target], 1);
}

const char *sp_sym_inspect_name(const char *name);   /* lib/sp_str_cold.c */
static inline sp_sym sp_exc_sym_intern(const char *s) {
  return sp_json_sym_intern_fn ? sp_json_sym_intern_fn(s) : (sp_sym)0;
}

const char *sp_catch_tag_of(sp_RbVal v, unsigned char *kind) {
  if (v.tag == SP_TAG_SYM) { *kind = 0; return sp_sym_name_fn ? sp_sym_name_fn((sp_sym)v.v.i) : ""; }
  /* A String matches by identity, as equal? does: a plain one by its
     pointer (kind 2), a shared one by its handle (kind 3). By content an
     equal copy met the original, where CRuby raises UncaughtThrowError. */
  if (sp_rbval_is_string(v)) { *kind = 3; return (const char *)v.v.p; }
  if (v.tag == SP_TAG_INT) { *kind = 1; return (const char *)(intptr_t)v.v.i; }
  if (v.tag == SP_TAG_NIL) { *kind = 1; return (const char *)&sp_catch_nil_tag; }
  if (v.tag == SP_TAG_BOOL) { *kind = 1; return (const char *)(v.v.b ? &sp_catch_true_tag : &sp_catch_false_tag); }
  *kind = 1;
  return (const char *)v.v.p;
}

SP_NORETURN void sp_throw_boxed(sp_RbVal tagv, sp_RbVal val) {
  unsigned char kind; const char *tag = sp_catch_tag_of(tagv, &kind);
  sp_throw(tag, kind, val);
}

/* Whether a throw that no catch of the running fiber takes has its catch in
   a fiber that walks an Enumerator through this one. CRuby runs each, map or
   to_a in the caller's fiber; #next has a fiber of its own, which a throw
   does not leave. */
static int sp_throw_past_walk(const char *tag, int kind) {
  for (sp_Fiber *f = sp_fiber_current; f && f->walk && f->resumer; f = f->resumer) {
    const sp_exc_ctx_t *x = (const sp_exc_ctx_t *)f->resumer->exc_ctx;
    for (int i = x ? x->cn - 1 : -1; i >= 0; i--) {
      const char *t = x->cf[i].tag;
      int k = x->cf[i].tag_kind;
      if (k == 3 && t && sp_String_of_literal(((const sp_String *)(const void *)t)->data)) {
        t = ((const sp_String *)(const void *)t)->data;
        k = 2;
      }
      if (k == kind && (kind ? t == tag : strcmp(t, tag) == 0)) return 1;
    }
  }
  return 0;
}
/* Whether a throw ended the walk's fiber: the kind of its tag + 1, else 0 */
int sp_throw_left_walk(void) {
  if (sp_unwind_kind != SP_UNWIND_WALK) return 0;
  sp_unwind_kind = SP_UNWIND_NONE;
  sp_gc_wb(sp_fiber_current);
  sp_fiber_current->thrown_tag = (const char *)sp_unwind_home;
  return sp_unwind_target + 1;
}
SP_NORETURN void sp_throw(const char *tag, int kind, sp_RbVal val) {
  if (kind == 3 && tag && sp_String_of_literal(((sp_String *)tag)->data)) {
    tag = ((sp_String *)tag)->data;
    kind = 2;
  }
  int i = sp_catch_top - 1;
  while (i >= 0) {
    if (sp_catch_tag_kind[i] == 3 && sp_catch_tag[i] &&
        sp_String_of_literal(((sp_String *)sp_catch_tag[i])->data)) {
      sp_catch_tag[i] = ((sp_String *)sp_catch_tag[i])->data;
      sp_catch_tag_kind[i] = 2;
    }
    if (sp_catch_tag_kind[i] == kind &&
        (kind ? sp_catch_tag[i] == tag : strcmp(sp_catch_tag[i], tag) == 0)) {
      sp_catch_val[i] = val;
      if (sp_exc_top > sp_catch_exc_top[i]) {       /* run intervening ensures first */
        sp_unwind_kind = SP_UNWIND_THROW; sp_unwind_target = i; sp_unwind_exc_top = sp_catch_exc_top[i];
        sp_unwind_resume();
      }
      sp_catch_top = i + 1;
      sp_brk_top = sp_catch_brk_top[i];
      sp_poly_recur_pop(sp_catch_recur_mark[i]);
      if (sp_re_frame_top) sp_re_unwind_hook(1, i);
      longjmp(sp_catch_stack[i], 1);
    }
    i--;
  }
  /* the fiber runs its ensures and ends, and its resumer throws again */
  if (sp_throw_past_walk(tag, kind)) {
    sp_gc_wb(sp_fiber_current);
    sp_fiber_current->thrown = val;
    sp_unwind_kind = SP_UNWIND_WALK; sp_unwind_target = kind; sp_unwind_exc_top = 0;
    sp_unwind_home = (sp_proc_home *)(uintptr_t)tag;   /* kept with the kind across an ensure */
    sp_unwind_resume();
  }
  /* a String tag (kind 2, 3) is UncaughtThrowError#tag as a String, and
     the message inspects it as CRuby's does */
  if (kind == 2 || kind == 3) {
    sp_String *ts = kind == 3 ? (sp_String *)(void *)tag : sp_String_new_shared(tag);
    SP_GC_ROOT(ts);
    sp_exc_stage_val(val);
    sp_exc_stage_key(sp_box_obj((void *)ts, SP_BUILTIN_STRBUF));
    sp_raise_cls("UncaughtThrowError", sp_sprintf("uncaught throw %s", sp_str_inspect(sp_String_cstr(ts))));
  }
  sp_exc_stage_val(val);
  if (kind) sp_raise_cls("UncaughtThrowError", "uncaught throw");
  sp_exc_stage_key(sp_box_sym(sp_exc_sym_intern(tag)));
  sp_raise_cls("UncaughtThrowError", sp_sprintf("uncaught throw %s", sp_sym_inspect_name(tag)));
}

SP_NOINLINE SP_COLD void sp_brk_stack_init(size_t cap) {
  sp_brk_stack = (jmp_buf *)malloc(sizeof(jmp_buf) * cap);
  sp_brk_val = (sp_RbVal *)malloc(sizeof(sp_RbVal) * cap);
  sp_brk_serial = (sp_int *)malloc(sizeof(sp_int) * cap);
  sp_brk_exc_top = (int *)malloc(sizeof(int) * cap);
  sp_brk_recur_mark = (int *)malloc(sizeof(int) * cap);
  sp_brk_re_top = (void **)malloc(sizeof(void *) * cap);
  if (!sp_brk_stack || !sp_brk_val || !sp_brk_serial || !sp_brk_exc_top ||
      !sp_brk_recur_mark || !sp_brk_re_top)
    sp_oom_die();
}

SP_NORETURN void sp_brk_throw(sp_int serial, sp_RbVal v) {
  for (int i = sp_brk_top - 1; i >= 0; i--) {
    if (sp_brk_serial[i] != serial) continue;
    sp_brk_val[i] = v;
    if (sp_exc_top > sp_brk_exc_top[i]) {  /* run intervening ensures first */
      sp_unwind_kind = SP_UNWIND_BREAK; sp_unwind_target = i;
      sp_unwind_exc_top = sp_brk_exc_top[i];
      sp_unwind_resume();
    }
    sp_brk_top = i + 1;
    sp_poly_recur_pop(sp_brk_recur_mark[i]);
    sp_re_unwind_to(sp_brk_re_top[i]);
    longjmp(sp_brk_stack[i], 1);
  }
  /* no live scope carries the serial: an escaped/foreign proc's break. An
     inlined block's serial is always live, so this is unreachable for those. */
  sp_exc_stage_key(sp_box_sym(sp_exc_sym_intern("break")));
  sp_exc_stage_val(v);   /* LocalJumpError#exit_value = the valued break (#3024) */
  sp_raise_cls("LocalJumpError", "break from proc-closure");
}

SP_NORETURN void sp_proc_return(sp_int id, sp_RbVal v) {
  for (sp_proc_home *h = sp_proc_ret_head; h; h = h->prev) {
    if (h->id == id) {
      h->val = v;
      if (sp_exc_top > h->exc_top) {   /* run intervening ensures first */
        sp_unwind_kind = SP_UNWIND_PROCRET; sp_unwind_home = h; sp_unwind_exc_top = h->exc_top;
        sp_unwind_resume();
      }
      sp_poly_recur_pop(h->recur_mark);
      sp_re_unwind_to(h->re_top);
      longjmp(h->jb, 1);
    }
  }
  sp_exc_stage_key(sp_box_sym(sp_exc_sym_intern("return")));
  sp_exc_stage_val(v);   /* LocalJumpError#exit_value carries the returned value (#3024) */
  sp_raise_cls("LocalJumpError", "unexpected return");
}
/* Push a handled exception. sp_rescue_sp grows with recursion *through* rescue
   bodies (the handler stays pushed across the recursive call it makes, unlike a
   begin frame which is popped first), so a fixed SP_EXC_STACK_MAX can be reached;
   fail loudly rather than write past sp_exc_handling.
   An exception an at_exit hook handles takes the place of the one the hook
   started with: `$!` is nil once that rescue is done, until the next hook, as
   in CRuby, whose rescue clears the errinfo a hook started with. */
void sp_rescue_push(void *e) {
  if (sp_rescue_sp >= SP_EXC_STACK_MAX) {
    fprintf(stderr, "rescue nesting too deep (> %d)\n", SP_EXC_STACK_MAX);
    exit(1);
  }
  if (sp_at_exit_inherited) { sp_at_exit_inherited = 0; sp_exc_handling[0] = NULL; }
  sp_exc_handling[sp_rescue_sp++] = e;
}
static inline void sp_exc_frame_push(int top) {
  sp_exc_rootmark[top] = sp_gc_nroots; sp_rescue_mark[top] = sp_rescue_sp;
  sp_exc_msg[top] = 0; sp_exc_obj[top] = 0; sp_exc_top = top + 1;
}
void sp_exc_enter(void) {
  sp_exc_check_depth();
  sp_exc_frame_push(sp_exc_top);
}
/* The landings of begin/rescue sites, described in sp_exc_ctx.h */
int sp_exc_landed(void) {
  int top = sp_exc_top - 1;
  sp_exc_top = top;
  sp_gc_nroots = sp_exc_rootmark[top]; sp_rescue_sp = sp_rescue_mark[top];
  return sp_unwind_kind == SP_UNWIND_NONE;
}
/* A Fiber#kill (lib/sp_fiber.c) bypasses every rescue clause. strcmp, not
   sp_str_eq: a class name may be a bare literal, with no marker byte. */
static int sp_exc_is_kill(void) {
  const char *cls = (const char *)sp_last_exc_cls;
  return cls[0] == 'F' && strcmp(cls, "FiberKillSignal") == 0;
}
void sp_exc_rescue_land(void) {
  if (!sp_exc_landed()) sp_unwind_resume();
  if (sp_exc_is_kill()) sp_raise_cls("FiberKillSignal", sp_exc_msg[sp_exc_top]);
}
/* (strcmp here too, for the same reason) */
int sp_exc_matches_names(const char *raised, const char *names) {
  if (!names) return sp_exc_is_standard_error(raised);
  for (const char *n = names; *n; n += strlen(n) + 1) {
    if (*n == '*') return 1;
    if (*n == '=' ? !strcmp(raised, n + 1) : sp_exc_cls_matches(raised, n)) return 1;
  }
  return 0;
}
/* The exception goes on to the next handler as it was raised: its object
   (the ivars, a SystemExit's status: #1415, #2761), its cause and its
   raise's frames. */
SP_NORETURN void sp_exc_pass(void) {
  sp_pending_exc_obj = sp_exc_obj[sp_exc_top]; sp_bt_keep = 1;
  sp_raise_cls((const char *)sp_last_exc_cls, sp_exc_msg[sp_exc_top]);
}
sp_Exception *sp_exc_rescue_as(const char *names, int last, size_t size, const char *only) {
  const char *cls = (const char *)sp_last_exc_cls, *msg = sp_exc_msg[sp_exc_top];
  if (!sp_exc_matches_names(cls, names)) {
    if (last) sp_exc_pass();
    return NULL;
  }
  /* The object the raise carried, so that $!, the clause's variable and what
     was raised are one, or one built now. A carried one of another class than
     the variable's has not its fields: the variable gets an empty one. */
  sp_Exception *e = (sp_Exception *)sp_exc_obj[sp_exc_top];
  if (size) {
    if (!e || (only && !sp_exc_cls_matches(cls, only))) e = (sp_Exception *)sp_exc_new_sub_sized(size, cls, msg);
  }
  else if (!e) e = sp_exc_new_for_catch(cls, msg);
  /* The push is what roots one built here, so it goes ahead of anything that
     allocates; the arm's end pops it. */
  sp_rescue_push(e);
  /* Only an exception without a backtrace takes this raise's (#895, #4310). */
  sp_exc_take_backtrace(e);
  /* It never loses a cause it already carries (#3745). The object can be OLD
     (raised again, or a constant's), so the store takes the barrier, after
     what allocates: a collection there would clear the barrier's record. */
  if (!e->cause) { sp_gc_wb((void *)e); e->cause = (sp_Exception *)sp_pending_cause; }
  sp_pending_cause = NULL;
  return e;
}
sp_Exception *sp_exc_rescue(const char *names, int last) {
  return sp_exc_rescue_as(names, last, 0, NULL);
}
int sp_exc_rescue_rearm(const char **msg, const char **cls) {
  int top = sp_exc_top;
  if (sp_exc_is_kill()) { *msg = sp_exc_msg[top]; *cls = sp_exc_cls[top]; return 0; }
  /* the clauses read the exception at sp_exc_top, one slot above the frame
     pushed here: it moves up first */
  sp_exc_check_depth();
  if (SP_UNLIKELY(top + 1 >= SP_EXC_STACK_MAX)) sp_stack_too_deep();
  sp_exc_msg[top + 1] = sp_exc_msg[top]; sp_exc_cls[top + 1] = sp_exc_cls[top]; sp_exc_obj[top + 1] = sp_exc_obj[top];
  sp_exc_frame_push(top);
  return 1;
}
int sp_exc_rescue_left(const char **msg, const char **cls, void **obj) {
  if (!sp_exc_landed()) return 0;
  int top = sp_exc_top;
  /* held as its object, which takes the cause a raise in a clause gave it
     (the exception that clause handled), as a rescue's binding does */
  sp_Exception *e = sp_exc_obj[top] ? (sp_Exception *)sp_exc_obj[top] : sp_exc_new_for_catch(sp_exc_cls[top], sp_exc_msg[top]);
  if (!e->cause) { sp_gc_wb((void *)e); e->cause = (sp_Exception *)sp_pending_cause; }
  sp_pending_cause = NULL;
  *msg = sp_exc_msg[top]; *cls = sp_exc_cls[top]; *obj = e;
  return 1;
}
void sp_exc_arm(jmp_buf b)     { sp_exc_check_depth();
#ifdef SP_CEXT
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
#endif
  memcpy(sp_exc_stack[sp_exc_top], b, sizeof(jmp_buf)); sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++; }
void sp_exc_disarm(void)       { if (sp_exc_top > 0) sp_exc_top--; }
/* The innermost handler's class, message and object */
const char *sp_exc_cur_cls(void) { return sp_exc_top > 0 ? sp_exc_cls[sp_exc_top-1] : sp_str_empty; }
const char *sp_exc_cur_msg(void) { return sp_exc_top > 0 ? sp_exc_msg[sp_exc_top-1] : sp_str_empty; }
void *sp_exc_cur_obj(void)       { return sp_exc_top > 0 ? sp_exc_obj[sp_exc_top-1] : NULL; }
/* The object a message-only or class-only raise delivers, built here so it can take a cause: the program's
   #initialize runs, as it does for a raise that makes its object later (sp_raise_cls). */
static sp_Exception *sp_exc_new_for_raise(const char *cls, const char *msg) {
  if (sp_user_exc_reinit_fn && msg && !sp_exc_cls_matches(cls, "NameError") && !sp_exc_cls_matches(cls, "KeyError")) {
    void *made = sp_user_exc_reinit_fn(cls, msg, NULL);
    if (made) return (sp_Exception *)made;
  }
  return sp_exc_new_for_catch(cls, msg);
}

sp_Exception *sp_exc_prepare_cause(const char *cls, const char *msg, void *obj, int has_cause, void *cause) {
  SP_GC_ROOT_STR(msg);
  SP_GC_ROOT(obj);
  SP_GC_ROOT(cause);
  if (!has_cause) {
    void *h = sp_cur_handled();
    if (!h) return (sp_Exception *)obj;
    sp_Exception *e = obj ? (sp_Exception *)obj : sp_exc_new_for_raise(cls, msg);
    SP_GC_ROOT(e);
    if (!e->cause && h != (void *)e && !sp_exc_cause_chain_reaches((sp_Exception *)h, e)) {
      if (sp_gc_is_frozen(e)) e = sp_exc_dup(e);
      sp_gc_wb(e);
      e->cause = (sp_Exception *)h;
    }
    return e;
  }
  sp_Exception *e = obj ? (sp_Exception *)obj : sp_exc_new_for_raise(cls, msg);
  SP_GC_ROOT(e);
  /* (an exception named as its own cause is injected with none, as `cause: nil` is) */
  if (cause && cause != (void *)e) {
    if (sp_exc_cause_chain_reaches((sp_Exception *)cause, e))
      sp_raise_cls("ArgumentError", "circular causes");
    if (sp_gc_is_frozen(e)) e = sp_exc_dup(e);
    sp_gc_wb(e);
    e->cause = (sp_Exception *)cause;
  } else {
    if (e->cause) {
      if (sp_gc_is_frozen(e)) e = sp_exc_dup(e);
      sp_gc_wb(e);
      e->cause = NULL;
    }
    e->cause_nil = 1;
  }
  return e;
}

void sp_fiber_reraise(const char *cls, const char *msg, void *obj) {
  if (obj) {
    sp_pending_exc_obj = obj;
    /* (an exception that has no cause takes the one of the rescue it passes into, unless it was given none) */
    if (((sp_Exception *)obj)->cause || ((sp_Exception *)obj)->cause_nil) {
      sp_explicit_cause = ((sp_Exception *)obj)->cause;
      sp_explicit_cause_set = 1;
    }
  }
  /* the message a raise left in the handler stack, or one the program
     handed Fiber#raise / Thread#raise: a String with a marker byte. A
     frozen one (a literal's, sp_exc_msg_plain) is handed on counted, so
     the re-raise keeps its mark */
  if (msg && !sp_exc_msg_empty_given(msg) && !sp_cmsg_p(msg) &&
      (((const unsigned char *)msg)[-1] == SP_STR_MARKER_HEAP_FROZEN))
    msg = sp_exc_msg_counted_frozen(msg, sp_str_byte_len(msg));
  sp_raise_cls(cls, msg);
}
void sp_fiber_reraise_inject(const char *cls, const char *msg, void *obj) {
  sp_explicit_cause = obj ? ((sp_Exception *)obj)->cause : NULL;
  sp_explicit_cause_set = 1;
  sp_fiber_reraise(cls, msg, obj);
}
int sp_exc_protect(void (*fn)(void *), void *ctx) {
  int catch_top = sp_catch_top, brk_top = sp_brk_top;
  sp_proc_home *ret_head = sp_proc_ret_head;
  sp_exc_check_depth();
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
  sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) { fn(ctx); sp_exc_top--; return 0; }
  sp_exc_top--;
  sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
  sp_catch_top = catch_top; sp_brk_top = brk_top; sp_proc_ret_head = ret_head;
  sp_unwind_kind = SP_UNWIND_NONE;
  /* a `raise x, cause: expr` stages its cause before evaluating expr; an
     unwind out of expr that lands here must not leave it staged for the next
     raise */
  sp_explicit_cause = NULL; sp_explicit_cause_set = 0;
  return 1;
}
int sp_exc_call_guarded(void (*fn)(void *), void *ctx, sp_exc_guard_state *out) {
  memset(out, 0, sizeof *out);
  if (SP_UNLIKELY(sp_exc_top >= SP_EXC_STACK_MAX)) {
    out->has_exit = 1;
    out->stack_overflow = 1;
    return 1;
  }
  int catch_top = sp_catch_top, brk_top = sp_brk_top;
  sp_proc_home *ret_head = sp_proc_ret_head;
  sp_exc_check_depth();
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
  sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) { fn(ctx); sp_exc_top--; return 0; }
  sp_exc_top--;
  sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
  sp_catch_top = catch_top; sp_brk_top = brk_top; sp_proc_ret_head = ret_head;
  sp_unwind_state uw = sp_unwind_pause();
  out->has_exit = 1;
  out->cls = sp_exc_cls[sp_exc_top];
  out->msg = sp_exc_msg[sp_exc_top];
  out->obj = sp_exc_obj[sp_exc_top];
  out->cause = sp_pending_cause;
  out->raise_site = sp_raise_last_site;
  out->uw_kind = uw.kind;
  out->uw_target = uw.target;
  out->uw_exc_top = uw.exc_top;
  out->uw_home = uw.home;
  out->uw_value = uw.value;
  sp_pending_cause = NULL;
  sp_explicit_cause = NULL; sp_explicit_cause_set = 0;
  return 1;
}
SP_NORETURN void sp_exc_replay(const sp_exc_guard_state *st) {
  if (st->stack_overflow) sp_stack_too_deep();
  sp_unwind_state uw;
  uw.kind = st->uw_kind;
  uw.target = st->uw_target;
  uw.exc_top = st->uw_exc_top;
  uw.home = (sp_proc_home *)st->uw_home;
  uw.value = st->uw_value;
  sp_unwind_restore(&uw);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  const char *cls = st->cls, *msg = st->msg;
  void *obj = st->obj;
  void *cause = st->cause;
  SP_GC_ROOT_STR(msg);
  SP_GC_ROOT(obj);
  SP_GC_ROOT(cause);
  sp_pending_exc_obj = obj;
  sp_raise_last_site = (const sp_raise_site_t *)st->raise_site;
  if (obj && ((sp_Exception *)obj)->cause == cause) {
    sp_reraise_continues = 1;
  } else {
    sp_explicit_cause = cause;
    sp_explicit_cause_set = 1;
    sp_bt_keep = 1;
  }
  sp_raise_cls(cls, msg);
}
void sp_sched_trap_enter(void);   /* lib/sp_sched.c: Mutex#lock raises inside a trap proc */
void sp_sched_trap_leave(void);
void sp_sig_proc_done(int no);   /* lib/sp_cold.c: unblocks the signal; a delivery that waited for the proc runs next */
void sp_sig_claims_drop(void);   /* lib/sp_cold.c */
void sp_sig_proc_jumped(void);
/* The depth check of sp_trap_call, for sp_sig_run_pending to make before it
   claims the signal, and whether it would pass, for sp_sig_hold_end_run
   (sp_exc_check_depth is this file's) */
int sp_trap_has_room(void) { return sp_exc_top < SP_EXC_STACK_MAX; }
void sp_trap_check_depth(void) { sp_exc_check_depth(); }
void sp_trap_call(sp_Proc *p, int no) {
  sp_exc_check_depth();
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
  sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
  sp_sched_trap_enter();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    SP_GC_ROOT(p);   /* the proc may re-trap its signal, dropping sp_trap_proc's hold */
    sp_int slot = (sp_int)no;
    _sp_proc_poly_args[0] = sp_box_int((sp_int)no);
    sp_proc_call(p, 1, &slot);
    sp_sched_trap_leave();
    sp_exc_top--;
    return;
  }
  sp_sched_trap_leave();
  sp_exc_top--;
  sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
  /* Take the exit before unblocking: a delivery that was pending runs its
     proc right there, reusing this slot, and must not see (or clear) an
     unwind still in flight. */
  const char *ecls = sp_exc_cls[sp_exc_top], *emsg = sp_exc_msg[sp_exc_top];
  void *eobj = sp_exc_obj[sp_exc_top];
  SP_GC_ROOT_STR(emsg); SP_GC_ROOT(eobj);
  sp_unwind_state state = sp_unwind_pause();
  SP_GC_ROOT_RBVAL(state.value);
  /* out of line on purpose: glibc marks sigprocmask __leaf__, and GCC would
     keep the unwind state in registers across a direct call */
  sp_sig_proc_done(no);
  sp_sig_claims_drop();
  sp_sig_proc_jumped();   /* (a signal that waited for this proc runs ahead of the rescue, as in CRuby) */
  sp_unwind_restore(&state);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  sp_pending_exc_obj = eobj; sp_raise_cls(ecls, emsg);
}

/* Backtrace captured at the most recent raise (for Exception#backtrace).
   A release build has no frames to format: it answers its raise point's
   (sp_raise_site_trace), or none. */
sp_StrArray *sp_backtrace_captured(void) {
#if SP_BT_AVAILABLE
  if (sp_bt_enabled) return sp_bt_format(sp_bt_buf, sp_bt_n);
#endif
  return sp_raise_site_trace();
}
void sp_fin_run_exit(void);   /* lib/sp_gc.c: finalizers still registered at exit */

static void sp_at_exit_begin(void) {
  sp_rescue_sp = 0; sp_at_exit_inherited = 0;
  if (sp_at_exit_errinfo) {
    sp_Exception *xe = (sp_Exception *)sp_at_exit_errinfo;
    sp_rescue_push(xe);
    sp_at_exit_inherited = 1;
    sp_exc_take_backtrace(xe);
  }
}

static int sp_at_exit_pop(sp_Proc **h) {
  SP_AT_EXIT_LOCK();
  size_t n = sp_at_exit_count;
  *h = n > 0 ? sp_at_exit_hooks[--sp_at_exit_count] : NULL;
  SP_AT_EXIT_UNLOCK();
  return n > 0;
}

/* Run the at_exit hooks, most recently registered first, and answer the status
   the process should end with. `status` in is what the terminating path would
   have used on its own (0 falling off main's end, N for `exit N`, 1 for abort
   or an uncaught raise); a hook that ends the program replaces it, and the
   last such hook wins -- which is CRuby's rule: `exit 7` in a hook makes the
   program exit 7, and a hook raising anything else makes it exit 1.

   Each hook runs under its own protect frame -- the same sequence the ext-host
   `<init>_try` helper arms (src/codegen.c) -- because that is what CRuby does:
   every end proc runs inside its own rb_protect, so a hook that exits, aborts
   or raises ends THAT hook and the ones after it still run. Without the frame
   `exit` inside a hook would take sp_exit_raise's direct branch and kill the
   process from inside this loop, and an uncaught error waiting to be printed
   after the drain would be lost with it. On a landing the frame's own exception
   is read out of the slot it was stored in: a SystemExit gives the new status,
   anything else is printed where it happened -- CRuby prints a hook's error at
   once, before the remaining hooks run -- and leaves the status 1.

   Each hook is also popped off the table BEFORE it is called, so a hook that
   registers another one during the drain gets it run (CRuby does too), and no
   hook can run twice. The popped hook is rooted for the duration of its call:
   the table is the collector's only handle on it, and the pop takes that handle
   away.

   Each hook reads `$!` as the exception ending the program, or as the last
   hook's that raised or exited, and nil when there is none: it starts with
   that one as the only exception being handled, so a raise in it takes that
   one as its cause too, as in CRuby.

   The table and drain live here rather than in the header so that every TU
   shares one hook table (multi-TU builds and Fluxpinel included) and the drain
   is compiled once in the runtime archive; SP_COLD: it runs once, at exit,
   and cc optimizes it for size. */
SP_COLD int sp_at_exit_run(int status) {
  /* The hooks run at top level. A raise that reached here unhandled, or an exit
     from inside a walk, abandoned whatever walk it was inside; drop the frames
     it left, or the first hook to inspect or compare that same object is told
     it is already inside it. */
  sp_poly_recur_pop(0);
  /* The hooks run at termination, where the path that got here has left its own
     raise in the pending slots. Clear them, or the first `raise` inside a hook
     binds the TERMINATING exception instead of its own: sp_raise_cls' recovery
     guards read sp_pending_exc_obj and take it as the object being raised. */
  sp_pending_exc_obj = NULL; sp_pending_cause = NULL; sp_inflight_cause = NULL;
  sp_explicit_cause = NULL; sp_explicit_cause_set = 0;
  /* A raise another thread queued on main, behind the exit or the raise that
     is ending the program, is taken here, once, before any hook runs: it is
     then the exception the program ends with (the hooks read it as `$!`, it is
     printed after them, and the status is 1), as CRuby's cleanup checks main's
     interrupts once before its end procs. Left queued, it came up at the first
     wait inside a hook and cut that hook short. Only with no handler frame:
     the raise ends the program by the uncaught path, which comes back here.
     After the slots above are cleared, or the raise takes the exception
     ending the program as its own object. */
  if (sp_exc_top == 0 && sp_exit_check_ints_fn) sp_exit_check_ints_fn();
  /* setjmp: `st` is written on the landing path and read after it. */
  volatile int st = status;
  sp_int args[16] = {0};   /* sp_proc_call's fixed slot convention */
  for (;;) {
    sp_Proc *h;
    if (!sp_at_exit_pop(&h)) break;
    SP_GC_ROOT(h);
    if (!h) continue;
    /* Every hook starts from an empty proc-return / break / catch state, the
       way CRuby's end procs do: it has unwound the whole program before the
       first one runs, and a hook that ends by raising has unwound itself
       before the next one does. So a `break` or `throw` from a hook, or a
       `return` through a proc that escaped a method an earlier hook raised
       out of, MISSES and raises what CRuby raises -- LocalJumpError,
       UncaughtThrowError -- instead of longjmping into a C frame that has
       already returned. (A `return` written in the hook itself is compiled
       as the block's own return and never reaches these stacks.) Only the
       exception stack is left alone: this loop's own frame is on it. */
    sp_proc_ret_head = NULL; sp_brk_top = 0; sp_catch_top = 0;
    sp_at_exit_begin();
    /* The check every other arm of this stack has. It cannot fire here --
       every path into the drain arrives with the exception stack empty -- but
       an arm without it is the one a reader has to reason about. */
    sp_exc_check_depth();
    sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
    sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      sp_proc_call(h, 0, args);
      sp_exc_top--;
      continue;
    }
    sp_exc_top--;
    sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
    { const char *ecls = sp_exc_cls[sp_exc_top];
      const char *emsg = sp_exc_msg[sp_exc_top];
      void *eobj = sp_exc_obj[sp_exc_top];
      SP_GC_ROOT_STR(emsg);   /* printing formats a backtrace, which allocates */
      SP_GC_ROOT(eobj);
      if (ecls && sp_exc_cls_matches(ecls, "SystemExit")) st = sp_exc_exit_status(eobj);
      else {
        sp_StrArray *ebt = eobj ? sp_exc_backtrace((sp_Exception *)eobj) : NULL;
        if (!ebt) ebt = sp_backtrace_captured();
        SP_GC_ROOT(ebt);
        sp_ExcReport report = { NULL, NULL, NULL, NULL };
        int failed = 0;
        if (sp_user_exc_detailed_fn) {
          /* the object and its cause as the hooks after this one read them */
          eobj = sp_exc_ending_obj(ecls ? ecls : "RuntimeError", emsg, eobj, sp_pending_cause);
          report.exception = eobj;
          void *cause = sp_pending_cause; SP_GC_ROOT(cause);
          sp_pending_exc_obj = NULL;
          failed = sp_exc_run_report(ecls ? ecls : "RuntimeError", &report);
          sp_pending_cause = cause;   /* (the method's own raise left its) */
        }
        SP_GC_ROOT_STR(report.detail);
        sp_exc_write_uncaught(ecls ? ecls : "RuntimeError", sp_exc_msg_resolve(emsg, eobj), ebt, failed, report.detail);
        st = 1;
      }
      /* the hooks after this one read it as `$!` */
      sp_at_exit_errinfo = sp_exc_ending_obj(ecls ? ecls : "RuntimeError", emsg, eobj, sp_pending_cause);
      sp_pending_cause = NULL;
    }
  }
  /* then the finalizers still registered, as CRuby's ruby_finalize runs them:
     after the at_exit hooks, before the process's own exit handlers tear the
     C world down (a library's static destructors among them) */
  sp_fin_run_exit();
  return st;
}

#ifdef SP_THREADS
/* Stop-the-world support: push this worker's per-worker in-flight GC roots
   onto its shadow stack so the collector marks them while the worker is parked
   (sp_safepoint_publish_hook, lib/sp_sched.c). */
void sp_publish_worker_roots(void) {
  for (int i = 0; i <= sp_exc_top && i < SP_EXC_STACK_MAX; i++) {
    if (sp_exc_obj[i]) _sp_gc_root_push((void **)&sp_exc_obj[i]);
    if (sp_exc_msg[i]) _sp_gc_root_push((void **)((uintptr_t)&sp_exc_msg[i] | (uintptr_t)2));
  }
  if (sp_pending_exc_obj) _sp_gc_root_push((void **)&sp_pending_exc_obj);
  if (sp_pending_cause) _sp_gc_root_push((void **)&sp_pending_cause);
  if (sp_inflight_cause) _sp_gc_root_push((void **)&sp_inflight_cause);
  sp_exc_clear_above_window();
  for (int i = 0; i < sp_rescue_sp; i++)
    if (sp_exc_handling[i]) _sp_gc_root_push((void **)&sp_exc_handling[i]);
  for (sp_proc_home *h = sp_proc_ret_head; h; h = h->prev)
    _sp_gc_root_push((void **)((uintptr_t)&h->val | (uintptr_t)1));
  for (int i = 0; i < sp_brk_top; i++)
    _sp_gc_root_push((void **)((uintptr_t)&sp_brk_val[i] | (uintptr_t)1));
  for (int i = 0; i < sp_catch_top; i++)
    _sp_gc_root_push((void **)((uintptr_t)&sp_catch_val[i] | (uintptr_t)1));
  if (sp_explicit_cause) _sp_gc_root_push((void **)&sp_explicit_cause);
  if (sp_pending_exc_flags & 1) _sp_gc_root_push((void **)((uintptr_t)&sp_pending_exc_recv | (uintptr_t)1));
  if (sp_pending_exc_flags & 2) _sp_gc_root_push((void **)((uintptr_t)&sp_pending_exc_key | (uintptr_t)1));
  if (sp_pending_exc_flags & 4) _sp_gc_root_push((void **)((uintptr_t)&sp_pending_exc_val | (uintptr_t)1));
  _sp_gc_root_push((void **)((uintptr_t)&_sp_proc_poly_ret | (uintptr_t)1));
  for (int i = 0; i < SP_PROC_ARG_SLOTS; i++)
    _sp_gc_root_push((void **)((uintptr_t)&_sp_proc_poly_args[i] | (uintptr_t)1));
  _sp_gc_root_push((void **)&_sp_proc_poly_wide);
}
#endif
