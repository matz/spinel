#ifndef SP_EXC_H
#define SP_EXC_H
/* sp_exc.h -- sp_Exception struct + cold ops.
 *
 * sp_user_exc_parent_fn is a function-pointer HOOK (like
 * sp_gc_mark_globals_hook): codegen's emitted main() sets it to the
 * per-program sp_user_exc_parent (`sp_user_exc_parent_fn =
 * sp_user_exc_parent;`), which stays static/resident since its body is
 * program-specific. Everything that reaches the user exception hierarchy
 * only needs the POINTER, resolved at runtime -- not the per-program
 * function itself -- so it's a real cross-archive dependency, not a
 * program-generated-code blocker. sp_pending_exc_recv/key/val/flags (the
 * raise-site introspection staging slots) are the same shape: already
 * SP_TLS globals, just needed `static` removed.
 *
 * sp_exc_recover_named (need sp_sym_intern, a REAL
 * program-generated function whose body differs per compiled program --
 * not a hook) stay in spinel_rt.h,
 * along with sp_exc_reason_acc/sp_exc_tag_acc (the two accessors that
 * access the staged value) and the raise/longjmp control flow
 * (sp_raise_exc/sp_raise_cls and friends), which threads through the
 * TU-local exception-stack globals.
 *
 * 0 optcarrot uses for every function below.
 */
#include "sp_types.h"   /* sp_int, sp_bool */
#include "sp_gc.h"      /* sp_RbVal, sp_gc_alloc, sp_gc_mark, sp_mark_string */
#include "sp_alloc.h"   /* sp_box_nil/int, sp_str_empty, sp_raise_cls, sp_sprintf */
#include "sp_builtin_classes.h"   /* SP_BCLS_*: the class ids an exception carries */
#include <signal.h>     /* SIGINT for sp_exc_new's Interrupt#signo default */

typedef struct sp_Exception_s {
  const char *cls_name;
  const char *parent_cls_name; /* builtin ancestor for user subclasses, or NULL */
  const char *msg;
  struct sp_Exception_s *cause; /* the exception being handled when this was raised, or NULL */
  sp_RbVal result;             /* StopIteration#result (the iteration's return value); nil otherwise */
  sp_RbVal xname;              /* NameError/NoMethodError#name (the missing name); nil otherwise */
  sp_RbVal xkey;               /* KeyError#key / UncaughtThrowError#tag / LocalJumpError#reason /
                                  NoMethodError#args; nil otherwise */
  sp_RbVal xrecv;              /* KeyError/NameError/NoMethodError/FrozenError#receiver; nil otherwise */
  sp_bool has_recv;           /* was a receiver actually recorded? nil is a legal
                                  receiver (nil.foo), so the box cannot say (#3036) */
  sp_bool has_key;            /* likewise for KeyError#key (#3030) */
  sp_bool priv_call;          /* NoMethodError#private_call? (#3042) */
  int cls_id;                 /* cls_name's builtin class id (SP_BCLS_*) when it names a builtin
                                 exception class, else 0: class questions about a builtin compare
                                 ids (sp_exc_id_is_a) and only a class of the program's, or a name
                                 without an id, walks names. Set where the exception is made
                                 (sp_exc_set_cls_id); an instance the generated code builds for a
                                 class of the program's leaves it 0. The generated subclass structs
                                 mirror this field (codegen.c, emit_class_struct), between priv_call
                                 and backtrace. */
  sp_StrArray *backtrace;     /* an attached backtrace set by #set_backtrace; nil
                                 means "no caller ever set one" (CRuby answers
                                 nil for the unset case). The GC mark visits it
                                 alongside the boxed fields. */
  void *msg_h;                /* the message as a shared String handle (an
                                 sp_String *), or NULL: raises with the
                                 String it
                                 was given, which #message answers itself
                                 (sp_exc_attach_msg). Read the message
                                 through sp_exc_message / sp_exc_msg_text. */
  const struct sp_raise_site_s *raise_site;
                              /* a release build's rescued exception: the frame
                                 of its raise point (sp_raise_site_t, static
                                 data), which its backtrace is made of when it is
                                 first read (sp_exc_backtrace), and kept after,
                                 as the mark of a backtrace a raise made
                                 (sp_exc_bt_from_raise); NULL for one never
                                 rescued, or given its backtrace by
                                 #set_backtrace */
  sp_RbVal bt_locs;           /* #backtrace_locations' Array, made on the first
                                 call and answered again by the next, as CRuby
                                 keeps it (packages/backtrace_locations);
                                 valid when has_bt_locs */
  sp_bool has_bt_locs;
  sp_bool cause_nil;           /* an injected raise said `cause: nil`: a rescue it passes into
                                 gives it none */
  void *bt_frames;            /* a debug build's rescued exception: the return
                                 addresses of its raise (an sp_IntArray), which
                                 its backtrace is made of when it is first
                                 read (sp_exc_backtrace); NULL otherwise */
} sp_Exception;
/* The message of a class method's super that finds no method
   (sp_raise_super_nomethod): CRuby builds its text from the receiving class
   (xrecv) and the method's name (xname) each time it is read, so it calls no
   method of the program's at the raise. Copies keep it as it is; every reader
   of the text gets it through sp_exc_msg_resolve. */
