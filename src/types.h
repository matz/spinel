/* The Spinel type lattice, as a C enum.
 *
 * The legacy compiler represents types as string tags ("int", "string",
 * "poly", "int_array", ...). We port the closed core as an enum and will
 * grow parameterized containers (arrays/hashes) into a richer struct as
 * later milestones need them. For now scalars + the poly top suffice.
 */
#ifndef SPINEL_TYPES_H
#define SPINEL_TYPES_H
#include <stddef.h>

/* Fast equality for short strings. The iterated analysis/codegen passes compare
   huge numbers of short keys / type names / method names; glibc's strcmp
   resolves to __strcmp_avx2, whose per-call AVX setup dominates for strings
   this short (and is paid in full even when the first byte already differs). An
   inline byte loop is several times cheaper here -- strcmp self-time was ~47% of
   a profiled optcarrot compile. Returns 1 if equal. */
#ifdef SP_WORK_COUNT
extern unsigned long long g_nt_work;   /* see NT_WORK in node_table.h */
#endif
static inline int sp_streq(const char *a, const char *b) {
#ifdef SP_WORK_COUNT
  g_nt_work++;   /* a name compare is the unit of every by-name scan */
#endif
  for (;; a++, b++) {
    if (*a != *b) return 0;
    if (*a == 0) return 1;
  }
}
static inline unsigned sp_strhash(const char *s) {
  unsigned h = 2166136261u;
  for (; *s; s++) { h ^= (unsigned char)*s; h *= 16777619u; }
  return h;
}
/* sp_strhash of the first n bytes of s (a name without its suffix, with no copy) */
static inline unsigned sp_strnhash(const char *s, unsigned n) {
  unsigned h = 2166136261u;
  for (unsigned i = 0; i < n; i++) { h ^= (unsigned char)s[i]; h *= 16777619u; }
  return h;
}
/* ASCII Ruby identifier word character ([A-Za-z0-9_]). */
static inline int sp_word_char(char ch) {
  return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
         (ch >= '0' && ch <= '9') || ch == '_';
}
/* Shared qsort comparators (types.c). */
int sp_int_cmp(const void *a, const void *b);
int sp_str_ptr_cmp(const void *a, const void *b);
/* 1 if string s equals any entry of NULL-terminated list set (types.c). */
int str_in(const char *s, const char *const *set);
int int_in(const int *v, int n, int x);
const char *path_leaf(const char *path);   /* the last segment of a constant's path (`Net::Protocol` is `Protocol`) */
int uf_root(int *up, int k);               /* k's root in the union-find forest up, whose path is shortened */

/* ---- The boxed-receiver face table ----

   A call on a receiver typed TY_POLY has no emitter of its own for most of
   the builtin surface. What it has is a pretence: unbox the value to ONE
   concrete kind, retype the receiver node as that kind, and re-enter the
   typed emitter, which is then the implementation. This table says which
   kinds own which names, and both halves of the compiler read it -- the
   inference answers as the typed call would, under the same pin codegen
   installs, so the result slot and the emission agree by construction
   (#3449 introduced the shape for the Hash face; the String, Integer and
   Enumerable lists in the poly emitter grew separately and are folded in).

   A name several kinds own is dispatched on the receiver's run-time kind,
   one re-entry per owner (see the poly emitter); a name none owns falls
   through to whatever arm comes next, so this is not a catch-all and a name
   without a typed emitter still reports the missing method.

   A row marked PF_LAST answers only once no poly-receiver emitter of its own
   has claimed the name, because a claimed name's face answer is a type
   nothing renders (find and detect were such names -- their emitter walks
   the elements and answers one of them). The read-only Hash face is all
   PF_LAST; a Hash row ahead of it either reads alone (assoc) or carries
   PF_MUT and writes back, because the normalization copies every variant
   but the general one and a plain write would be lost. The table itself is
   in types.c. */
