#ifndef SP_PROC_H
#define SP_PROC_H
/* sp_proc.h -- sp_Proc / sp_Curry struct layouts + cold ops.
 *
 * sp_proc_call itself (the hot per-call dispatch) stays a plain
 * (non-static) function defined directly in spinel_rt.h -- like
 * sp_sprintf/sp_argv, its body is resolved at the final link against the
 * generated TU, so it doesn't need to move for lib/sp_proc.c to reach it.
 * _sp_proc_poly_args/_sp_proc_poly_ret (the boxed calling-convention side
 * channel) are likewise already non-static SP_TLS globals in
 * spinel_rt.h; only extern declarations are needed here.
 *
 * Proc#>>/<</compose and the Proc-return (non-local return via longjmp)
 * machinery stay in spinel_rt.h: sp_proc_compose_fn calls sp_poly_to_i
 * (a value-dispatch function that's hot in optcarrot and excluded from
 * eviction), and proc-return threads through the TU-local exception-stack
 * globals (sp_exc_top / sp_unwind_kind / sp_proc_ret_head).
 *
 * 0 optcarrot uses for every function below.
 */
#include "sp_types.h"   /* sp_int, sp_sym, sp_bool */
#include "sp_gc.h"      /* sp_RbVal, sp_gc_alloc, sp_gc_mark */
#include "sp_alloc.h"   /* sp_PolyArray, sp_box_sym, sp_box_poly_array, sp_raise_cls */
#include "sp_string.h"  /* sp_box_str_new */

typedef struct sp_Proc { void *fn; void *cap; void (*cap_scan)(void *); sp_int arity; sp_bool lambda_p; sp_bool frozen; /* Object#freeze observed (sp_gc_alloc zero-fills) */ sp_bool self_set; /* 0: no block of the program made it */ sp_bool rehome_set; /* rehome is recorded */ /* (the flags sit together: one word, not one each) */ sp_int param_count; const sp_sym *param_kinds; const sp_sym *param_names; void *origin; /* dup/clone lineage root for Proc#== (NULL: self is the root) */ sp_int ie_cls; const char *src_file; /* #source_location of the block or lambda it was built from (sp_proc_at), NULL: none */ sp_int src_line; sp_RbVal self_rb; /* the self its block was made in, for #binding.receiver */ void *rehome; /* the $~ frame its block was made in (sp_re_home_box; NULL: the top level) */ struct sp_Proc *shape_of; /* the proc whose shape this one took (sp_proc_take_shape): #parameters read through it, so a Method's proc answers the Method's, which its capture holds; NULL: its own */ } sp_Proc;
/* arity: the count this accumulator realizes at -- Proc#curry(n)'s n, else
   the target's required-parameter count (CRuby's min arity, so a variadic
   base realizes on its first call). Carried here so a curry that travels
   through a container or an untyped slot still knows when it is done.
   args holds nargs values: each application allocates the next accumulator
   one slot wider, so a curry of any count keeps every argument (a fixed 16
   dropped the 17th on, and the call then bound nil past the 16th). */
typedef struct { sp_Proc *target; sp_int arity; sp_int nargs; sp_RbVal args[]; } sp_Curry;

sp_int sp_proc_call(sp_Proc *p, sp_int argc, sp_int *args);   /* lib/sp_proc.c */
/* The argument slots of a call with none: a callee reads a parameter it was
   not given as 0 there, and none writes into its arguments. One read-only
   copy, so a call site holds no 16-slot array of its own in its frame (nor
   in a parked coroutine's copy of it). */
extern const sp_int sp_proc_noargs[16];
#define SP_PROC_NOARGS ((sp_int *)sp_proc_noargs)
/* The proc calling convention's boxed side channel: how many arguments it
   carries. Every publisher, the GC scan that keeps them alive, and the gates
   that decline a longer call read this one name -- a second copy of the
   number in any of them is a call whose arguments are published and never
   marked, or marked and never passed. Machine-generated code reaches 17
   parameters and the old 16 refused it outright. */
#define SP_PROC_ARG_SLOTS 64
extern SP_TLS sp_RbVal _sp_proc_poly_args[SP_PROC_ARG_SLOTS];    /* defined in the generated TU */
extern SP_TLS sp_RbVal _sp_proc_poly_ret;                        /* defined in the generated TU */
/* A call wider than the channel: its boxed arguments past the
   SP_PROC_ARG_SLOTS slots ride a call-sized store the call opens
   (sp_proc_wide_open) and its callee reads (sp_proc_arg). The store stays
   here, marked with the channel, until the next wide call replaces it. */
typedef struct { sp_int n; sp_RbVal v[]; } sp_ProcWide;
extern SP_TLS sp_ProcWide *_sp_proc_poly_wide;                   /* defined in the generated TU */

/* The lineage root of a proc: dups/clones of one proc share it, so Proc#== /
   #eql? compare roots (a dup == its original) while distinct literals differ. */
static inline sp_Proc *sp_proc_root(sp_Proc *p) { return (p && p->origin) ? (sp_Proc *)p->origin : p; }
/* The proc whose shape p answers for: p itself, or the end of its shape_of
   chain (a generator's trampoline over a forward over the block given). */
static inline sp_Proc *sp_proc_shape_root(sp_Proc *p) { while (p && p->shape_of) p = p->shape_of; return p; }
/* A forward's shape source: `&v` forwarded as `{ |*r| v.call(*r) }`
   (analyze_desugar's fwd_made) remembers v when it is a Proc or a Method,
   for #parameters and for a generator's trampoline (sp_proc_take_shape); its
   own fields stay, so the spreading of a yield to it does not change. A
   Method's is a call-less proc carrying the Method, which
   sp_proc_parameters_of reads as a Method proc's. Anything else: no source. */
sp_Proc *sp_proc_shape_from(sp_Proc *p, sp_RbVal v);

void sp_Proc_scan(void *p);
sp_Proc *sp_proc_new_meta(void *fn, void *cap, void (*cap_scan)(void *), sp_int arity, sp_bool lambda_p, sp_int param_count, const sp_sym *param_kinds, const sp_sym *param_names);
sp_Proc *sp_proc_dup(sp_Proc *p, int keep_frozen);
/* stamps a Proc built from a block or lambda literal with that literal's #source_location */
static inline sp_Proc *sp_proc_at(sp_Proc *p, const char *file, sp_int line) { if (p) { p->src_file = file; p->src_line = line; } return p; }
/* Stamp the self a proc's block was made in, which #binding.receiver
   answers: only in a program that reads it (proc_binding_selves). A dup or
   clone copies it. (the barrier: boxing the self can collect, and promote
   the proc, ahead of the store) */
