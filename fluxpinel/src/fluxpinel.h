/* fluxpinel.h -- shared declarations of the Fluxpinel walker.

   Fluxpinel is one TU: main.c includes every other .c file (see fx_tu.c for
   why). This header holds the types that those files share. */

#ifndef FX_H
#define FX_H

#include "fx_tu.h"
#include "prism.h"

/* the members of the records are a part of the table of a kernel */
#ifndef FX_KERNEL
#undef FX_EXT_RECORD
#endif

struct FxClass;

/* What a method does when it is called. FX_M_BUILTIN is the builtin
   method of the name, which an entry carries for its visibility only
   (`private :first` in a reopened Array, `private_class_method :new`). */
typedef enum { FX_M_DEF, FX_M_READER, FX_M_WRITER, FX_M_FFI, FX_M_ENTRY, FX_M_EXTM, FX_M_PROC, FX_M_BUILTIN,
               FX_M_UNDEF } FxMethodKind;
/* FX_M_EXTM: a method of a class of the kernel, called by name through the
   table of --ext-class (sp_ext_send, host.c) */
/* FX_M_UNDEF: an undef of the name in this class; a lookup that reaches it
   stops with no method, so a method of a superclass stays hidden */

/* The visibility of a method, and the default of a scope for a def. */
enum { FX_VIS_PUBLIC, FX_VIS_PRIVATE, FX_VIS_PROTECTED };

/* Why a call missed, for the words of NoMethodError (fx_no_method). */
enum { FX_MISS_METHOD, FX_MISS_VCALL, FX_MISS_PRIVATE, FX_MISS_PROTECTED, FX_MISS_SUPER };

/* The class id and the slot of the last access of one ivar. An object of
   that class id keeps the ivar at that slot, because a slot never moves.
   A cls_id below FX_CLS_BASE (0 at the start) never hits (FX_IC_HIT). */
typedef struct {
  int cls_id;
  int slot;
} FxIvarCache;

/* The classes and modules around a place of the code, the innermost
   first: the lexical scopes of the place. A constant as a bare name comes
   from each of them. A node never changes, and it stays for the run:
   fx_nest answers one node for one pair of a class and the nodes around
   it. */
typedef struct FxNest {
  struct FxClass *klass;
  const struct FxNest *outer;   /* NULL: the top level is around */
} FxNest;

/* No symbol, in a field that holds one or none. The id 0 is a symbol: in
   the host build it is the first one of the kernel, often a method name. */
#define FX_NO_SYM ((sp_sym)-1)

typedef struct {
  sp_sym name;
  FxMethodKind kind;
  int vis;                    /* FX_VIS_* */
  const pm_def_node_t *def;   /* FX_M_DEF */
  const pm_node_t *at;        /* the node that ran when the method was made: whose code it is of (fx_mixes_compiled) */
  sp_sym ivar;                /* FX_M_READER / FX_M_WRITER: "@name" */
  FxIvarCache ic;             /* FX_M_READER / FX_M_WRITER: the slot of ivar */
  struct FxClass *owner;    /* the class or module that defines it */
  struct FxClass *lexical;  /* FX_M_DEF: the cref where the def is written, for
                                 the constants of the body; NULL for owner */
  const FxNest *nest;       /* FX_M_DEF: the lexical scopes where the def is
                                 written; NULL for those of lexical (fx_frame_nest) */
  int matches;                /* whether the body can set $~: 0 not known yet, 1 no, 2 yes */
  unsigned gvar_gen;          /* fx_gvar_alias_gen when matches was computed */
  struct FxFfi *ffi;        /* FX_M_FFI: what ffi_func and its kin declared */
  int entry;                  /* FX_M_ENTRY: the row of fx_kernel_entries (host.c). FX_M_EXTM: 1 + the class id of
                                 the kernel for a builtin module that it opens again, else 0 */
  int argc;                   /* FX_M_EXTM: the arity of the row of the table */
  void *proc;                 /* FX_M_PROC: the FxProc of define_method; L.procs roots it */
  sp_sym builtin;             /* FX_M_BUILTIN: the builtin method that the entry calls
                                 (an alias of one); FX_NO_SYM for the method of its own name */
  const struct FxClass *home; /* an alias of a method of another class, or its copy with another visibility:
                                 the class that has it */
  uint8_t home_single;        /* it is in the singleton class of home */
  sp_sym orig;                /* an alias: the name of the method it copies
                                 (Method#original_name); FX_NO_SYM for a method of its own name */
  unsigned char single;       /* a class method of owner: its entry in the ancestors
                                 is that of the singleton class of owner. An alias
                                 keeps the answer of the method it copies. */
  unsigned char data_to_h;    /* an alias of to_h of a Data: FX_DATA_TO_H_ENUM when
                                 the class included Enumerable when the alias was
                                 made, FX_DATA_TO_H_DATA when it did not; 0 otherwise */
  unsigned char bound_mod;    /* FX_M_BUILTIN from a builtin module: FX_BOUND_ENUM calls fx_enum_core_of with
                                 bound=1, FX_BOUND_CMP is Comparable#== (fx_comparable_eq); 0 otherwise */
  sp_MethodDef defn;          /* the definition, which an alias shares: two Methods with one
                                 id are ==, in the interpreter and as Hash keys of the runtime */
} FxMethod;

#define FX_DATA_TO_H_DATA 1
#define FX_DATA_TO_H_ENUM 2
#define FX_BOUND_ENUM 1
#define FX_BOUND_CMP 2

typedef struct {
  FxMethod **items;
  int n, cap;
} FxMethodTable;

typedef struct {
  sp_sym name;
  sp_RbVal value;         /* marked by the globals hook */
  const char *autoload;   /* the file that defines it, until a read loads it */
  struct FxLoading *loading;   /* while the file of the autoload runs, else NULL */
  const pm_node_t *at;    /* the node that ran when the constant was made, or NULL
                             (Module#const_source_location) */
  uint8_t internal;       /* preloaded runtime constant: loads without Ruby Kernel#require,
                             and stays marked once its file defines it */
  uint8_t priv;           /* private_constant */
  uint8_t provided;       /* the feature was provided when the autoload was set: a module of the name is a new one */
} FxConst;

/* An autoload whose file runs. The loading fiber holds lock, and reads the
   constant that the file defines here; for another thread the autoload is
   still pending until the file has run. */
typedef struct FxLoading {
  struct FxLoading *next;
  struct FxClass *of;         /* the class or module of the constant */
  sp_mutex *lock;
  unsigned long long fiber;   /* the loading one (fx_load_mine) */
  const char *path;           /* the autoload's path, for the loading fiber */
  char *real;                 /* the file that its require found, NULL until then */
  uint8_t defined;
  uint8_t again;              /* autoload was called again with the path: none for autoload? */
  uint8_t copied;             /* a dup or clone copied this loading entry */
  FxConst c;
} FxLoading;

/* One place in the ancestors of a class or a module. The entries of a
   class are a list: the class, the modules that it prepends, the class
   again as the entry with its methods (its origin, there only once it
   prepends a module), and the modules that it includes. The list of a
   class goes on with that of its superclass (fx_entry_up).

   An include or a prepend puts the entries of the module in the list at
   that time, and an entry then keeps its place, as an iclass of CRuby
   does. So a module can be in the ancestors two times, and a super goes
   on from the entry where its method was found. */
typedef struct FxEntry {
  struct FxClass *mod;      /* the class or module that the entry stands for */
  struct FxEntry *next;     /* the next entry of the same holder; NULL at the end */
  struct FxEntry *origin;   /* the entry with the methods of mod: the entry
                                 itself, or the one after the modules that mod
                                 prepends */
  struct FxClass *holder;   /* the class or module whose list has the entry */
  unsigned born;              /* fx_methods_gen when the entry was made: a frame
                                 of an older lookup did not see it (fx_find_super) */
  unsigned char bare;         /* the entry before the prepended modules of mod: it
                                 has no method and is not among the ancestors */
  unsigned char is_origin;    /* an entry that the origin of another one names */
} FxEntry;

/* A class or a module. A builtin class (Integer, Object, ...) gets one
   too, on first use, so that a program can reopen it and so that constant
   lookup and is_a? see one hierarchy. */
