/* builtin_ops.h -- builtin methods as data, read by inference and codegen.

   A row says what a builtin call on a receiver of one TyKind answers and
   how codegen emits it. Inference reads the result kind; codegen reads the
   emitter id and runs the emitter codegen_ops.c keeps for it. One row
   replaces the matching rule in infer_call_inner and the matching arm in
   emit_call_body, which today each decide the same call separately (#7100).

   A family's lookup sits where that family's legacy branch sat in each
   chain, so everything an earlier branch claims still goes there; it moves
   up only once nothing earlier can match the same call. */
#ifndef SPINEL_BUILTIN_OPS_H
#define SPINEL_BUILTIN_OPS_H

#include "types.h"

/* Name-only properties of the boxed builtin surfaces. They do not depend
   on a call's arity, block, or the concrete receiver row. */
enum {
  BOP_READ_NUMERIC = 1u,
  BOP_READ_CONTAINER = 2u,
  BOP_READ_STRING = 4u,
  BOP_READ_ARRAY_INTACT = 8u   /* reads an Array and leaves it as it is (a template over a constant's elements) */
};
enum {
  BOP_MUT_LOCAL = 1u,
  BOP_MUT_CONTAINER = 2u,
  BOP_MUT_IVAR = 4u,
  BOP_MUT_NARROW = 8u,
  BOP_MUT_STATE = 16u
};
int bop_name_has_reader(const char *name, unsigned surface);
int bop_name_mutates(const char *name, unsigned sites);
/* Whether a lone splat into `name` on a boxed receiver reaches the builtin
   through its generic entry (an_bi_generic_splat, bi_generic_fn), and up to
   how many arguments (*most, -1 for every count the builtin takes). */
int bop_generic_entry(const char *name, int *most);

/* ---- what a builtin calls back on the values it is handed ----
   Generated from CRuby (src/builtin_callbacks.inc, tools/gen_builtin_callbacks.rb):
   for a builtin method, the methods of the objects it is handed that it calls
   without the program naming them, and in what role the object is handed over.
   A role is the position the object is in when the builtin calls it. */
enum {
  BCR_ARG = 1u,     /* an argument */
  BCR_ELEM = 2u,    /* an element of the receiver, or of an argument that is a collection */
  BCR_BLOCK = 4u,   /* a value the block answers */
  BCR_SELF = 8u,    /* the receiver, when it is a program subclass of the core class */
  BCR_CLASS = 16u,  /* a class object handed over (raise K, K as a key) */
  BCR_PORT = 32u,   /* an IO argument */
  BCR_ASKED = 64u,  /* asked through rb_check_funcall: respond_to?, respond_to_missing?, method_missing */
  BCR_LOADED = 128u,/* an object the data builds (Marshal.load, YAML.unsafe_load): any class of the program may receive it */
  BCR_GVAR = 256u,  /* $stdout or $stderr holding the object: the assignment is a write of a port global, whose row keeps it */
  BCR_HOOK = 512u,  /* the receiver, a class or module of the program: a singleton hook it defines that the builtin calls (const_get: const_missing) */
  BCR_KEY = 1024u,  /* with BLOCK: the answer is compared with another answer of the block (sort_by, min_by), not with a number of the builtin's own (bsearch's 0): a property of the BLOCK call, never a call of its own */
  BCR_MADE = 2048u, /* an object the builtin makes and initializes (Class#new: the instance's initialize): no value handed to the builtin */
  BCR_ALL = 4095u,
  BCR_HANDED = BCR_ALL & ~BCR_MADE   /* the roles of a value handed to a builtin: all but MADE */
};
typedef struct { const char *name; unsigned roles; } BopCallback;
/* What any core method called `builtin` may call back, the union over its
   receivers: the callbacks written to *out and their count, 0 for a name that
   is no core method, -1 for a core name the table does not cover (nothing
   was probed for it: it may call anything). For a pass that runs before
   types exist. */
/* Is name a core method name the callback table holds a row for (a
   class's singleton methods, File.lutime, too)? */
int bop_core_name(const char *name);
int bop_name_callbacks(const char *builtin, const BopCallback **out);
/* Every callback name with the roles in which some builtin calls it, sorted;
   their number */
int bop_callback_names(const BopCallback **out);
/* The roles in which some builtin calls `name` (BCR_ bits), 0 for a name none does */
unsigned bop_callback_roles(const char *name);
/* The callbacks of `builtin` on one receiver class ("Array"; "File." for a
   singleton method), for the typed passes. -1 means unknown, as it does for
   bop_name_callbacks: that receiver was not probed for it, and the caller
   treats the builtin as one that may call anything. */
int bop_class_callbacks(const char *recv_class, const char *builtin, const BopCallback **out);
/* --check-bop-callbacks: the generated tables' order and shape; answers the
   number of problems */
int builtin_ops_callbacks_check(void);
/* --check-bop-features: every row of a method CRuby has only with a library names it; 1 on a miss */
int builtin_ops_features_check(void);

/* The runtime call behind a zero-argument IO/String row. Boxed dispatch
   owns its tag and result-slot guards; it shares the call facts with the
   typed rows without borrowing their arity or return-value policy. */
typedef struct {
  TyKind recv;
  const char *name, *fn;
  TyKind result;
  const char *tail;
} BuiltinZeroOp;
const BuiltinZeroOp *bop_zero_find(TyKind recv, const char *name);

/* What a row asks of the call's block. BF_ANY: the legacy rule ignored the
   block, so the row does too. */
typedef enum { BF_ANY, BF_NONE, BF_REQUIRED } BopBlock;

/* The emitter codegen runs for a row (codegen_ops.c). BOPE_NONE: the row
   only types the call; codegen leaves it to the legacy chain. */