static inline sp_Proc *sp_proc_rehome(sp_Proc *p, void *h) { p->rehome = h; p->rehome_set = 1; return p; }
static inline sp_Proc *sp_proc_self(sp_Proc *p, sp_RbVal self) { p->self_rb = self; p->self_set = 1; sp_gc_wb((void *)p); return p; }
sp_Proc *sp_proc_new(void *fn, void *cap, void (*cap_scan)(void *));
sp_int sp_proc_arity(sp_Proc *p);
sp_bool sp_proc_lambda_p(sp_Proc *p);
sp_Proc *sp_lambda_of(sp_Proc *p);
const char *sp_proc_inspect(sp_Proc *p);
const char *sp_proc_to_s(sp_Proc *p);
const char *sp_curry_inspect(sp_Curry *c);
sp_PolyArray *sp_proc_parameters_ids(sp_Proc *p, int mode, sp_sym req_id, sp_sym opt_id);
sp_PolyArray *sp_proc_parameters(sp_Proc *p);
/* A Proc as the body of a define_method, which runs it as a lambda: the
   method's #arity, and its #parameters as a Method's text ("req:a rest:r") */
sp_int sp_proc_lambda_arity(sp_Proc *p);
const char *sp_proc_lambda_params_text(sp_Proc *p);
void sp_curry_scan(void *p);
sp_Curry *sp_curry_new(sp_Proc *p);
sp_Curry *sp_curry_new_n(sp_Proc *p, sp_int n, sp_int max);
sp_Curry *sp_curry_copy(sp_Curry *c);
sp_Curry *sp_curry_apply(sp_Curry *c, sp_RbVal arg);
sp_Curry *sp_curry_apply_ary(sp_Curry *c, sp_PolyArray *args);

/* ---- BoundMethod (Method object): sp_bound_method_new is hot in
   optcarrot (69 uses), so it stays static inline here -- pure textual
   move, same per-TU inlining as before. sp_BoundMethod_scan is a GC
   callback (only ever invoked indirectly through the function pointer
   sp_bound_method_new hands to sp_gc_alloc), so moving its body to
   lib/sp_proc.c costs nothing -- taking its address from an inline
   context is just an embedded constant, not a call site. ---- */
/* What `self` holds, so the scan knows whether to follow it: a Method can be
   bound to an Integer or a Float as easily as to an object, and marking the
   raw value as a pointer reads whatever address it names. */
#define SP_BM_SELF_NONE 0   /* not a reference: a number, a class value it does not keep, unbound */
#define SP_BM_SELF_OBJ  1
#define SP_BM_SELF_STR  2
#define SP_BM_SELF_SYM  4   /* a Symbol, held as its id: boxed back as a Symbol, not an Integer */
#define SP_BM_SELF_BOOL 3   /* true or false, held as 1 or 0: no reference either, but a value #receiver answers */
#define SP_BM_SELF_MAIN 5   /* main, the top level's self (sp_main_obj, a root of its own): boxed back as sp_main_self() */
#define SP_BM_SELF_INT  6   /* an Integer, held as its value: no reference, boxed back as that Integer */
#define SP_BM_SELF_CLASS 7  /* a class value, kept by sp_bm_set_self_class: its id in self_cls, and its
                               name in self where only the name identifies it (SP_CLASS_BY_NAME) */
#define SP_BM_SELF_RBVAL 8  /* a receiver the self word cannot carry -- a Float's whole double:
                               the box itself, in an sp_RbVal cell the collector's scan marks */
/* How the legacy sp_int C return is boxed back into a Ruby value. Any method
   whose C return fits the register records its kind here: a plain Integer, a
   `const char *` String, a nullable `sp_Bigint *`, a void/nil, a bool, a
   Symbol id, a typed-array or user-object pointer. A synthesized typed-array
   adapter (`<int_array>.method(:push)`) launders the array/string it returns
   through the same register. */
/* Which rule a Method's proc's #parameters follow (sp_BoundMethod.proc_params,
   sp_proc_parameters_of), by what the bind site knows of its target. */
#define SP_BM_PROC_PARAMS_LIST  0   /* a Ruby body: the Method's own list, every required positional optional in the proc view */
#define SP_BM_PROC_PARAMS_ARITY 1   /* none (a builtin written in C, an attribute accessor, a Struct member): the unnamed list of its arity, in either view */
#define SP_BM_PROC_PARAMS_PLAIN 2   /* the bind site cannot tell which method it stands for (a builtin or a reopen's def): a plain proc's answer */
#define SP_BM_RET_INT       0
#define SP_BM_RET_INT_ARRAY 2
#define SP_BM_RET_STR_ARRAY 3
/* A void C return (a Ruby method whose value is nil, or unused): the cast
   reads an undefined register and the answer is nil regardless. */
#define SP_BM_RET_NIL       4
/* The C function returns sp_RbVal (a poly Ruby return): a 16-byte struct
   comes back in two registers, which no sp_int cast can read, so the call
   arms take the sp_RbVal cast for this kind and box nothing. */
#define SP_BM_RET_POLY      5
/* A bool C return: the callee writes the low byte of the return register and
   leaves the rest undefined (SysV x86-64 and AArch64 both), so the low byte
   is the whole answer. A Symbol is its id in an sp_int. */
#define SP_BM_RET_BOOL      6
#define SP_BM_RET_SYM       7
/* A user-class pointer return: the low byte is the kind and the bits above it
   carry the class id the bind site knew statically (a class without
   subclasses), or nothing when the object carries its own id in its first
   field (a subclassed class: the _dyn box reads it, as the generated boxing
   sites do). Unlike the kinds above, this one is NOT a plain enumerator, so
   sp_bm_box_ret matches on the low byte. */
#define SP_BM_RET_OBJ       8
#define SP_BM_RET_OBJ_DYN   9
/* A Bigint return: a nullable `sp_Bigint *` riding the register, boxed into
   the Ruby value it points at (NULL boxes as nil). */
#define SP_BM_RET_BIGINT   10
/* Native Ruby methods and typed-array adapters return String handles. */
#define SP_BM_RET_STRBUF   11
#define SP_BM_RET_KIND(r)   ((r) & 0xff)
#define SP_BM_RET_OBJ_OF(cls) (SP_BM_RET_OBJ | ((sp_int)(cls) << 8))
/* Copies of one Ruby definition can have different callable addresses.
   Its name and identity are shared by all those captures. hkey is the
   number a held Method of that name hashes by (sp_BoundMethod.hkey). */