enum {
  PF_STRING = 1 << 0,  /* re-enter as TY_STRING (sp_poly_recv_s) */
  PF_ARRAY  = 1 << 1,  /* TY_POLY_ARRAY, an Array at run time only */
  PF_ENUM   = 1 << 2,  /* TY_POLY_ARRAY over any collection's elements (a hash's pairs) */
  PF_HASH   = 1 << 3,  /* TY_POLY_POLY_HASH */
  PF_INT    = 1 << 4,  /* TY_INT */
  PF_FLOAT  = 1 << 5,  /* TY_FLOAT: an owner beside Integer for the names both have (step) */
  PF_RANGE  = 1 << 6,  /* TY_RANGE: an Integer Range (step / bsearch with a block) */
  PF_FRANGE = 1 << 7,  /* TY_FLOAT_RANGE */
  PF_SRANGE = 1 << 8,  /* TY_STR_RANGE */
  PF_RANDOM = 1 << 9,  /* TY_RANDOM */
  PF_TRANGE = 1 << 10, /* TY_TIME_RANGE: a Range of Times (step with a block) */
  PF_ORANGE = 1 << 11, /* TY_OBJ_RANGE: a Range of the program's objects (step with a block) */
  PF_RATIONAL = 1 << 12, /* TY_RATIONAL: an owner beside Integer and Float for the names Numeric gives all three (step) */
  PF_BIGINT = 1 << 13, /* TY_BIGINT: a Bignum's step with a block */
  PF_OWNERS = 0x3fff,
  PF_ARRAY_LIVE = 1 << 24, /* read a boxed Array across yields without copying its elements */
  PF_HASH_RECV  = 1 << 25, /* keep original boxed Hash receiver for KeyError */
  PF_MUT      = 1 << 26,  /* mutates the receiver: the result is written back through the box */
  PF_STR_BANG = 1 << 14, /* String value-form bang: re-enter the plain name, nil when unchanged */
  PF_STR_SELF = 1 << 15, /* ... but a bang that answers self (succ!/next!): never nil */
  PF_ARGS_OWN = 1 << 16, /* the arguments must be of the owner's own kind (concat) */
  PF_VAL_SELF = 1 << 17, /* a mutator whose value is the receiver: the box itself, or for a String the box its variable holds after the write */
  PF_SAME_OK  = 1 << 19, /* ... and contents that are the receiver's own mean no write, so no frozen check (scrub!) */
  PF_ENC      = 1 << 20, /* ... and the new contents carry the result's encoding, which a shared handle takes, binary or text (bytesplice, tr!, tr_s!, sub!, gsub!) */
  PF_STR_TYPED = 1 << 21, /* a String bang for a receiver known to be a String (ty_str_typed_bang_flags), whose row is the mutator kind's for a boxed receiver (reverse!, scrub!); PF_STR_SELF on it says it answers self, PF_SAME_OK that an unchanged String is no write */
  PF_SPREAD   = 1 << 22, /* the owner's typed emitter takes a splat's operand list too (concat, prepend, merge): a call that spreads one re-enters it */
  PF_SPREAD_ONLY = 1 << 23, /* ... a row for that call alone: a plain one keeps the boxed arm it has (merge) */
  PF_LAST     = 1 << 18  /* answers only once no poly-receiver emitter of its own has claimed the name */
};
typedef struct {
  const char *name;
  unsigned flags;
  signed char argc_min, argc_max;  /* argc_max -1: any count */
  signed char blk;                 /* 1 block required, 0 none, -1 either */
} PolyFace;
/* The owners of `name` at a call of `argc` arguments with or without a block:
   the OR of every matching row's flags (an owner bit per kind, plus the
   write-back flags of the rows that carry them), the last-resort rows
   included or not. A call whose arguments are not all positional (a splat,
   a block argument -- see nt_call_args_plain) is no count a
   bounded row can match: only a row open to any count and any block shape
   answers it, which is how the name lists this table replaced answered.
   0 when no row matches. */
unsigned ty_poly_face_owners(const char *name, int argc, int has_blk, int plain, int with_last);
/* The flags of the rows that give `owner` the name at this call shape: the
   owner's own write-back and argument rules, apart from the other owners'. */
unsigned ty_poly_face_owner_flags(const char *name, int argc, int has_blk, int plain, unsigned owner);
/* Does the read-only Hash face answer `name` in some form? The face sites
   ask by name alone, before the call's shape is known. */
int ty_poly_hash_face_name(const char *nm);
/* A String value-form bang -- a PF_STR_BANG row of the face table, the one
   list of them: its PF_STR_BANG and PF_STR_SELF flags, or 0 for any other
   name. Its plain name is the bang without the '!' (str_bang_plain). */
unsigned ty_str_bang_flags(const char *name);
/* ty_str_bang_flags for a receiver known to be a String, which the
   PF_STR_TYPED rows (reverse!, scrub!) join: PF_STR_BANG, with their
   PF_STR_SELF, PF_SAME_OK and PF_ENC */
unsigned ty_str_typed_bang_flags(const char *name);
void str_bang_plain(const char *bang, char *out, int n);