typedef struct FxClass {
  sp_int cls_id;                    /* the runtime id: builtin < 0, Fluxpinel >= FX_CLS_BASE */
  sp_int inst_id;                   /* the id that an instance carries: cls_id for a Fluxpinel
                                       class; an alias >= FX_CLS_BASE for Object */
  const char *name;                 /* "A::B" */
  int is_module;
  int by_program;                   /* a class or module statement, or Class.new and its kin, of the program made it */
  struct FxClass *super;          /* NULL for BasicObject and for a module */
  struct FxClass *lexical;        /* the class or module around the first body: the
                                       lexical scope of a frame that has no nest of
                                       its own (fx_frame_nest) */
  const FxNest **nests;           /* the nodes of fx_nest with this class */
  int nnests, nests_cap;
  FxMethodTable methods;          /* instance methods */
  FxMethodTable smethods;         /* singleton methods (class methods) */
  struct FxEntry *chain;          /* the first entry of the class: the ancestors
                                       (fx_anc_first) and the method lookup */
  struct FxEntry **uses;          /* a module: its entries in the lists of the
                                       classes and modules that have it, for an
                                       include or a prepend into it afterwards */
  int nuses, uses_cap;
  FxConst *consts;
  int nconsts, consts_cap;
  FxConst *cvars;                   /* the class variables (@@x) of this class */
  int ncvars, cvars_cap;
  sp_RbVal ivar_obj;               /* the object holding class instance variables */
  sp_sym *ivars;                    /* the slot names of an instance */
  int nivars, ivars_cap;
  int qkind;                        /* 0 not known yet, 1 no runtime class to hold among the ancestors, else
                                       the kind of a subclass of one (fx_queue_kind) */
  int tmpname;                      /* anon, and set_temporary_name or a constant of an
                                       anonymous module gave it the name */
  int name_walk;                    /* the fx_name_nested walk that renamed it last */
  char mask_key[24];                /* a class of the program's key of a
                                       Thread.handle_interrupt mask (fx_class_key) */
  const char **old_names;           /* the names it had before name, which an exception
                                       built under one carries (fx_class_named_any) */
  int nold_names;
  int anon;                         /* made by Class.new or Struct.new and not yet
                                       assigned to a constant: name is "#<Class:0x...>" */
  int record;                       /* a class that Struct.new or Data.define made:
                                       FX_REC_STRUCT or FX_REC_DATA, else 0 */
  int keyword_init;                 /* Struct keyword_init: 1 true, -1 false, 0 nil */
  int frozen;                       /* the class value is frozen (C.freeze) */
  int copying;                      /* 1 while fx_class_copy populates the copy: each_object and subclasses skip it */
  sp_sym *members;                  /* the members of a record class */
  int nmembers;
  const void *ext_rec;              /* a Struct or a Data class of the kernel: its
                                       sp_ext_record (host.c), with members and nmembers
                                       above. record stays 0: an object of it is no
                                       FxObject, and new is the kernel's */
  int kernel_box;                   /* the id that boxes an instance of a class of the kernel under Array, Hash,
                                       String, Range or Time; 0 until one is seen (fx_hook_bsub_cls) */
  int native;                       /* a native class of a package (native_struct) or its
                                       subclass: an instance is a C struct of the package,
                                       not a FxObject, and keeps its ivars in sp_bivar */
  int native_sub;                   /* native_subclass: the class may be subclassed in Ruby */
  void *native_ctor;                /* the native_new binding (an FxFfi) the class registered, which allocate uses
                                       whatever the program does with the public new */
  struct FxClass *refined;        /* a refinement (refine C in a module): the class
                                       C that it refines; super is C */
  struct FxClass **refines;       /* a module: its refinements, in refine order */
  int nrefines, refines_cap;
  int singleton;                    /* a singleton class, of an object or of a class */
  struct FxClass *attached;       /* the singleton class of a class M (fx_meta_of): M,
                                       whose smethods are the methods of this class */
  struct FxClass *meta;           /* the singleton class of this class, once asked */
  struct FxClass *mod_class;      /* for an instance of a Module subclass: its class; NULL otherwise */
  struct FxClass *wrapof;         /* the singleton class of the self of a wrapped load: its wrap module */
} FxClass;

#define FX_REC_STRUCT 1
#define FX_REC_DATA 2

/* An instance of a Fluxpinel class. It starts like a spinel object (cls_id
   first), so the runtime reads its class id as it reads an AOT object's. */
typedef struct {
  sp_int cls_id;
  sp_PolyArray *iv;        /* slot i holds the ivar cls->ivars[i] */
  sp_IntArray *iv_order;   /* slot indices in insertion order when it differs from 0..len-1 */
} FxObject;

/* The slot of an ivar that remove_instance_variable took: a nil whose class
   id says so, since the objects of a class share its slots. A read answers
   nil for it; instance_variables, instance_variable_defined?, inspect and
   Marshal pass it over. */
#define FX_IVAR_GONE 1
static inline int fx_ivar_gone(sp_RbVal v) { return v.tag == SP_TAG_NIL && v.cls_id == FX_IVAR_GONE; }

/* a separator of the segments of a path: "\" too on Windows */
#ifdef _WIN32
#define FX_IS_DIR_SEP(c) ((c) == '/' || (c) == '\\')
#else
#define FX_IS_DIR_SEP(c) ((c) == '/')
#endif

/* The length of the root of an absolute path: 1 for "/"; 0 for a relative
   path. On Windows, the roots of the runtime's File.expand_path (a
   drive's "C:/", a share's "//server/share/", see sp_file_path_root_len),
   and 1 for "\" too (the root of the current drive). */
static inline size_t fx_path_root_len(const char *p) {
#ifdef _WIN32
  size_t n = sp_file_path_root_len(p);
  return n ? n : p[0] == '\\';
#else
  return p[0] == '/';
#endif
}
#define fx_path_abs(p) (fx_path_root_len(p) > 0)
/* The length of a root (rl, from fx_path_root_len) as a path that is only
   the root spells it: "//server/share" with no separator after it, as
   File.expand_path does. */
static inline size_t fx_path_root_shown(const char *p, size_t rl) {
#ifdef _WIN32
  return sp_file_path_root_shown(p, rl);
#else
  (void)p;
  return rl;
#endif
}

/* "./x" or "../x": a path from the working directory, which a require
   does not look for in $LOAD_PATH. ".\x" and "..\x" too on Windows, as in
   CRuby. */
static inline int fx_path_explicit_rel(const char *p) {
  return p[0] == '.' && (FX_IS_DIR_SEP(p[1]) || (p[1] == '.' && FX_IS_DIR_SEP(p[2])));
}

/* The separator of a list of paths (RUBYLIB, GEM_PATH, PATH and the lists
   of the build): File::PATH_SEPARATOR, ";" on Windows, where ":" is in a
   drive path. */
#ifdef _WIN32
#define FX_PATH_SEP ';'
#define FX_PATH_SEP_S ";"
#else
#define FX_PATH_SEP ':'
#define FX_PATH_SEP_S ":"
#endif

struct FxFrame;

/* The frames of one fiber that are live, outermost first, by serial. Each
   fiber that runs walker code has its own, since fibers interleave their
   frames. A stack is never freed: a block may still name it. */
/* What a backtrace says of a frame (fx_bt_build). The frames live on the
   C stack, which a raise unwinds before a handler can read them, so each
   frame stack keeps one of these per depth, on the heap. */
enum { FX_TR_TOP, FX_TR_METHOD, FX_TR_BLOCK, FX_TR_CLASS, FX_TR_MODULE, FX_TR_SCLASS, FX_TR_BUILTIN };
typedef struct {
  const pm_node_t *at;            /* the statement or call under evaluation */
  const pm_node_t *body;          /* the def or block node, for a frame before its
                                     first statement */
  const FxMethod *method;         /* a method frame, or the method of a block */
  const char *cls;                /* a class or module body: its name; a builtin
                                     method: the builtin class of its receiver */
  const char *bname;              /* a builtin method: its name */
  uint8_t kind;                   /* FX_TR_* */
  uint8_t singleton;              /* the method runs on a class: "A.m", not "A#m" */
  uint8_t levels;                 /* a block: how many blocks deep in its method */
  uint8_t scope;                  /* a block: the kind of the frame around its blocks
                                     (FX_TR_CLASS with the name in cls, ...) */
  uint64_t call;                  /* the serial of the call of the frame that has a
                                     block literal now (FxBlock.call); 0 for none */
} FxTrace;

/* a Time <=> b that asked b <=> Time, innermost first (fx_time_invcmp) */
typedef struct FxInvCmp { const void *a, *b; struct FxInvCmp *prev; } FxInvCmp;

typedef struct FxFrameStack {
  const void *fiber;              /* the sp_Fiber that runs these frames */
  uint64_t *serial;
  FxTrace *tr;                    /* by depth, with serial */
  int depth, cap;
  int bop_depth, bop_answered;    /* the shadow trace of fx_builtin_call */
  FxInvCmp *invcmp;
  const void *plain[2];           /* the receiver and the argument that a super operator reads as plain values */
  int in_bt_raise;                /* a raise runs the backtrace or set_backtrace of the program (fx_bt_raise) */
  int sig_held;                   /* and holds signals for it (fx_sig_hold) */
  int in_tp;                       /* trace.c: suppress events inside the hook */
  int deferred;                   /* and holds a Thread#raise or a kill (fx_defer_hold) */
  int mm_why;                     /* the current fiber's last miss (FX_MISS_*) */
  int asking;                     /* a to_path of $LOAD_PATH runs (fx_load_path_as) */
  const FxClass *const_private_ref; /* scope whose const_missing runs for a private constant */
} FxFrameStack;

/* A block that a call passes: a block literal, a lambda, `&:sym` or the
   block of a Proc. A block literal lives in the C frame of its call. */
typedef struct FxBlock {
  const pm_node_t *node;          /* a block or a lambda node; NULL for &:sym */
  struct FxFrame *home;         /* the frame where the block was written */
  uint64_t serial;                /* home->serial then */
  FxFrameStack *fs;             /* the frame stack of home */
  const struct FxBlock *site;   /* the call that break leaves; NULL for none */
  uint64_t call;                  /* the serial of that call; the call runs while
                                     fs->tr[depth].call == call */
  int depth;                      /* home->depth; the home is live while
                                     fs->serial[depth] == serial */
  int lambda;
  struct sp_re_home_box *re_home; /* sp_re_home() where the block was written ($~) */
  void *proc;                     /* the FxProc that carries the block, or NULL */
  /* a block of C: a yield calls cfn(ctx, argc, argv). It stops the call
     that it was given to with fx_cblock_stop. */
  sp_RbVal (*cfn)(void *ctx, int argc, sp_RbVal *argv);
  union {
    void *ctx;                    /* cfn is set */
    sp_sym sym;                   /* &:sym, with no cfn or node */
  };
} FxBlock;