typedef enum {
  BOPE_NONE,
  BOPE_RANGE_CLONE,      /* Range#clone(freeze: ...) */
  BOPE_RANGE_FREEZE,     /* Range#freeze */
  BOPE_COPY_CLONE,       /* Array#clone / Hash#clone(freeze: ...) */
  BOPE_TEMPLATE,          /* arg, its placeholders filled (codegen_ops.c) */
  BOPE_PSTATUS_SUCCESS,   /* Process::Status#success?: true, false or nil */
  BOPE_CLASS_VALUE,       /* #class of a builtin receiver: the class value of the builtin `arg` names (NilClass's for a nil slot) */
  BOPE_PSTATUS_EQ,        /* Process::Status#== / #eql? with no operand */
  /* the concurrency handles (codegen_call_concurrency.c) */
  BOPE_THREAD_RAISE,      /* Thread#raise */
  BOPE_THREAD_TLS,        /* Thread#[] / []= / key? / thread_variable_*, any key */
  BOPE_MUTEX_SLEEP,       /* Mutex#sleep */
  BOPE_CONDVAR_WAIT,      /* ConditionVariable#wait */
  BOPE_QUEUE_PUSH,        /* Queue#push / << / enq, with non_block and timeout: */
  BOPE_QUEUE_POP,         /* Queue#pop / shift / deq, likewise */
  BOPE_FIBER_RESUME,      /* Fiber#resume */
  BOPE_FIBER_TRANSFER,    /* Fiber#transfer */
  BOPE_FIBER_RAISE,       /* Fiber#raise */
  /* Numeric: Integer, Float, Complex and Rational (codegen_call_numeric.c) */
  BOPE_RATIONAL_ROUND,    /* Rational#round/floor/ceil/truncate with digits or half: */
  BOPE_INT_ROUND,         /* Integer#round/floor/ceil/truncate with digits or half: */
  BOPE_INT_CHR,           /* Integer#chr(enc) */
  BOPE_INT_AREF,          /* Integer#[](bit / range / start, len) */
  BOPE_INT_DIVMOD,        /* Integer#divmod(other) */
  BOPE_INT_DIV,           /* Integer#div(other) */
  BOPE_INT_GCD_LCM,       /* Integer#gcd / #lcm(other) */
  BOPE_INT_MODULO,        /* Integer#modulo(other) */
  BOPE_INT_REMAINDER,     /* Integer#remainder(other) */
  BOPE_INT_GCDLCM,        /* Integer#gcdlcm(other) */
  BOPE_INT_CLAMP,         /* Integer#clamp(min, max) / #clamp(range) */
  BOPE_INT_DIGITS,        /* Integer#digits(base) */
  BOPE_INT_BITS,          /* Integer#allbits? / #anybits? / #nobits?(mask) */
  BOPE_INT_CEILDIV,       /* Integer#ceildiv(other) */
  BOPE_INT_POW,           /* Integer#pow(exp [, mod]) */
  BOPE_INT_COERCE,        /* Integer#coerce(other) */
  BOPE_INT_EQL,           /* Integer#eql? / #equal?(other) */
  BOPE_FLOAT_TO_I,        /* Float#to_i / #to_int */
  BOPE_FLOAT_CLAMP,       /* Float#clamp(min, max) / #clamp(range) */
  BOPE_FLOAT_FDIV,        /* Float#fdiv(other) */
  BOPE_FLOAT_EQL,         /* Float#eql? / #equal?(other) */
  BOPE_FLOAT_EQQ,         /* Float#===(other) */
  /* String (codegen_call_recv.c) */
  BOPE_POLY_CASE_OPTIONS, /* boxed String/Symbol case mapping with options */
  BOPE_STR_SET_N,         /* String#squeeze / #delete / #count over several sets */
  BOPE_STR_AFFIX_ANY,     /* String#start_with? / #end_with? over several candidates */
  /* Hash (codegen_call_hash.c) */
  BOPE_HASH_PATTERN,      /* any?/none?/one?/count with a pattern, no block */
  BOPE_HASH_PATTERN_ALL,  /* all? with a pattern, no block */
  BOPE_HASH_DEFAULT_PROC, /* Hash#default_proc */
  BOPE_HASH_TO_PROC,      /* Hash#to_proc */
  BOPE_HASH_AREF,         /* Hash#[] */
  BOPE_HASH_HAS_KEY,      /* has_key?/key?/include?/member? */
  BOPE_HASH_KEY,          /* Hash#key */
  BOPE_HASH_DEFAULT,      /* Hash#default, #default(key) */
  BOPE_HASH_KEYS,         /* Hash#keys */
  BOPE_HASH_DIG,          /* one key reads as [], a path walks boxed keys */
  BOPE_ENV_VALUES_AT,
  BOPE_HASH_VALUES_AT,    /* values_at / fetch_values */
  BOPE_HASH_SUBSET,       /* slice / except */
  BOPE_HASH_FETCH,        /* fetch(key), no default, no block */
  BOPE_HASH_TO_S,         /* Hash#to_s */
  BOPE_HASH_COMPACT_BANG, /* compact!: self when it dropped a nil value, else nil */
  BOPE_HASH_REHASH,       /* Hash#rehash */
  BOPE_HASH_REPLACE,      /* replace(hash) of the same variant, or into PolyPoly */
  BOPE_HASH_SET_DEFAULT,  /* Hash#default= */
  BOPE_HASH_MERGE_SOURCES,   /* merge, merge! and update with one block over several sources */
  BOPE_HASH_MERGE_BANG_MANY, /* merge!/update(h1, h2, ...) of the same variant */
  BOPE_HASH_SHIFT,        /* Hash#shift, no block */
  BOPE_HASH_DELETE,       /* delete(key) without a block literal */
  BOPE_HASH_INVERT,       /* Hash#invert */
  BOPE_HASH_FLATTEN,      /* Hash#flatten, #flatten(depth) */
  BOPE_HASH_TO_A,         /* to_a / entries */
  BOPE_HASH_NIL_RECV,     /* length / size / count / empty?: a receiver that may be nil is tested under the name as written */
  BOPE_HASH_SORT,         /* sort, no block */
  BOPE_HASH_FIRST,        /* first, no block */
  BOPE_HASH_TAKE,         /* first(n) / take(n), no block */
  BOPE_HASH_DROP,         /* drop(n), no block */
  BOPE_HASH_ASSOC,        /* assoc / rassoc */
  BOPE_HASH_COMPACT,      /* Hash#compact */
  /* Array (codegen_call_array.c) */
  BOPE_ARRAY_BSEARCH,     /* Array#bsearch / #bsearch_index */
  BOPE_ARRAY_SHIFT_N,     /* Array#shift(n) / #pop(n) */
  BOPE_ARRAY_CYCLE_N,     /* Array#cycle(n) without a block, materialized */
  BOPE_ARRAY_LAST,        /* Array#last */
  BOPE_ARRAY_FIRST,       /* Array#first (no count) */
  BOPE_ARRAY_POP_SHIFT,   /* Array#pop / #shift (no count) */
  BOPE_ARRAY_JOIN,        /* Array#join, with or without a separator */
  BOPE_ARRAY_PACK_BUFFER, /* Array#pack(format, buffer: string) */
  BOPE_ARRAY_SORT_BANG,   /* Array#sort! */
  BOPE_ARRAY_SLICE_BANG_RANGE, /* Array#slice!(range) */
  BOPE_ARRAY_PLUS,        /* Array#+ */
  BOPE_ARRAY_SETOP,       /* Array#& | - and intersection / union / difference with operands */
  BOPE_ARRAY_INTERSECT_P, /* Array#intersect? */
  BOPE_ARRAY_REPLACE,     /* Array#replace */
  BOPE_ARRAY_MINMAX,      /* Array#minmax without a block */
  BOPE_ARRAY_SORT,        /* Array#sort */
  BOPE_ARRAY_UNIQ,        /* Array#uniq */
  BOPE_ARRAY_FILL, /* Array#fill with a value or a block */
  BOPE_ARRAY_NMIN,        /* Array#min(n) / #max(n) without a block */
  BOPE_ARRAY_SUM0,        /* Array#sum without a seed or a block */
  BOPE_ARRAY_COMPACT_BANG, /* Array#compact! / #flatten! with no depth */
  BOPE_ARRAY_FLATTEN,     /* Array#flatten / #flatten(depth) / #flatten!(depth) */
  BOPE_ARRAY_INSERT_N,    /* Array#insert(i, v...) (poly) */
  BOPE_ARRAY_TRANSPOSE,   /* Array#transpose (poly) */
  BOPE_ARRAY_NIL_RECV,    /* Array#length / size / count / empty? / to_a / entries: a receiver that may be nil is tested */
  BOPE_ARRAY_ASSOC,       /* Array#assoc / #rassoc (poly) */
  BOPE_ARRAY_COMBINATION, /* Array#combination / #permutation and the repeated forms, blockless */
  BOPE_ARRAY_PRODUCT,     /* Array#product without a block */
  BOPE_ARRAY_VALUES_AT, /* Array#values_at with indices */
  BOPE_ARRAY_FETCH_VALUES, /* Array#fetch_values with indices */
  BOPE_ARRAY_FETCH_VALUES0, /* Array#fetch_values with no keys (typed) */
  BOPE_ARRAY_PRED0,       /* Array#all? / any? / none? / one? with no pattern or block */
  BOPE_ARRAY_DIG_N,       /* Array#dig with two or more keys (typed) */
  BOPE_ARRAY_SUM1,        /* Array#sum(seed) without a block (poly) */
  BOPE_ARRAY_CONCAT,      /* Array#concat(*arrays) (poly) */
  BOPE_ARRAY_BLOCK_INDEX, /* mixed Array#index, rindex with block, no arguments */
  BOPE_ARRAY_DELETE, /* Array#delete */
  BOPE_ARRAY_EACH_INDEX, /* Array#each_index with block */
  BOPE_ARRAY_EXTREME, /* mixed Array#min, max without arguments or block */
  BOPE_ARRAY_FIND, /* mixed Array#find, detect with block and optional Proc ifnone */
  BOPE_ARRAY_PREPEND, /* Array#prepend */
  BOPE_ARRAY_INDEX_V,     /* Array#index / find_index / rindex of a value (poly) */
  BOPE_ARRAY_CYCLE_ENDLESS, /* Array#cycle with no count or block (stage 3) */
  BOPE_ARRAY_SLICE_GROUPS, /* Array#slice_before / slice_after without a block (stage 3) */
  BOPE_ARRAY_JOIN_STR,    /* Array#* with a String (stage 4) */
  BOPE_ARRAY_PRED_CLASS,  /* Array#any? / all? / none? / one? with a Class (stage 5) */
  BOPE_KERNEL_STRING,     /* Kernel.String with its to_str / to_s protocol */
  BOPE_KERNEL_CONV,       /* Kernel's conversions Integer, Float, Array and Hash */
  BOPE_KERNEL_NUMERIC,    /* Kernel#Complex and #Rational (stage 3) */
  BOPE_KERNEL_FORMAT,     /* Kernel#format and #sprintf */
  BOPE_KERNEL_RAND,       /* Kernel#rand and #srand */
  BOPE_KERNEL_INPUT,      /* Kernel#select, #gets and #readline */
  BOPE_KERNEL_PROCESS,    /* Kernel#fork, #at_exit, #sleep, #exit, #exit! and #abort */
  BOPE_KERNEL_INTROSPECT, /* Kernel#__dir__, #__method__, #__callee__, #block_given?, #freeze and #frozen? */
  BOPE_KERNEL_OUTPUT,     /* Kernel#puts, #print, #p, #pp, #putc, #warn and #printf as a value */
  BOPE_KERNEL_FLOW,       /* Kernel#caller, #caller_locations, #loop, #catch, #throw, `, #system and #trap (stage 1) */
  BOPE_KERNEL_RAISE,      /* Kernel#raise and #fail (stage 2) */
  BOPE_KERNEL_REQUIRE,    /* Kernel#require and #require_relative that reach codegen (stage 4) */
  BOPE_CONV_USER_OK,      /* a receiverless implicit conversion, arg(boxed x, user_ok): __kw_hash (user_ok: a program class may answer by method_missing) */
  /* Method and Proc (codegen_call_method.c) */
  BOPE_METHOD_UNBIND,     /* Method#unbind */
  BOPE_METHOD_SUPER_METHOD, /* Method#super_method */
  BOPE_METHOD_BIND,       /* UnboundMethod#bind(obj) */
  BOPE_METHOD_TO_PROC,    /* Method#to_proc */
  BOPE_METHOD_NAME,
  BOPE_METHOD_ORIGINAL_NAME, /* Method#original_name */
  BOPE_METHOD_SOURCE_LOCATION, /* Method#source_location */
  BOPE_METHOD_PARAMETERS, /* Method#parameters (stage 1) */
  BOPE_METHOD_OWNER,      /* Method#owner */
  BOPE_METHOD_RECEIVER,   /* Method#receiver */
  BOPE_METHOD_ARITY,      /* Method#arity */
  BOPE_PROC_PARAMETERS,   /* Proc#parameters, #parameters(lambda: ...) */
  BOPE_PROC_SOURCE_LOCATION, /* Proc#source_location */
  BOPE_IVAR_REFLECTION,   /* reflection on a builtin value without ivar slots */
  BOPE_FLOAT_RATIONALIZE,
  BOPE_STRING_SCAN_CHECKED,
  BOPE_STRING_UNPACK,
  /* String#[]=, #insert, #clear and #slice!, which change the receiver's
     String in place through its handle (codegen_call_string.c, stage 7) */
  BOPE_STRING_ASET,
  BOPE_STRING_INSERT,
  BOPE_STRING_CLEAR,
  BOPE_STRING_SLICE,
  BOPE_STRING_BYTESPLICE,
  BOPE_STRING_APPEND_AS_BYTES,
  BOPE_STRING_CONCAT_LIST,
  BOPE_STRING_PREPEND_LIST,
  BOPE_STRING_DEDUP,     /* String#dedup: -@ under the name a nil receiver is raised with */
  BOPE_STRING_SCRUB_BLOCK, /* String#scrub with a block */
  BOPE_STRING_LINES,       /* String#lines without a block */
  BOPE_STRING_CASECMP,
  BOPE_BOXED_ARRAY_COUNT, /* a count-taking Enumerable read through a box */
  BOPE_BOXED_ARRAY_ONLY,  /* a boxed Array read that requires an Array */
  BOPE_BOXED_ARRAY_OR_RANGE, /* a boxed read that accepts Array and Range */
  /* IO's own methods, class-side rows (codegen_call_io.c) */
  BOPE_IO_FOR_FD,         /* IO.for_fd / IO.new(fd [, mode] [, autoclose:]) */
  BOPE_IO_SELECT,         /* IO.select(read [, write [, error [, timeout]]]) */
  BOPE_IO_COPY_STREAM,    /* IO.copy_stream(src, dst [, length [, offset]]) */
  BOPE_IO_SYSOPEN,        /* IO.sysopen(path [, mode [, perm]]) */
  BOPE_IO_IOCTL_LIST,     /* IO#ioctl with a splat */
  BOPE_IO_SET_WINSIZE,    /* IO#winsize= (io/console) with an Integer Array */
  /* Class.new / Module.new the call plan answers (cplan_class_new, codegen_call_class.c) */
  BOPE_CLASS_NEW,
  BOPE__COUNT
} BopEmit;