typedef enum {
  TY_UNKNOWN = 0,  /* not yet inferred, or an unsupported construct */
  TY_VOID,         /* a statement with no usable value */
  TY_NIL,
  TY_INT,
  TY_BIGINT,       /* arbitrary-precision integer (sp_Bigint *) */
  TY_FLOAT,
  TY_STRING,
  TY_SYMBOL,
  TY_BOOL,
  TY_RANGE,
  TY_FLOAT_RANGE,  /* (1.0..3.0): endpoints are sp_float (sp_FloatRange) */
  TY_STR_RANGE,    /* ("a".."e"): endpoints are strings (sp_StrRange) */
  TY_TIME,
  TY_COMPLEX,      /* Cartesian Complex value (sp_Complex: re, im) */
  TY_RATIONAL,     /* Rational value (sp_Rational: num, den) */
  TY_MATCHDATA,
  TY_REGEX,
  TY_EXCEPTION,
  TY_INT_ARRAY,
  TY_FLOAT_ARRAY,
  TY_STR_ARRAY,
  TY_POLY_ARRAY,
  TY_INT_ARRAY_ARRAY, /* array of int-arrays (sp_PtrArray of sp_IntArray*):
                         the typed nested counterpart of TY_POLY_ARRAY for a
                         monomorphic array-of-int-array. Produced ONLY by the
                         post-fixpoint narrow_object_arrays pass, like
                         TY_OBJ_ARRAY, so it never cascades through the
                         fixpoint. Indexing yields a typed sp_IntArray* with no
                         per-element boxing (#3145 / BabyStark ExtField).
                         Its float mirror is TY_FLOAT_ARRAY_ARRAY, last. */
  TY_STR_INT_HASH,
  TY_STR_STR_HASH,
  TY_INT_INT_HASH,
  TY_INT_STR_HASH,
  TY_SYM_POLY_HASH,  /* symbol keys, boxed (poly) values */
  TY_STR_POLY_HASH,  /* string keys, boxed (poly) values */
  TY_POLY_POLY_HASH, /* heterogeneous keys and values (both sp_RbVal) */
  TY_PROC,         /* a first-class Proc/lambda value (sp_Proc *) */
  TY_CURRY,        /* a curried Proc argument accumulator (sp_Curry *) */
  TY_FIBER,        /* a cooperative Fiber (sp_Fiber *) */
  TY_THREAD,       /* a green Thread (sp_thread *) */
  TY_QUEUE,        /* a thread-safe Queue (sp_queue *) */
  TY_MUTEX,        /* a Mutex (sp_mutex *) */
  TY_CONDVAR,      /* a ConditionVariable (sp_condvar *) */
  TY_RANDOM,       /* a per-instance PRNG (sp_Random *) */
  TY_DIR,          /* an open directory handle (sp_Dir *) */
  TY_ADDRINFO,     /* one resolved endpoint (sp_Addrinfo *) */
  TY_SOCKOPT,      /* Socket::Option (sp_SockOpt *) */
  TY_TMS,          /* Process.times -> Process::Tms (sp_Tms, four Floats) */
  TY_PROCESS_STATUS, /* Process::Status (sp_ProcessStatus, one pid + one int) */
  TY_OPENSTRUCT,   /* OpenStruct: dynamic symbol->value members (#3135) */
  TY_METHOD,       /* a bound Method object (sp_BoundMethod *) */
  TY_IO,           /* a File/IO handle (sp_File *) */
  TY_ARGF,         /* the ARGF pseudo-IO singleton (sp_Argf *) */
  TY_ENUMERATOR,   /* an external Enumerator (sp_Enumerator *) */
  TY_CLASS,        /* a Class/Module value (sp_Class, carries cls_id) */
  TY_POLY,         /* union / top: a value whose static type widened */
  /* Array of float-arrays (sp_PtrArray of sp_FloatArray*): the mirror of
     TY_INT_ARRAY_ARRAY for a numeric table, `Array.new(r) { Array.new(c, 0.0) }`.
     Same container representation and the same post-fixpoint-only production;
     only the element cast on index differs. Kept last, not beside its sibling:
     abi_sig_token encodes a kind as 100000 + (int)TyKind, so inserting mid-enum
     renumbers every kind after it. */
  TY_FLOAT_ARRAY_ARRAY,
  TY_TIME_RANGE,   /* (t1..t2): a Range of Times (sp_TimeRange *), after the
                      last for the same reason */
  TY_OBJ_RANGE,    /* (d1..d2): a Range of the program's objects whose class
                      defines <=> (sp_ObjRange *, its ends boxed) */
  TY_ENV,           /* ENV, the process environment: one value, a pointer to
                      the static sp_env_obj as ARGF's is to its own (sp_Env *),
                      after the last for the same reason */
  /* Array of string-arrays (sp_PtrArray of sp_StrArray*): the table of a
     `lines.map { |l| l.split(",") }`. As its Integer and Float siblings, and
     last for the reason TY_FLOAT_ARRAY_ARRAY gives. */
  TY_STR_ARRAY_ARRAY
} TyKind;

/* The receiver type an owner bit re-enters the typed emitter with. */
static inline TyKind ty_poly_face_kind(unsigned owner) {
  switch (owner) {
    case PF_STRING: return TY_STRING;
    case PF_ARRAY:
    case PF_ENUM:   return TY_POLY_ARRAY;
    case PF_HASH:   return TY_POLY_POLY_HASH;
    case PF_INT:    return TY_INT;
    case PF_FLOAT:  return TY_FLOAT;
    case PF_RANGE:  return TY_RANGE;
    case PF_FRANGE: return TY_FLOAT_RANGE;
    case PF_SRANGE: return TY_STR_RANGE;
    case PF_RANDOM: return TY_RANDOM;
    case PF_TRANGE: return TY_TIME_RANGE;
    case PF_ORANGE: return TY_OBJ_RANGE;
    case PF_RATIONAL: return TY_RATIONAL;
    case PF_BIGINT: return TY_BIGINT;
  }
  return TY_UNKNOWN;
}