typedef struct { int id; const char *name; sp_int hkey; } sp_MethodDef;
typedef struct sp_BoundMethod { void *self; sp_int fn; const char *name; sp_int arity;
  const char *desc;   /* #inspect rendering: a literal, a string formatted at capture, or NULL */
  const char *desc_tpl;   /* a rendering with run-time parts (a Class.new class, a singleton receiver), read through sp_bm_desc_fn */
  const char *params; /* compile-time #parameters list, "kind[:name]" entries
                         separated by spaces ("req:a opt:b rest:* req"), or
                         NULL where the bind site knows no target: what
                         sp_bm_parameters answers. The rendering cannot carry
                         it: CRuby writes a parameter with no name (an
                         accessor's, a builtin's) as `_`, as it writes one
                         named `_`. */
  unsigned char self_kind;  /* SP_BM_SELF_* */
  unsigned char unbound;    /* built by #unbind on a boxed Method: reports UnboundMethod */
  unsigned char recv_bound; /* the target's C ABI takes the bound receiver as its leading
                        argument, so the self-ful cast must be used even when
                        `self` is NULL because the receiver VALUE is zero
                        (Integer 0, false, nil) (#4395). `self != NULL` cannot
                        tell a top-level method (self-less) from a
                        receiver-bound wrapper whose value is 0 (#4395); this
                        flag is the bind site's receiver-bound fact. It is
                        independent of legacy_int_abi: an object-bound Method
                        with a non-int return still needs its self slot. */
  unsigned char held_target; /* hkey identifies the user function behind a wrapper */
  int lookup_class;          /* where that lookup started, before bind or escape */
  sp_int legacy_int_abi; /* whether the target can ride the legacy sp_int-cast poly-call
                            path: 0 declines, 1 callable. A regular method rides when
                            its C return is a box-able kind recorded by legacy_ret
                            (Integer/String/Bigint/nil/bool/Symbol/typed array/user
                            object); a float, by-value struct, or unclassifiable
                            return declines. A synthesized __bam_ wrapper and the
                            typed-array adapters record their kind the same way. See
                            method_legacy_int_abi (#4395). */
  const char *legacy_sig; /* per-position C ABI type tokens, eight chars each, or NULL.
                             Each scalar kind (int/bool/symbol/nil) has its own token,
                             TY_UNKNOWN is the wildcard 0, and every other kind uses
                             100000 + TyKind (an object class encodes its class id in
                             TyKind), so a bool parameter never accepts an int and a
                             String parameter never accepts an IntArray. */
  sp_int legacy_fixed;  /* number of fixed positional C slots the signature fills */
  sp_int legacy_rest;   /* always 0 now: method_legacy_int_abi declines every rest
                           parameter (its trailing sp_PolyArray* has no slot in the
                           static cast), but the runtime gate keeps the rest-form
                           check for any future caller that stamps it */
  sp_int legacy_ret;    /* SP_BM_RET_*: how to box the sp_int C return */
  sp_int poly_abi;      /* whether the target's C signature is the promote poly
                           ABI -- `sp_RbVal fn([void *self,] sp_RbVal...)`:
                           every fixed parameter slot and the return are
                           TY_POLY, with the same structural declines as the
                           legacy classifier (rest/keyword/post-rest, an
                           explicit &blk, a leading _sp_cls). Stamped at bind
                           time by method_poly_abi (codegen_call.c); the
                           promote poly-call arms gate on it instead of
                           assuming every target is poly-signatured -- a
                           Float-parameter or String-returning target read the
                           sp_RbVal registers as garbage (and wasm, whose
                           indirect calls check the callee signature, traps). */
  sp_int poly_fixed;    /* number of fixed sp_RbVal slots the poly signature
                           reads; a call must pass exactly this count */
  sp_int thunk;         /* the per-target THUNK the bind site synthesized (#4542):
                           `sp_int fn(void *cap, sp_int argc, sp_int *args)`, the
                           proc-ABI shape of sp_method_proc_tramp itself, reading
                           every argument from the boxed side-channel, converting
                           each to the parameter's C type (TypeError otherwise),
                           filling omitted optionals from their defaults, packing
                           a rest, and publishing the boxed result. It covers the
                           signatures neither ABI stamp accepts (a Float, a
                           default below full arity, a rest, a mixed promote
                           signature); 0 when the bind site had no static target
                           or the target's shape declines (keywords). */
  sp_int thunk_min, thunk_max;   /* the argument counts it binds (max -1 for a rest: any count) */
  sp_Class owner;         /* compile-time #owner, the class value the static
                             #owner answers (a singleton's id for
                             #<Class:C>), or SP_CLASS_NIL where the bind
                             site knows no target: what sp_bm_owner answers */
  const char *src_file;   /* compile-time #source_location: the def's file,
                             a frozen literal (CRuby's path is frozen), and
                             line; NULL / 0 for none (nil): what
                             sp_bm_source_location answers */
  sp_int src_line;
  sp_int proc_params;     /* the rule its proc's #parameters follow,
                             SP_BM_PROC_PARAMS_*: stamped at the bind site
                             (sp_bm_set_proc_params) */
  const sp_MethodDef *definition; /* static, for a definition with separately compiled copies */
  const char *ident;      /* "Owner#name" of the builtin method a synthesized
                             wrapper stands for, a literal; NULL for any other
                             target. Each `.method(:sym)` on a builtin receiver
                             gets its own wrapper (its own fn), so two Methods
                             of one builtin method differ in fn: sp_bm_same and
                             sp_bm_hash read this key in place of it
                             (sp_bm_set_ident) */
  const char *aliases;    /* " a b c ": the names of the owner's alias group of
                             a builtin method's ident (sp_bm_set_group); a held
                             Method has no owner, so it finds its own name here.
                             A held Method's own: " Class=Owner#canonical ... ",
                             the method its name calls on each builtin class
                             where the name has other spellings
                             (sp_bm_held_alias_same) */
  sp_int hkey;            /* one number for every spelling of the method's
                             name group (builtin_name_group_hash), 0 for none:
                             the hash of a builtin or held Method takes it */
  sp_int self_cls;        /* the box class id of a builtin self bound by its
                             pointer (a String handle, an Array, a Hash),
                             which carries none in its first field; 0 for
                             any other self (sp_bm_set_self_cls) */
  sp_int held;            /* self is the one-element sp_PolyArray a boxed
                             receiver's wrapper (bam_poly) carries its receiver
                             in, made afresh by every `.method(:sym)`: the
                             receiver is that element, so sp_bm_same and
                             sp_bm_hash read it in place of the holder
                             (sp_bm_set_held) */
} sp_BoundMethod;
void sp_bm_cap_scan(void *p);
void sp_method_proc_scan(void *p);
sp_int sp_method_proc_tramp(void *cap, sp_int argc, sp_int *args);
sp_int sp_method_proc_entry(void *cap, sp_int argc, sp_int *args);
sp_Proc *sp_method_to_proc(sp_BoundMethod *m);
void sp_BoundMethod_scan(void *p);