/* A Proc value. It starts with a spinel sp_Proc, so that the runtime reads
   the fields that it knows (lambda?, frozen?). Fluxpinel answers a call of
   a Proc in a script itself. The runtime and native code call the Proc
   through fn, which comes back into the walker (fx_proc_fn of walk.c). */
typedef struct {
  sp_Proc p;
  FxBlock b;
} FxProc;

/* A Method value (obj.method(:name)), or an UnboundMethod
   (Mod.instance_method(:name), Method#unbind) when bm.unbound is set. It
   starts with a spinel sp_BoundMethod, so that the runtime hashes and
   compares it by the receiver and the definition (or the name of a
   builtin method), as a Hash key needs, and
   names its class. Its fn is 0: Fluxpinel answers every call. m is the
   method of the program that the name found, or NULL for a builtin
   method, which a call sends by name. */
typedef struct {
  sp_BoundMethod bm;
  sp_RbVal recv;          /* nil when unbound */
  const FxMethod *m;
  const struct FxEntry *at; /* the entry of the ancestors where method() found m:
                               a super in m goes on after it; NULL for none */
  sp_sym name;
  const FxClass *klass;   /* unbound: the class or module that gave it */
  const FxClass *bowner;  /* a builtin method: the owner that the lookup found when the value was made, or NULL */
  int sing;               /* a class method of klass (def self.name): only klass and its subclasses take it */
  unsigned char waiter_pid; /* unbound Method#unbind of a Process.detach waiter's #pid */
  int own_init;       /* an initialize that CRuby has below the owner found here (fx_init_below) */
  FxProc *proc;           /* the Proc of to_proc and of `&m`, made at the first */
} FxMethodValue;

/* The local variables and the context of one scope: the program, a class
   body, a method call or a block call. locals[i] holds the variable
   names->ids[i]; each slot is a GC root. */
typedef struct FxFrame {
  sp_RbVal *locals;
  const pm_constant_id_list_t *names;
  sp_RbVal self;              /* rooted by the caller */
  FxClass *cref;            /* the lexical class: def target and constant scope */
  const FxNest *nest;       /* the lexical scopes, cref first: the scopes of a
                                 bare constant, of a class variable and of
                                 Module.nesting. NULL: the top level for a cref
                                 of Object, else the scopes that the classes
                                 keep (fx_frame_nest) */
  FxClass *definee;         /* the def target when it is not cref: the class of
                                 class_eval or instance_eval; NULL for cref */
  const FxMethod *method;   /* the running method, for super; NULL outside one */
  const FxEntry *entry;     /* the entry of the ancestors where a super found
                                 the method; NULL for a method of a call, whose
                                 entry is the first one of its owner that was
                                 there at the call (gen) */
  struct FxFrame *parent;   /* a block frame: the frame of the enclosing scope */
  const FxBlock *block;     /* the block of the method, for yield; NULL for none */
  sp_RbVal *it;               /* the slot of `it` (a rooted slot after the locals) */
  sp_RbVal *anon;             /* [0]: anonymous *rest, [1]: anonymous **kwrest, also
                                 what `...` takes (rooted slots after `it`) */
  uint64_t serial;            /* unique to this frame, for FxBlock.serial */
  int depth;                  /* the index of this frame in its frame stack */
  unsigned gen;               /* fx_methods_gen at the call of the method */
  FxFrameStack *fs;         /* the frame stack of the fiber that runs it */
  uint64_t flips;             /* the flip-flops that are on, in the frame of a method or of an eval (fx_flip_flop) */
  struct FxEnv *env;        /* a frame on the C stack: its heap copy, once a
                                 Proc keeps it; a GC root */
  const pm_node_t *body;      /* a class body frame: the body node, whose end
                                 ends a `using` in it; NULL otherwise */
  /* the scope that the label of a block written here tells, also after this frame has ended */
  const FxMethod *bt_method;
  const char *bt_cls;
  uint8_t singleton_defs;     /* 1: inside class << self; 2: after module_function;
                                 3: instance_eval of an object, whose singleton
                                 methods Fluxpinel does not model; 4: instance_eval
                                 of a class, where only a def is a class method */
  uint8_t vis;                /* the default visibility of a def here (FX_VIS_*): a
                                 block frame uses that of its scope (fx_vis_frame) */
  uint8_t vis_scope;          /* a block frame with a scope of its own: a class
                                 body of Class.new, or a define_method body */
  uint8_t lambda;             /* a lambda frame: return leaves it */
  uint8_t heap;               /* the frame of a FxEnv */
  uint8_t eval_top;           /* the first frame of an eval, which has its own flip-flops */
  uint8_t extra_slots;        /* the heap copy needs it or the anonymous parameters */
  uint8_t bt_scope, bt_single, bt_levels;
} FxFrame;

/* A frame that a Proc keeps, on the heap, since the Proc can outlive the
   scope. The frame on the C stack moves its slots here when the first Proc
   takes it, and runs on with them, so both see one set of variables. */
typedef struct FxEnv {
  FxFrame frame;            /* first: a pointer to the frame is one to the env */
  FxFrame *stack;           /* the frame on the C stack; valid while that is live */
  size_t nslots;
  sp_RbVal slots[];           /* the locals, then optional slots for `it` and forwarding */
} FxEnv;

/* A pending jump out of the statement under evaluation. A break in a
   block becomes FX_CTL_BREAK_BLOCK at the block boundary; it ends the
   call that passed the block (L.ctl_target). A return ends the frame
   L.ctl_target. A redo runs the body of the loop or the block again. */
typedef enum {
  FX_CTL_NONE, FX_CTL_RETURN, FX_CTL_BREAK, FX_CTL_NEXT, FX_CTL_BREAK_BLOCK, FX_CTL_RETRY, FX_CTL_REDO
} FxCtl;

/* A source file that Fluxpinel parsed: the main program or a file that
   require_relative loaded. Its AST and its bytes live until the end, since
   methods keep its nodes. */
typedef struct FxSource {
  const char *path;          /* as given for the main program; real path otherwise */
  const char *real;          /* the real path, by which a file loads once */
  const uint8_t *start, *end;   /* the bytes, to find the file of a node */
  pm_newline_list_t newline_list;
  const pm_encoding_t *encoding;
  int32_t start_line;
  uint8_t warned;             /* a cached eval would skip the warnings */
  pm_node_t *root;
  uint8_t of_kernel;         /* its defs are the kernel's own (fx_redefines_compiled): 1 a text the kernel
                                handed over with Fluxpinel.eval_with, 2 a file the kernel was compiled
                                from, 3 neither, 0 not asked yet */
  uint8_t file;              /* the text is a file's: an error in it has the mark under its
                                source (fx_mark_text), as error_highlight reads a file back */
  struct FxSource *running_next;
  sp_mutex *lock;            /* held by the fiber whose require runs the file, else NULL */
  unsigned long long fiber;  /* that fiber, while lock is set (fx_load_mine) */
  uint8_t loaded;            /* 1: a require runs it now; 2: a require ran it, and it is loaded
                                while $LOADED_FEATURES names its real path (fx_source_held).
                                3: a library CRuby has before the program, loaded while the list
                                was frozen. A file that raised is not loaded. */
  struct {                   /* the refinements that `using` made active in this
                                file, newest last: a call at a byte in
                                [from, to) sees r */
    FxClass *r;
    const uint8_t *from, *to;
  } *using;
  int nusing, using_cap;
} FxSource;

/* One source in the chain of a page of the source index (walk.c). */
typedef struct FxSrcLink {
  FxSource *s;
  struct FxSrcLink *next;
} FxSrcLink;

/* The record of a prism node in the side table (docs/side-table.md). A
   node kind that keeps fields adds its struct to the union. Only the case
   of the walker for that kind reads or writes the field, so the case
   makes sure of the kind. */
/* The record of a call node: the shape of its arguments, and the method
   that the last call on an object of the program found. */
typedef struct {
  uint8_t ready;    /* dyn and fwd are set */
  uint8_t dyn;      /* fx_args_dynamic of the arguments */
  uint8_t fwd;      /* fx_has_forwarding of the arguments */
  int cls_id;       /* the class id of the last object of the program that
                       the call took as its receiver or self */
  int no_using;     /* L.nusing when no refinement was active at the call:
                       the call skips the refinements while L.nusing is
                       the same; 0 never hits */
  unsigned gen;     /* fx_methods_gen of the lookup; 0 never hits */
  FxMethod *m;      /* the method of cls_id, or NULL */
} FxCallCache;

typedef struct {
  union {
    int gvar;           /* global slot plus one, zero unknown, negative for special names */
    FxIvarCache ivar;   /* a node of @x: read, write, op-write, target */
    FxCallCache call;   /* a call node */
    struct { sp_sym id; uint8_t known; } symbol;   /* a literal Symbol */
    uint32_t local;     /* local slot plus one, zero until first use */
    uint8_t param_slots; /* method parameters: 0 unknown, 1 in order, 2 general binding */
    uint8_t mw;         /* a node of a multiple assignment or of a nested target
                           (fx_mw_split) */
    struct {
      uint8_t re_touch;  /* a block or a lambda (fx_re_block_touches): 0 until classified by re.c */
      uint8_t r2k;       /* ruby2_keywords, shared by methods of the same def or block */
    };
  };
} FxSide;