const char *ty_name(TyKind t);         /* legacy string tag, for diagnostics */
int ty_builtin_ivar_less(TyKind t);    /* a builtin value that lays out no ivars */
int ty_bivar_keyed(TyKind t);          /* ...whose ivars the runtime's map can hold */
int ty_is_numeric(TyKind t);           /* INT, BIGINT, or FLOAT */
int ty_is_string(TyKind t);            /* TY_STRING. Repr distinguishes handles from byte views. */
static inline int ty_is_range(TyKind t) {
  return t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE || t == TY_TIME_RANGE || t == TY_OBJ_RANGE;
}
static inline int ty_is_int_or_float(TyKind t)       { return t == TY_INT || t == TY_FLOAT; }
int ty_no_string_arg(TyKind t);        /* (analyze_util.c) a String pattern slot raises for every value */
static inline int ty_is_untyped(TyKind t)            { return t == TY_POLY || t == TY_UNKNOWN; }
static inline int ty_is_nil_or_void(TyKind t)        { return t == TY_NIL || t == TY_VOID; }
static inline int ty_is_unknown_or_void(TyKind t)    { return t == TY_UNKNOWN || t == TY_VOID; }
static inline int ty_is_nil_void_or_unknown(TyKind t){ return t == TY_NIL || t == TY_UNKNOWN || t == TY_VOID; }
/* Has the store `recv.attr op= v` makes at the ivar a form of the operator
   for a slot of type t? An object's, a Time's or a Set's own operator, a
   String's other than +, and an Array's under a boxed receiver have none. */
int ty_attr_store_has_op(TyKind t, const char *op, int boxed_recv);
static inline int ty_is_num_array(TyKind t)          { return t == TY_INT_ARRAY || t == TY_FLOAT_ARRAY; }
static inline int ty_is_prim_array(TyKind t)         { return t == TY_INT_ARRAY || t == TY_FLOAT_ARRAY || t == TY_STR_ARRAY; }
int ty_never_callable(TyKind t);       /* kind can never answer #call */
int ty_never_compares_int(TyKind t);   /* kind never compares with an Integer */
/* The runtime check (sp_slot_*_ck) through which a slot of kind t takes a
   boxed value: one of its kind or nil is stored, any other raises; NULL
   for a kind that has none. Read by the emitter's store and by the
   inference, which keeps such a slot typed where a boxed value is
   destructured into it. */
const char *ty_slot_check_fn(TyKind t);
TyKind ty_promote_numeric(TyKind a, TyKind b); /* arithmetic promotion */
/* What an arithmetic operator (`+ - * / %`) answers for two unboxed Integer,
   Float, Rational or Complex operands; TY_UNKNOWN for any other pair, and for
   a Complex `%`, which has none. */
TyKind ty_scalar_arith_result(const char *op, TyKind a, TyKind b);
/* Can a seeded fold (sum(seed), inject(seed, :op)) keep the element's C type?
   Ruby's accumulator is the SEED's object and every step is the seed's own
   operator, so only a seed of the element's own class stays in that slot --
   plus an Integer seed over Floats, which widens exactly and answers a Float
   in Ruby too. Every other seed folds boxed. Read by the inference and by the
   emitters, so the two can never disagree about which fold is emitted. */
int fold_seed_typed(TyKind seed, TyKind elem);
TyKind fold_sum_type(TyKind seed, TyKind elem, int promote);
/* Shared type for a block fold's accumulator binding and result slot. */
TyKind fold_accumulator_type(TyKind seed, TyKind value);
int fold_value_leaves_container(TyKind seed, TyKind value);
/* The seed kind a fold decides by, from the kind already resolved for the node
   and the node's own type name. An empty `[]` or `{}` literal resolves to
   TY_UNKNOWN so that a later push can narrow it, and TY_UNKNOWN is the one
   kind fold_seed_typed lets through to the typed accumulator -- but as a fold
   SEED the literal is already an Array or a Hash and belongs in the boxed
   fold. The inference and the emitter each pass the kind they resolved, so the
   rule itself is written once and they cannot answer differently. */
TyKind fold_seed_kind(TyKind resolved, const char *node_type);
int ty_is_array(TyKind t);
int is_scalar_ret(TyKind t);
/* Array.new(x) copies x when x is an Array of one of these kinds, which have
   a copy constructor of their own (sp_<K>Array_dup); any other argument is
   the size form. Read by the inference and the emitter alike (#7449). */
int array_new_copies(TyKind t);
/* Set while the type fixpoint iterates; defined in analyze.c. Declared here
   because ty_array_of consults it -- see the TY_UNKNOWN case. */
extern int g_infer_optimistic;
/* Set while infer_write_types is re-deriving local types. That pass resets
   every non-param local to UNKNOWN at the top of each round and re-derives in
   node order, so a read reached BEFORE its own write answers UNKNOWN -- and
   ty_unify drops UNKNOWN. The previous round's answer is stashed in gc_root;
   the local-read rule falls back to it while this is set. */