/* A set of argument kinds, one bit per TyKind: BOP_K(TY_INT) | BOP_K(TY_FLOAT) */
typedef unsigned long long BopKinds;
#define BOP_K(k) (1ULL << (k))
_Static_assert(TY_ENV < 64, "a BopKinds set holds a bit per TyKind");

typedef struct BuiltinOp {
  TyKind recv;            /* receiver kind the row applies to */
  const char *name;
  signed char argc_min, argc_max;
  BopBlock block;
  TyKind result;          /* the native result kind or a BOPR_* derivation;
                             TY_UNKNOWN leaves inference to other rules */
  BopEmit emit;
  const char *arg;        /* BOPE_TEMPLATE's C text */
  BopKinds arg0, arg1;    /* the kinds the first and second argument may
                             have (BOP_K), or 0 for any */
  unsigned int flags;     /* BOPF_* */
  unsigned char stage;    /* the codegen lookup that emits the row: 0, the
                             default, is the one each family has always had;
                             a family whose arms sit at several distant
                             places in the emission chain gives the rows of
                             each place their own stage. Inference reads
                             every row whatever its stage. */
  const char *feature;    /* the library that defines the method
                             (io/console), or NULL for the core's: the row
                             answers only where the program has it
                             (sp_feature_enabled) */
} BuiltinOp;

/* The row answers for a boxed (poly) receiver too, behind a run-time class
   check: emit_poly_builtin_method emits these names unboxed, so inference
   types the call with the row's result (bop_find_boxed). A String row
   carries it for a name that answers the same kind whatever the box holds
   (inspect, include?): the String row stands for the boxed value, and
   --plan-check accepts it for the row of the kind codegen emits the call
   typed with (a yield read per call site, a face) when both state the same
   result. */
#define BOPF_BOXED 1
/* The call answers its receiver: the same object, not a copy, and so an
   instance of a subclass answers that instance (<<, push, concat, replace,
   clear, sort!, freeze, to_ary, each with a block, ...). A fact about
   CRuby's method, whatever the row's result kind says about the value's
   representation (BOPR_SELF is the receiver's kind, which a copy has too).
   A conversion that answers the receiver only when its class is exactly
   the builtin is BOPF_SELF_EXACT instead. */
#define BOPF_SELF 2
/* The call answers its receiver when it changed it, and nil when it changed
   nothing: the bang methods with a no-change contract (uniq!, compact!,
   select!, sub!, strip!, ...). Never set together with BOPF_SELF; a bang
   that answers the receiver either way (sort!, reverse!, succ!) is
   BOPF_SELF. */
#define BOPF_SELF_OR_NIL 4
/* The call answers an object of the receiver's class: the receiver itself
   or a copy of it, depending on whether it is frozen (String#+@ answers
   the receiver when it is not frozen, a copy when it is; -@ and dedup the
   receiver when it is frozen, a frozen copy when it is not). A subclass
   instance answers an instance of that subclass. */
#define BOPF_SELF_CLASS 8
/* The call answers its receiver when its class is exactly the builtin, and
   a new object of the plain builtin for a subclass instance, without the
   instance's ivars: Array#to_a, Hash#to_h without a block (the new Hash
   keeps the default and the default proc), String#to_s and #to_str. */
#define BOPF_SELF_EXACT 16
/* The call answers a new object of the receiver's class, never the
   receiver: a copy carrying its instance variables, and a Hash's default
   and default proc, with the pairs or elements the method leaves (dup and
   clone, Hash#merge and #compact). clone carries the frozen state too, the
   others answer an unfrozen copy. String#encode, which answers an
   instance of the receiver's class without its ivars, carries no flag. */
#define BOPF_COPY_CLASS 32
/* The call combines, compares or copies its arguments of the receiver's
   builtin class as that builtin: a subclass instance among them is read
   for its elements, pairs or bytes, and none of its own methods (each,
   to_ary, to_hash, to_str, ==, !=, <=>, ...) runs. Array#+ - & | <=> == != eql?
   concat replace union difference intersection intersect? product zip;
   Hash#merge merge! update replace == eql? < <= > >=; String#+ concat <<
   prepend insert replace == === eql? <=> < <= > >= between?. A method that
   stores an argument as an element, key or value (push, <<, insert and []=
   on an Array, store and []= on a Hash) or takes it as a pattern or
   separator (String#include?, #sub, #split) is not flagged; for those the
   flag's absence says nothing about how the argument is read. The rows'
   argument kinds (arg0/arg1) cannot say this: they guard which row fits a
   call, a guarded row is not found by a lookup without the arguments'
   kinds, and they cover only the first two arguments. */
#define BOPF_ARGS_BUILTIN 64
/* The row's result is TY_UNKNOWN because inference types the call in a rule
   of its own, from a fact of this call that no kind carries, and the row
   only gives codegen its emitter. Method#receiver is the type of the
   Method's bound receiver expression; a Float range's begin, first, min and
   last are the endpoint the Range literal wrote ((1..2.5).begin is the
   Integer 1); String#scan reads the pattern literal's source for capture
   groups and String#unpack1 the format literal; Rational#round, truncate,
   floor and ceil with a digit count answer an Integer or a Rational by the
   value of the Integer literal that gives it (a positive count keeps the
   Rational; a count that is no literal is boxed). A call whose answer is a
   function of the receiver's and the arguments' kinds does not belong
   here: it states its kind. --plan-check expects inference to have
   answered such a call without a row, as long as the call was typed; a
   TY_UNKNOWN row without the flag is a call the table does not type yet.

   Only those rows set it: most TY_UNKNOWN rows whose answer genuinely is
   hand-written elsewhere (`[]`, `slice`, `[]=`, `==`, `fetch`'s 2-arg
   form, ...) were never given the flag either, so its absence is not
   reliable evidence that a row is unfinished rather than a deliberate defer
   -- check what reads the row (an arm in
   infer_array_call/infer_numeric_call/infer_hash_call, or a plan-check
   expectation) before assuming a bare TY_UNKNOWN is a gap to close. */
#define BOPF_INFERRED 128

/* A blockless row that answers the call unless the call is the receiver of
   a call with a block (`arr.select.with_index { }`; `.each { }` excepted,
   which runs the method the Enumerator came from): the chain emitters own
   that shape and the inner call is answered by the rules after the lookup,
   so inference does not read the row for it. The row states what the call
   answers anywhere else, an Enumerator. Only the rows that carry the flag
   pay for the test, which walks the calls. */
#define BOPF_NOT_CHAIN_RECV 256
/* The method is private in CRuby: only a call that ignores visibility
   (`__send__`, `send`, a call with no receiver or with `self`) reaches the
   row; an explicit receiver is NoMethodError, and the call is left to the
   rules after the lookup (cplan_class_row, bop_flags). */
#define BOPF_PRIVATE 512
/* The method is Class's, not Module's (Class#inherited): a Module value
   has none. Spinel types a module as a class too, so the row answers a call
   only on a receiver proven a Class (cplan_recv_class). */
#define BOPF_CLASS_ONLY 1024
/* The method is BasicObject's (singleton_method_added): it stands after
   Object's methods, so a top-level def of the name is the one a send
   reaches (send_blind_recv_owns does not count the row). */
#define BOPF_BASIC_OBJECT 2048
/* The method takes keywords in CRuby (clone(freeze:), round(half:),
   step(by:, to:), sample(random:), pack(buffer:), lines(chomp:) ...): a `**`
   operand of its call is the method's own. A name with a row that lacks the
   flag takes none (bop_name_kwless; a library's row where the program
   requires the library), and builtin_name_takes_keywords answers
   for the names a splat dispatch keeps the `**` of. */