/* The side table is a list of chunks of FX_SIDE_CHUNK records, so that a
   record never moves when the table grows. The first access to a record
   allocates the chunk containing it. */
#define FX_SIDE_BITS 5
#define FX_SIDE_CHUNK ((uint32_t)1 << FX_SIDE_BITS)

typedef struct {
  const char *path;
  char **args;           /* the arguments after the path, for ARGV */
  int nargs;
  pm_constant_pool_t pool;   /* the constants of every file: a node's
                                constant id indexes this one pool */
  FxSource **sources;      /* the parsed files; sources[0] is the main one */
  FxSource *running;       /* files with a require lock */
  int nsources, sources_cap;
  struct {                 /* the sources by the pages of their bytes (fx_source_of, walk.c) */
    uintptr_t *pages;      /* page number + 1 of each slot; 0 for an empty one */
    struct FxSrcLink **chains;   /* the sources with bytes in the page of the slot */
    size_t cap, n;
  } srcidx;
  uint32_t node_ids;     /* the last node id of all parses: each parse
                            continues the count of the one before */
  FxSide **side;         /* the side table: chunk i holds the records of the
                            node ids from i << FX_SIDE_BITS, or is NULL */
  uint32_t side_chunks;  /* the length of side */
  FxClass **classes;   /* Fluxpinel classes; classes[i] has cls_id FX_CLS_BASE + i */
  int nclasses, classes_cap;
  FxClass **builtins;  /* builtin classes made so far */
  int nbuiltins, builtins_cap;
  FxClass *object;     /* Object: top-level def and constants go here */
  sp_RbVal main;         /* the top-level self; a GC root */
  FxCtl ctl;
  sp_RbVal ctl_val;      /* the value that the jump carries; a GC root */
  sp_RbVal popens;       /* IO.popen: the pid of each open child by its IO, a Hash or nil; a GC root (global.c) */
  const void *ctl_target;   /* FX_CTL_RETURN: a FxFrame; FX_CTL_BREAK_BLOCK: a FxBlock */
  uint64_t serial;       /* the last FxFrame.serial */
  const void *kwhash;    /* the Hash that a call passes as keywords (`m(a: 1)`), so
                            that a Hash literal in the last place stays positional */
  const void *kwnone;    /* an empty Hash of a class of the script that the call gives as `**h` alone:
                            it is no argument, and a `**k` of the callee is of its class. The caller
                            keeps it after its last argument (FX_ARGS_DYN) */
  int vcall;             /* the next fx_call_self is a bare name (`foo`), whose
                            miss is a NameError */
  FxFrameStack *fs;    /* the frame stack of the running fiber. A frame pops
                            its entry when it ends; a rescue cuts the entries of
                            the frames that a raise unwound */
  FxFrameStack *main_fs;   /* the stack of the frames of a root fiber */
  const char *bt_keep; /* a raise by name is raised again: its next landing keeps bt. The runtime can take
                          the raise with no landing, so this is the class name, to tell a later raise by */
  sp_StrArray *bt;     /* the backtrace of a raise by name that landed, for the
                          exception object that fx_caught_obj makes */
  sp_RbVal bt_locs;    /* and its Thread::Backtrace::Location array */
  const pm_node_t *bt_node;   /* and the node of its raise, for the mark of a NameError */
  struct { const void *fiber; FxFrameStack *fs; } *fstacks;   /* by fiber */
  int nfstacks, fstacks_cap;
  FxConst *globals;    /* the global variables that the program assigned;
                            marked by the mark hook */
  int nglobals, globals_cap;
  struct { sp_sym from, to; } *gvar_aliases;   /* alias $from $to: to is the name an
                                                   alias stands for (fx_gvar_canon) */
  int ngvar_aliases, gvar_aliases_cap;
  void **procs;          /* the FxProc of each define_method, also of a method
                            that a later definition replaced, as a call of it
                            can still run; marked by the mark hook */
  int nprocs, procs_cap;
  int nusing;            /* the refinements active in all files: zero means no
                            call looks for one */
  int nundefs;           /* the undef entries of all tables: zero means no call
                            looks for one */
} Fluxpinel;

static Fluxpinel L;

/* A frozen String of the bytes s, in a handle of its own: the value of a
   call that answers a frozen String in CRuby (defined?, ENV[], the
   subject of a MatchData). The handle is new, so the freeze reaches no
   String that the program holds. NULL is nil. */
static inline sp_RbVal fx_box_str_frozen(const char *s) {
  sp_RbVal v = sp_box_str_fresh(s);
  if (v.tag == SP_TAG_OBJ && v.v.p) sp_String_freeze((sp_String *)v.v.p);
  return v;
}

/* $LOAD_PATH as the program has it, with the state that tells whether it and
   the list of the runtime can differ (global.c). key is own, or an address
   that no value has until the program reads the variable. */
typedef struct { const void *data; sp_int len; int32_t frozen; } FxListShape;
static struct {
  const void *key;
  sp_PolyArray *own;
  sp_PolyArray *from;             /* the entries of the two as they were last brought */
  sp_StrArray *seen;              /* together, own's and the runtime's, */
  FxListShape own_was, raw_was;   /* and the shapes */
  char touched;                   /* the program has used own since */
  char stale;                     /* compiled code has run since */
  char loose;                     /* an Enumerator that can change own was made */
  const FxFrameStack *in;         /* a method that changes own as its block runs */
  const char *in_at;              /* (its thread or fiber, and its C frame), or NULL */
} fx_lp = { .key = &fx_lp };
static SP_COLD SP_NOINLINE void fx_load_path_touch(void);

/* The bytes of a String into an Array of Strings. The Array of the runtime
   takes the handle of a String, so the bytes get their handle first. The
   handle and the room in the Array are allocated here, and a collection
   can run in each: the bytes and then the handle are roots until the
   Array holds them. */
static inline void fx_strs_push(sp_StrArray *a, const char *s) {
  SP_GC_ROOT(a);
  SP_GC_ROOT_STR(s);
  sp_String *h = sp_String_new_shared(s);
  SP_GC_ROOT(h);
  sp_StrArray_push_e(a, h);
}
static inline void fx_strs_insert(sp_StrArray *a, sp_int i, const char *s) {
  SP_GC_ROOT(a);
  SP_GC_ROOT_STR(s);
  sp_String *h = sp_String_new_shared(s);
  SP_GC_ROOT(h);
  sp_StrArray_insert_e(a, i, h);
}

/* fx_tu.c: FX_UNLOCKED keeps the call state of this thread over a wait */
static const void *fx_flagged_kw;   /* walk.c */
static void fx_park_save(FxPark *p) {
  p->flagged_kw = fx_flagged_kw;
  p->kwhash = L.kwhash;
  p->kwnone = L.kwnone;
  p->vcall = L.vcall;
}
static void fx_park_restore(const FxPark *p) {
  fx_flagged_kw = p->flagged_kw;
  L.kwhash = p->kwhash;
  L.kwnone = p->kwnone;
  L.vcall = p->vcall;
}

static __attribute__((noreturn)) void fx_side_broken(uint32_t id);
static FxSide *fx_side_chunk(uint32_t i);

/* The record of the node n in the side table. */
static inline FxSide *fx_side(const pm_node_t *n) {
  uint32_t id = n->node_id;
  if (__builtin_expect(id == 0 || id > L.node_ids, 0)) fx_side_broken(id);
  FxSide *chunk = L.side[id >> FX_SIDE_BITS];
  if (__builtin_expect(!chunk, 0)) chunk = fx_side_chunk(id >> FX_SIDE_BITS);
  return &chunk[id & (FX_SIDE_CHUNK - 1)];
}

static sp_RbVal fx_eval(FxFrame *f, const pm_node_t *n);
static sp_RbVal fx_send(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv);
static sp_RbVal fx_send_b(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk);
static int fx_newest_extreme(sp_RbVal a, const char *name, int argc, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_send_items(sp_RbVal a, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk);
static sp_RbVal fx_send_v(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            int check, const sp_RbVal *caller);
static sp_RbVal fx_call_self(FxFrame *f, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk);
static sp_RbVal fx_yield(const FxBlock *b, int argc, sp_RbVal *argv);
static sp_RbVal fx_block_proc(const FxBlock *b);
static __attribute__((noreturn)) void fx_arity_error(int argc, int nreq, int nopt, int rest);
static int fx_iter(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_proc_frozen(sp_RbVal r);
static int fx_proc_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                        sp_RbVal *out);
static int fx_range_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_hash_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                          sp_RbVal *out);
static int fx_array_hash(sp_RbVal r, const char *name, int argc, sp_RbVal *out);
static int fx_array_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out);
static int fx_string_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out);
static int fx_builtin_call(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out);
static FxClass *fx_class_named(const char *name);
static FxClass *fx_class_named_any(const char *name);
static const char *fx_class_key(const FxClass *c);
static int fx_prelude_call(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out);   /* prelude.c */
static int fx_prelude_has(sp_RbVal r, const char *name);
static void fx_prelude_gap(const char *name, int argc, sp_RbVal *argv);
static int fx_is_string(sp_RbVal v);
static int fx_is_array(sp_RbVal v);
static int fx_fast_call(sp_RbVal r, sp_sym s, int argc, sp_RbVal *argv, sp_RbVal *out);   /* builtin.c */
static int fx_integer_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_symbol_class(const FxClass *k, const char *name, int argc, sp_RbVal *out);
static int fx_fast_eqq(sp_RbVal v, sp_RbVal s, sp_RbVal *out);
static FxFrameStack *fx_fs(void);
/* A raise, a throw or a jump landed in the C frame at: the method of fx_lp.in
   is over where its own frame was below that one */