extern int g_infer_write_round;
/* The highest round the inference fixpoint reached. 128 means it hit the cap
   and stopped because the cap said so, not because it converged -- which costs
   compile time and, where the cap lands mid-oscillation, can decide which of
   two typings gets emitted. SP_FIXPOINT_LOG=1 prints it. (#4116) */
extern int g_fixpoint_rounds;

TyKind ty_array_of(TyKind elem);       /* element type -> array kind */
TyKind ty_array_elem(TyKind arr);      /* array kind -> element type */
/* The type a builtin call answers on a receiver of kind `recv`, for the
   builtins whose result follows the receiver (yield.first, yield.dup, ...);
   0 when the pair is not one of them. `promote` is the caller's
   g_promote_mode (--int-overflow=promote), which a few arms (succ, sum)
   answer differently under than the default. `arg1` is the second
   argument's kind (TY_UNKNOWN when there is no second argument), needed
   by clamp(lo, hi). `range_has_float_bound` is whether a one-argument Range
   literal argument has a Float-typed left or right bound (0 when the
   argument isn't such a literal), needed by clamp(range) -- both computed
   by ty_recv_call_extra_args (analyze_infer.c), which either of this
   function's two callers can call identically. The analyzer widens a
   diverging yield only where every site's kind is answered here, and
   codegen types each site's call from it, so the two sides read one table
   (see types.c). *row, when not NULL, is the builtin-op row the answer came
   from (NULL where a rule of the table answered with no row). */
struct BuiltinOp;
int ty_recv_builtin_result(const char *name, int argc, TyKind arg0, TyKind arg1,
                            int range_has_float_bound, TyKind recv, int promote, TyKind *out,
                            const struct BuiltinOp **row);
int ty_is_hash(TyKind t);
/* Does a receiver of type t, which may be nil, lack logic operator name (`&`, `|`, `^`), so that NilClass's
   answers for nil and the class raises: a String's or a Hash's all three, an Array's `^` */
int nil_logic_recv_lacks(TyKind t, const char *name);
/* Object's identity protocol on the native kinds (=== == != equal? eql?
   frozen? freeze, and on the IO family to_s and <=> as well), answered by
   emit_native_object_protocol and typed by infer_call from this ONE decision
   so the two can never drift. kind: 1 a GC heap handle (its pointer is its
   identity), 2 a by-value struct (Time, Process::Tms, a String range: equal
   values, no identity), 0 neither. answers: whether the arm claims `name` on
   a receiver of kind rt with an operand of kind at (argc 0 or 1); the
   cross-family tier for a Range, Array or Bignum receiver lives here too. */
int ty_object_protocol_kind(TyKind t);
int ty_object_protocol_family(TyKind t);
int ty_object_protocol_answers(TyKind rt, TyKind at, const char *name, int argc);
TyKind ty_hash_of(TyKind key, TyKind val); /* (key,val) -> hash kind (UNKNOWN if unsupported) */
TyKind ty_hash_key(TyKind h);
TyKind ty_hash_val(TyKind h);
const char *ty_hash_cname(TyKind h);   /* "StrInt" etc, for sp_<X>Hash_* */

/* Block-yield protocol for builtin iterators. The params a block bound to
   `recv.<name>` receives, expressed purely against the receiver's
   element/key/value -- i.e. the context-free iterators whose yield depends only
   on the receiver shape, not on call arguments or a receiver chain. Writes up
   to `max` param types into out[] and returns the count, or 0 if `name` is not
   such an iterator on `recv`. The single source of truth for builtin block
   protocols (forwarded-`&callable` desugar arity, builtin yield-stubs); keeps
   that knowledge from being re-encoded as scattered method-name lists. */
int ty_block_yield(TyKind recv, const char *name, TyKind *out, int max);

/* Iterator collection shape -- what a value-producing iterator BUILDS, as
   opposed to ty_block_yield's block-param types. One source of truth for the
   map/collect, select/filter, reject classifications codegen dispatches on. */
typedef enum { TY_ITER_NONE, TY_ITER_MAP, TY_ITER_SELECT, TY_ITER_REJECT } TyIterShape;
TyIterShape ty_iter_shape(const char *name);
/* Merge two observed types into the narrowest type covering both.
   Equal -> same; UNKNOWN acts as identity; otherwise widen to POLY
   (numeric int+float stays POLY for now -- mixed-numeric vars are rare
   and handled when they appear). */
TyKind ty_unify(TyKind a, TyKind b);
extern int (*g_ty_obj_lca)(int a, int b);

/* User-defined object types are encoded above the built-in range so the
   flat TyKind node-type array still works: a class with index i has type
   TY_OBJECT_BASE + i. The class table (names, ivars) lives in Compiler. */