/* The target's address as the Method stores it. On wasm the C compiler
   turns a direct call through a function pointer of another type into a
   thunk, and where it cannot convert an argument or the return (a bool
   against a pointer or an sp_int) the thunk is a trap; it sees such a call
   when it can prove which function the slot holds, which after inlining
   the constructor it can. The slot goes through memory the optimiser may
   not look through, and every call is the indirect one the ABI means, whose
   check is the wasm signature (all i32) and passes. Elsewhere the store is
   the store. */
static inline sp_int sp_bm_fn_opaque(sp_int fn) {
#if defined(__wasm__)
  volatile sp_int v = fn;
  return v;
#else
  return fn;
#endif
}
static inline sp_BoundMethod *sp_bound_method_new(void *self, sp_int self_kind, sp_int fn, const char *name, sp_int arity) { sp_BoundMethod *m = (sp_BoundMethod *)sp_gc_alloc(sizeof(sp_BoundMethod), NULL, sp_BoundMethod_scan); m->self = self; m->self_kind = self_kind; m->fn = sp_bm_fn_opaque(fn); m->name = name; m->arity = arity; m->desc = NULL; m->desc_tpl = NULL; m->params = NULL; m->unbound = 0; m->recv_bound = 0; m->legacy_int_abi = 0; m->legacy_sig = NULL; m->legacy_fixed = 0; m->legacy_rest = 0; m->legacy_ret = SP_BM_RET_INT; m->poly_abi = 0; m->poly_fixed = 0; m->thunk = 0; m->thunk_min = 0; m->thunk_max = 0; m->owner = SP_CLASS_NIL; m->src_file = NULL; m->src_line = 0; m->proc_params = SP_BM_PROC_PARAMS_LIST; m->definition = NULL; m->held_target = 0; m->lookup_class = -1; m->ident = NULL; m->aliases = NULL; m->hkey = 0; m->self_cls = 0; m->held = 0; return m; }
/* Tag a freshly-built Method with whether its target has the legacy sp_int C
   ABI, the per-position type signature, the fixed/rest slot counts, and how
   its sp_int C return boxes. The constructors default to 0 (unsafe), so every
   statically-known binding sets this before the Method can reach a poly slot
   (#4395). */
static inline sp_BoundMethod *sp_bm_set_abi(sp_BoundMethod *m, sp_int recv_bound, sp_int legacy_int_abi, const char *legacy_sig, sp_int legacy_fixed, sp_int legacy_rest, sp_int legacy_ret, sp_int poly_abi, sp_int poly_fixed) { m->recv_bound = recv_bound; m->legacy_int_abi = legacy_int_abi; m->legacy_sig = legacy_sig; m->legacy_fixed = legacy_fixed; m->legacy_rest = legacy_rest; m->legacy_ret = legacy_ret; m->poly_abi = poly_abi; m->poly_fixed = poly_fixed; return m; }
/* Stamp the bind site's thunk (0 for none) and the counts it binds. */
static inline sp_BoundMethod *sp_bm_set_thunk(sp_BoundMethod *m, sp_int thunk, sp_int tmin, sp_int tmax) { m->thunk = sp_bm_fn_opaque(thunk); m->thunk_min = tmin; m->thunk_max = tmax; return m; }
/* Whether a call passing `argc` arguments takes the thunk: a bound Method
   with one, the count within the side-channel's slots. A count the
   signature cannot bind is the thunk's own ArgumentError, in CRuby's words,
   so the range is not tested here. */
static inline sp_bool sp_bm_thunk_ok(sp_BoundMethod *m, sp_int argc) {
  return m && !m->unbound && m->thunk && argc <= SP_PROC_ARG_SLOTS;
}
/* Box the raw sp_int a legacy-ABI Method returned according to the Ruby return
   the bind site recorded. A plain Integer return is SP_BM_RET_INT; a String or
   Bigint return, an array-returning method, and a void/bool/Symbol return each
   box their own kind; a typed array adapter that returns self (push) or a
   laundered element (StrArray get/set) boxes the real value instead of
   mis-tagging the pointer as an Integer (#4395). A Bigint pointer boxes into
   its Ruby value. SP_BM_RET_INT is a plain Integer: a method whose return
   is a nullable Integer answers an sp_oint, two registers, which this
   one-register ABI cannot carry -- such a method is bound through the boxed
   (sp_RbVal) ABI instead. */
static inline sp_RbVal sp_bm_box_ret(sp_BoundMethod *m, sp_int raw) {
  sp_int r = m ? m->legacy_ret : SP_BM_RET_INT;
  switch (SP_BM_RET_KIND(r)) {
    case SP_BM_RET_STRBUF:    return sp_box_nullable_obj((void *)(uintptr_t)raw, SP_BUILTIN_STRBUF);
    case SP_BM_RET_INT_ARRAY: return sp_box_nullable_obj((void *)(uintptr_t)raw, SP_BUILTIN_INT_ARRAY);
    case SP_BM_RET_STR_ARRAY: return sp_box_nullable_obj((void *)(uintptr_t)raw, SP_BUILTIN_STR_ARRAY);
    case SP_BM_RET_NIL:       return sp_box_nil();
    case SP_BM_RET_BOOL:      return sp_box_bool((raw & 0xff) != 0);
    case SP_BM_RET_SYM:       return (sp_sym)raw != (sp_sym)-1 ? sp_box_sym((sp_sym)raw) : sp_box_nil();
    case SP_BM_RET_OBJ:       return sp_box_nullable_obj((void *)(uintptr_t)raw, (int)(r >> 8));
    case SP_BM_RET_OBJ_DYN:   return sp_box_nullable_obj_dyn((void *)(uintptr_t)raw, 0);
    case SP_BM_RET_BIGINT:    return raw ? sp_box_bigint((sp_Bigint *)(uintptr_t)raw) : sp_box_nil();
    default:                  return sp_box_int(raw);
  }
}
/* The raw register as the trampoline hands it back untouched to a typed
   caller: a bool callee wrote only the low byte, so normalise it to 0/1 there;
   every other kind is already the value (an int, a Symbol id, a pointer). */
static inline sp_int sp_bm_norm_ret(sp_BoundMethod *m, sp_int raw) {
  return (m && SP_BM_RET_KIND(m->legacy_ret) == SP_BM_RET_BOOL) ? ((raw & 0xff) != 0) : raw;
}
/* Keep the class value a Method of it was looked up on, which #receiver
   answers after the program rebinds the slot it was read from; the calls
   take no self (recv_bound), so the slot only carries it. */