static inline void fx_load_path_landed(const void *at) {
  if (SP_UNLIKELY(fx_lp.in != NULL) && fx_lp.in == fx_fs() && fx_lp.in_at < (const char *)at) fx_lp.in = NULL;
}
static FxSource *fx_source_of(const pm_node_t *n);   /* walk.c */
static int fx_library_class(const FxClass *k);        /* load.c */
static int fx_library_code(const pm_node_t *n);
/* The code at is about to give class k (its class side for singleton) a method of the name, or to take it away:
   NotImplementedError where a compiled class has the method (host.c). fx_mixes_compiled: to put the module m in k. */
enum { FX_OVER_ALL, FX_OVER_BEHIND, FX_OVER_OWN };
static void fx_redefines_compiled(const FxClass *k, int singleton, sp_sym name, const pm_node_t *at, int over);
static void fx_mixes_compiled(const FxClass *k, const FxClass *m, const pm_node_t *at, int over);
static const pm_node_t *fx_const_here(void);   /* object.c */
static int fx_irb_library(const char *path);   /* main.c */
static void fx_source_index(FxSource *s);
static int fx_line(const pm_node_t *n);
static void fx_bt_land(sp_Exception *e, const char *cls);
static void fx_bt_raise(sp_RbVal v);
static void fx_sig_hold(FxFrameStack *s);
static int fx_sig_release(FxFrameStack *s);
static void fx_defer_hold(FxFrameStack *s);
static int fx_defer_release(FxFrameStack *s);
/* A switch to another fiber */
#define FX_SWITCH(call) do { FxFrameStack *_fs = fx_fs(); const int _held = fx_sig_release(_fs); call; if (_held) fx_sig_hold(_fs); } while (0)
#define FX_YIELD(call) do { FxFrameStack *_ys = fx_fs(); const int _deferred = fx_defer_release(_ys); FX_SWITCH(call); if (_deferred) fx_defer_hold(_ys); } while (0)
static sp_RbVal fx_exc_of_class(sp_RbVal klass, int argc, sp_RbVal *argv);
static const char *fx_str_mut(sp_RbVal r, const char *name);   /* string.c */
static void fx_frame_tag(FxFrame *f, int kind, const FxMethod *m, const char *cls, const pm_node_t *body,
                         int singleton, int levels);

/* The exception that a handler caught: its class name, message and object
   (NULL when the runtime raised by name only). */
typedef struct {
  const char *cls, *msg;
  void *obj;
} FxCaught;
/* The exception that landed in the handler of this scope. FX_TRY_LANDED
   reads it from the runtime (fx_caught_slot) and keeps it as _fx_landed. */
static FxCaught fx_caught_slot(void);
#define fx_caught() (_fx_landed)
static sp_Exception *fx_caught_obj(FxCaught *c);
static void fx_run_main_source(const FxSource *s);   /* load.c */
/* Event bits shared with lib/fluxpinel/trace_point.rb. */
enum { FX_TP_CALL = 8, FX_TP_RETURN = 16, FX_TP_B_CALL = 256, FX_TP_B_RETURN = 512 };
static int fx_tp_on;
static sp_RbVal fx_tp_eval(FxFrame *f, const pm_node_t *scope, const pm_node_t *body, int in, int out);
static __attribute__((noreturn)) void fx_reraise(FxCaught c);

/* Pushes a rescue handler and pops it, as the code that spinel emits
   does (src/codegen: begin/rescue). FX_TRY_LANDED restores the GC roots,
   the rescue stack and the walker lock at a landing, and cuts the frame
   stack of Fluxpinel, since a raise skips the cleanup of the frames that
   it unwinds. The two go in one scope. */
#define FX_TRY_PUSH()                                                                \
  int _fx_lockmark = fx_lock_depth();                                                  \
  const uint64_t _fx_callmark =   /* FxTrace.call of the frame that lands */         \
    fx_fs()->depth ? fx_fs()->tr[fx_fs()->depth - 1].call : 0;                       \
  sp_exc_check_depth();                                                                \
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots;                                          \
  sp_rescue_mark[sp_exc_top] = sp_rescue_sp;                                           \
  sp_exc_msg[sp_exc_top] = 0;                                                          \
  sp_exc_obj[sp_exc_top] = 0;                                                          \
  sp_exc_top++
#define FX_TRY_LANDED(d)                                                             \
  sp_exc_top--;                                                                        \
  /* The landed exception comes first. The runtime keeps it in the slot past  \
     top, which a switch of OS worker clears (sp_exc_ctx_load), and its class \
     in a thread-local that no switch carries; the lock below can park, and   \
     the thread can come back on another worker. The message becomes a copy   \
     of its own, rooted, as the slot owned the one it held (sp_msg_heapify   \
     and the root, as sp_exc_new does), and the object is rooted, as the slot \
     kept it alive. */                                                         \
  FxCaught _fx_landed = fx_caught_slot();                                            \
  sp_gc_nroots = sp_exc_rootmark[sp_exc_top];                                          \
  sp_rescue_sp = sp_rescue_mark[sp_exc_top];                                           \
  sp_Exception *_fx_landed_obj = (sp_Exception *)_fx_landed.obj;                      \
  SP_GC_ROOT(_fx_landed_obj);                                                          \
  const char *_fx_landed_msg = _fx_landed.msg && !sp_exc_msg_sentinel(_fx_landed.msg) \
                                 ? sp_msg_heapify(_fx_landed.msg) : _fx_landed.msg;    \
  SP_GC_ROOT_STR(_fx_landed_msg);                                                      \
  _fx_landed.msg = _fx_landed_msg;                                                     \
  fx_lock_set_depth(_fx_lockmark);   /* after the roots: a lock can park and collect */ \
  fx_bt_land(_fx_landed_obj, _fx_landed.cls);   /* the trace of the frames, before the cut */ \
  fx_fs()->depth = (d);                                                              \
  if ((d)) fx_fs()->tr[(d) - 1].call = _fx_callmark;                                 \
  fx_load_path_landed(__builtin_frame_address(0));                                   \
  L.kwhash = L.kwnone = NULL

/* An entry into the walker from the runtime or the kernel: stmt runs
   under the walker lock, which a raise gives up on its way out. So does a
   throw or a jump of the runtime, which goes on to its target. */
#define FX_LOCKED(stmt)                                                                \
  do {                                                                                 \
    fx_lock();                                                                         \
    const int _fx_depth = fx_fs()->depth;                                              \
    FX_TRY_PUSH();                                                                     \
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {                                   \
      stmt;                                                                            \
      sp_exc_top--;                                                                    \
      fx_unlock();                                                                     \
    } else {                                                                           \
      FX_TRY_LANDED(_fx_depth);                                                        \
      if (sp_unwind_kind != SP_UNWIND_NONE) {                                          \
        fx_unlock();                                                                   \
        sp_unwind_resume();                                                            \
      }                                                                                \
      FxCaught _fx_c = fx_caught();                                                    \
      fx_unlock();                                                                     \
      fx_reraise(_fx_c);                                                               \
    }                                                                                  \
  } while (0)

/* A hook of the runtime: as FX_LOCKED from another thread, and a plain
   call from walker code, which holds the lock already. */
#define FX_HOOKED(stmt)                                                                \
  do {                                                                                 \
    if (fx_lock_depth()) { stmt; } else FX_LOCKED(stmt);                               \
  } while (0)
/* object.c: the operator that the script gives a class of the kernel */
static sp_RbVal fx_script_binop_u(const char *op, sp_RbVal a, sp_RbVal b, sp_bool *handled);
/* iter.c: Method values */
static int fx_builtin_arity(const char *cls, const char *name, int side, int *out);
static int fx_method_value_new(sp_RbVal r, sp_RbVal name, int public_only, sp_RbVal *out);
static sp_RbVal fx_method_value_make(sp_RbVal recv, const FxMethod *m, sp_sym name, const FxClass *k, int unbound);
static int fx_is_method_value(sp_RbVal v);
static const FxBlock *fx_method_value_block(sp_RbVal v);
static sp_RbVal fx_method_value_call(const FxMethodValue *mv, int argc, sp_RbVal *argv, const FxBlock *blk);
static sp_RbVal fx_method_value_step(void *ctx, int argc, sp_RbVal *argv);
static sp_RbVal fx_method_value_params(const FxMethodValue *mv);
static sp_RbVal fx_proc_params(const FxBlock *b, int as_lambda);
static int fx_method_value_arity(const FxMethodValue *mv);
static int fx_method_value_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                                  sp_RbVal *out);