#define BOPF_KEYWORDS 4096
/* A row of a function the compiler makes calls to and the program cannot
   write (a BOP_KERNEL row such as __env_to_h): it answers a call node the
   compiler made (builtin_only) whatever the program defines, and a call
   the program wrote never takes it. It is no CRuby method, so the arity
   check against CRuby's counts skips it. */
#define BOPF_INTERNAL 8192
/* A class-side row (BuiltinClassOp) whose answer is built as an instance of
   its own class (IO.pipe, IO.for_fd, IO.new): a subclass's call (File.pipe)
   answers instances of the subclass, which the row's emitter does not
   build, so the row answers for its own class only and the lookup does not
   hand it down the singleton chain. */
#define BOPF_OWN_CLASS 16384
/* The emitter accepts the full Ruby operand list, including a spread or
   a fixed count beyond BOP_ARGC_ANY. A boxed arm can reuse held operands. */
#define BOPF_ARGV 32768
/* The call's own answer can be nil on a miss, empty receiver, EOF, timeout,
   fixed-offset Time without a zone name, missing capture, or out-of-range
   slice/index, even when its receiver is not nil (distinct from
   BOPF_SELF_OR_NIL, which answers nil when a mutator changed nothing). */
#define BOPF_MAY_NIL    65536u
/* An Array removal (pop(), shift(), delete(x), delete_at(i)) that answers
   nil once the Array is empty, the index is outside it, or no element
   matches: NFW_TAKEN on an object Array (and may-nil on any Array). */
#define BOPF_TAKEN_NIL  131072u
/* An Array call whose returned Array holds elements taken from its receiver
   (select, reject, uniq, sort, reverse, take, drop, subarray slices,
   first(n), pop(n), ...), so element-nilness (NFW_ELEM_NIL) flows from
   receiver to result. Compacting calls (compact, filter_map) omit it. */
#define BOPF_KEEP_ELEMS 262144u
/* A call returning a container whose elements may be nil even when its
   receiver holds no nil (Array#values_at(i, ...), Array#minmax/minmax_by on
   an empty Array, StringRange#minmax on an empty range, Hash#values). */
#define BOPF_ELEM_NIL   524288u
/* The row answers only a call whose operand list holds a splat, a list
   whose length is known at run time (`s.concat(*parts)`); the call's other
   forms are left to the rows and routes of their own. */
#define BOPF_SPREAD     1048576u
/* A call whose answer reads every character or byte of its receiver,
   whatever its arguments (a length that counts characters, a count, a
   search, match or scan, a case or character conversion, a split, a
   substitution), so its time grows with what the receiver holds: one call
   on a long String may take milliseconds. A loop or builtin iterator step
   whose pass makes one polls at that pass (loop_pass_grows). Not a
   comparison or a character-indexed read, which stop at the shorter
   operand or at the index, typically a short literal or the first
   characters, where a poll at each pass of a tight loop would cost more
   than it saves. */
#define BOPF_WALKS_RECV 2097152u
/* A Kernel function that never returns (raise, fail, throw, exit, exit!,
   abort): the code after a call of it is not reached by falling through. */
#define BOPF_DIVERGES   4194304u
/* A Kernel function that writes $stdout (puts, print, p, pp, putc, printf):
   a program that reassigns $stdout must route it. */
#define BOPF_STDOUT     8388608u
/* A Kernel function whose emitter also renders the counts outside the row's (CRuby's): an ArgumentError, a
   keyword hash counted as an argument, the arm's own reading. A call of a count the row does not fit reaches
   the emitter of the row that has this flag. */
#define BOPF_ARM_COUNT  16777216u
/* The row's C emitter returns a native String handle (sp_String *) while its
   Ruby result type (`result`) is TY_STRING. */
#define BOPF_RET_HANDLE 33554432u
/* The call raises nothing on an operand of a non-nil value (the first argument's kinds, when the row has
   them, are the ones it holds for): analyze_raise.c reads it to leave out the exception frame. A fact that
   depends on a value (an overflowing +, a literal divisor) stays in that analysis. */
#define BOPF_NO_RAISE 67108864u
/* The call raises nothing whatever its operands, a nil one included (== and !=, nil?, !). */
#define BOPF_NO_RAISE_NILOK 134217728u
/* The call answers one of the receiver's [key, value] pairs (a Hash's first,
   shift, min, max, find, min_by, max_by): the class facts give the answer a
   container of its own holding the receiver's keys and values. */
#define BOPF_PAIR 268435456u

static inline int bop_returns_handle(const BuiltinOp *op) {
  return op && (op->flags & BOPF_RET_HANDLE) != 0;
}
/* Parsed summary of a plain BOPE_TEMPLATE row whose placeholders are restricted
   to $r or $S (receiver, appearing before any arg), optional $A/$H (container
   variant name), and 0..2 positional args ($i/$s/$f/$b + 0..1) in strict
   left-to-right order (each argument slot used once). */
typedef struct {
  unsigned char uses_handle;  /* 1 => $S, 0 => $r */
  unsigned char uses_arr;     /* 1 => $A */
  unsigned char uses_hash;    /* 1 => $H */
  unsigned char nargs;        /* 0..2 */
  char arg_kind[2];           /* 'i', 's', 'f', 'b' */
} BopPlainTmpl;

int bop_is_plain_template(const BuiltinOp *row, BopPlainTmpl *out);
/* True when row is a zero-argument BOPE_TEMPLATE whose C template uses only
   $r or only $S (never both, no other placeholders, and $S only on TY_STRING).
   Sets *uses_handle_out to 1 for $S, 0 for $r. */
int bop_is_zero_template(const BuiltinOp *row, int *uses_handle_out);

/* A row's recv may name a family of kinds rather than one; a caller looks
   the family up with the family's value. Not a TyKind any value has. */
#define BOP_IVAR_LESS ((TyKind)-4)  /* ty_builtin_ivar_less, at the reflection lookup */
#define BOP_ANY_HASH  ((TyKind)-2)   /* every Hash kind (ty_is_hash) */
#define BOP_ANY_ARRAY ((TyKind)-3)   /* every Array kind (ty_is_array) */

/* A row's result may be derived from the receiver's kind (bop_result). */
#define BOPR_SELF       ((TyKind)-10)   /* the receiver's own kind */
#define BOPR_HASH_VAL   ((TyKind)-11)   /* a Hash's value kind */
#define BOPR_HASH_KEYS  ((TyKind)-12)   /* an Array of a Hash's keys */
#define BOPR_HASH_VALS  ((TyKind)-13)   /* an Array of a Hash's values */
#define BOPR_ELEM       ((TyKind)-14)   /* an Array's element kind */
#define BOPR_HASH_KEY_OF ((TyKind)-15)  /* Hash#key: a Symbol for a Symbol-keyed
                                           hash, else the boxed key or nil */
#define BOPR_HASH_INVERT ((TyKind)-16)  /* Hash#invert: a String=>String hash
                                           stays one, any other is the general hash */
#define BOPR_ARRAY_SUM   ((TyKind)-17)  /* Array#sum, no seed or block: the element
                                           kind; a String array's is boxed (it only
                                           raises, or answers 0 when empty). Float results are
                                           boxed too; Integer results defer to mode-aware inference. */
#define BOPR_ARRAY_INDEX ((TyKind)-18)  /* Array#index/find_index/rindex(v), and a String
                                           Range's find_index(v): an Integer, nil on a
                                           miss (an oint), whatever the receiver */
#define BOPR_ARRAY_TUPLES ((TyKind)-19) /* blockless combination & co.: a poly array
                                           whose position keeps the tuples (BOPX_KEPT)
                                           materializes them, any other call answers an
                                           Enumerator */
#define BOPR_ARRAY_PLUS  ((TyKind)-20)  /* Array#+(other): bop_result_args. An Array
                                           of the receiver's kind or an untyped one
                                           (an empty literal) keeps the receiver's
                                           kind, another Array's gives a poly array,
                                           a boxed operand is boxed; any other
                                           operand states no kind */
#define BOPR_ARRAY_SETOP ((TyKind)-21)  /* Array#& | - and union, intersection and
                                           difference, folded over every operand:
                                           the receiver's kind when each keeps it,
                                           else a poly array if each is an Array
                                           or boxed, else no kind */
#define BOPR_ASSOC       ((TyKind)-22)  /* Array#assoc / #rassoc(v): a poly array's
                                           matching sub-array is a poly array; an
                                           Integer, Float, String, Symbol or boolean
                                           array holds none to match, the boxed nil;
                                           any other array states no kind */
#define BOPR_ARG0        ((TyKind)-23)  /* the first argument's kind (Hash#default=:
                                           it answers the value it was given) */
#define BOPR_ARG1        ((TyKind)-24)  /* the second argument's kind
                                           (instance_variable_set(name, value)) */
#define BOPR_HASH_REPLACE ((TyKind)-25) /* Hash#replace(other): the receiver's kind
                                           when other is the same Hash kind, else
                                           the general hash. replace returns self,
                                           but self's slot widens to the general
                                           hash when other is another variant or a
                                           boxed one (which holds whichever variant
                                           the value really is), so a `r = h.replace(o)`
                                           capture agrees from the first fixpoint
                                           round (#2374, #3975) */
#define BOPR_HASH_STORE  ((TyKind)-26)  /* Hash#[]= and store(key, value): the
                                           value's kind unified with the Hash's
                                           value kind */
#define BOPR_ARRAY_SUM_SEED ((TyKind)-27) /* blockless Array#sum(seed): the seed
                                           and element kinds, in the build mode */
#define BOPR_ARG_LAST    ((TyKind)-28)  /* the last argument's kind (String#[]=:
                                           an assignment answers its right-hand
                                           object, whatever the method does
                                           with it) */