static inline sp_BoundMethod *sp_bm_set_self_class(sp_BoundMethod *m, sp_Class k) {
  if (m) { m->self_kind = SP_BM_SELF_CLASS; m->self_cls = k.cls_id; m->self = k.cls_id == SP_CLASS_BY_NAME ? (void *)k.name : NULL; }
  return m;
}
static inline sp_Class sp_bm_self_class(const sp_BoundMethod *m) { sp_Class k = { m->self_cls, (const char *)m->self }; return k; }
/* The self word keeps a value kind's payload -- an int, a bool, a Symbol id,
   an object pointer, a class's name-or-NULL. What no word carries (a
   Float's double, wider than the slot on a 32-bit target) keeps its whole
   box in an sp_RbVal cell whose scan marks what the box references. */
static inline void *sp_bm_rbval_cell(sp_RbVal v) { sp_RbVal *cell = (sp_RbVal *)sp_gc_alloc(sizeof(sp_RbVal), NULL, sp_cell_scan_rbval); *cell = v; return cell; }
/* The Method's receiver as a boxed value, for a target that takes self boxed
   (a reopening of Object): by what the self slot holds. */
static inline sp_RbVal sp_bm_self_boxed(const sp_BoundMethod *m) {
  switch (m->self_kind) {
    case SP_BM_SELF_OBJ:  return !m->self ? sp_box_nil() : m->self_cls ? sp_box_obj(m->self, (int)m->self_cls) : sp_box_nullable_obj_dyn(m->self, 0);
    case SP_BM_SELF_STR:  return sp_box_str_new((const char *)m->self);
    case SP_BM_SELF_BOOL: return sp_box_bool((sp_bool)(uintptr_t)m->self);
    case SP_BM_SELF_SYM:  return sp_box_sym((sp_sym)(uintptr_t)m->self);
    case SP_BM_SELF_MAIN: return sp_main_self();
    case SP_BM_SELF_CLASS: return sp_box_class(sp_bm_self_class(m));
    case SP_BM_SELF_RBVAL: return m->self ? *(sp_RbVal *)m->self : sp_box_nil();
    default:              return sp_box_int((sp_int)(uintptr_t)m->self);
  }
}
/* Mark a statically-built instance_method/#unbind result as an UnboundMethod,
   so a later dynamic .call/[] through a container sees m->unbound and raises
   instead of invoking the instance C function with no self (#4395). */
static inline sp_BoundMethod *sp_bm_set_unbound(sp_BoundMethod *m) { if (m) m->unbound = 1; return m; }
/* Stamp the rule the Method's proc's #parameters follow (sp_BoundMethod.proc_params). */
static inline sp_BoundMethod *sp_bm_set_proc_params(sp_BoundMethod *m, sp_int rule) { if (m) m->proc_params = rule; return m; }
static inline sp_BoundMethod *sp_bm_set_held(sp_BoundMethod *m) { if (m) m->held = 1; return m; }
static inline sp_BoundMethod *sp_bm_set_self_cls(sp_BoundMethod *m, sp_int cls) { if (m) m->self_cls = cls; return m; }
static inline sp_BoundMethod *sp_bm_set_definition(const sp_MethodDef *d, int lookup_class, sp_BoundMethod *m) {
  if (m) { m->definition = d; m->lookup_class = lookup_class; }
  return m;
}
static inline sp_BoundMethod *sp_bm_set_ident(sp_BoundMethod *m, const char *ident) { if (m) m->ident = ident; return m; }
static inline sp_BoundMethod *sp_bm_set_group(sp_BoundMethod *m, const char *aliases, sp_int hkey) { if (m) { m->aliases = aliases; m->hkey = hkey; } return m; }
/* The receiver a held Method carries (sp_BoundMethod.held) and whether two
   holders carry one value: the same tag and class and the same payload word,
   which is an immediate's value or an object's identity. */
static inline sp_RbVal sp_bm_held_recv(void *holder) { return sp_PolyArray_get_m((sp_PolyArray *)holder, 0); }
/* A box may name a singleton class before its first method runs.
   For an ordinary object read the class installed at capture time. */
static inline int sp_bm_object_class(sp_RbVal obj) {
  if (obj.tag != SP_TAG_OBJ || obj.cls_id < 0 || !obj.v.p) return -1;
  return sp_box_nullable_obj_dyn(obj.v.p, obj.cls_id).cls_id;
}
static inline sp_BoundMethod *sp_bm_set_held_target(sp_int fn, sp_BoundMethod *m) {
  if (m && fn) {
    m->held_target = 1;
    m->hkey = fn;
    if (m->held) m->lookup_class = sp_bm_object_class(sp_bm_held_recv(m->self));
  }
  return m;
}
static inline sp_BoundMethod *sp_bm_set_alias_target(sp_int fn, int lookup_class, sp_BoundMethod *m) {
  return sp_bm_set_held_target(fn, sp_bm_set_definition(NULL, lookup_class, m));
}
/* Bind and unbind change the receiver without looking up the
   method again. A new receiver may override that same name. */
static inline sp_BoundMethod *sp_bm_copy_definition(const sp_BoundMethod *src, int lookup_class, sp_BoundMethod *m) {
  sp_bm_set_definition(src->definition, lookup_class, m);
  return src->held_target ? sp_bm_set_held_target(src->hkey, m) : m;
}
/* Use the underlying function and its receiver together. A wrapper
   still needs its own function and holder for the invocation ABI. */
static inline sp_int sp_bm_target_fn(const sp_BoundMethod *m) {
  return m->held_target ? m->hkey : m->fn;
}
/* Dispatch through the captured function only when its class was
   installed at capture. A box can already name a future singleton. */
static inline sp_int sp_bm_super_fn(const sp_BoundMethod *m) {
  return m->held && m->held_target && m->lookup_class == sp_bm_held_recv(m->self).cls_id ? m->hkey : m->fn;
}
static inline void *sp_bm_target_self(const sp_BoundMethod *m) {
  return m->held_target && m->held ? sp_bm_held_recv(m->self).v.p : m->self;
}


/* Method#receiver on a Method read back out of a container: a held
   receiver is its holder's element, a Boolean, Symbol, String or main self
   is the value its kind says, and so is an Integer (SP_BM_SELF_INT). Any
   other self-less Method (a top level def's, a class value's, nil's) answers
   nil, as before. */