extern const char *const sp_exc_msg_deferred;
static inline int sp_exc_msg_built_on_read(const char *m) { return m == sp_exc_msg_deferred; }
/* the program's builder of that text, which codegen emits beside such a super's raise */
extern const char *(*sp_exc_super_text_fn)(sp_RbVal recv, sp_RbVal name);
/* The text of message m, which exception o (NULL for none) holds or the
   handler stack carries beside it: m itself, or the text a deferred one
   builds now */
const char *sp_exc_msg_resolve(const char *m, const void *o);
/* No message was given: msg is NULL (a constructor given none, or super(nil)).
   #message then answers the class name, read when it is asked; a deferred one
   also builds its text when asked. */
static inline int sp_exc_msg_absent(const sp_Exception *e) { return !e->msg || sp_exc_msg_built_on_read(e->msg); }

extern const char *(*sp_user_exc_parent_fn)(const char *);   /* set by the generated main() */
/* A program's exception class with ivars of its own, for an instance the
   runtime allocates by the class's name (sp_exc_new, sp_exc_new_sub_sized):
   its struct's size and the scan that marks its ivars (0 for any other
   name), and the seeding of their unset state. */
extern size_t (*sp_user_exc_layout_fn)(const char *, void (**)(void *));
extern void (*sp_user_exc_ivinit_fn)(void *);
/* Copies the ivars the runtime's map holds for one exception onto another
   (Exception#exception(msg) is a copy), once the program can write one. */
extern void (*sp_exc_bivar_copy_fn)(void *from, void *to);
/* The ivar named ivar (with its @) of an exception, where the program can
   set it: a field of its class of the program's, or the runtime's map
   (instance_variable_set). 1 with its value in *out, 0 where it is not
   set. LoadError#path reads @path through it. */
extern int (*sp_exc_ivar_get_fn)(void *e, const char *ivar, sp_RbVal *out);
/* The modules a class includes, NULL-terminated, or NULL for none. Ruby's type
   hierarchy is not a chain -- `rescue IO::WaitReadable` and `e.is_a?(Retryable)`
   both ask about a MODULE, which a single-parent walk cannot answer. Same shape
   as the parent hook: a builtin table plus a per-program hook. */
extern const char *const *(*sp_user_exc_modules_fn)(const char *);
extern int (*sp_user_exc_mod_match_fn)(const char *, const char *);
const char *const *sp_exc_modules_of_name(const char *cls);
/* CRuby aliases some exception classes to one object (Errno::EWOULDBLOCK IS
   Errno::EAGAIN). Names cannot express identity, so both sides of a match are
   canonicalized first. Returns `cls` itself when it has no alias. */
const char *sp_exc_canonical_name(const char *cls);
extern SP_TLS sp_RbVal sp_pending_exc_recv, sp_pending_exc_key, sp_pending_exc_val;
extern SP_TLS unsigned char sp_pending_exc_flags;
extern SP_TLS const char *sp_pending_exc_name;
extern sp_RbVal (*sp_missing_name_fn)(sp_int);
void sp_exc_stage_name_id(sp_int id);
void sp_exc_stage_name_str(const char *nm);   /* NameError#name, a String */
void sp_exc_stage_name_bytes(const char *nm); /* NameError#name, a length-bearing Ruby String */
void sp_exc_stage_name_counted(const char *nm);   /* a Symbol name with its byte length */

int sp_exc_cls_matches(const char *raised, const char *target);
/* Does the builtin exception class `cid` descend from the builtin exception
   class `tid` (SP_BCLS_* ids)? 1 or 0 when the id hierarchy answers, -1 when
   it does not (an id of 0, a class without an id, a target that is no
   exception class): the caller then walks names. */