/* argc_max of a row that takes any number of arguments */
#define BOP_ARGC_ANY 127

/* The row for `name` called with `argc` arguments (and a block when
   has_block) on a receiver of kind rt, or NULL. Pure: it reads no node and
   no Compiler state.

   Rows of one name are tried narrowest arity first, and among rows of the
   same arity in the order they are written. So a codegen row for one arity
   comes before the wider row that only types the call for every arity, and
   a row with an argument guard before the unguarded row of its arity. A
   row with an argument guard never fits here: bop_find_arg checks the
   guard. */
/* the rows, in order, for a check that walks them (builtin_ops_arity_check) */
int bop_row_count(void);
const BuiltinOp *bop_row(int i);
const BuiltinOp *bop_find(TyKind rt, const char *name, int argc, int has_block);
/* Does the row of `name` for rt answer one of the receiver's pairs (BOPF_PAIR)? */
int bop_answers_pair(TyKind rt, const char *name, int argc, int has_block);
/* Whether `name` is Array#pack (whose 2-arg form writes into its buffer keyword). */
static inline int bop_is_array_pack_buffer(const char *name) {
  const BuiltinOp *op = bop_find(BOP_ANY_ARRAY, name, 2, 0);
  return op && op->emit == BOPE_ARRAY_PACK_BUFFER;
}
/* Kernel's hand-lowered functions (format, rand, puts, raise, loop, ...) have rows of their own, one per name
   and arity form, apart from bop_rows until the dispatch default renders them. The first row that fits `name`
   with argc arguments (and a block when has_block) and is rendered at `stage` (-1: at any), else the row of
   the name that has BOPF_ARM_COUNT, which takes the other counts; NULL for none. Emission and inference ask this
   one lookup, so they cannot disagree about a call's count. The first row of `name`
   (its facts, flags and result, are the name's: every row of a name states the same), or NULL. */
const BuiltinOp *bop_kernel_fn_named(const char *name);
/* Is name a Kernel function that a method of the program's can call for its caller with the arguments it was given: one
   that reads neither its caller's frame nor a block, but open, whose block is handed on (puts, format, rand, gets,
   sleep, exit, system)? */
int bop_kernel_fn_passed_on(const char *name);
const BuiltinOp *bop_kernel_fn(const char *name, int argc, int has_block, int stage);
/* ...in order, for a check that walks them (builtin_ops_arity_check): row i, NULL past the last */
const BuiltinOp *bop_kernel_fn_row(int i);
/* The flags (BOPF_*) of the row of kind rt for `name`, 0 for none */
unsigned bop_flags(TyKind rt, const char *name);
/* BOPF_NO_RAISE / BOPF_NO_RAISE_NILOK of the rows of kind rt for `name` that take argc arguments and an
   argk first argument (TY_UNKNOWN for none): 0 when no row says the call raises nothing */
unsigned bop_no_raise(TyKind rt, const char *name, int argc, TyKind argk);
/* Does `name` on `rt` walk its receiver (BOPF_WALKS_RECV, on any of its rows)? */
int bop_walks_recv(TyKind rt, const char *name);
/* Is there a row of `name` whose method takes no keywords in CRuby (a row
   without BOPF_KEYWORDS, of any kind)? Its call gets a non-empty `**` operand
   as one positional Hash, and an empty one as nothing. */
int bop_name_kwless(const char *name);
/* Is there a row of `name` that takes keywords (BOPF_KEYWORDS)? */
int bop_name_keywords(const char *name);
/* Does a builtin class below Object have a row of `name`, a method it
   defines as the compiler implements it (StopIteration#result, IO#write),
   in a library the program has (builtin_library_fact_holds)?
   A row of one of Object's own methods (itself, class, !=) says how a call
   on that kind is emitted, not that the class defines it, and does not
   count. */
int bop_below_object_answers(const char *name);
/* May some builtin value answer a call of `name`: one of Object's own
   methods, a core method the callback table lists, or a row of any kind
   (no name: it may)? */
int bop_any_answers(const char *name);
/* ...as an instance method only: bop_any_answers less the names the callbacks table has for a class method alone
   (Thread.list, Signal.list) */
int bop_instance_answers(const char *name);
/* Does the builtin answer `name` on a class (or module) itself, taking argc
   arguments and a block when has_block, where no method of the program's
   of the name runs yet: Module's own, as its builtin-op rows (TY_CLASS)
   list them (`name`, `to_s`, `inspect`, `include?`)? A negative argc (no
   one count) is not answered, nor a private row: a hook (`inherited`,
   `included`, ...) whose version entry falls back to super, the core's
   no-op (ver_named_kind). */
int bop_class_answers(const char *name, int argc, int has_block);
/* ...or a reader every class and module answers on itself that has no row there (`frozen?`, `ancestors`,
   `method_defined?`), at argc arguments and with no block, whose call on the class is right as it is lowered: the else
   arm of an entry over the program's later defs of it. */
int bop_class_reader(const char *name, int argc);
/* The builtin's own singleton `name` at argc arguments, for a program's def of it that runs after the call: what the
   call finds with no version of the program's run (BSA_*), and the facts a call to the builtin needs (BSF_*).
   BSA_YES: the builtin answers, and a call of it, as lowered, is right: a Kernel module function a row takes at argc
   (BSF_KERNEL_FN: called bare, as `Kernel.puts x` is), or a class method the arity tables hold (builtin_cmethod_row: on its singleton
   chain), public in CRuby's tables (BSF_BAD_COUNT: not at this count, the ArgumentError of the arity table). BSA_NO: CRuby's tables hold the builtin and not the name,
   NoMethodError. BSA_UNKNOWN: anything else, which keeps the table's answer: no count (a splat), Module's own rows
   (bop_class_answers), `new`, Object, a Kernel method that is no module function (`open`), a function private on
   Kernel's singleton (`pp`), one that reads the caller's frame (BSF_FRAME: `block_given?`), a count the row does not
   take, a builtin or name the tables leave out. blk: some call of the name passes a block, and the answer is yes only where a row records what the builtin does with it (a Kernel function's block form; a class method whose class-side row says it ignores the block or runs it, builtin_cmethod_block_use): otherwise unknown. BSF_BLOCK: the lowering takes the caller's block. BSF_ARG_VALUE: the call's value is its one argument (p, putc), which the
   caller of a bare call makes. */
enum { BSA_UNKNOWN = -1, BSA_NO = 0, BSA_YES = 1 };
enum { BSF_KERNEL_FN = 1, BSF_BLOCK = 2, BSF_FRAME = 4, BSF_ARG_VALUE = 8, BSF_BAD_COUNT = 16 };
typedef struct { int answer; unsigned facts; } BuiltinSingletonAt;
BuiltinSingletonAt bop_builtin_singleton_at(const char *cls, const char *name, int argc, int blk);
/* Is a receiverless builtin row of `name` the compiler's own (BOPF_INTERNAL),
   at any arity: a call the compiler writes, which the program neither writes
   nor shadows? */
int bop_kernel_internal(const char *name);
/* Does a receiverless builtin row (BOP_KERNEL, not one of the compiler's own)
   answer `name` for a call of argc arguments and a block when has_block: a
   Kernel method the program's own def of the name stands in front of
   (respond_to_missing?)? A negative argc asks for the name at any count. */
int bop_kernel_answers(const char *name, int argc, int has_block);

/* bop_find, with arg_of(ud, i) answering argument i's kind for the rows
   that guard it. It is called at most once per argument, and only when
   such a row is a candidate, so a lookup that needs no argument's kind
   computes none. */
typedef TyKind (*BopArgKind)(const void *ud, int i);
const BuiltinOp *bop_find_arg(TyKind rt, const char *name, int argc, int has_block,
                              BopArgKind arg_of, const void *ud);
/* bop_find_arg over the rows of one stage only (codegen's lookups); a
   negative stage reads every row, as bop_find_arg does. spread says the
   call's operands hold a splat: only then do the BOPF_SPREAD rows fit. */
const BuiltinOp *bop_find_stage(TyKind rt, const char *name, int argc, int has_block, int spread,
                                BopArgKind arg_of, const void *ud, int stage);

/* Is op a library's IO row (io/console's winsize, winsize=) that emits the
   call? The boxed IO dispatch serves these on a handle read back out of a
   container, as the typed arm does (emit_call_poly_io_arms). */
int bop_io_library_row(const BuiltinOp *op);

/* A builtin class's own method (a singleton method: IO.select), as a row:
   op says what `Cls.name(...)` answers and how codegen emits it, as a
   BuiltinOp row does for an instance's method (op.recv is TY_CLASS). */
typedef struct {
  const char *cls;        /* the builtin class whose singleton defines it */
  BuiltinOp op;
} BuiltinClassOp;
/* The class-side row for `name` called with argc arguments (a block when
   has_block) on builtin class cls, read through cls's singleton chain as
   CRuby looks the method up: File.select finds IO's row. A row flagged
   BOPF_OWN_CLASS answers on its own class only, and a row of a library
   (op.feature) only where the program has the library. NULL for none. */
const BuiltinClassOp *bop_class_find(const char *cls, const char *name, int argc, int has_block);
/* Does a class-side row of the name decline a call of argc arguments with a block (builtin_ops.c) */
int bop_class_row_declines_block(const char *cls, const char *name, int argc);
/* The class of cls's singleton chain whose rows have class method name:
   the first with a row of the name, as CRuby finds a singleton method
   (File.sysopen is IO's), whatever the count. NULL for none. */