/* exc.c */
static int fx_is_exc(sp_RbVal v);
static sp_RbVal fx_exc_box(sp_Exception *e);
static int fx_fd_of(sp_RbVal v);                                                   /* process.c */
static int fx_child_fd(sp_RbVal v, int *fd);
static void fx_child_check(sp_RbVal opts);
static void fx_spawn_opts_check(sp_RbVal opts);
static int fx_spawn_has_fds(sp_RbVal opts);
static sp_RbVal fx_past_std(sp_RbVal opts);
static void fx_exec_opts_check(sp_RbVal opts, const char *call);
static sp_RbVal fx_spawn_slot(sp_RbVal opts, sp_PolyArray *slots, int slot, int *owned, int *done);
static void fx_mark_note(sp_Exception *e, const pm_node_t *n);
static int fx_is_exc_class(const FxClass *k);
static sp_RbVal fx_exc_new(FxClass *k, int argc, sp_RbVal *argv, const FxBlock *blk);
static void fx_exc_init(sp_RbVal v, int argc, sp_RbVal *argv);
static int fx_exc_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_exc_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_exc_matches(const char *cls, sp_RbVal ev, sp_RbVal target);

/* re.c */
static sp_RbVal fx_re_literal(FxFrame *f, const pm_node_t *n);
static sp_RbVal fx_re_graphemes(const char *s);
static sp_RbVal fx_re_last(void);
static void fx_re_set_last(sp_RbVal v);
static sp_RbVal fx_time_exact(sp_RbVal v);
static const char *fx_gvar_canon(const char *name);
static unsigned fx_gvar_alias_gen;
static FxConst *fx_gvar_cached(const pm_node_t *n, sp_sym s);
static FxConst *fx_gvar_slot(sp_sym s);
static sp_RbVal fx_re_nth(int n);
static sp_RbVal fx_re_backref(const char *g);
static sp_RbVal fx_re_match_write(FxFrame *f, const pm_match_write_node_t *w);
static int fx_re_frame_enter(const FxMethod *m, sp_re_frame *rf);
static int fx_re_is_subst(const char *name);
static int fx_re_subst_objs(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_re_call(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                        sp_RbVal *out);

/* struct.c */
static const FxClass *fx_record_of(const FxClass *k);
static void fx_check_super(const FxClass *super);
static void fx_record_init(sp_RbVal self, int argc, sp_RbVal *argv);
static const char *fx_record_inspect(sp_RbVal self);
static int fx_struct_class(FxFrame *f, FxClass *k, const char *name, int argc, sp_RbVal *argv,
                             const FxBlock *blk, sp_RbVal *out);
static int fx_record_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out);
static int fx_record_enum(const char *name);
static int fx_is_env(sp_RbVal r);
static sp_RbVal fx_env_hash(void);
static int fx_data_enum_to_h(sp_RbVal r, const char *name);
static int fx_record_own(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_record_first(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_record_responds(sp_RbVal r, const char *name);

/* fiber.c */
static int fx_fiber_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out);
static int fx_fiber_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static double fx_time_interval(sp_RbVal v, int inf_ok);
static sp_RbVal fx_to_enum(sp_RbVal recv, int argc, sp_RbVal *argv);
static void fx_recv_size_attach(sp_Enumerator *e);
static sp_RbVal fx_to_enum_memo(sp_RbVal recv, sp_RbVal memo, int sized);
static int fx_toenum_chain(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_blockless_name(const char *name);
static void fx_exc_from_object(int argc, sp_RbVal *argv);   /* exc.c */
static int fx_enum_over(sp_RbVal r, const char *name, sp_RbVal *out);   /* iter.c */
static void fx_recv_size_attach(sp_Enumerator *e);
static int fx_toenum_with_object(sp_RbVal r, sp_RbVal memo, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_to_enum_b(sp_RbVal recv, int argc, sp_RbVal *argv, const FxBlock *blk);
static int fx_slice_enum(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);
static int fx_is_slice_enum(sp_RbVal r);
static int fx_slice_each(sp_RbVal r, const FxBlock *blk, sp_RbVal *out);
static int fx_reenum_each(sp_RbVal r, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_slice_step(void *ctx, int argc, sp_RbVal *argv);
static sp_RbVal fx_slice_collect_step(void *ctx, int argc, sp_RbVal *argv);
static int fx_toenum_size(sp_RbVal r, sp_RbVal *out);
static void fx_regroup_size_attach(sp_Enumerator *res, sp_Enumerator *src, sp_int n, int cons);
static int fx_toenum_each(sp_RbVal r, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_with_index_step(void *ctx, int argc, sp_RbVal *argv);
static int fx_toenum_with_index(sp_RbVal r, sp_int from, const FxBlock *blk, sp_RbVal *out);
static void fx_sched_end(void);
static void fx_thread_set_waiter(sp_RbVal thr, sp_int pid);
static int fx_is_waiter_thread(sp_RbVal r);
static sp_RbVal fx_thread_spawn(const FxBlock *blk);
static sp_RbVal fx_fork(const FxBlock *blk);   /* process.c: Kernel#fork and Process.fork */

/* ffi.c */
static int fx_ffi_class(FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static void fx_ffi_mark(void);
static sp_RbVal fx_ffi_invoke(const struct FxFfi *x, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk);
static sp_RbVal fx_native_allocate(FxClass *k);

/* process.c */
static void fx_process_consts(FxClass *c);
static void fx_fcntl_consts(FxClass *c);
static int fx_process_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_process_responds(sp_RbVal r, const char *name);
static int fx_process_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_process_status_core(sp_RbVal r, const char *name, int argc, sp_RbVal *out);

/* file.c */
static sp_RbVal fx_kernel_open(int argc, sp_RbVal *argv, const FxBlock *blk);
static const char *fx_path_arg(sp_RbVal v);
static int fx_file_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);
static int fx_file_responds(sp_RbVal r, const char *name);
static int fx_dir_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);

/* socket.c */
static int fx_sock_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);
static int fx_sock_core(sp_File *f, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_addrinfo_core(sp_RbVal r, const char *name, int argc, sp_RbVal *out);
static void fx_sock_init(void);

/* builtin.c */
static sp_RbVal fx_dig_rest(sp_RbVal v, int argc, sp_RbVal *argv);

/* load.c: a source run under a frame, with the self and the cref of ctx */
static sp_RbVal fx_eval_in(FxFrame *under, const FxFrame *ctx, const char *src, const char *path, int line,
                           FxFrame **kept);

/* iter.c: the blocks of C of a curried Proc and of a composed one */
static sp_RbVal fx_yield_under(const FxBlock *b, sp_RbVal self, FxClass *k, int argc, sp_RbVal *argv);
static sp_RbVal fx_curry_step(void *ctx, int argc, sp_RbVal *argv);
static sp_RbVal fx_compose_call(void *ctx, int argc, sp_RbVal *argv, const FxBlock *blk);
static sp_RbVal fx_compose_step(void *ctx, int argc, sp_RbVal *argv);
static sp_RbVal fx_hash_proc_step(void *ctx, int argc, sp_RbVal *argv);
static sp_PolyPolyHash *fx_hash_mut(sp_RbVal r, const char *name);

/* random.c */
static int fx_random_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_random_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_responds(sp_RbVal v, const char *name);   /* time.c */
static sp_RbVal fx_respond_to(sp_RbVal r, sp_RbVal a, sp_RbVal all);
static int fx_responds_to_conv(sp_RbVal v, const char *name);
static const char *fx_default_to_s(int cls_id, void *p);
static sp_RbVal fx_try_convert_by(sp_RbVal v, const char *meth, const char *cls, int (*is)(sp_RbVal));
static sp_RbVal fx_respond_to_as(sp_RbVal r, sp_RbVal a, sp_RbVal all, int hook_past_private);
static int fx_random_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);

/* ostruct.c */
static int fx_ostruct_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_ostruct_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out);
static int fx_ostruct_member(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_ostruct_responds(sp_RbVal r, const char *name);

/* time.c */
static void fx_time_zones_mark(void);
static int fx_time_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_time_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);

/* complex.c */
static int fx_is_complex(sp_RbVal v);
static sp_RbVal fx_kernel_complex(int argc, sp_RbVal *argv, int raise);
static int fx_complex_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_complex_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_to_c(sp_RbVal r, const char *name, int argc, sp_RbVal *out);

/* encoding.c */
static int fx_encoding_const(FxClass *enc, sp_sym name, sp_RbVal *out);
static sp_RbVal fx_unicode_version = { .tag = SP_TAG_NIL };
static int fx_encoding_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_encoding_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);

/* main.c */
static void fx_start(void);

/* host.c */
static void fx_host_init(void);
static sp_RbVal fx_entry_invoke(int i, int argc, sp_RbVal *argv);
static sp_RbVal fx_extm_invoke(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk);

/* load.c */
static int fx_load_call(const pm_node_t *n, sp_RbVal self, int on_kernel, const char *name, int argc,
                          sp_RbVal *argv, sp_RbVal *out);
static sp_RbVal fx_require_lib(const char *name);
static sp_RbVal fx_require(const pm_node_t *n, const char *arg, int rel);
static void fx_require_exact(const char *path);

/* RUBY_DESCRIPTION of Fluxpinel, which `fluxpinel -v` prints: the version
   of Fluxpinel, the commit of spinel and the version of Ruby that spinel
   gives (the Makefile). */
#define FX_DESCRIPTION \
  "fluxpinel " FX_VERSION " (spinel " FX_SPINEL_REV ", ruby " FX_RUBY_VERSION ") [" SP_RUBY_ARCH "-" SP_RUBY_OS "]"

/* responds.c */
static int fx_rs_responds(sp_RbVal r, const char *mn);
static int fx_rs_has_row(const char *name);
static int fx_rs_singleton(const char *cls, const char *mn);
static int fx_rs_known(sp_RbVal r, const char *mn);
static int fx_rs_lacks(sp_RbVal r, const char *mn);
static int fx_rs_errno_name(const char *name);
static void fx_rs_errno_names_push(sp_PolyArray *a);
static int fx_rs_own(sp_RbVal r, const char *mn);
static sp_RbVal fx_to_h_pair(sp_RbVal pair, sp_int idx);
static int fx_rs_own_of(const char *cls, const char *mn);
static int fx_rs_own_bound_of(const char *cls, const char *mn);
static sp_bool fx_hash_eql(sp_RbVal a, sp_RbVal b);
static int fx_rs_own_private_of(const char *cls, const char *mn);
static const char *fx_rs_owner(const char *cls, const char *mn);
static const char *fx_rs_sing_owner(const char *cls, const char *mn);
static const char *fx_rs_sing_owner_name(const char *cls, const char *mn);
static int fx_bt_builtin_enter(const char *cls, const char *name, int singleton);
static void fx_bt_builtin_exit(int *d);
static int fx_rs_has_row(const char *name);
static int fx_rs_instance(const char *cls, const char *mn);
static int fx_rs_exc_responds(sp_RbVal r, const char *mn);
static int fx_rs_exc_listed(sp_RbVal r);
static int fx_rs_class_own(const char *cls, const char *mn);
static int fx_rs_private(const char *cls, const char *mn);
static int fx_rs_private_defined(const FxClass *k, const char *mn, int inherit);
static void fx_rs_private_names(sp_PolyArray *a, const char *cls);
static int fx_rs_defined(const FxClass *k, const char *mn, int inherit);
static void fx_rs_own_names(sp_PolyArray *a, const char *cls);
static void fx_rs_singleton_names(sp_PolyArray *a, const char *cls);
static void fx_names_push(sp_PolyArray *a, sp_sym s);   /* object.c */
/* The ancestors of a class, one entry for each: the first one of c, and
   the one after e (object.c). The count of the ancestors has no limit. */
static const FxEntry *fx_anc_first(const FxClass *c);
static const FxEntry *fx_anc_next(const FxEntry *e);
static sp_RbVal fx_global_names(void);   /* global.c */

/* global.c */
static sp_RbVal fx_gvar_eval(FxFrame *f, const pm_node_t *n);
static int fx_gvar_stdout(sp_RbVal *out);
static sp_RbVal fx_gvar_get(const char *name);
/* ARGF (global.c): the stream it reads now (an IO, or nil), the name of
   that file, whether a file was opened yet, and the lines read. The mark
   hook of object.c keeps the two values. */
static struct {
  sp_RbVal file, name;
  int started;
  sp_int lineno;
} fx_argf = { { .tag = SP_TAG_NIL }, { .tag = SP_TAG_NIL }, 0, 0 };
static int fx_argf_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_io_select(int argc, sp_RbVal *argv);
static void fx_gvar_set(const char *name, sp_RbVal v);
static void fx_gvar_alias(sp_sym from, const char *old);
static int fx_is_io(sp_RbVal v);
static int fx_is_stat(sp_RbVal v);
static int fx_io_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_io_console(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);
static int fx_env_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);
static int fx_is_proc(sp_RbVal v);
static int fx_is_rt_proc(sp_RbVal v);
static sp_RbVal fx_proc_in(sp_RbVal v);
static int fx_is_range(sp_RbVal v);
static int fx_is_hash(sp_RbVal v);
static sp_RbVal fx_clone_kwargs(sp_RbVal h);
static sp_RbVal fx_class_copy(sp_RbVal r, FxClass *k, int clone, sp_RbVal fz, sp_RbVal kw);
static int fx_class_copyable(const FxClass *k);
static int fx_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_kernel_drops_block(const char *name);
static int fx_object_no_block(const char *name);
static void fx_trace_missing(const char *owner, const char *name, int argc);
static int fx_builtin_responds(sp_RbVal r, const char *name);
static int fx_is_md(sp_RbVal v);
static int fx_is_plain_time(sp_RbVal v);   /* a Time of no subclass of the program */
static int fx_time_eq_cmp(sp_RbVal r, sp_RbVal v, FxMethod *m);
static int fx_enum_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                        sp_RbVal *out);
static int fx_enum_helpers_builtin(void);
static int fx_prelude_enum_call(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                                sp_RbVal *out);
static int fx_enum_core_of(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out, int bound);
static sp_RbVal fx_enum_walk_step(void *ctx, int argc, sp_RbVal *argv);
static sp_PolyArray *fx_enum_first_n(sp_RbVal r, sp_int n);
static sp_RbVal fx_hook_to_a_u(sp_RbVal v);
static void fx_comparable_eq(sp_RbVal r, sp_RbVal arg, sp_RbVal *out);
/* The real path of this binary (fx_exe_path of main.c): RbConfig.ruby. */
static const char *fx_exe_real;
/* The libraries and the build kit. The Makefile names their paths
   (FX_PACKAGES_DIR, FX_BUILTINS_DIR, FX_LIB_DIR, FX_KIT_CONF); a build in
   a spinel checkout also names the checkout, FX_ROOT, and the path of the
   binary in it, FX_ROOT_EXE. A binary that moved with the files of its
   checkout (a copy, or an archive unpacked on another machine) reads the
   files of the tree it is in: each of the four paths is then the path
   under that tree when the file is there, else the path of the Makefile
   (fx_relocated, load.c). */