#define TY_OBJECT_BASE 1000
/* A homogeneous array of object class i (every element an instance of one
   user class) is encoded as TY_OBJ_ARRAY_BASE + i, above the object range.
   It maps to the runtime sp_PtrArray (unboxed void* elements), so indexing
   yields a typed `sp_X *` directly with no per-element boxing/dispatch --
   the typed counterpart of TY_POLY_ARRAY for monomorphic object arrays.
   Produced ONLY by the conservative post-fixpoint narrow_object_arrays pass,
   never by forward inference, so it cannot cascade through the fixpoint. */
#define TY_OBJ_ARRAY_BASE 1000000
static inline int    ty_is_object(TyKind t)   { return (int)t >= TY_OBJECT_BASE && (int)t < TY_OBJ_ARRAY_BASE; }
static inline TyKind ty_object(int class_id)  { return (TyKind)(TY_OBJECT_BASE + class_id); }
static inline int    ty_object_class(TyKind t){ return (int)t - TY_OBJECT_BASE; }
static inline int    ty_is_obj_array(TyKind t)   { return (int)t >= TY_OBJ_ARRAY_BASE; }
static inline TyKind ty_obj_array(int class_id)  { return (TyKind)(TY_OBJ_ARRAY_BASE + class_id); }
static inline int    ty_obj_array_class(TyKind t){ return (int)t - TY_OBJ_ARRAY_BASE; }
/* Names a boxed HANDLE answers by being unboxed back to its own type. Each
   one belongs to exactly one builtin handle class and to no other class in
   the language, so the name alone identifies the receiver: a value of any
   other kind was going to raise NoMethodError anyway, and the emitted arm
   checks the runtime cls_id before it dereferences. Every one of them is a
   reader that takes no arguments, so a call that passes any is not one of
   them, whatever its name.

   This is the exclusive-name mechanism, and exclusivity is the whole safety
   argument -- a SHARED name (Dir#path is also IO#path, Dir#read is also
   IO#read) must never come here, or a poly IO receiver gets a sp_Dir body
   compiled against it. That family needs a runtime tag arm instead.

   Answers TY_UNKNOWN for a name that is not one of these. */
static inline TyKind ty_poly_handle_face(const char *nm) {
  if (!nm) return TY_UNKNOWN;
  {
    static const char *const ADDRINFO[] = {
      "ip_address", "unix_path", "afamily", "pfamily", "afamily_name",
      "ip_port", "socktype", "protocol", "ipv4?", "ipv6?", "unix?", "ip?",
      "to_sockaddr", "inspect_sockaddr", "ip_unpack", "ipv6_to_ipv4", "canonname", "marshal_dump",
      "ipv4_loopback?", "ipv4_multicast?", "ipv4_private?", "ipv6_loopback?",
      "ipv6_multicast?", "ipv6_linklocal?", "ipv6_sitelocal?", "ipv6_unique_local?",
      "ipv6_unspecified?", "ipv6_v4compat?", "ipv6_v4mapped?", "ipv6_mc_nodelocal?",
      "ipv6_mc_linklocal?", "ipv6_mc_sitelocal?", "ipv6_mc_orglocal?", "ipv6_mc_global?",
      "family_addrinfo", "getnameinfo", "connect_from", "connect_to", 0 };
    for (int i = 0; ADDRINFO[i]; i++) if (sp_streq(nm, ADDRINFO[i])) return TY_ADDRINFO;
  }
  {
    static const char *const SOCKOPT[] = {
      "int", "bool", "level", "optname", "family", "linger", 0 };
    for (int i = 0; SOCKOPT[i]; i++) if (sp_streq(nm, SOCKOPT[i])) return TY_SOCKOPT;
  }
  {
    /* MatchData's own readers. strscan's StringScanner has these names too,
       as native methods: the use sites stand down when a native class
       defines the name (native_class_defines / an_native_defines_method). */
    static const char *const MATCHDATA[] = { "pre_match", "post_match", "captures", "regexp", "string", 0 };
    for (int i = 0; MATCHDATA[i]; i++) if (sp_streq(nm, MATCHDATA[i])) return TY_MATCHDATA;
  }
  {
    /* an Enumerator's own: the external-iteration reads and the chain
       steps no other class answers */
    static const char *const ENUMERATOR[] = { "next_values", "peek_values", "with_index", 0 };
    for (int i = 0; ENUMERATOR[i]; i++) if (sp_streq(nm, ENUMERATOR[i])) return TY_ENUMERATOR;
  }
  if (sp_streq(nm, "fixed_encoding?")) return TY_REGEX;
  return TY_UNKNOWN;
}
/* The same, for a call passing `argc` arguments: the zero-argument names
   above, and the handle names that take arguments, each with the counts it
   takes. A name is exclusive at that count: Range#begin and #end take none,
   so MatchData#begin(n) and #end(n) are MatchData's alone. */