const char *bop_class_owner(const char *cls, const char *name);
/* Does class method name of builtin class cls take keywords in CRuby, as
   its own class-side rows say (BOPF_KEYWORDS): 1, 0 for rows without the
   flag, -1 where cls has no row of the name. */
int bop_class_keywords(const char *cls, const char *name);
/* Does a class-side row of the name, of any class, lack BOPF_KEYWORDS? */
int bop_class_name_kwless(const char *name);
int bop_class_row_count(void);
const BuiltinClassOp *bop_class_row(int i);   /* the i-th class-side row, NULL past the last */

/* Whether any row applies to receivers of kind rt: a caller checks this
   before reading the call's arguments, so receivers no row covers cost
   nothing. */
int bop_covers(TyKind rt);

/* The kind whose rows a receiver of kind rt reads: rt itself where a row
   covers it, else the Array or Hash family's (every variant shares them). */
TyKind bop_family_of(TyKind rt);
int bop_row_takes(TyKind rt, const char *name, int argc, int has_block);

/* The native result on a receiver of kind rt, with a derived result
   (BOPR_*) worked out from rt. BOPF_RET_HANDLE marks an sp_String * result. */
TyKind bop_native_result(const BuiltinOp *op, TyKind rt);
/* bop_native_result for the rows whose answer also turns on the call's operands'
   kinds (BOPR_ARRAY_PLUS, BOPR_ARRAY_SETOP, BOPR_ARG0, BOPR_ARG1, BOPR_ARG_LAST,
   BOPR_HASH_REPLACE, BOPR_HASH_STORE); any other row answers as bop_native_result
   does. arg_of(ud, i) answers argument i's kind, as for
   bop_find_arg, and is called only for those rows. TY_UNKNOWN where the row
   states no kind for these operands. It reads no node: the caller brings
   the kinds. BOPR_ARRAY_SUM_SEED reads the seed through fold_seed_kind at
   the caller and takes the integer overflow mode, and BOPR_ARRAY_TUPLES
   whether the call keeps its tuples, through facts (BOPX_*).
   BOPR_ARRAY_INDEX can keep the boxed nil result under BOPX_BOXED_USE. */
TyKind bop_native_result_args(const BuiltinOp *op, TyKind rt, int argc, BopArgKind arg_of, const void *ud, int facts);
/* The Ruby type of the result. A row declaring a String handle answers
   TY_STRING to inference. Derived kinds keep the type supplied by their
   receiver or operands, including any existing type refinement. */
TyKind bop_result(const BuiltinOp *op, TyKind rt);
TyKind bop_result_args(const BuiltinOp *op, TyKind rt, int argc, BopArgKind arg_of, const void *ud, int facts);
/* Facts about the call that no operand's kind carries, for bop_result_args */
#define BOPX_PROMOTE 1  /* --int-overflow=promote */
#define BOPX_TO_HASH_OTHER 8 /* a Hash literal's replace(obj) whose obj.to_hash
                           answers a Hash of another kind (an_replace_to_hash_other):
                           the general hash, which the literal is copied into */
#define BOPX_KEPT    2  /* a blockless combination & co. whose position keeps
                           the tuples as an Array (an_blockless_tuples_kept) */
#define BOPX_BOXED_USE 4 /* an index query of a typed Array or a String Range in a program
                           that reads an Integer with a call nil answers
                           otherwise -- `& | ^`, `method`, ...
                           (an_int_nil_sensitive_use), unless an `||` replaces
                           its nil in a declared Integer return
                           (an_index_nil_replaced): it answers boxed, as
                           it did before it answered the oint */

/* The BOPF_BOXED row of kind rt for `name`, or NULL. */
const BuiltinOp *bop_find_boxed(TyKind rt, const char *name, int argc, int has_block);

/* Whether the builtin `name` called with argc arguments (and a block when
   has_block) on a receiver of kind rt answers that receiver, a copy of it,
   or the plain builtin: BOPF_SELF, BOPF_SELF_OR_NIL, BOPF_SELF_CLASS,
   BOPF_SELF_EXACT or BOPF_COPY_CLASS, or 0 when it answers another value
   or no row has the call. An Array or Hash kind reads its family's rows
   (BOP_ANY_ARRAY, BOP_ANY_HASH), a String buffer the String rows. The
   flags sit on the unguarded rows, the ones a lookup without the
   arguments' kinds finds. */
int bop_answers_self(TyKind rt, const char *name, int argc, int has_block);
/* Whether that call's value is its receiver itself, or nil (a bang that
   changed nothing): a BOPF_SELF, BOPF_SELF_OR_NIL or BOPF_SELF_EXACT row,
   or, given a block, an iterator row (iter_row_of) answering IA_RECV or
   IA_BLOCKVALS_INPLACE (each, tap, map!). The value is then another name
   of the receiver's object, not a copy of it. */
int bop_answers_recv(TyKind rt, const char *name, int argc, int has_block);
/* Does `name` with a block and no argument answer the receiver on a boxed
   value, by the Array and the Hash iterator rows (IA_RECV in each family
   that has the name)? */
int iter_boxed_answers_recv(const char *name);
/* Does `name` answer a copy of a boxed receiver (BOPF_COPY_CLASS), by the
   String, Array and Hash rows that have it: 1 when each of them does, 2
   when the Hash's does and another's does not (Array#compact makes a new
   Array, Hash#compact a copy), else 0 */
int bop_boxed_answers_copy(const char *name, int argc);
/* Is `name` a method every value answers that hands its block the receiver
   itself, once (an any-receiver iterator row yielding YS_RECV: tap, then,
   yield_self)? Its answer is the receiver or the block's value. */
int iter_hands_recv(const char *name);
/* Whether that call reads its arguments of the receiver's builtin class as
   that builtin (BOPF_ARGS_BUILTIN), looked up as bop_answers_self does. */
int bop_args_as_builtin(TyKind rt, const char *name, int argc, int has_block);

/* Whether a builtin call's own answer can be nil (analyze_nil.c), read from
   the row's flags (BOPF_SELF_OR_NIL, BOPF_TAKEN_NIL, BOPF_MAY_NIL), Object
   pass-throughs (itself, tap, dup, clone, freeze), and container
   element-returning rows (BOPR_ELEM). */
typedef enum {
  BOPN_NONE = 0,       /* never nil on a non-nil receiver */
  BOPN_RECV,           /* nil iff the receiver is nil */
  BOPN_SELF_OR_NIL,    /* nil when unchanged (BOPF_SELF_OR_NIL) */
  BOPN_TAKEN,          /* Array removal (BOPF_TAKEN_NIL) */
  BOPN_ELEM_ONLY,      /* returns an element of the receiver; raises on miss */
  BOPN_MAY_NIL,        /* can return nil (BOPF_MAY_NIL) */
  BOPN_UNKNOWN         /* no builtin row covers this call */
} BopNilKind;
BopNilKind bop_nil_kind(TyKind rt, const char *name,
                        int argc, int has_block, BopArgKind arg_of, const void *ud);

/* How an Array-returning builtin call propagates element-nilness
   (NFW_ELEM_NIL in analyze_nil.c). */
typedef enum {
  BOPEL_NONE = 0,      /* result does not inherit nil elements (compact, filter_map, ...) */
  BOPEL_RECV,          /* result inherits receiver's element-nilness */
  BOPEL_MERGE,         /* result inherits receiver's and operand Arrays' element-nilness */
  BOPEL_MAP,           /* result elements come from the block's value */
  BOPEL_FLAT_MAP,      /* result elements come from the block's value or its elements */
  BOPEL_MAY_NIL        /* call itself can introduce nil elements (values_at(i, ...)) */
} BopElemNil;
BopElemNil bop_elem_nil_kind(TyKind rt, const char *name, int argc, int has_block,
                             BopArgKind arg_of, const void *ud);

/* Whether the runtime or a builtin may invoke a user method named `name`
   with arguments the analysis cannot see at a Ruby call site (equality,
   ordering, coercion, method_missing/respond_to_missing?, copy hooks,
   module/class definition hooks, Marshal/YAML loaders). */
int bop_runtime_callback(const char *name);

/* ---- Which values a builtin call answers and keeps (#6765) ----
   One row per receiver family and name: which of the values the call is
   handed its answer can be (the receiver, an element, an argument, its
   block's value), and where its arguments can end up (among the receiver's
   elements, in a new container, in a buffer written in place, with a proc
   or initialize). BSH_PURE is neither, and it is judged by a String's
   identity: no String handed in is answered or kept. Hash#key and
   Hash#keys answer the frozen copy the Hash made, so their rows are
   BSH_PURE; bop_share_kinds, which the class flow asks about the key
   object itself, answers BSH_ELEM and BSH_SUB for them. The enum below is
   the whole list. Generated pure rows cover exact observed names; "*"
   denotes an operator. For a name without a row, bop_share answers
   BSH_PURE in a family whose builtins keep and answer nothing they are
   handed (bop_share_pure_family), unless the name runs any method
   (bop_share_reflective); everywhere else, and from bop_share_named
   always, such a name answers 0, the unknown treatment. bop_share_kinds
   answers 0 for it too, except for the names it lists itself because no
   family's rows have them: an Enumerator's next, peek, next_values and
   peek_values, and Integer#digits.

   The rows were written for the String share plan, which #11391 removed,
   and the BSH_ and bop_share names are from it. What reads them today:
     - where a value of any kind goes and what a container holds: the
       Array widening walk (analyze.c bw_answers_of_elems, bw_elem_safe,
       bw_local_elem_safe, bw_value_safe) and the class flow
       (analyze_cls.c cf_builtin_rule, and cf_call for what a builtin
       class's `new` keeps of its arguments, the BOP_CLASS_NEW rows);
     - how many positional arguments such a `new` takes, from the same
       rows (analyze_splat.c splat_constructor_arity);
     - whether the String a scan block walks has another name
       (analyze.c scan_fresh_leaf_bad, scan_local_reads_unaliased), and
       whether a call in that block is an Array store or a builtin with a
       row at all (scan_block_call);
     - three answers at emission: a String call that answers a new value
       (codegen_call_string.c str_fresh_value), one that answers a frozen
       String (repr.c repr_frozen_literal), and pack's buffer keyword
       (codegen_poly_plan.c emit_poly_defaults_n). */