static inline sp_RbVal sp_bm_receiver(const sp_BoundMethod *m) {
  if (m->held) return sp_bm_held_recv(m->self);
  switch (m->self_kind) {
    case SP_BM_SELF_OBJ:  return !m->self ? sp_box_nil() : m->self_cls ? sp_box_obj(m->self, (int)m->self_cls) : sp_box_nullable_obj_dyn(m->self, 0);
    case SP_BM_SELF_STR:  return sp_box_str_new((const char *)m->self);
    case SP_BM_SELF_BOOL: return sp_box_bool(m->self != NULL);
    case SP_BM_SELF_SYM:  return sp_box_sym((sp_sym)(uintptr_t)m->self);
    case SP_BM_SELF_MAIN: return sp_main_self();
    case SP_BM_SELF_INT:  return sp_box_int((sp_int)(intptr_t)m->self);
    case SP_BM_SELF_CLASS: return sp_box_class(sp_bm_self_class(m));
    case SP_BM_SELF_RBVAL: return m->self ? *(sp_RbVal *)m->self : sp_box_nil();
    default:              return sp_box_nil();
  }
}
static inline sp_bool sp_bm_recv_same(sp_RbVal x, sp_RbVal y) {
  if (x.tag != y.tag || x.cls_id != y.cls_id) return 0;
  /* a Float is the whole double: on a 32-bit target sp_int is half of it, and
     1.5 and 2.5 share their low word (compared by bits, as CRuby compares the
     object: 0.0 and -0.0 are two receivers) */
  if (x.tag == SP_TAG_FLT) return memcmp(&x.v.f, &y.v.f, sizeof(sp_float)) == 0;
  return x.v.i == y.v.i;
}
static inline sp_bool sp_bm_held_recv_same(void *a, void *b) {
  return a == b || sp_bm_recv_same(sp_bm_held_recv(a), sp_bm_held_recv(b));
}
/* A held Method and one whose receiver is typed stand for one method when the
   typed one is a builtin's (its ident names the method) and both bind one
   receiver value under one name as written: `s.method(:upcase)` and the same
   call on the `s` read back out of an Array. A held Method knows no owner, so
   it cannot name the first of an alias group (size and length): the two
   spellings of one method compare unequal across the representations, as they
   always did, and equal within one. */
static inline sp_bool sp_bm_cross_same(const sp_BoundMethod *h, const sp_BoundMethod *u) {
  if (!h->name || !u->name) return 0;
  /* a class method of the program's bound on a class value read back out of
     a box (`k.method(:read)` beside `Source.method(:read)`): one receiver
     class under one name as written is one method, as two held binds are */
  if (!u->ident && !u->definition && u->self_kind == SP_BM_SELF_CLASS) {
    sp_RbVal x = sp_bm_held_recv(h->self);
    return x.tag == SP_TAG_CLASS && strcmp(u->name, h->name) == 0 && sp_bm_recv_same(x, sp_bm_self_boxed(u));
  }
  if (!u->ident) return 0;
  if (strcmp(u->name, h->name) != 0) {
    /* another spelling of the typed method's own alias group (size, length) */
    if (!u->aliases) return 0;
    size_t n = strlen(h->name);
    int found = 0;
    for (const char *p = u->aliases; *p && !found;) {
      while (*p == ' ') p++;
      const char *e = p;
      while (*e && *e != ' ') e++;
      found = (size_t)(e - p) == n && memcmp(p, h->name, n) == 0;
      p = e;
    }
    if (!found) return 0;
  }
  /* (a typed receiver's class id is not known at run time, so an object is told
     by its pointer alone: sp_bm_self_boxed leaves cls_id unset) */
  sp_RbVal x = sp_bm_held_recv(h->self), y = sp_bm_self_boxed(u);
  if (x.tag != y.tag) return 0;
  if (x.tag == SP_TAG_OBJ) return x.v.i == y.v.i;
  return sp_bm_recv_same(x, y);
}
/* The method a held Method's map (sp_BoundMethod.aliases) says its name calls
   on a receiver of class cls: the "Owner#canonical" word after " cls=", and its
   length in *n; NULL when the map does not list cls. */
static inline const char *sp_bm_held_canon(const char *map, const char *cls, size_t *n) {
  size_t cl = strlen(cls);
  for (const char *p = map; *p;) {
    while (*p == ' ') p++;
    const char *e = p;
    while (*e && *e != ' ') e++;
    if ((size_t)(e - p) > cl && memcmp(p, cls, cl) == 0 && p[cl] == '=') { *n = (size_t)(e - p) - cl - 1; return p + cl + 1; }
    p = e;
  }
  return NULL;
}
/* Two held Methods of one receiver under two names call one builtin method
   when both maps list the receiver's class with one Owner#canonical:
   `[].method(:size)` and `[].method(:length)` from a boxed `[]`. A class the
   maps leave out (a program's subclass, a reopening that may answer the
   name) keeps the names apart. */
const char *sp_poly_class_name(sp_RbVal v);
static inline sp_bool sp_bm_held_alias_same(const sp_BoundMethod *x, const sp_BoundMethod *y) {
  if (!x->aliases || !y->aliases) return 0;
  const char *cls = sp_poly_class_name(sp_bm_held_recv(x->self));
  if (!cls) return 0;
  size_t xn, yn;
  const char *xc = sp_bm_held_canon(x->aliases, cls, &xn), *yc = sp_bm_held_canon(y->aliases, cls, &yn);
  return xc && yc && xn == yn && memcmp(xc, yc, xn) == 0;
}
/* The key an UnboundMethod of m keeps (its ident): m's own, or for a held
   Method the "Owner#canonical" its map lists for the receiver's class, so
   two names of one builtin method unbind to equal UnboundMethods
   (`a.method(:size).unbind == a.method(:length).unbind` for a boxed a).
   The text lives as long as the program, as a literal ident does. */
static inline const char *sp_bm_unbind_ident(const sp_BoundMethod *m) {
  if (!m || m->ident || !m->held || !m->aliases) return m ? m->ident : NULL;
  const char *cls = sp_poly_class_name(sp_bm_held_recv(m->self));
  size_t n;
  const char *cn = cls ? sp_bm_held_canon(m->aliases, cls, &n) : NULL;
  if (!cn) return NULL;
  char *s = (char *)malloc(n + 1);
  if (!s) return NULL;
  memcpy(s, cn, n);
  s[n] = 0;
  return s;
}
/* Is the receiver whose whole box cell keeps the one u holds in the self slot itself? One receiver is kept either way,
   by the type it was bound with: an object is its pointer, whose class the slot may not know, and another value its
   tag and payload. */