#if defined(FX_ROOT) && !defined(FX_EMBED)
#define FX_RELOCATABLE 1
static const char *fx_moved_root(void);
static const char *fx_relocated(const char *path);
static const char fx_packages_dir_built[] = FX_PACKAGES_DIR, fx_builtins_dir_built[] = FX_BUILTINS_DIR,
                  fx_lib_dir_built[] = FX_LIB_DIR;
#undef FX_PACKAGES_DIR
#undef FX_BUILTINS_DIR
#undef FX_LIB_DIR
#define FX_PACKAGES_DIR fx_relocated(fx_packages_dir_built)
#define FX_BUILTINS_DIR fx_relocated(fx_builtins_dir_built)
#define FX_LIB_DIR fx_relocated(fx_lib_dir_built)
#ifdef FX_KIT_CONF
static const char fx_kit_conf_built[] = FX_KIT_CONF;
#undef FX_KIT_CONF
#define FX_KIT_CONF fx_relocated(fx_kit_conf_built)
#endif
#endif
/* dir followed by rel ("/thread_group.rb"): a path made once with malloc and
   kept, so nothing the collector owns is held while more are made (a String
   of sp_sprintf, freed by a collection between two comparisons). dir is
   FX_LIB_DIR or another: kept for good (a literal, or fx_relocated's). */
#include <pthread.h>
static const char *fx_dir_path(const char *dir, const char *rel) {
  static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
  static struct { const char *dir, *rel; char *path; } memo[64];
  static int n;
  pthread_mutex_lock(&lock);
  for (int i = 0; i < n; i++)
    if (!strcmp(memo[i].dir, dir) && !strcmp(memo[i].rel, rel)) { char *p = memo[i].path; pthread_mutex_unlock(&lock); return p; }
  size_t len = strlen(dir) + strlen(rel) + 1;
  char *p = malloc(len);
  if (!p) { fprintf(stderr, "fluxpinel: out of memory\n"); exit(1); }
  snprintf(p, len, "%s%s", dir, rel);
  if (n < 64) { memo[n].dir = dir; memo[n].rel = rel; memo[n].path = p; n++; }
  pthread_mutex_unlock(&lock);
  return p;
}
static void fx_autoload_ran(const char *path);
static int fx_autoload_running_here(const FxLoading *p, const char *path);
static int fx_autoload_same(const FxLoading *p, const char *path);
static int fx_autoload_provided(const char *path);
static int fx_autoload_provided_quiet(const char *path);
/* The features of --enable and --disable (fx_options of main.c), as ruby
   names them: gems is on unless --disable-gems (then RbConfig and Gem are
   not defined before the program, and a require of rbconfig or rubygems
   defines them), and frozen_string_literal is on unless
   --disable=frozen-string-literal: each plain string literal of each file
   is frozen, as in the code that spinel emits. A host build keeps these
   defaults. */
static int fx_gems = 1;
static int fx_did_you_mean = 1;   /* --disable=did_you_mean */
/* The categories of warnings that -w, -W and -W:category set, in the order
   of the names: -1 for one that they leave as it is, 0 off, 1 on
   (fx_options of main.c). Warning takes them when it loads. */
static const char *const fx_warn_names[] = { "deprecated", "experimental", "performance", "strict_unused_block" };
#define FX_WARN_N ((int)(sizeof fx_warn_names / sizeof fx_warn_names[0]))
static int fx_warn_cats[] = { -1, -1, -1, -1 };
static int fx_gem_known(const char *name);
static int fx_gem_installed(const char *name);
static int fx_gem_activate(const char *name);
static int fx_frozen_literals = 1;
static int fx_other_encodings;   /* a source is in another encoding than UTF-8 */
static __attribute__((noreturn)) void fx_unsupported(const pm_node_t *n, const char *what);
static __attribute__((noreturn)) void fx_gap(const char *what);
static int fx_native_has_row(const FxClass *k);
static FxClass *fx_extend_target(sp_RbVal obj);
static sp_sym fx_sym(pm_constant_id_t id);
static sp_RbVal fx_new_string(const uint8_t *p, size_t len);
static void fx_lit_mark(void);
static int fx_str_interned(sp_RbVal v);
static int fx_singleton_frozen(sp_RbVal v);
static int fx_is_regexp(sp_RbVal v);   /* re.c */
static int fx_exc_is(sp_RbVal v, const char *name);   /* exc.c */