static inline TyKind ty_poly_handle_face_args(const char *nm, int argc) {
  if (!nm || argc < 0) return TY_UNKNOWN;
  if (argc == 0) return ty_poly_handle_face(nm);
  static const struct { const char *nm; TyKind k; int lo, hi; } ARGS[] = {
    { "begin", TY_MATCHDATA, 1, 1 }, { "end", TY_MATCHDATA, 1, 1 },
    { "bytebegin", TY_MATCHDATA, 1, 1 }, { "byteend", TY_MATCHDATA, 1, 1 },
    { "offset", TY_MATCHDATA, 1, 1 }, { "byteoffset", TY_MATCHDATA, 1, 1 },
    { "match_length", TY_MATCHDATA, 1, 1 },
    /* named_captures(symbolize_names: true): Regexp#named_captures takes none */
    { "named_captures", TY_MATCHDATA, 1, 1 },
    { "with_index", TY_ENUMERATOR, 1, 1 },
    { "feed", TY_ENUMERATOR, 1, 1 },
    { "family_addrinfo", TY_ADDRINFO, 1, 3 }, { "getnameinfo", TY_ADDRINFO, 1, 1 },
    { "connect_from", TY_ADDRINFO, 1, 3 }, { "connect_to", TY_ADDRINFO, 1, 3 },
    { 0, TY_UNKNOWN, 0, 0 } };
  for (int i = 0; ARGS[i].nm; i++)
    if (sp_streq(nm, ARGS[i].nm) && argc >= ARGS[i].lo && argc <= ARGS[i].hi) return ARGS[i].k;
  return TY_UNKNOWN;
}

/* A table: an array whose rows are all one kind of scalar array. */
static inline int    ty_is_row_table(TyKind t)   { return t == TY_INT_ARRAY_ARRAY || t == TY_FLOAT_ARRAY_ARRAY ||
                                                          t == TY_STR_ARRAY_ARRAY; }
/* TY_OBJ_ARRAY and the row tables (ty_is_row_table) are all backed by
   sp_PtrArray (unboxed void* elements): code that only cares about the container
   representation (new, push, length, box, GC-root) uses this; the element cast on
   index differs. ty_ptr_array_elem_ctype names that cast. */
static inline int    ty_is_ptr_array(TyKind t)   { return ty_is_obj_array(t) ||
                                                          ty_is_row_table(t); }
/* The scalar-array element of a nested ptr-array kind ("sp_IntArray" /
   "sp_FloatArray"), or NULL for an object array, whose element C type is the
   class's own struct and has to come from the class table. */
static inline const char *ty_ptr_array_elem_ctype(TyKind t) {
  if (t == TY_INT_ARRAY_ARRAY)   return "sp_IntArray";
  if (t == TY_FLOAT_ARRAY_ARRAY) return "sp_FloatArray";
  if (t == TY_STR_ARRAY_ARRAY)   return "sp_StrArray";
  return 0;   /* types.h has no stddef.h; NULL is not in scope here */
}

/* ---- ty_traits: a builtin kind's spellings (R7, #7100) ----
   One row per builtin TyKind, one column per spelling the compiler writes
   for a value of that kind, each read off one existing function (named
   beside it); where two functions spell the same thing differently, each
   has its own column. A user object's kind (TY_OBJECT_BASE + class) has no
   row: its spellings depend on its class. ty_traits_check.c compares every
   cell with its function (spinel --check-traits). In the renderings, $e is
   the expression and $t the first temp the form takes. */
typedef struct {
  const char *ctype;          /* c_type_name */
  const char *zero;           /* default_value */
  const char *zero_tail;      /* raise_tail_value: an untyped slot's dead value */
  const char *nil;            /* nil_value */
  const char *box;            /* ty_box_fn: emit_boxed, a value that is never nil */
  const char *box_nil;        /* ty_box_nil_fn: emit_boxed, a slot that holds nil */
  const char *box_text;       /* emit_boxed_text's rendering, or NULL: no box */
  const char *box_id;         /* ty_nullable_builtin_id */
  const char *hash_id;        /* hash_box_cls */
  const char *unbox;          /* emit_unbox_text's rendering */
  const char *unbox_nil;      /* emit_unbox_nilable_text's rendering */
  const char *unbox_rhs;      /* poly_rhs_unbox_fn: emit_poly_rhs_coerced */
  const char *unbox_sink;     /* poly_sink_unbox_fn: emit_typed_sink_text */
  const char *unbox_token;    /* token_unbox_fmt: emit_unresolved_coerced */
  const char *nil_test_local; /* local_nil_test for a slot with no flags, or NULL */
  unsigned char null_is_nil;  /* ty_null_is_nil */
  unsigned char needs_root;   /* needs_root */
  unsigned char struct_valued;/* ty_is_struct_valued */
  unsigned char scalar_ret;   /* is_scalar_ret */
  unsigned char store_class;  /* repr_store_class (SC_*) */
  unsigned char box_form;     /* the form --repr-check records for box_text (RF_*) */
  const char *elem_sfx;       /* typed_elem_sfx: the element-store entries of a typed Array or a String Hash's values */
  unsigned char elem_held;    /* typed_elem_held: the kind its element (a Hash's value) is held as */
} TyTraits;
#define TY_TRAITS_N ((int)TY_STR_ARRAY_ARRAY + 1)
extern const TyTraits ty_traits[TY_TRAITS_N];
/* the row of builtin kind t, or NULL (a user object's kind) */
extern int g_traits_promote;   /* --int-overflow=promote (main.c) */
extern const TyTraits ty_traits_promote_rational;
static inline const TyTraits *ty_traits_of(TyKind t) {
  if (t == TY_RATIONAL && g_traits_promote) return &ty_traits_promote_rational;
  return (int)t >= 0 && (int)t < TY_TRAITS_N ? &ty_traits[t] : (const TyTraits *)0;
}