static inline sp_bool sp_bm_cell_same(const sp_BoundMethod *cell, const sp_BoundMethod *u) {
  sp_RbVal x = sp_bm_self_boxed(cell);
  if (x.tag == SP_TAG_OBJ) return u->self_kind == SP_BM_SELF_OBJ && x.v.p == u->self;
  return sp_bm_recv_same(x, sp_bm_self_boxed(u));
}
/* Method#== / #eql? / #equal? and the Hash-key compare: the same bound receiver
   and the same target -- one fn, or one builtin method (ident). A class
   method has no fn (0), so its name tells it apart; an alias of a def shares
   the fn and is equal, as CRuby's. */
static inline sp_bool sp_bm_same(const sp_BoundMethod *x, const sp_BoundMethod *y) {
  if (!x || !y) return x == y;
  if (x->unbound != y->unbound) return 0;   /* (a Method is never an UnboundMethod's equal) */
  /* Compare where lookup actually started. A singleton acquired
     between captures changes that class. Unbind drops the origin. */
  if (x->lookup_class >= 0 && y->lookup_class >= 0 && x->lookup_class != y->lookup_class) return 0;
  if (x->held_target || y->held_target)
    return !x->definition && !y->definition && !x->ident && !y->ident &&
           sp_bm_target_fn(x) == sp_bm_target_fn(y) && sp_bm_target_self(x) == sp_bm_target_self(y);
  if (x->held != y->held) return x->held ? sp_bm_cross_same(x, y) : sp_bm_cross_same(y, x);
  int cells = x->held ? 0 : (x->self_kind == SP_BM_SELF_RBVAL) + (y->self_kind == SP_BM_SELF_RBVAL);
  if (cells == 1) {
    if (!(x->self_kind == SP_BM_SELF_RBVAL ? sp_bm_cell_same(x, y) : sp_bm_cell_same(y, x))) return 0;
  }
  /* (nil is held as an object's NULL: nil and the Integer 0 are two receivers) */
  if (!x->held && !cells && !x->self && !y->self && (x->self_kind == SP_BM_SELF_INT) != (y->self_kind == SP_BM_SELF_INT)) return 0;
  /* (a Boolean receiver is held as 1 or 0 with no reference: false and the
     Integer 0 under one method, object_id, are two receivers) */
  if (!x->held && !cells && (x->self_kind == SP_BM_SELF_BOOL) != (y->self_kind == SP_BM_SELF_BOOL)) return 0;
  /* (a Symbol receiver is held as its id: :a, id 0, and the Integer 0 under
     object_id are two receivers) */
  if (!x->held && !cells && (x->self_kind == SP_BM_SELF_SYM) != (y->self_kind == SP_BM_SELF_SYM)) return 0;
  /* An id-boxed class has a NULL self word, just like nil or integer zero,
     but its identity is kept in self_cls. */
  if (!x->held && !cells && (x->self_kind == SP_BM_SELF_CLASS) != (y->self_kind == SP_BM_SELF_CLASS)) return 0;
  if (x->held) {
    /* the receivers are the elements of two holders, equal as CRuby's
       Method#== reads them: one value (an immediate's bits, or one object) */
    if (!sp_bm_held_recv_same(x->self, y->self)) return 0;
  }
  else if (cells == 2) {
    /* two cells of one receiver value are different addresses: the boxes
       inside them carry the receiver (a Float's bits) to compare */
    if (!sp_bm_recv_same(sp_bm_self_boxed(x), sp_bm_self_boxed(y))) return 0;
  }
  else if (x->self_kind == SP_BM_SELF_CLASS && y->self_kind == SP_BM_SELF_CLASS) {
    /* a class kept by id alone leaves self NULL: its id in self_cls is
       what tells one class's Method from another's */
    if (x->self != y->self || x->self_cls != y->self_cls) return 0;
  }
  else if (!cells && x->self != y->self) return 0;
  if (x->definition || y->definition)
    return x->definition && y->definition && x->definition->id == y->definition->id;
  if (x->ident || y->ident) return x->ident && y->ident && strcmp(x->ident, y->ident) == 0;
  /* a held Method's wrapper is one per `.method(:sym)` site, and a boxed
     receiver's class is only known at run time, so no ident names its method:
     the same receiver value and the same name stand for one method (unless the
     class is reopened between the two calls) */
  if (x->held) return x->name == y->name || (x->name && y->name && strcmp(x->name, y->name) == 0) || sp_bm_held_alias_same(x, y);
  if (x->fn != y->fn) return 0;
  return x->fn != 0 || x->name == y->name || (x->name && y->name && strcmp(x->name, y->name) == 0);
}
/* The hash sp_bm_same agrees with. */
static inline sp_int sp_bm_hash(const sp_BoundMethod *m) {
  if (!m) return 0;
  /* a receiver kept whole (a cell's box, a class's id-or-name) hashes by the
     box's payload word -- the same value sp_bm_held_recv reads for a held
     Method, so == pairs hash alike across the two representations */
  uintptr_t h = m->held ? (uintptr_t)sp_bm_held_recv(m->self).v.i * 31
    : (m->self_kind == SP_BM_SELF_RBVAL || m->self_kind == SP_BM_SELF_CLASS)
      ? (uintptr_t)sp_bm_self_boxed(m).v.i * 31
    : (uintptr_t)m->self * 31;
  /* A Method of a class receiver may be equal across the two representations
     with no key both know (sp_bm_cross_same: a held one has its name, a typed
     one its function, and an alias shares the function): the receiver and
     the class id alone, so every == pair hashes alike */
  if (!m->definition && !m->ident && !m->held_target &&
      (m->held ? sp_bm_held_recv(m->self).tag == SP_TAG_CLASS : m->self_kind == SP_BM_SELF_CLASS ||
       (m->self_kind == SP_BM_SELF_RBVAL && sp_bm_self_boxed(m).tag == SP_TAG_CLASS))) {
    sp_RbVal r = m->held ? sp_bm_held_recv(m->self) : sp_bm_self_boxed(m);
    return (sp_int)(h + (uintptr_t)(r.cls_id + 1) * 1000003u);
  }
  /* Equal Methods may be held or typed, and spell an alias differently: a
     held one knows its name and neither the definition nor the owner. So all
     of them add the number every spelling of the name shares. */
  if (m->definition) return (sp_int)(h + (uintptr_t)m->definition->hkey);
  if (m->ident || m->held || m->held_target) return (sp_int)(h + (uintptr_t)m->hkey);
  const char *k = m->fn == 0 ? m->name : NULL;
  if (k) { for (; *k; k++) h = h * 33 + (unsigned char)*k; }
  else h += (uintptr_t)m->fn;
  return (sp_int)h;
}

/* The scalar-kind ABI token of a boxed argument (see abi_sig_token in
   codegen_call.c: TY_INT/TY_BOOL/TY_SYMBOL/TY_NIL are 1/2/3/4), or 0 when the
   value has no scalar sp_int slot at all (a pointer, Float, or Bigint). The
   generic Method trampoline and the poly spread path read the same encoding as
   the statically-typed sp_bm_legacy_abi_ok. */