/* object.c */
static FxClass *fx_class_of(sp_RbVal v);
static FxClass *fx_class_value(sp_RbVal v);
static sp_RbVal fx_class_box(const FxClass *c);
static sp_RbVal fx_loop_enum(sp_RbVal recv);   /* walk.c */
static FxMethod *fx_find_method(const FxClass *c, sp_sym name);
static FxMethod *fx_find_hook(sp_RbVal r, const char *hook);
static FxMethod *fx_output_method(sp_RbVal so, const char *name);
static FxMethod *fx_find_smethod(const FxClass *c, sp_sym name);
static int fx_super_has_builtin(const FxClass *c, const FxMethod *m, const FxEntry *at, unsigned gen,
                                  const char *name);
static const FxEntry *fx_super_start(const FxClass *c, const FxMethod *m, const FxEntry *at, unsigned gen);
static FxMethod *fx_find_super(const FxClass *c, const FxMethod *m, const FxEntry *at, unsigned gen,
                                   const FxEntry **found);
static sp_RbVal fx_invoke(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv);
static sp_RbVal fx_invoke_b(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk);
static int fx_object_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_class_core(FxFrame *f, sp_RbVal r, const char *name, int argc, sp_RbVal *argv,
                           const FxBlock *blk, sp_RbVal *out);
static int fx_is_fx_object(sp_RbVal v);
static sp_RbVal fx_bsub_unview(sp_RbVal v);
static sp_RbVal fx_class_cmp_int(sp_RbVal c);   /* array.c */
static __attribute__((noreturn)) void fx_range_expected(sp_RbVal g);   /* object.c */
static int fx_is_kernel_object(sp_RbVal v);
static int fx_basic_only(sp_RbVal r, const char *name);
static __attribute__((noreturn)) void fx_key_missing(sp_RbVal r, sp_RbVal key);
static sp_int fx_identity_hash(sp_RbVal v);
static int fx_kernel_after(const FxClass *c, const FxMethod *m);
static int fx_unknown_builtin(const char *name);
static int fx_autoload_set(FxClass *c, sp_sym name, const char *path);
/* Set from the first const_added that the program defines or undefines.
   Before that no write has a hook to look for. */
static int fx_const_added_seen;
static int fx_set_backtrace_seen, fx_exception_seen;
static void fx_const_added_call(FxClass *c, sp_sym name, sp_RbVal v);
static FxMethod *fx_const_added_hook(FxClass *c, int *undef);

/* Inline, so a write of a program with no const_added costs one test. */
static inline void fx_const_added(FxClass *c, sp_sym name, sp_RbVal v) {
  if (fx_const_added_seen) fx_const_added_call(c, name, v);
}
static int fx_const_autoload_dead(const FxClass *c, sp_sym name);
static void fx_autoload_builtin(FxClass *c, sp_sym name, const char *path);
/* An instance of a class of the program under Array, Hash or String: its
   Array, Hash or String handle, with the class and its ivars after it
   (object.c). */
typedef struct {
  sp_int inst_id;
  sp_RbVal ivars;   /* the hidden object of the ivars, or nil */
} FxSubTail;
typedef struct FxArraySub {
  sp_PolyArray a;
  FxSubTail t;
} FxArraySub;
typedef struct FxHashSub {
  sp_PolyPolyHash h;
  FxSubTail t;
} FxHashSub;
typedef struct FxStrSub {
  sp_String s;
  FxSubTail t;
} FxStrSub;
typedef struct FxTimeSub {
  sp_Time tm;
  FxSubTail t;
  unsigned char inited;
} FxTimeSub;
static FxSubTail *fx_bsub_tail(sp_RbVal v);
static FxArraySub *fx_arysub_of(sp_RbVal v);
static FxHashSub *fx_hashsub_of(sp_RbVal v);
static FxStrSub *fx_strsub_of(sp_RbVal v);
static FxTimeSub *fx_timesub_of(sp_RbVal v);
static int fx_is_time_class(const FxClass *k);
static int fx_bsub_cls_id(const FxClass *k);
static sp_RbVal fx_timesub_wrap(FxClass *k, const sp_Time *src);
static void fx_timesub_check(sp_RbVal v);
static void fx_timesub_copy_init(sp_RbVal dst_v, sp_RbVal src_v);
static void fx_strsub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk);
static void fx_timesub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk);
static int fx_is_bsub_class(const FxClass *k);
static sp_RbVal fx_bsub_copy(sp_RbVal v, int clone);
static sp_RbVal fx_bsub_copy_kw(sp_RbVal v, int clone, sp_RbVal kw);
static void fx_arysub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk);
static void fx_hashsub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk);
static void fx_hashsub_fill(sp_RbVal to, sp_RbVal from);
static sp_RbVal fx_bsub_new(FxClass *k);
static sp_RbVal fx_bsub_like(sp_RbVal v);
static FxClass *fx_singleton_of(sp_RbVal v, int create);
static void fx_singleton_copy(sp_RbVal src, sp_RbVal dst);
static int fx_undef_hit(const FxClass *k, sp_sym name);
static void fx_set_subclass_compat(FxClass *c);
static int fx_location_class(const FxClass *k, const char *name, sp_RbVal *out);
static void fx_include_module(FxClass *k, FxClass *m);
static FxClass *fx_wrap_of(sp_RbVal self);
static int fx_main_like(sp_RbVal self);
static int fx_is_kernel(sp_RbVal v);
static FxClass *fx_meta_scope(FxClass *k, FxClass *around);
static int fx_kw_exception(sp_RbVal kw);
static FxClass *fx_lookup_class(sp_RbVal v);
static int fx_singleton_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                               sp_RbVal *out);
/* Binding (binding.c) */
static void fx_binding_init(void);
static int fx_is_binding(sp_RbVal v);
static sp_RbVal fx_binding_new(FxFrame *f, struct sp_re_home_box *re_home, const char *path, int line);
static sp_RbVal fx_binding_eval(sp_RbVal bv, const char *src, const char *path, int line);
static int fx_binding_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out);
static int fx_binding_responds(const char *name);
/* Thread::Backtrace::Location (location.c) */
static void fx_location_init(void);
static int fx_is_location(sp_RbVal v);
static sp_RbVal fx_locations_build(const FxFrameStack *s, int top, int skip, sp_int len);
static sp_RbVal fx_bt_frames(const FxFrameStack *s);
static sp_RbVal fx_bt_locations(sp_Exception *e);
static int fx_each_caller_location(int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static int fx_location_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out);
static int fx_location_responds(const char *name);
static sp_RbVal fx_trap(int argc, sp_RbVal *argv, const FxBlock *blk);   /* walk.c */
static int fx_range_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);   /* walk.c */
static const char *fx_eval_source_name(const FxFrame *f);   /* walk.c */
static const char *fx_eval_source_name_top(void);
static int fx_kernel_block(FxFrame *f, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out);
static sp_RbVal fx_for_step(void *ctx, int argc, sp_RbVal *argv);   /* walk.c */
static sp_RbVal fx_eval_string(FxFrame *f, int argc, sp_RbVal *argv);   /* load.c */
/* refinements (walk.c) */
static int fx_refine(FxFrame *f, FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                     sp_RbVal *out);
static FxClass *fx_class_anon(int is_module, FxClass *super, FxClass *lexical);   /* struct.c */
static const FxMethod *fx_frame_method(const FxFrame *f);
/* Marshal (marshal.c) */
static void fx_marshal_init(void);
static int fx_marshal_fn(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_marshal_responds(const char *name);
/* The role of a source at its run (load.c). A source of the API
   (Fluxpinel.eval, host.c) has the frame of a main program, but it is not
   the main program: it can run before that one. */
enum { FX_RUN_REQUIRED, FX_RUN_MAIN, FX_RUN_API };
static sp_RbVal fx_run_source_as(const FxSource *s, int main);

/* fiber.c */
static int fx_queue_kind(FxClass *k);
static sp_RbVal fx_native_held(sp_RbVal v);
static void fx_native_copy(sp_RbVal cp);
static void fx_native_freeze(sp_RbVal v);
static int fx_is_ostruct(sp_RbVal v);
static void fx_queue_init(sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk);
static int fx_native_own(const char *name);
static int fx_native_hit(int kind, const char *name);
static sp_RbVal fx_queue_inner(sp_RbVal self);
static int fx_queue_delegate(sp_RbVal self, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out);

/* hash.c */
static sp_RbVal fx_hash_box(sp_PolyPolyHash *h);
static sp_PolyPolyHash *fx_hash_dup(sp_PolyPolyHash *h);
static void fx_block_parts(const pm_node_t *n, const pm_constant_id_list_t **locals, const pm_node_t **params,
                           const pm_node_t **body);
static int fx_r2k_flagged(sp_RbVal v);
static sp_RbVal fx_r2k_flag_copy(sp_PolyPolyHash *h);
static sp_RbVal fx_r2k_flag(sp_RbVal v);
/* whether a Hash was flagged or a method ruby2_keywords, so a call checks for the flag */
static int fx_r2k_used;

/* array.c */
static FxMethod *fx_hook_method(sp_RbVal v, const char *name);

static int fx_proc_arity(const FxBlock *b);
#endif