int sp_exc_id_is_a(int cid, int tid);
/* e's class against the builtin exception class `tid` named `name`: by id
   where the ids answer, else by name. */
static inline int sp_exc_is_cls(const sp_Exception *e, int tid, const char *name) {
  if (e->cls_id == tid) return 1;
  if (e->cls_id) {
    int r = sp_exc_id_is_a(e->cls_id, tid);
    if (r >= 0) return r;
  }
  return sp_exc_cls_matches(e->cls_name, name);
}
sp_bool sp_exc_acc_gated_name(const char *acc);
sp_bool sp_exc_has_acc(sp_Exception *e, const char *acc);   /* has the class-gated accessor */
int sp_exc_nearest_cls(const char *raised, const char *const *targets, int n);
SP_COLD void sp_exc_acc_gate_slow(sp_Exception *e, int tid, const char *cls, const char *acc);
/* The accessor `acc` is defined on builtin exception class `cls` (id `tid`):
   an exception of exactly that class passes with one compare. */
static inline void sp_exc_acc_gate(sp_Exception *e, int tid, const char *cls, const char *acc) {
  if (!e || e->cls_id != tid) sp_exc_acc_gate_slow(e, tid, cls, acc);
}
int sp_exc_is_standard_error(const char *raised);
sp_Exception *sp_exc_new_for_catch(const char *cls, const char *msg);
/* the object an ensure holds for the exception passing through it */
void *sp_exc_ensure_obj(void **obj, const char **msg, const char *cls);
/* The message a bare `raise` carries: empty, and distinct from "no message
   given" (which falls back to the class name, as Exception.new does) (#3711). */
extern const char *const sp_exc_no_msg;
/* The same for an explicitly given empty literal (`raise C, ""`), whose
   message CRuby keeps frozen: also "" to every reader of the raw message,
   and an exception built from it holds a frozen "". */
extern const char *const sp_exc_no_msg_frozen;
/* Is m one of the two explicit-empty sentinels? A raise's message is
   laundered onto the heap unless it is one, which keeps its identity. */
static inline int sp_exc_msg_empty_given(const char *m) {
  return m == sp_exc_no_msg || m == sp_exc_no_msg_frozen;
}
/* Is m a sentinel a raise keeps by its identity: one of those two, or the
   deferred one? */
static inline int sp_exc_msg_sentinel(const char *m) {
  return sp_exc_msg_empty_given(m) || sp_exc_msg_built_on_read(m);
}
/* An explicitly given raise message: an empty one stays empty rather than
   falling back to the class name the way a message-less raise does. */
const char *sp_exc_msg_counted(const char *m, size_t n);   /* lib/sp_exc.c */
const char *sp_exc_msg_counted_frozen(const char *m, size_t n);   /* the same, for a frozen String */
const char *sp_exc_msg_plain(const char *m);   /* a frozen counted message as frozen text */
const char *sp_exc_cat(int n, ...);   /* parts joined by byte length, NULs kept */
/* the report, no call site, default options */
const char *sp_exc_full_text(volatile sp_Exception *e);
/* opts: the keywords full_message was given, a Hash, or nil */
const char *sp_exc_full_render(volatile sp_Exception *e, const struct sp_raise_site_s *site,
                               int highlight, int bottom, sp_RbVal opts);
/* What the program's detailed_message answers for e (packages/detailed_message
   installs the call, sp_exc_detailed_install), the class's name where that is
   no String or an empty one; NULL when the program defines none. */
extern const char *(*sp_user_exc_detailed_fn)(sp_Exception *e, int highlight, sp_RbVal opts);
const char *sp_exc_detailed_text(volatile sp_Exception *e, const char *msg);   /* "msg (Class)" */
const char *sp_exc_detailed_highlight(volatile sp_Exception *e, const char *msg);
/* m is a Spinel String here (the generated code gives only those), so its header's
   length is safe to read; a NUL inside it travels as a counted message (#7556). */
static inline const char *sp_exc_msg_given(const char *m) {
  if (!m) return m;
  size_t n = sp_str_byte_len(m);
  /* a frozen String (a literal) travels counted with its frozen mark, an
     empty one as the frozen empty sentinel */
  if (sp_str_is_frozen_val(m)) return n == 0 ? sp_exc_no_msg_frozen : sp_exc_msg_counted_frozen(m, n);
  if (n == 0) return sp_exc_no_msg;
  return memchr(m, 0, n) ? sp_exc_msg_counted(m, n) : m;
}
void *sp_exc_new_sub_sized(size_t sz, const char *cls_name, const char *msg);