static inline sp_int sp_bm_boxed_scalar_token(sp_RbVal e) {
  switch (e.tag) {
    case SP_TAG_INT:  return 1;   /* TY_INT */
    case SP_TAG_BOOL: return 2;   /* TY_BOOL */
    case SP_TAG_SYM:  return 3;   /* TY_SYMBOL */
    case SP_TAG_NIL:  return 4;   /* TY_NIL */
    default:          return 0;   /* pointer/Float/Bigint: no scalar slot */
  }
}
/* Whether a boxed argument with scalar token `code` fits the signature's slot
   at position `i`, under the same rule as sp_bm_sig_pos_match: an exact
   scalar-kind match, or the TY_UNKNOWN 0 wildcard on the parameter side. A
   code of 0 (a value with no scalar slot) never fits. */
static inline sp_bool sp_bm_sig_pos_scalar_ok(sp_int code, const char *sig, sp_int i) {
  if (!sig || code == 0) return FALSE;
  sp_int want = 0;
  for (int k = 0; k < 8; k++) want = want * 10 + (sig[8 * i + k] - '0');
  return want == code || want == 0;
}
/* Whether a call passing `argc` arguments whose per-position ABI type tokens
   (eight chars each; see abi_sig_token in codegen_call.c) are `arg_sig` can
   ride the target's legacy sp_int ABI.
   The count must fit the target's fixed signature and every fixed position's
   C type must match exactly: a bool parameter is never handed an int, a
   String* is never handed an IntArray*, and an sp_Foo* is never handed an
   sp_Bar*. An optional parameter is only safe at full arity (the C signature
   reads every fixed slot), so a shorter call declines. Declines a non-callable
   target, an unbound Method, and a non-int return (legacy_int_abi == 0). */
static inline sp_bool sp_bm_sig_pos_match(const char *a, const char *b) {
  if (memcmp(a, b, 8) == 0) return TRUE;
  /* 0 is the TY_UNKNOWN wildcard: it accepts any scalar-kind token, and a
     scalar-kind arg accepts an unknown parameter. Pointer tokens carry the
     100000 offset, so they never match the wildcard. */
  sp_int va = 0, vb = 0;
  for (int i = 0; i < 8; i++) { va = va * 10 + (a[i] - '0'); vb = vb * 10 + (b[i] - '0'); }
  if (va == 0) return vb < 100000;
  if (vb == 0) return va < 100000;
  return FALSE;
}
/* Whether a call passing `argc` arguments can ride the target's promote poly
   ABI (every slot an sp_RbVal): the stamp must be set, the Method bound, and
   the count exactly the fixed slot count the C signature reads. */
static inline sp_bool sp_bm_poly_abi_ok(sp_BoundMethod *m, sp_int argc) {
  return m && !m->unbound && m->poly_abi && argc == m->poly_fixed;
}
static inline sp_bool sp_bm_legacy_abi_ok(sp_BoundMethod *m, sp_int argc, const char *arg_sig) {
  if (!m || m->unbound || !m->legacy_int_abi || !m->legacy_sig || !arg_sig) return FALSE;
  if (m->legacy_rest) { if (argc < m->legacy_fixed) return FALSE; }
  else if (argc != m->legacy_fixed) return FALSE;
  sp_int n = argc < m->legacy_fixed ? argc : m->legacy_fixed;
  for (sp_int k = 0; k < n; k++)
    if (!sp_bm_sig_pos_match(arg_sig + 8 * k, m->legacy_sig + 8 * k)) return FALSE;
  return TRUE;
}
/* The function a builtin's private method's Method binds (initialize,
   initialize_copy ... of a builtin class, which a compiled program has no
   route to call): its call, by whatever ABI the call site casts it to, raises
   NotImplementedError before it reads an argument. */
static SP_UNUSED sp_int sp_bm_private_builtin_call(void) {
  sp_raise_cls("NotImplementedError", "spinel: a call through a Method of a builtin's private method (initialize, "
               "initialize_copy, initialize_dup, initialize_clone, respond_to_missing?) is not supported");
  return 0;
}
/* ...and the thunk such a Method takes for a call of any count */
static SP_UNUSED sp_int sp_bm_private_builtin_thunk(void *cap, sp_int argc, sp_int *args) {
  (void)cap; (void)argc; (void)args;
  return sp_bm_private_builtin_call();
}
const char *sp_bm_desc_tpl(void *bm);
static inline sp_BoundMethod *sp_bound_method_new_d(void *self, sp_int self_kind, sp_int fn, const char *name, sp_int arity, const char *desc, const char *params, sp_Class owner, const char *src_file, sp_int src_line) { sp_BoundMethod *m = sp_bound_method_new(self, self_kind, fn, name, arity); if (desc && desc[0] == 1) { m->desc_tpl = desc; sp_bm_desc_fn = sp_bm_desc_tpl; } else m->desc = desc;   /* (a marked text is filled in when it is read; the hook is set here, so sp_gc.o does not pull sp_proc.o into a link) */ m->params = params; m->owner = owner; m->src_file = src_file; m->src_line = src_line; return m; }
/* Method#unbind on a BOXED method: the same target with the receiver dropped.
   A boxed value carries no syntax for the compile-time unbound rendering, so
   the copy records it (the #class arm reads `unbound`) (#3692). */
static inline sp_BoundMethod *sp_bm_unbind(sp_BoundMethod *m) {
  if (!m) return NULL;
  sp_BoundMethod *u = sp_bound_method_new(NULL, SP_BM_SELF_NONE, m->fn, m->name, m->arity);
  u->desc = m->desc; u->desc_tpl = m->desc_tpl;
  u->params = m->params;
  u->owner = m->owner;
  u->src_file = m->src_file;
  u->src_line = m->src_line;
  u->proc_params = m->proc_params;
  u->ident = sp_bm_unbind_ident(m); u->aliases = m->aliases; u->hkey = m->hkey;
  u->unbound = 1;
  u->legacy_int_abi = m->legacy_int_abi;
  u->legacy_sig = m->legacy_sig;
  u->legacy_fixed = m->legacy_fixed;
  u->legacy_rest = m->legacy_rest;
  u->legacy_ret = m->legacy_ret;
  u->poly_abi = m->poly_abi;
  u->poly_fixed = m->poly_fixed;
  u->thunk = m->thunk;
  u->thunk_min = m->thunk_min;
  u->thunk_max = m->thunk_max;
  return sp_bm_copy_definition(m, -1, u);
}

#endif