#define BOP_KERNEL   ((TyKind)-5)   /* a receiverless builtin (Kernel) */
#define BOP_ANY_RECV ((TyKind)-6)   /* Object's methods, on any receiver */
#define BOP_CALLABLE ((TyKind)-7)   /* a proc, a lambda or a Method */
#define BOP_CLASS_NEW ((TyKind)-8)  /* a builtin class's `new`, by the class's name */
#define BOP_FILE_CLASS ((TyKind)-9) /* a class method of File (`File.join`) */
#define BOP_ENV      ((TyKind)-10)  /* ENV's methods (`ENV["HOME"]`) */
#define BOP_FILETEST ((TyKind)-11)  /* FileTest's path tests */
#define BOP_BOXED_FALLBACK ((TyKind)-12)  /* boxed helpers reached after earlier call routes */

typedef enum {
  BSH_PURE = 1,   /* keeps none of its arguments; answers no value it was handed
                     (a block a container's runs is handed its elements) */
  BSH_FROZEN,     /* answers a frozen String: its receiver if frozen, else a
                     frozen copy (-@, dedup); nothing can change it in place
                     any more. freeze answers its receiver (BSH_RECV) */
  BSH_RECV,       /* answers its receiver */
  BSH_CLAMP,      /* answers its receiver or one of its bounds */
  BSH_ELEM,       /* answers an element of the receiver (with a count: a SUB) */
  BSH_SUB,        /* answers a container of the receiver's elements */
  BSH_STORE_LAST, /* stores its last argument among the receiver's elements */
  BSH_STORE_ALL,  /* stores every argument among them */
  BSH_STORE_TAIL, /* stores every argument but the first (insert, fill) */
  BSH_MERGE,      /* stores the elements of its container arguments; answers
                     the receiver or a container of both */
  BSH_ARGS,       /* answers its one argument, or an Array of several (p) */
  BSH_LAST,       /* answers its last argument without retaining it */
  BSH_ARRAY_OF,   /* answers its Array argument, or an Array holding it (Array()) */
  BSH_FILL1,      /* writes into its second argument in place (IO#read(n, buf)) */
  BSH_FILL2,      /* writes into and answers its third argument (IO#pread) */
  BSH_PACK,       /* writes into and answers its buffer keyword, when given */
  /* the iterators' answers, BSH_ITER to BSH_ITER_THEN, stay together
     (iter_rows_check reads the run) */
  BSH_ITER,       /* block parameters bind elements; answers the receiver (each) */
  BSH_ITER_SEL,   /* block parameters bind elements; answers a container of
                     some of them (select, sort_by) */
  BSH_ITER_MAP,   /* block parameters bind elements; answers a new container
                     of the block's values (map) */
  BSH_ITER_MAP_BANG, /* the same, keeping the values in the receiver (map!) */
  BSH_ITER_SUB,   /* block parameters bind containers of elements (each_slice,
                     group_by's groups); answers containers of them */
  BSH_ITER_FIND,  /* block parameters bind elements; answers one of them */
  BSH_ITER_FRESH, /* block parameters bind fresh values (each_char, each_line) */
  BSH_ITER_FRESH_RECV, /* the same, answering the receiver (gsub!, sub!) */
  BSH_ITER_MEMO0, /* inject/reduce: parameter 0 the memo (argument 0), the
                     others elements; answers the memo or the block's value */
  BSH_ITER_MEMO1, /* each_with_object: parameter 1 the memo (argument 0) */
  BSH_ITER_SELF,  /* tap: parameter 0 the receiver; answers the receiver */
  BSH_ITER_THEN,  /* then: parameter 0 the receiver; answers the block's value */
  BSH_FETCH,      /* answers an element, or its last argument (fetch's default) */
  BSH_ELEM_N,     /* answers an element, or with a count a container of them
                     (first, last, pop, shift, sample) */
  BSH_CALL,       /* calls a proc or a Method with its arguments */
  BSH_METHOD_REF, /* makes a Method (or defines one) of the method its first
                     argument names: that method is called from anywhere */
  BSH_IVAR_GET,   /* answers the ivar its first argument names */
  BSH_IVAR_SET,   /* stores its second argument in the ivar its first names */
  BSH_EXEC,       /* runs its block with its arguments (instance_exec) and
                     answers the block's value */
  BSH_NEW,        /* constructs: its arguments go to initialize */
  BSH_FLATTEN,    /* answers a container of the receiver's elements and of
                     its nested containers' elements, at any depth (flatten) */
  /* the constructors (BOP_CLASS_NEW): */
  BSH_NEW_FILL,   /* a container of its second argument and of its block's
                     values (Array.new(n, s), Array.new(n) { }); also holds the
                     elements of an Array first argument (Array.new(a)) */
  BSH_NEW_DEFAULT, /* a container of its default argument and of its block's
                     values; the block is handed the container and each key a
                     lookup asks for (Hash.new) */
  BSH_NEW_YIELDER, /* a container of what its block hands its first parameter
                     (Enumerator.new's yielder) */
  BSH_NEW_FIELDS, /* a container of its Hash argument's values (OpenStruct.new) */
  BSH_SUM,        /* the initializer, receiver elements and block values can
                     contribute to the answer; the block takes elements */
  BSH_FILL,       /* fill stores arguments, or its block's values */
  BSH_QUERY,      /* an element query: a bare Enumerator retains the receiver */
  BSH_SUBST,      /* a String substitution yields its pattern, returns a fresh String */
  BSH_SUBST_BANG, /* the same, answering the receiver */
  BSH_LINE,       /* line iteration may yield the receiver for a nil separator */
  BSH_BLOCK,      /* answers its block's value; yields a fresh value */
  BSH_EMPTY_SELF, /* answers an empty receiver itself, otherwise a new String */
  BSH_UNKNOWN     /* a mixed identity contract, conservatively untracked */
} BopShare;

/* The BSH_* of `name` on receiver family fam (TY_STRING, BOP_ANY_ARRAY,
   BOP_ANY_HASH, TY_IO, BOP_KERNEL, BOP_ANY_RECV, or a scalar kind), the
   family's default row's when the name has none, or 0 when the family has
   no default either. */
int bop_share(TyKind fam, const char *name);
int builtin_ops_share_check(void);
/* Exact name lookup, including iterator contracts. */
int bop_share_named(TyKind fam, const char *name);
/* The share row of a call with no receiver of `name` (BOP_KERNEL's), where
   builtin_only says the compiler made the call: a name whose lowering row is
   the compiler's own (BOPF_INTERNAL) answers only such a call, as
   cplan_kernel_row gives it the row; the program's own call of the name
   reaches no builtin, 0. */
/* The distinct share kinds of `name` across Object's row and the String,
   Array and Hash rows, whichever of those the receiver turns out to be:
   written to out[0..max), their count answered, 0 when no row names it. */
int bop_share_kinds(const char *name, int *out, int max);
/* Hand and iterator contracts only: generated observations cover typed receivers. */

/* ---- What a builtin iterator yields to its block, and answers (#6765) ----
   One row per receiver family, name and run of argument counts: where each
   value a step hands the block comes from, and what the call answers.
   The readers are bop_share (the BSH_ITER_* contracts), the block-shape desugar
   (iter_shape_count) and ty_block_yield, which the forwarded-&callable
   desugar and the boxed-element widening (analyze_pass.c
   widen_boxed_elem_sources) ask. See iter_rows for the receiver families. */
typedef enum {
  YS_NONE,
  YS_ELEM,      /* an element of the receiver */
  YS_PAIR_KEY,  /* a Hash's key: the frozen copy it stored of a String */
  YS_PAIR_VAL,  /* a Hash's value */
  YS_PAIR,      /* a Hash's [key, value] pair, as one value */
  YS_SUB,       /* a run of the receiver's elements (each_slice, combination) */
  YS_TUPLE,     /* a tuple of an element and the arguments' (zip, product) */
  YS_FRESH,     /* a new String each step (each_char, a gsub match) */
  YS_NUM,       /* a number the step computes (times, step, each_byte) */
  YS_INDEX,     /* an element's index */
  YS_MEMO,      /* the accumulator (inject, each_with_object) */
  YS_RECV,      /* the receiver itself (tap, then) */
  YS_ARG0       /* the first argument (catch's tag) */
} IterYield;
typedef enum {
  IA_RECV,              /* the receiver (or nil, for a bang that changed nothing) */
  IA_SOME,              /* a new container of some of the elements (select, sort) */
  IA_ONE,               /* one of the elements (find, min_by) */
  IA_BLOCKVALS,         /* a new container of the block's values (map) */
  IA_BLOCKVALS_INPLACE, /* the receiver, holding the block's values (map!) */
  IA_BLOCKVAL,          /* the block's value (then) */
  IA_MEMO,              /* the accumulator */
  IA_GROUPS,            /* a Hash of containers of the elements (group_by) */
  IA_PARTS,             /* containers of the elements (partition, minmax) */
  IA_FRESH,             /* a new String (gsub) */
  IA_OTHER              /* a value the call computes (count, any?) or nil */
} IterAnswer;
/* Legacy coverage, to be cleared: today's readers do not all read every row
   (builtin_ops.c lists the gaps at the table). A PR that closes a gap clears
   its bit, with a test for the C it changes. */