/* A kind a value of which can be boxed into a poly value (emit_boxed_text):
   a builtin kind whose row has a box, a String of either face, a user
   object or an object array. An unsettled kind (TY_UNKNOWN) cannot. */
static inline int ty_boxable(TyKind t) {
  if (ty_is_string(t)) return 1;
  const TyTraits *tr = ty_traits_of(t);
  if (tr) return tr->box_text != 0;
  return ty_is_object(t) || ty_is_obj_array(t);
}

/* TyTraits / TyKind representation queries (types.c). */
const char *ty_nullable_builtin_id(TyKind t);
int ty_null_is_nil(TyKind t);
const char *ty_box_fn(TyKind t);
const char *ty_box_nil_fn(TyKind t);
const char *poly_rhs_unbox_fn(TyKind slot);
const char *poly_sink_unbox_fn(TyKind slot);
const char *token_unbox_fmt(TyKind target);
const char *c_type_name(TyKind t);
const char *default_value(TyKind t);
const char *raise_tail_value(TyKind t);
const char *nil_value(TyKind t);
int needs_root(TyKind t);
const char *hash_box_cls(TyKind t);
int oint_kind(TyKind t);
int proc_slot_is_direct(TyKind t);
int proc_slot_is_ptr(TyKind t);
const char *cell_value_struct(TyKind t);

/* A builtin kind held by a C pointer (a String handle, a Proc, a Regexp, an
   Array or Hash variant, an Exception, ...): its ctype ends in `*`. Against
   a different kind it is another C struct, a scalar, or an `sp_PtrArray *`
   holding other elements, so neither passes as the other. A scalar, a by-value struct, a poly, a user object and an object
   array (no row here) are not builtin pointer kinds. */
static inline int ty_is_builtin_ptr(TyKind t) {
  const TyTraits *tr = ty_traits_of(t);
  if (!tr || !tr->ctype) return 0;
  int n = 0; while (tr->ctype[n]) n++;
  return n > 0 && tr->ctype[n - 1] == '*';
}
/* Kinds whose C representation is a struct passed by value (ty_traits_of). */
int ty_is_struct_valued(TyKind t);

/* Checked compiler allocators (sp_xalloc.h). */
#include "sp_xalloc.h"

/* A name composed by a format (`"%s="`, `"@%s"`, `"%s::%s"`): in the
   struct's own bytes when it fits, else on the heap, so a long name (a
   method, an attribute or a constant of any length) is never cut short.
   Declare it with SP_NAME, which frees the heap copy as the scope ends:
     SP_NAME(wn); const char *w = sp_namef(&wn, "%s=", base);
   A second sp_namef on the same SpName replaces the first. */
typedef struct { char *heap; char sb[256]; } SpName;
/* The longest name every path is known to hold whole (each kind of name at
   this length: test/long_names_at_limit.rb), and a fixed buffer with room
   for a C text that composes a few such names with their prefixes
   (`((sp_C *)_cap)->c_x`, `__cap_T_x`). A longer name may still be cut
   short where a fixed buffer remains. */
#define SP_NAME_MAX 240
#define SP_NAMES_BUF 1024
void sp_name_drop(SpName *n);
const char *sp_namef(SpName *n, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#define SP_NAME(v) SpName v __attribute__((cleanup(sp_name_drop))) = { .heap = NULL }
/* sp_namecat appends to what the SpName holds ("" as SP_NAME declares it);
   an argument may be that text itself. sp_name_str is the text. */
const char *sp_namecat(SpName *n, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static inline const char *sp_name_str(const SpName *n) { return n->heap ? n->heap : n->sb; }
/* The one copy of name s for the rest of the run: what a maker that returns
   its static buffer returns instead for a name longer than that buffer. */
const char *sp_name_keep(const char *s);

/* Ensure dynamic array `arr` (capacity `cap`) has room for `need` elements,
   doubling from `init` via sp_xrealloc. */
#define SP_VEC_ENSURE(arr, cap, need, init) do { \
  int _sp_need = (need); \
  if (_sp_need > (cap)) (arr) = sp_vec_grow((arr), &(cap), _sp_need, (init), sizeof(*(arr))); \
} while (0)

#endif