void sp_exc_gc_scan(void *p);
sp_Exception *sp_exc_new(const char *cls_name, const char *msg);
sp_bool sp_exc_eq(sp_Exception *a, sp_Exception *b);
/* Exception#set_backtrace: attach (or replace) the backtrace array. The
 * StrArray is GC-managed; the sp_Exception holds a single owner reference
 * and is updated in place. Returns the boxed value so chained assignments
 * (`e = e.set_backtrace(bt)`) work. */
sp_RbVal sp_Exception_set_backtrace(sp_Exception *e, sp_StrArray *bt);
/* A release build's backtrace of the last raise: its raise point's frame
   (sp_raise_site_t, sp_alloc.h), or an empty Array for a point that stored
   none */
sp_StrArray *sp_raise_site_trace(void);
/* Exception#backtrace: the stored one, made from the raise point's frame on
   the first read (sp_Exception.raise_site), or NULL for none */
sp_StrArray *sp_exc_backtrace(sp_Exception *e);
/* set by sp_exc_backtrace_arg for an Array of Thread::Backtrace::Location,
   taken by the #set_backtrace it is given to */
extern SP_TLS int sp_exc_bt_arg_locations;
extern SP_TLS void *sp_exc_bt_arg_locs;

/* --debug: each line of block code, by the C function it was compiled into,
   with how many blocks deep it is, so a backtrace frame there reads
   `block in X` (set by the debug-build main(); defined in lib/sp_cold.c). */
typedef struct { const char *sym, *file; int line, depth; } sp_bt_block;
extern const sp_bt_block *sp_bt_blocks;
extern int sp_bt_nblocks;
sp_Exception *sp_exc_new_sub(const char *cls_name, const char *parent_cls, const char *msg);
sp_Exception *sp_exc_dup(sp_Exception *e);
sp_Exception *sp_exc_clone(sp_Exception *e);
sp_Exception *sp_exc_clone_freeze(sp_Exception *e, int freeze);
void *sp_exc_apply_staged(const char *cls, const char *msg, void *obj);
int sp_exc_exit_status(void *obj);
sp_Exception *sp_exc_exception(sp_Exception *e, const char *msg);
const char *sp_exc_class_name(volatile sp_Exception *ve);
const char *sp_exc_cls_display(const char *cn);   /* how class `cn` prints (a Class.new class: #<Class:0x...>) */
sp_bool sp_exc_cls_unnamed(const char *shown);   /* an unnamed Class.new class's address form */
const char *sp_exc_message(volatile sp_Exception *ve);
/* the message a raise of e carries on the handler stack: the one it holds as
   it is (a deferred one too), else its text (a message never given) */
const char *sp_exc_raise_msg(volatile sp_Exception *ve);
/* the message's text now, not to be kept (a handle's live buffer) */
const char *sp_exc_msg_text(volatile sp_Exception *ve);
/* e with the String handle h as its message (sp_Exception.msg_h); answers e */
void *sp_exc_attach_msg(void *e, void *h);
/* e's message in place of the one before; NULL clears it */
void sp_exc_set_msg(sp_Exception *e, const char *msg);
/* #to_s as #inspect renders it: a user override (the generated program's
   sp_user_exc_to_s, installed in the hook) else the stored message */
extern const char *(*sp_user_exc_to_s_fn)(sp_Exception *);
/* #message the same way (the program's sp_user_exc_message), for the report of
   an uncaught exception; NULL when no exception class overrides its text */
extern const char *(*sp_user_exc_message_fn)(sp_Exception *);
/* The program's reopenings of builtin exception classes that define initialize
   (sp_user_exc_reinit): an error the runtime raises itself is built by the
   runtime, which CRuby builds through that initialize. Asked with the class
   name, the message the runtime has for it and the object already made for the
   raise (or NULL); answers the object whose initialize ran, or NULL when no
   reopening applies to the class. NULL when the program has none. */
extern void *(*sp_user_exc_reinit_fn)(const char *cls, const char *msg, void *obj);
/* The same reopenings for `k.new(...)` on a Class value that holds a builtin
   exception class (sp_class_value_new_fallback): the exception of the class
   named cls, built through the initialize of the nearest reopening up its
   ancestry that defines one, which takes the call's argc arguments av
   (sp_user_exc_new). NULL when none runs for the class, and the runtime's own
   construction stands. NULL when the program has none. */