#define IRF_GAP_SHARE     1   /* bop_share skips this iterator row */
#define IRF_GAP_SHAPE     2   /* the block-shape desugar does not read it */
#define IRF_GAP_FWD       4   /* ty_block_yield does not: the forwarded-
                                 &callable desugar, and the boxed-element
                                 widening, which asks it whether an Array
                                 iterator's first parameter is an element */
#define IRF_GAP_RUN_BOXED 8   /* the block-shape desugar types the run a step
                                 yields as a boxed Array, not the receiver's kind */
#define IRF_SHAPE_BOXED  16   /* the block-shape desugar reads the row on a
                                 boxed receiver too (of the Array and Hash
                                 rows, only these) */
#define IRF_PAIRS        32   /* the answer takes the block's values apart, as
                                 [key, value] pairs (to_h); with no block,
                                 the elements are those values */
/* How often an iterator runs its block (IterRow.runs): IR_ELEMS, the
   default, is read off the values a step yields (iter_row_runs): at most once
   per element, and not at all for some (uniq and sort_by! skip it for a short
   receiver, slice_before and slice_after return an enumerator that runs it
   when forced); the others are stated by their row. */
typedef enum {
  IR_ELEMS,      /* at most once per element of the receiver, when each value a step yields is one element's */
  IR_EACH,       /* exactly once per element of the receiver (each, map, each_with_index): a non-empty receiver runs it */
  IR_ONCE,       /* once, whatever the receiver is (tap, then, catch) */
  IR_COUNT_RECV, /* as many times as the receiver's value (Integer#times) */
  IR_MANY        /* a number of times the receiver's size does not tell (cycle, loop) */
} IterRuns;
/* Canonical Layer 1 iterator operation IDs stored on IterRow.op.
   Every row with the same method name carries the same IterOp (verified by
   iter_rows_check), giving O(1) dispatch without duplicating name tables. */
typedef enum {
  ITER_OP_NONE = 0,
  ITER_OP_EACH,
  ITER_OP_EACH_PAIR,
  ITER_OP_EACH_VALUE,
  ITER_OP_EACH_KEY,
  ITER_OP_EACH_WITH_INDEX,
  ITER_OP_REVERSE_EACH,
  ITER_OP_EACH_ENTRY,
  ITER_OP_EACH_SLICE,
  ITER_OP_EACH_CONS,
  ITER_OP_EACH_CHAR,
  ITER_OP_EACH_BYTE,
  ITER_OP_EACH_LINE,
  ITER_OP_EACH_GRAPHEME_CLUSTER,
  ITER_OP_EACH_CODEPOINT,
  ITER_OP_TAP,
  ITER_OP_SPLIT,
  ITER_OP_SCAN,
  ITER_OP_CHARS,
  ITER_OP_BYTES,
  ITER_OP_CODEPOINTS,
  ITER_OP_GRAPHEME_CLUSTERS,
  ITER_OP_STEP,
  ITER_OP_TIMES,
  ITER_OP_UPTO,
  ITER_OP_DOWNTO,
  ITER_OP_PERMUTATION,
  ITER_OP_COMBINATION,
  ITER_OP_REPEATED_PERMUTATION,
  ITER_OP_REPEATED_COMBINATION,
  ITER_OP_DELETE_IF,
  ITER_OP_REJECT_BANG,
  ITER_OP_TAKE_WHILE,
  ITER_OP_DROP_WHILE,
  ITER_OP_SUM,
  ITER_OP_COUNT,
  ITER_OP_ALL,
  ITER_OP_ANY,
  ITER_OP_NONE_Q,
  ITER_OP_ONE,
  ITER_OP_TO_H,
  ITER_OP_MAX
} IterOp;
typedef struct IterRow {
  TyKind fam;
  const char *name;
  signed char argc_min, argc_max;
  unsigned char nyield;     /* values per step */
  unsigned char yield[3];   /* IterYield per position */
  unsigned char answer;     /* IterAnswer */
  unsigned char flags;      /* IRF_* */
  unsigned char runs;       /* IterRuns */
  unsigned char op;         /* IterOp */
} IterRow;

/* The first row of family fam for `name` that takes argc arguments (any
   count when argc < 0) and carries none of the flags in `skip`, or NULL. */
const IterRow *iter_row(TyKind fam, const char *name, int argc, unsigned skip);
/* Has some receiver family a row for `name`: is it a builtin iterator,
   one that yields to its block before it answers? (The load-phase record
   asks it of a block whose receiver is not typed yet.) */
int iter_row_named(const char *name);
/* Canonical IterOp for iterator method `name` from iter_rows[] (O(1) hash
   lookup), or ITER_OP_NONE if `name` has no cataloged IterOp. */
IterOp iter_op_of_name(const char *name);
/* Does family fam's row for `name` take the block's values apart as
   [key, value] pairs (IRF_PAIRS: to_h)? */
int iter_row_pairs(TyKind fam, const char *name);
/* Does Object's builtin of `name` run its block before it answers, on
   any receiver: an any-receiver iterator row of a name Object's surface
   answers (tap, then, yield_self)? */
int object_iter_runs_now(const char *name);
/* The iterator row a call with a block reads on a receiver of kind rt:
   any receiver's (tap, then, each_with_object), else its family's (an
   Array's, a Hash's, a Range's, ...), or NULL. A call with no receiver is
   asked as kind BOP_KERNEL: Kernel's rows (catch, loop). */
const IterRow *iter_row_of(TyKind rt, const char *name, int argc);
/* What the row of `name` on a receiver of kind rt says of how often it runs
   its block: IR_EACH, IR_ONCE, IR_COUNT_RECV, IR_ELEMS for a row that steps
   at most once per element of its receiver (the record counts a literal's
   elements), else IR_MANY (also for a name with no row). */
IterRuns iter_row_runs(TyKind rt, const char *name, int argc);
/* The kind the value at position k of a step has, on a receiver of kind rt
   (TY_POLY: a boxed receiver, whose elements are boxed). */
TyKind iter_yield_kind(const IterRow *r, int k, TyKind rt);
/* The block-shape desugar's reading (analyze_desugar.c): how many values the
   builtin iterator `nm` yields its block per step (0: not one it handles),
   the kind a single yielded value has, and whether that value is a Hash's
   [key, value] pair. */
int iter_shape_count(TyKind rt, const char *nm, int argc, TyKind *elem, int *hash_pair);
/* --plan-check: the rows are well formed, no two rows of a family and name
   take the same argument count, and an explicit iterator contract
   overrides an eligible row with a different answer. Prints a
   "plan-check: iter-row-error" line per fault. */
void iter_rows_check(void);

/* Layer 1 Math module primitive IDs for plain float-returning Math.* calls. */
typedef enum {
  BMATH_NONE = 0,
  BMATH_SQRT, BMATH_SIN, BMATH_COS, BMATH_TAN,
  BMATH_ASIN, BMATH_ACOS, BMATH_ATAN,
  BMATH_SINH, BMATH_COSH, BMATH_TANH,
  BMATH_ASINH, BMATH_ACOSH, BMATH_ATANH,
  BMATH_EXP, BMATH_CBRT, BMATH_EXPM1, BMATH_LOG1P,
  BMATH_ERF, BMATH_ERFC, BMATH_GAMMA,
  BMATH_LOG, BMATH_LOG2, BMATH_LOG10,
  BMATH_ATAN2, BMATH_HYPOT, BMATH_LOG_BASE
} BopMathOp;

/* Single Layer 1 catalog for plain float-returning Math.* operations, shared
   by analyze_infer.c and call_plan.c. Pass argc < 0 to match any arity (type
   inference). */
BopMathOp bop_math_lookup(const char *name, int argc);
const char *bop_math_c_fn(BopMathOp op);
const char *bop_math_poly_c_fn(BopMathOp op);

/* Single Layer 1 catalog for Math::PI / Math::E constants. Returns the C macro
   expression (`"SP_FLT_PI"` / `"SP_FLT_E"`) when `name` is a built-in Math
   constant, or NULL otherwise. */
const char *bop_math_const_c_expr(const char *name);

/* The arithmetic operations on two plain numbers, once the kind the operation
   runs in is known: an Integer's in sp_int, a Float's in sp_float. */
typedef enum {
  BARITH_NONE = 0,
  BARITH_INT_ADD, BARITH_INT_SUB, BARITH_INT_MUL,
  BARITH_INT_DIV, BARITH_INT_MOD, BARITH_INT_POW,
  BARITH_FLOAT_ADD, BARITH_FLOAT_SUB, BARITH_FLOAT_MUL, BARITH_FLOAT_DIV,
  BARITH_FLOAT_MOD, BARITH_FLOAT_MOD_INT, BARITH_FLOAT_POW
} BopArithOp;

/* The operation of operator `op` run in kind `in` (TY_INT, TY_FLOAT) with a
   right operand of kind `rhs`, BARITH_NONE for any other kind or operator.
   Read by the binary operators, the op-assigns and the folds. */
BopArithOp bop_arith_lookup(TyKind in, TyKind rhs, const char *op);
/* The runtime function that runs it: an overflow check, Ruby's floored
   division and modulo, a power that raises for a Complex result. NULL for the
   four Float operations that are the C operator of the same name. */
const char *bop_arith_c_fn(BopArithOp op);

#endif