extern void *(*sp_user_exc_new_fn)(const char *cls, sp_int argc, const sp_RbVal *av);
#ifndef SP_TLS_GROUP
extern SP_TLS int sp_exc_user_raise;   /* set by the raise a program wrote (sp_raise_cls_u / sp_raise_u) */
#endif
const char *sp_exc_to_s_fallback(sp_Exception *e);
const char *sp_exc_to_s_text(sp_Exception *e);
const char *sp_exc_inspect(void *p);   /* Exception's own #inspect: #<Cls: msg> */
/* The program's #inspect for the exception's class (sp_user_exc_inspect);
   NULL where its class has none. NULL when the program defines none. */
extern const char *(*sp_user_exc_inspect_fn)(sp_Exception *);
const char *sp_exc_inspect_v(void *p);   /* the text the exception's own class shows it as */
sp_Exception *sp_exc_cause(volatile sp_Exception *ve);
sp_RbVal sp_exc_result(volatile sp_Exception *ve);
sp_RbVal sp_exc_result_acc(sp_Exception *e);   /* StopIteration#result, gated on the class */
const char *sp_errno_class_name(int e);   /* "Errno::ENOENT" for ENOENT; the parent for an unlisted one */
const char *sp_errno_const_name(int i);   /* "E2BIG" ...; NULL past the last (Errno.constants) */
sp_RbVal sp_exc_errno_acc(sp_Exception *e);   /* SystemCallError#errno */
sp_RbVal sp_exc_error_code_acc(sp_Exception *e);   /* Socket::ResolutionError#error_code */
/* The name is a static method name from the generated program. */
SP_NORETURN void sp_raise_remove_absent(sp_int cls, int sg, const char *name, const char *owner, int string_name);
SP_NORETURN void sp_raise_lookup_absent(sp_RbVal recv, const char *name, int string_name, const char *kind, const char *owner);
SP_NORETURN void sp_raise_undef_absent(sp_RbVal recv, const char *name, const char *kind, const char *owner);
SP_NORETURN void sp_raise_resolution_error(int code, const char *msg);
sp_RbVal sp_exc_parse_line_acc(sp_Exception *e);     /* JSON::ParserError#line */
sp_RbVal sp_exc_parse_column_acc(sp_Exception *e);   /* JSON::ParserError#column */
sp_RbVal sp_exc_enc_acc(sp_Exception *e, int which);   /* the readers of the Encoding conversion errors */
sp_RbVal sp_exc_enc_src_name_acc(sp_Exception *e);
sp_RbVal sp_exc_enc_dst_name_acc(sp_Exception *e);
sp_RbVal sp_exc_enc_src_acc(sp_Exception *e);
sp_RbVal sp_exc_enc_dst_acc(sp_Exception *e);
sp_RbVal sp_exc_enc_char_acc(sp_Exception *e);
sp_RbVal sp_exc_enc_bytes_acc(sp_Exception *e);
sp_RbVal sp_exc_enc_readagain_acc(sp_Exception *e);
sp_RbVal sp_exc_enc_incomplete_acc(sp_Exception *e);

enum { SP_SYSERR_NONE, SP_SYSERR_NUM, SP_SYSERR_BASE, SP_SYSERR_BARE };
int sp_syserr_kind(const char *cls, sp_int *num);   /* where cls stands in the SystemCallError family */
const char *sp_syserr_text(int has_num, sp_int num, const char *func, const char *msg);
void sp_exc_syserr_init(sp_Exception *e);   /* #errno from the class's Errno ancestor */
sp_int sp_errno_num(const char *cls);   /* Errno::ENOENT::Errno; -1 for a name outside Errno:: */
sp_int sp_class_errno_const(sp_Class k, const char *(*to_s)(sp_Class), const int *plain);   /* klass::Errno on a Class value */
const char *sp_exc_parent_of_name(const char *cls);
/* The builtin classes' printed names by id (lib/sp_builtin_classes.h), which
   the generated sp_class_to_s answers a builtin id with, sp_str_empty for an
   id that has none; and the id a printed name belongs to, SP_CLASS_NIL_ID for
   none. Compiled once here rather than in every program. */
const char *sp_builtin_class_to_s(sp_int id);
sp_int sp_builtin_id_of_name(const char *n);
int sp_builtin_class_is_module(sp_Class c);   /* a builtin module, by id or by name */
/* FNV-1a over a class name, for the name-keyed tables of the exception
   hierarchy. src/codegen.c fills the slots of the generated
   sp_user_exc_parent with the same function: change both together. */
static inline unsigned sp_exc_name_hash(const char *n) {
  unsigned h = 2166136261u;
  for (; *n; n++) h = (h ^ (unsigned char)*n) * 16777619u;
  return h;
}
int sp_exc_name_slot(const char *n, const char *const *keys, int stride,
                     const unsigned short *slots, unsigned mask);
sp_RbVal sp_exc_name_acc(sp_Exception *e);
sp_RbVal sp_exc_key_acc(sp_Exception *e);
sp_RbVal sp_exc_receiver_acc(sp_Exception *e);
sp_RbVal sp_exc_matchee_acc(sp_Exception *e);
sp_RbVal sp_exc_args_acc(sp_Exception *e);
/* lists a failed call's n arguments for it, and answers msg (lib/sp_poly_cold.c) */
const char *sp_stage_args_msg(const char *msg, sp_int n, sp_RbVal *args);
sp_RbVal sp_exc_path_acc(sp_Exception *e);   /* LoadError#path */
sp_bool sp_exc_private_call_acc(sp_Exception *e);
sp_RbVal sp_exc_exit_value_acc(sp_Exception *e);
sp_RbVal sp_exc_throw_value_acc(sp_Exception *e);
sp_RbVal sp_exc_status_acc(sp_Exception *e);
sp_bool sp_exc_success_acc(sp_Exception *e);
sp_int sp_exc_signo_acc(sp_Exception *e);
const char *sp_exc_signm_acc(sp_Exception *e);

/* Signal name lookup (sp_poly_cold.c) and exception constructors (sp_cold.c). */
SP_COLD int sp_signal_resolve(sp_RbVal sig);
const char *sp_signal_signame(sp_int no);
sp_Exception *sp_signal_exc_new_m(sp_RbVal sig, const char *msg);
sp_Exception *sp_signal_exc_new(sp_RbVal sig);
sp_Exception *sp_interrupt_new(const char *msg);

/* ---- The arity ArgumentError every binder raises: CRuby's words for a
   positional count the callee cannot take (rb_arity_error_new): `given G,
   expected N` for an exact count, `N..M` with optionals, `N+` past a rest
   (max < 0). `kw` is NULL or the "; required keyword(s): a, b" CRuby appends
   for a callee with required keywords (argument_arity_error, vm_args.c) --
   a fact of the signature the compiler spells (arity_kw_suffix), so the
   run-time count and the compile-time one read the same. ---- */
SP_NORETURN void sp_raise_arity(sp_int given, sp_int min, sp_int max, const char *kw);
static inline void sp_arity_check(sp_int given, sp_int min, sp_int max, const char *kw) {
  if (given < min || (max >= 0 && given > max)) sp_raise_arity(given, min, max, kw);
}
/* The keyword ArgumentErrors in CRuby's words (argument_kw_error): `kind`
   "missing" or "unknown", naming the `count` keywords in `names`, each
   already inspected and joined by ", ". */
SP_NORETURN void sp_raise_kw_error(const char *kind, sp_int count, const char *names);
/* Exception#is_a?(ClassName), modules and the user hierarchy included. */
sp_int sp_exc_is_a(volatile sp_Exception *ve, const char *cn);
/* A fixed-depth handler stack overflowed: CRuby's words on stderr, then exit. */
SP_NORETURN SP_COLD void sp_stack_too_deep(void);

struct sp_Proc;
int sp_at_exit_is_armed(void);
struct sp_Proc *sp_at_exit_push(struct sp_Proc *p);
SP_COLD int sp_at_exit_run(int status);
#ifdef SP_THREADS
void sp_publish_worker_roots(void);
#endif

/* Shared cross-TU counters and singleton catch-tag sentinels (lib/sp_exc.c). */
extern sp_int sp_catch_seq;
extern const char sp_catch_nil_tag, sp_catch_true_tag, sp_catch_false_tag;
extern sp_int sp_brk_seq;
extern sp_int sp_proc_home_seq;

/* Non-local jump and lazy break-stack initialization helpers (lib/sp_exc.c). */
const char *sp_catch_tag_of(sp_RbVal v, unsigned char *kind);
SP_NORETURN void sp_throw_boxed(sp_RbVal tagv, sp_RbVal val);
SP_NORETURN void sp_throw(const char *tag, int kind, sp_RbVal val);
SP_NOINLINE SP_COLD void sp_brk_stack_init(size_t cap);
SP_NORETURN void sp_brk_throw(sp_int serial, sp_RbVal v);
SP_NORETURN void sp_proc_return(sp_int id, sp_RbVal v);

#endif
