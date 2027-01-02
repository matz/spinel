/* call_plan.h -- the user method a call binds, resolved from the tables.

   cplan_user(c, id) answers which user method the call node `id` reaches
   -- the method scope, the class whose chain was searched, the arm kind
   (UC_*, compiler.h) and whether the class tables already decide the
   dispatch (one method, or a switch over overrides) -- from the scope and
   class tables and the settled node types alone. It never runs inference
   and never emits, so asking it changes nothing (#7100, Phase B).

   A plan is memoized per node, but only where the node is read as itself:
   no view, no instance_exec scope move or class, no inline splice. Inside
   one of those it is computed afresh and not kept. No plan ask hands out
   shared storage: every ask returns its plan by value, and the arms and
   message a plan points to are kept, unchanged, for the compile. So the
   caller's copy is its own: no later ask, of this call or another
   (resolving one reads Reprs and the analysis, which ask other plans), can
   change it under the caller. --plan-check compares it with inference's
   record and with the binding codegen made. */
#ifndef SPINEL_CALL_PLAN_H
#define SPINEL_CALL_PLAN_H

#include "compiler.h"
#include "repr.h"
#include "sp_strlist.h"

typedef enum {
  CP_NONE,      /* no user method */
  CP_DIRECT,    /* one method, whatever the receiver's runtime class */
  CP_SWITCH,    /* a switch on the runtime class: a descendant has its own
                   implementation, or a boxed receiver */
  CP_PER_ARM,   /* a switch whose arms take the call's arguments differently,
                   so each arm lays them out for itself (an instance dispatch:
                   dispatch_arms_disagree) */
  CP_REFUSE     /* the compiler refuses the call (cplan_refuse): rkind, msg */
} CplanDispatch;

/* what a refusal says the call is */
typedef enum {
  CR_NONE,
  CR_FEATURE,    /* a documented limit (unsupported_feature) */
  CR_NOMETHOD,   /* the program's NoMethodError, proved at compile time */
  CR_NAMEERROR,  /* the program's NameError (an undefined bare name) */
  CR_GAP         /* a codegen gap (unsupported) */
} CplanRefuse;

/* The call path a super into a builtin is lowered to (CallPlan.bpath): an Array, Hash, String or Time subclass's
   own, a Kernel module function's bare call, a module prepended into a builtin, a plain class's Object method,
   a reopened Hash's or Range's search among its elements (Enumerable's include?: the Array's over to_a), or none
   (the plan's arm, bsuper) */
typedef enum { BSP_NONE, BSP_ARRAY, BSP_KERNEL, BSP_PREPENDED, BSP_OBJECT, BSP_ELEMENTS } BsuperPath;
/* A Range of Strings or Floats reaches a method the program defines in Range: every method of the reopening then
   takes self boxed (repr_self_boxed), where an Integer Range alone is handed by value. The inference fixpoint
   latches it at the head of the first round that types such a call (an_latch_range_self_boxed, analyze.c): a
   literal Range's call is seen before any type is bound, one that flows through a slot on the round its slot is
   typed. It never swings back. */
extern int g_range_self_boxed;
/* A subclass of String the program defines has instance methods of its own: an instance of it may be self in a
   method the program adds to String, so every method of the reopening takes self boxed (repr_self_boxed), as one
   of Array does, and a call on self or on a value it hands out finds the subclass's method by the value. Set
   once ahead of the fixpoint from the class tables (an_latch_string_self_boxed, analyze.c). */
extern int g_string_self_boxed;
/* Is a value of kind t a Range the program's reopening of Range runs its methods on: an Integer Range, and a Range
   of Strings or Floats where the methods take self boxed? */
int ty_range_reopened(TyKind t);
/* Does the program give Range an each or a to_a of its own? The runtime's walks of a Range of Times or objects
   would not run it, so those two kinds are then not reopened. */
extern int g_range_walk_owned;
int ty_range_boxed_kind(TyKind t);   /* a Range, not of Integers, the reopening's methods may run */
/* Does the reopening's method of `name`, which call id finds on Range, run a Range of kind rk (Strings or Floats)
   with self boxed: a name CRuby's Range has no method of, or, for a Range of Strings, `sum` defined in Range itself
   (not through a module), whose super is the Array's over to_a (BSP_ELEMENTS)? Another name CRuby's Range answers
   stays with the typed Range's own emitters, as `sum` on a Range of Floats does (its builtin row is in front). */
int cplan_range_boxed_runs(Compiler *c, int id, const char *name, TyKind rk);

/* which decision refuses it, in the order codegen meets them: the prepasses
   before any emission, then the emitters' own */
typedef enum {
  CRF_NONE,
  CRF_SEND,        /* a send with a runtime name (reject_runtime_send) */
  CRF_CONST_GET,   /* a const_get with a runtime name (reject_runtime_const_get) */
  CRF_BINDING,     /* a bare binding (reject_binding) */
  CRF_LIMIT,       /* a documented limit (diagnose_unsupported_call) */
  CRF_EVAL,        /* Kernel#eval of a runtime string (diagnose_eval_call) */
  CRF_IO_REOPEN,   /* an IO arm with no callable proc form */
  CRF_BIND_CALL,   /* a bind_call on a Class value with an armless class */
  CRF_TOP_SELF,    /* a receiverless call in a top-level def to a name main has a singleton method for (diagnose_unsupported_call) */
  CRF_CAPTURE,     /* a record class's class method captured where its def may not have run, or a module's absent one where its NameError's class is not told, or a public_method's whose visibility is not told, or an instance_method's of a name a module the class mixes in brings by a mixin that may not have run (emit_call_method_obj_arms) */
  CRF_RECORD_NEW,  /* a record class's own `new` or `[]` called where its def may not have run (emit_new_call_arms, the bare new) */
  CRF_MAIN_CHAIN,  /* a bare call of a name a conditional or may-not-have-run mixin of main or Object defines (reject_main_chain) */
  CRF_DEFINER,     /* a define_method in a method body the plan answers as no version (reject_body_definers) */
  CRF_POLY_SPLAT,  /* a splat into a parameter list that cannot gather it, on a poly receiver (emit_poly_user_arms_n) */
  CRF_CALL_SHAPE   /* an unsupported builtin/reflection call shape decided from the call node and settled types */
} CplanRefuseFrom;

/* CallPlan.absent: the side a `method(:sym)` that finds no method names in
   CRuby's NameError: an instance side ('K'), a class side ('#<Class:K>'),
   or a module's class side before its singleton class is made ('Module'), or main's
   singleton class (CP_ABSENT_MAIN: a name the program defines only later, or main's chain meets nothing of);
   untold: a module's, where the record cannot tell which of the last two,
   whose capture the plan refuses (cplan_refuse_resolve); or, for a version
   entry's instance side of a class others inherit from, the receiver's
   class, read at the run (CP_ABSENT_RECV) */
enum { CP_ABSENT_NONE, CP_ABSENT_INST, CP_ABSENT_SG, CP_ABSENT_MODULE, CP_ABSENT_UNTOLD, CP_ABSENT_MAIN, CP_ABSENT_RECV };
/* CallPlan.closed past the visibilities (SP_VIS_PRIVATE, SP_VIS_PROTECTED): a class method's visibility a body's word
   sets, which the capture reads from the cells (CP_CLOSED_RUN), or which nothing there tells (CP_CLOSED_UNTOLD) */
enum { CP_CLOSED_RUN = 3, CP_CLOSED_UNTOLD };

/* CallPlan.bsuper: how the builtin a super reaches answers it, where no method of the program's does (mi -1) and the
   lowering of builtin supers left it a super (lower_builtin_supers): the one decision the super emission
   (emit_super_value) renders and its inference types. Each arm is chosen with its own conditions (the arity and the
   shape of the call it renders), in the order the ladder asks them; BSUP_NONE is CRuby's NoMethodError. */
typedef enum {
  BSUP_NONE,
  BSUP_OBJ_TEXT,      /* Kernel#inspect / #to_s: the default #<Name:0x...> */
  BSUP_STRUCT_TEXT,   /* Struct#inspect / #to_s: the default #<struct ...> */
  BSUP_JSON_TEXT,     /* json's Object#to_json: the JSON string of the object's to_s */
  /* a class method's */
  BSUP_CLASS_NEW,     /* Class#new (comp_super_is_class_new) */
  BSUP_ALLOCATE,      /* Class#allocate (allocate_super_reaches_class) */
  BSUP_CORE_HOOK,     /* Module's and Class's definition hooks: nil (cplan_core_hook) */
  BSUP_SUBCLASSES,    /* Class#subclasses */
  BSUP_ANCESTORS,     /* Module#ancestors */
  BSUP_SUPERCLASS,    /* Class#superclass */
  BSUP_CLASS_TEXT,    /* Module#name, #to_s, #inspect */
  BSUP_INSTANCE_METHODS, /* Module#instance_methods and its public_, private_ and protected_ kin */
  BSUP_INCLUDED_MODULES, /* Module#included_modules */
  BSUP_INCLUDE_P,     /* Module#include? */
  BSUP_IVAR_GET,      /* Object#instance_variable_get on a class/module */
  BSUP_IVAR_SET,      /* Object#instance_variable_set on a class/module */
  BSUP_IVAR_DEFINED_P,/* Object#instance_variable_defined? on a class/module */
  BSUP_BACKTICK,      /* Kernel#` (an_super_backtick_shape), from either side */
  /* an instance method's */
  BSUP_NATIVE_CTOR,   /* a native class's constructor, from a subclass's initialize (#9269) */
  BSUP_NATIVE,        /* a native class's binding of the name */
  BSUP_EXC_INIT,      /* Exception#initialize and its kin's */
  BSUP_COPY_HOOK,     /* Object#initialize_copy / _dup / _clone: the copy is made */
  BSUP_STRUCT_INIT,   /* Struct#initialize: the members */
  BSUP_OBJ_INIT,      /* BasicObject#initialize: nil */
  BSUP_EXC_REOPEN,    /* a program reopening of a builtin exception above the class, picked at run time */
  BSUP_EXC_TEXT,      /* Exception#message / #to_s: the stored message */
  BSUP_RESPOND_TO,    /* Object#respond_to?: the method table's answer */
  BSUP_FREEZE,        /* Object#freeze */
  BSUP_IS_A,          /* Object#is_a? / #kind_of? */
  BSUP_INSTANCE_OF,   /* Object#instance_of? */
  BSUP_DATA_WITH,     /* Data#with */
  BSUP_STRUCT_CONV,   /* Struct's and Data's to_h, members, deconstruct; Struct's to_a, values, size and length: from the members */
  BSUP_STRUCT_AREF,   /* Struct#[]: the member the key resolves to */
  BSUP_STRUCT_ASET,   /* Struct#[]=: the member the key resolves to takes the value */
  BSUP_STRUCT_EQ,     /* Struct#== and Data#==: an object of the same class whose members are == */
  BSUP_STRUCT_EQL,    /* Struct#eql? and Data#eql?: an object of the same class whose members are eql? */
  BSUP_COMP_CLAMP,    /* Comparable#clamp */
  BSUP_COMP_BETWEEN,  /* Comparable#between? */
  BSUP_COMP_OP,       /* Comparable#==, <, <=, > and >= */
  BSUP_SAME,          /* BasicObject#== / #equal?, Kernel#eql?: the same object */
  BSUP_FALSE,         /* BasicObject#!, Kernel#nil?: false */
  BSUP_FROZEN,        /* Kernel#frozen? */
  BSUP_SELF,          /* Kernel#itself */
  BSUP_HASH,          /* Kernel#hash of the reopened Object */
  BSUP_DUP,           /* Kernel#dup of the reopened Object */
  BSUP_KERNEL_ROW,    /* Kernel's builtin-op row of the name (comp_super_kernel_row) */
  BSUP_ARITY          /* a count the builtin's own method cannot take: CRuby's ArgumentError (cplan_super_wrong_count) */
} BsuperArm;
/* The count super id passes where the builtin it reaches cannot take it (BSUP_ARITY), and CRuby's "expected"
   text into *exp; -1 where it can, or the owner's facts do not prove it */
/* the node whose line a refusal of call id prints: the place the trace of an extended Hash or Array stopped, else the call */
int cplan_refused_at(const Compiler *c, int id);
int cplan_super_wrong_count(Compiler *c, int id, const char **exp);
/* Does super id pass a count only the run gives (a bare super's rest or keywords, a splat) into a builtin whose
   counts are lo..hi: its builtin arm gathers it and checks the count (emit_super_gathered_args), or its call on
   self switches on it (lower_builtin_supers)? */
int cplan_super_gathered(Compiler *c, int id, int *lo, int *hi);
/* Does Comparable's clamp or between? reached by super lack <=> on this receiver? */
int cplan_super_comparison_missing(Compiler *c, int id, int cls);

typedef struct CallPlan {
  int mi;                  /* the method scope, or -1; bcls the builtin class of a value of no program class (a method moved from a guard class is only its) */
  int method_node;         /* bound Method source node, or -1 */
  int send_fallback;       /* boxed send: top-level def if no class arm, or -1 */
  short owner_ci;          /* the class whose chain was searched, or -1 */
  unsigned char via;       /* UC_* */
  unsigned char dispatch;  /* CplanDispatch */
  unsigned char by_name;   /* a switch over every class with a class method of
                              the name (a class held in a variable) */
  unsigned char chain;     /* mi is the receiver class's own lookup of the
                              name (comp_method_in_chain(owner_ci, name)), not
                              a method reached another way (an operator's
                              stand-in, a subclass's override of a reader, a
                              reopen) */
  unsigned char method_call; /* a Method invocation, even with no source node */
  unsigned char closed;    /* a public_method's capture of a private or
                              protected method (SP_VIS_*) of the class its
                              receiver names, closed_cls, where it runs
                              (cplan_capture_closed): CRuby's NameError;
                              CP_CLOSED_RUN where the cells of the call
                              there tell it at the run, CP_CLOSED_UNTOLD
                              where nothing tells it (refused) */
  short closed_cls;
  unsigned char closed_sg;  /* visibility lookup side, independent of a module function's ABI */
  unsigned char absent;    /* a `method(:sym)` that finds no method of
                              owner_ci's side (CP_ABSENT_*): CRuby's
                              NameError, where it runs (mi -1) or while no
                              version of the entry mi is live
                              (cplan_capture_absent); for a reader of the
                              Method that capture makes, read on it directly
                              (`K.method(:m).owner`), the capture's where it
                              raises wherever it runs (mi -1): the reader
                              never runs */
  unsigned char rkind;     /* CP_REFUSE: CplanRefuse */
  const char *msg;         /* CP_REFUSE: the message, as the compiler prints it */
  unsigned char rfrom;     /* CP_REFUSE: CplanRefuseFrom */
  unsigned char bsuper;    /* a super with no program method (mi -1): BsuperArm */
  unsigned char bpath;     /* a super with no program method (mi -1): the BsuperPath whose call on self lower_builtin_supers lowers it to, BSP_NONE for bsuper's arm (for BSP_OBJECT the plan also decides that the call spells the argument list, cplan_object_args_spelled) */
  const char *bowner;      /* UC_SUPER with no program method (mi -1): the builtin class or module whose method the super reaches (MethodLookup.bowner); in a class method, the owner of a definition hook (cplan_core_hook) */
  unsigned char answers_receiver; /* mi is a class method of an ancestor of owner_ci that answers an instance of owner_ci (cmethod_receiver_class): the function returns a pointer to its own class's type, the call is cast to owner_ci's */
  const char *delegate;     /* the protocol method name, before alias resolution */
  unsigned char delegate_cut;   /* with delegate_undef: what the builtin answers before it calls the undefined delegate (BCUT_*, the delegate row's): the same object answers true (`==`, `===`) or false (`!=`), clamp's nil bounds and min above max answer as CRuby's */
  unsigned char delegate_undef; /* mi is -1 and delegate (`<=>` behind a Comparable operator, `==` behind `!=` and `===`, or the operator's own name where the record proves it undefined itself) is a method the record proves undefined where the call runs (cplan_implied_target's MLW_RECORD): the call raises CRuby's NoMethodError naming it */
  int nil_mi;               /* a super that Struct's or Data's own == or eql? answers (BSUP_STRUCT_EQ, BSUP_STRUCT_EQL): Object's method of the name, which stands behind that one but answers a self that is nil, as a variable of the class may hold; else -1 */
  int vis_cell;             /* the history cell + 1 whose visibility cell guards the call (a top-level def's visibility only the run tells, cplan_root_top_def), 0 for none */
} CallPlan;

/* Is plan p a program's method on a root of the builtin classes (Object,
   or Numeric or NilClass ahead of it), one that answers every receiver the
   lookup reaches it for (cplan_root_reopen)? A top-level def the lookup
   finds open to an explicit receiver is one: Object's method from where it
   runs, which takes no self. The kinds of reopening below that, a builtin
   class's own, bind by the receiver's type. */
int cplan_root_reopen_owner(Compiler *c, const CallPlan *p);
/* Is call id's plan p a root reopening's binding (cplan_root_reopen) that answers the call ahead
   of the builtin arms (not an alias that captured the builtin's method,
   nor an exception accessor picked at run time, nor a private or
   protected method of a name a builtin has, nor one closed to the call)?
   The analysis asks cplan_user_fresh's plan, its types still moving. */
int cplan_root_reopen_call(Compiler *c, int id, const CallPlan *p);
/* The program's Object method call `call` reaches in a poly dispatch's
   builtin arm, or -1: on an instance of builtin class cls (ArmCtx.arm_cls),
   the one cplan_root_reopen binds, none where cls answers the name ahead
   of Object (a String's bytesize); in an arm of any builtin's value (cls
   NULL), Object's method of the name, where the arm's re-entered call
   lands (emit_root_reopen_call). */
int cplan_arm_object_target(Compiler *c, int call, const char *cls);
/* The program's root method (cplan_root_reopen on Object, live at the call
   by the record) that boxed receiver call id reaches for a value no arm of
   its dispatch takes, where a builtin also answers the name (an IO's puts
   beside a Kernel reopening's): its poly dispatch's default arm runs it for
   every value but those of the classes a builtin answers it for ahead of
   Object, whose names (the topmost of each subtree, at most cap) go to
   ahead: the builtin classes (CRuby's tables over the class rows), and the
   program's classes that reach the root method with a builtin module or
   superclass ahead of it (an included Enumerable, the bare-call owner's
   fact). With none, the arm is the whole default. -1 where the owner
   cannot tell: a blank slate the default would reach, a splatted argument
   or a block, a top-level def (no class's table holds it), a visibility that refuses the call or that only the run
   tells, or a def the record does not place before the call. */
int cplan_root_default(Compiler *c, int id, const char **ahead, int *ahead_ci, int cap, int *nahead);
/* Can a class without its own method fall through to Object or a top-level def? */
int cplan_class_reaches_object(Compiler *c, int id, const char *name);
/* Self-free public top-level def bound as Object's fallback for boxed dispatch,
   or -1 when none applies (or a blank slate exists). */
int cplan_root_top_default(Compiler *c, int id, const char *name);
/* The top-level def a send with a block runs for a boxed receiver whose class has none of the name (send_fallback),
   a def that leaves the block unread; -1 for none. */
int cplan_send_block_fallback(Compiler *c, int id, const char *name);
/* Does a zero-argument boxed call's default arm split between the root method (cplan_root_default) and the builtin
   default: a builtin answers the name ahead of Object? (freeze has a guard of its own: emit_poly_obj_default_own_guard) */
int cplan_root_split0(Compiler *c, int id, TyKind ret);
/* the most classes cplan_root_default lists ahead, the cap its callers pass */
#define CPLAN_ROOT_AHEAD 56
/* The method of the program's that p binds directly to a call on a builtin
   value (a root class's or a reopened builtin class's), -1 where p binds
   none: its answer is the call's. */
int cplan_reopen_binding(CallPlan p);
/* ...of those, a root class's or a yielding one, -1 otherwise: its answer,
   a yield's block value included, is the call's ahead of the builtin's own
   lowering of the name. */
int cplan_reopen_target(Compiler *c, CallPlan p);
/* Does any scope define an instance method `name` every object answers: the
   top level's, or Object's, Kernel's or BasicObject's own? The name-level
   twin of cplan_root_reopen, for the desugars that run before types exist
   (it holds for a receiver whose builtin class owns the name too). */
int cplan_object_method_named(Compiler *c, const char *name);
/* does call id run with main as self (receiverless or on self, at a file's
   top level or in a method of main's own)? */
int cplan_runs_on_main(Compiler *c, int id);
/* The nearest call around node id whose literal block may run with another
   self than the code around it (an instance_eval, a define_method, a block a
   method of the program's may hand on), or -1 */
int cplan_block_self_call(Compiler *c, int id);
/* The step of main's chain (EMC_*, elab_main_chain_at) a self-call of name at call id meets, at its point or over the
   window it may run in; EMC_NONE for none of the program's, EMC_STOP where an undef stops the lookup (no method answers,
   nor the core's); -1 where the record cannot say or the answer moves with
   when the body runs */
int cplan_main_chain_step(Compiler *c, int id, const char *name);
/* Does call `call`, which takes a block, throw away every value its block
   answers? A builtin iterator of the each family does
   (is_block_value_dropped_iter: each, times, loop, each_char, ...), on any
   receiver but an Enumerator; a call a desugar wrote for the builtin's own
   (cplan_builtin_call) runs it. So does each method of the program's the
   call enters (cplan_entries; every method of the name where the plan lists
   none, a method_missing too) that reads none: whose yields' values are each
   thrown away (`def each = @n.times { |i| yield i }`, not `def each =
   p(yield)`), that hands its block to no super and hands its block
   parameter, if any, on only to such a call (`def each(&b) = @a.each(&b)`). */
int cplan_block_value_ignored(Compiler *c, int call);
typedef struct { int cls, mi, def_class; } CplanAccessorArm;
typedef struct { int n; CplanAccessorArm *arm; } CplanAccessorArms;
/* Is `name` a Kernel function's and class k, below the class a bare call of it stands in, one no reached code names?
   It has no instance, and its def leaves the call Kernel's, as desugar_bare_kernel_split has it. */
int cplan_kernel_def_unreached(Compiler *c, int k, const char *name);
/* Descendants overriding an instance reader, including inherited overrides.
   The caller frees arm. The field read is the default. */
CplanAccessorArms cplan_reader_overrides(Compiler *c, int id, int cid, const char *name);
/* The complete set of class methods reached through a singleton reader.
   Analysis owns the scratch arms. Emission borrows the settled plan. */
CplanAccessorArms cplan_accessor_arms(Compiler *c, int id);
void cplan_record_accessors(Compiler *c);
const CplanAccessorArms *cplan_recorded_accessor(Compiler *c, int id);
/* ...and the methods a super in s that no call stands for may run, into
   to[VER_MAX_ARMS]: that one, or each version a layer of a mixin's copies
   holds below a later one. How many, 0 for none */
int cplan_super_runs(Compiler *c, Scope *s, int *to);
int cplan_super_method_target(Compiler *c, int mi);
/* A definition or dispatch entry retained for a saved Method. */
int cplan_versioned_capture(Compiler *c, int mi);
/* Is scope e the version entry over a mixin's hidden copy that is a layer only for its module's undef or removal? It
   stands in the class of the method whose super runs it, and is no def of that class's. */
int cplan_entry_gone_only(Compiler *c, int e);
/* Parent functions an escaped capture can hold, including versions
   of a redefined method or a method-body alias. Caller frees *out. */
int cplan_capture_parents(Compiler *c, int mi, int **out);
/* A boxed Method's parent by captured function and current binding.
   A missing parent (CPLAN_ARM_NONE) returns nil. An unmodeled one
   refuses only if the corresponding function is reached at runtime.
   The caller frees the returned arms. */
enum { CPLAN_SUPER_UNMODELED = -2 };
typedef struct { int capture, fn, parent, unbound, held; } CplanBoxedSuper;
int cplan_boxed_super_step(Compiler *c, int mi, int *st);
int cplan_boxed_super_methods(Compiler *c, int recv, CplanBoxedSuper **out);
/* First arm above the owner of the saved method at index i. */
int cplan_super_method_next(Compiler *c, const int *tests, int n, int i);
int cplan_super_method_arms(Compiler *c, int mi, int *out, int *tests, int *after_own);
/* The arms a defined?(super) at node sup answers by where its super runs
   through a guard entry (a conditional mixin's copy, or an include's guarded
   copy behind the class's own def) or the entry over the versions of a class
   above that undefines the name: the entry's, in the order a lookup
   takes them, each under the test of its cells, a CPLAN_ARM_NONE one where
   that arm finds no method. How many, into out (and tests, two for each); 0
   where no cell decides the answer. */
int cplan_super_defined_arms(Compiler *c, int sup, int *out, int *tests);
/* A conversion performed by a helper, separately from the enclosing call. */
CallPlan cplan_conversion(Compiler *c, int id, int op, int ci, const char *name);
/* Keep the operand's selected to_ary for a direct call. A class switch
   still needs its own lookup per arm. Pass -1 for the table lookup. */
CallPlan cplan_to_ary_conversion(Compiler *c, int id, int op, int ci, int mi);
/* Does the capture `mn` (a `method(:sym)` call) bind, on some subclass's
   instance, another method than its static target (method_obj_self_family)?
   A Method it makes then has no one target where it is used. */
int cplan_method_family(Compiler *c, int mn);
CallPlan cplan_method_call(Compiler *c, int id);
/* The same plan for a known lookup and a subclass's target. */
CallPlan cplan_method_target_plan(Compiler *c, int id, int mn, int mi);
/* The Method a capture (`k.method(:a)`) makes where it finds no method of
   the name and k's class answers respond_to_missing?: the method
   desugar_missing_method_obj made for it (its scope on the capture), whose
   call runs method_missing(:a, ...); -1 for none. method_obj_lookup binds it in
   call_target's miss. */
int cplan_capture_missing(Compiler *c, int id);
/* May capture id (`recv.method(:sym)` on an object of program class k)
   make a method_missing Method: k's chain holds no method of the name and
   no accessor of it (a stand-in a later include or prepend puts in front
   of none aside), no builtin does or may (one of Object's instance
   methods as the oracle lists them, of a builtin module k includes, or of
   a native class; any name where the chain holds a builtin class other
   than Object, an Array's, an Exception's or a Struct's subclass, whose
   methods the tables do not all list: ver_builtin_chain), no class under
   k has one, and k's method_missing and respond_to_missing? are each a
   def the record shows surely live where id runs (ct_met_version, in the
   call plan's frame)? 0 where the record cannot tell: the capture keeps
   its NameError. desugar_missing_method_obj makes the Method's methods
   where it answers 1. */
int cplan_capture_misses(Compiler *c, int id, int k, const char *sym);
/* Do both hooks answer on class k's chain, as cplan_capture_misses asks of every class but a reopened String? */
int cplan_class_hooked(Compiler *c, int k);
/* Can the capture use BasicObject's default method_missing? */
int cplan_capture_uses_default_missing(Compiler *c, int k);
/* The test a capture of target t runs first,
   respond_to_missing?(:a, include_private), which raises NameError when
   false (the method desugar_missing_method_obj made, its scope on t's
   def); -1 for a target no such test guards. */
int cplan_missing_guard(Compiler *c, int t);
/* Is scope t an entry whose arms test the visibility of name's versions on class k's instances, some of them open to a call
   that enforces it at some point of the run? */
int cplan_entry_may_open(Compiler *c, int t, int k, const char *name);
/* What capture id binds for t, an arm of its target's guard: the
   method_missing Method (cplan_capture_missing) where t is the stand-in a
   later include put in front of no method (inc_super_behind), else t's
   function (cplan_arm_fn), or t where it has none. */
int cplan_capture_arm(Compiler *c, int id, int t);
/* The scope whose function a Method of method t calls: t's own proc-form
   clone where t yields or takes a block (make_yield_proc_forms), t where it
   does not; -1 for a yielding t with no clone of its own (a version an
   entry splices in). */
int cplan_arm_fn(Compiler *c, int t);
CallPlan cplan_send_arm(Compiler *c, int id);
CallPlan cplan_exception_render(Compiler *c, int id, int ci);
CallPlan cplan_user(Compiler *c, int id);
int cplan_method_value_read(Compiler *c, int mi); /* may anything read def mi's value */
int cplan_method_value_named_only(Compiler *c, int mi);
/* The program's def a builtin's wrapper, method mi, stands for in place of
   the builtin where its Method is made (a reopen's def of the name), -1
   where it stands for the builtin, -2 where the record cannot tell */
int cplan_bam_reopen_target(Compiler *c, int mi);
/* Pin call node `node` to method scope `scope` (ver_pin, visibility 0): a
   bound builtin's wrapper body call runs the def its maker's site met, not
   the version a later reopen gives the name (the pin an entry's arm has) */
void cplan_ver_pin(Compiler *c, int node, int scope);
/* Is call node an entry's arm pinned to a version the program defines in a reopened builtin class (`class Array;
   def sum` under a condition)? Its dispatch then runs that def for the builtin receiver, not the builtin */
int cplan_ver_pinned_core_reopen(Compiler *c, int node);
/* A Proc form keeps the same bound calls as the yielding body. */
int cplan_clone_proc_body(Compiler *c, int body);
/* Drop node's pin (cplan_ver_unpin): a rewrite that turned the call into a
   dispatch placeholder must not keep resolving it to the pinned def. */
void cplan_ver_unpin(Compiler *c, int node);
/* Move node from's pin to node to, and give node also (>= 0) the same pin: a
   desugar that moved the call to a new node (fwd_branch_on_callable) and
   made a copy of it, where both still run the version the pin names */
void cplan_ver_pin_move(Compiler *c, int from, int to, int also);
/* A guarded String chain a builtin Method wrapper selects at capture. */
int cplan_bam_string_guard(Compiler *c, int cap, int scope);
/* The program's def of sym that the Method maker node site meets on the
   ancestors of builtin class cls up to own (NULL: all of them), the walk
   cplan_bam_reopen_target asks of a wrapper's classes, asked before there
   is a wrapper (desugar_builtin_method_obj) and for a boxed receiver's
   classes (emit_method_params_by_recv). The def's scope where a reopen
   gives it one live at the maker, -1 where none does, -2 where the record
   cannot tell. */
int cplan_builtin_reopen_def(Compiler *c, int site, const char *cls, const char *sym, const char *own);
/* An unresolved call on a builtin value with no such method. Keep the
   compiler refusal for a method the builtin has but we cannot emit. */
int cplan_missing_value_method(Compiler *c, int id, TyKind rt, const char *name);
/* Is the def mi (cplan_builtin_reopen_def's answer) of sym public where the
   Method maker node site runs: the visibility the record gives it there, not
   the final one (a `public :sym` that follows does not count)? Not where the
   record cannot tell it. */
int cplan_reopen_def_public(Compiler *c, int site, int mi, const char *sym);
/* How does public_method capture id close sym on a value of class cls, whose def of it is mi? SP_VIS_PRIVATE or
   SP_VIS_PROTECTED where the table's answer is the run's, CP_CLOSED_RUN where only the cells tell it (a word or a def
   that may not have run), 0 where it is public. */
int cplan_capture_arm_closed(Compiler *c, int id, int cls, int mi, const char *sym);
/* Visibility of a program definition or declaration on this builtin's
   lookup path at the capture, or -1 for no known override. */
int cplan_capture_builtin_vis(Compiler *c, int site, const char *cls, const char *sym);
/* How a Method of `sym` that node mn makes stands for each class of the
   program a boxed receiver may be of at run time, in ascending class order:
   CP_CARM_METHOD the def's scope the capture meets there (call_target's
   capture on the class); CP_CARM_ENTRY the scope of a version entry, where
   the capture finds one a run-time test of its cells picks (the arms of
   cplan_method_arms); CP_CARM_READER or CP_CARM_WRITER the attribute the
   capture met, or the class's own where no def is. A class with none has no
   arm (the receiver of it raises NameError). *n their count; the caller
   frees the list. */
typedef enum { CP_CARM_METHOD, CP_CARM_READER, CP_CARM_WRITER, CP_CARM_ENTRY } CplanClassArmKind;
typedef struct { int cls, mi; CplanClassArmKind kind; } CplanClassArm;
CplanClassArm *cplan_poly_capture_classes(Compiler *c, int mi, int *n);
CplanClassArm *cplan_capture_class_arms(Compiler *c, int mn, const char *sym, int *n);
/* Can capture id of sym, on a receiver typed as class over, run while no class from k, one under over, up to over has
   defined sym itself yet? */
int cplan_capture_override_late(Compiler *c, int id, int k, int over, const char *sym);
int cplan_alias_original(Compiler *c, int mi);
/* out has room for 2 * (VER_MAX_ARMS + 1) scopes, as for cplan_method_held. */
int cplan_capture_arm_bodies(Compiler *c, CplanClassArm arm, int capture, int *out);
int cplan_held_function(Compiler *c, int cls, int mi);
/* The functions or version entries a held Method can identify, caller frees. */
CplanClassArm *cplan_held_targets(Compiler *c, int mi, int *n);
/* Which boxed receivers are known to lack the requested method at
   capture. For public_method, root_vis is the inherited method visibility,
   or -1 without a program root. overrides lists the program classes
   with a different effective visibility. The caller frees both lists.
   class_value: a class value is asked too, by its class methods and the
   Class surface (a name that is not one of Object's, nor Class's or
   Module's private ones, which every class value has). */
typedef enum { CP_BAM_UNCHECKED, CP_BAM_BUILTIN, CP_BAM_NEVER } CplanBuiltinMiss;
typedef struct { int cls, vis; } CplanCaptureVis;
typedef struct {
  CplanBuiltinMiss builtin;
  int *missing, n, class_value, class_private;
  CplanCaptureVis *overrides;
  int root_vis, noverrides;
  /* (the classes whose method of the name has cells, a version the run may not have made yet where the capture
     runs: each class's cells, the respond_to? of the name reads them so, cplan_presence_cells; ncells of them) */
  int *cell_cls, ncells;
  struct CplanCells *cells;
  /* (the program's exception classes that lack the name, and those that define it: their objects have the
     builtin exception's box, so the runtime's surface test cannot tell them apart; nexc_miss and nexc_has) */
  int *exc_miss, nexc_miss, *exc_has, nexc_has;
} CplanCaptureGuard;
CplanCaptureGuard cplan_capture_guard(Compiler *c, int id, int wrapper, const char *sym);
/* The method scope call `id` runs when it asks for `name`: on cls's
   instance side through its chain, CT_CMETHOD on its class side, CT_OWN
   in cls's own table only, CT_TOP among the top-level functions (cls not
   read; main's singleton methods first for a call on main); ml->def_class
   (when asked) the class whose table holds it, left as it was where none is
   found; -1 for none. The one place a site asks "what does this call run": it answers
   from the tables by name (a redefined method's entry is its last
   definition), and binding a call to one of a method's versions (#9898)
   is decided here. `id` is -1 where a helper that serves calls is asked
   with no call (class_reopen_cmethod for a respond_to? test): the name's
   last definition. A question about a name rather than one call (is it
   defined, which classes answer it) and a method the language calls by a
   fixed name (`initialize`, `<=>`) ask the tables directly. A later
   prepend's general guard is that table answer; the copy has a shadow
   name reached only by arms and captures. */
/* CT_REACH asks the same lookup for an explicit route such as super.
   CT_CAPTURE selects the definition live at construction, or its entry
   when the constructor must select an arm at run time. CT_IMPLIED asks for
   a name the node does not itself call but makes CRuby call (a row of
   tools/implied_calls.yml), which passes the gate on the node's own names.
   CT_INCLUDED asks the method a module the top level includes brings, as
   seen from node id (cls is not read); the record is not asked for it yet.
   CT_PUBLIC marks a call that enforces visibility (an explicit receiver
   that is not self, public_send): where the arms of the entry it binds
   differ in visibility, it binds the face entry that raises for the
   private ones (VF_PRIVATE), or with CT_PROTECTED also for the protected
   ones (VF_PUBLIC: public_send, or a caller to which a protected owner is
   not open).
   CT_WRITER asks the instance side's writer: name is the attribute's base
   (`x`), and the call is the setter `x=` (an attr_writer's, or a def's of
   that name); without it, name is the method's own name, and a plain
   name that happens to end in `=` finds no attribute. */
enum { CT_CMETHOD = 1, CT_OWN = 2, CT_TOP = 4, CT_REACH = 8, CT_CAPTURE = 16, CT_IMPLIED = 32, CT_INCLUDED = 64, CT_PUBLIC = 128, CT_PROTECTED = 256, CT_NOFACE = 512, CT_WRITER = 1024, CT_METHODS = 2048, CT_SHARED = 4096, CT_ATTR = 8192 };
/* The no-site ask (id -1) of a dispatcher or a survey that takes the final tables' answer for a name, the call sites
   having none to give it: CT_METHODS asks the instance chain for the method scope as the table primitive answers it,
   without ct_member's attribute precedence (an attribute nearer than a def answers with the def's scope); the other
   sides (CT_CMETHOD, CT_OWN, CT_TOP, CT_CAPTURE) are as they are. CT_SHARED marks the ask of a reader the call sites
   share: a node's frame that is open keeps its read counted as the node's (--method-table-check) until the site asks
   the plan itself. CT_ATTR asks the attribute alone (the writer's with CT_WRITER): ML_ATTR where the chain holds
   one, whatever def is nearer, as comp_reader_in_chain answers it. An accessor has a load point: asked at a call (id >= 0), the ask answers none where no attr_*
   call of the name has run by the call's point (ct_attr_point); with no call (id -1) it is a candidate scan of
   every class, and an accessor with versions is reported as an `accessor` table answer. */
/* CT_NOFACE asks the instance lookup with no visibility face, as a call
   that enforces nothing does: a private def is found. It is the one flag
   that says so by itself; every other flag but CT_WRITER (which asks the
   writer of a call that enforces what the call does) and CT_CMETHOD (a
   class method's call's) also leaves the face off, by being a flag
   (ct_vis_flags). */
/* The face of a version entry (VerEntry.face): 0 the entry every arm of
   which runs its version, VF_PRIVATE one whose arms of a private version
   raise, VF_PUBLIC one whose arms of a private or a protected version do;
   VF_VCALL the entry of a variable-like call (`f`, no receiver, arguments
   or parentheses: nt_vcall) on a chain that holds an undef, whose undef
   arm raises CRuby's NameError for it, where the others raise
   NoMethodError (ct_call_face); VF_SUPER the entry of a super that may
   meet no version of the chain, whose raise is super's NoMethodError;
   VF_IMPLIED the entry of an implied conversion (a row of
   tools/implied_calls.yml's `conversions`) that may meet no version of the
   chain, whose else arm answers what the conversion does where the object
   has no method of the name (NtConversion.missing: NTM_KEEP, nil, the value
   kept), not a call's NoMethodError */
enum { VF_NONE, VF_PRIVATE, VF_PUBLIC, VF_VCALL, VF_SUPER, VF_IMPLIED };
/* A record index constructor still calls [] after lowering to new. */
const char *call_node_own_name(const NodeTable *nt, int id);
/* The names call node id itself calls, into out: a call's or an attribute
   target's name, a `recv.m op= v`'s reader and writer, the op of any
   `x op= v`; how many (0 for any other node). call_target binds a call of
   one of them to the method version it runs; a method the language calls
   for the node keeps the last version. Super contributes the enclosing
   method's original name. A send of a literal name (`send`, `__send__`,
   `public_send`) calls that name too, a second one. */
#define CALL_NAMES_MAX 3
int call_node_names(Compiler *c, int id, const char *out[CALL_NAMES_MAX]);
/* The calls node id makes CRuby make that the plan binds by version: an
   implied call whose lowering asks the plan which method it runs
   (cplan_implied_target), as its row of tools/implied_calls.yml says
   (NtImplied.planned), with the operand that receives it; none for a call
   that runs no builtin (ic_node_runs_builtin). Into buf[0..cap)
   when they fit, else an array it allocates, which the caller frees; their
   count in *count. The collectors that read call_node_names
   for a call's own names read these too: the entries' survey and
   reachability's version marks (ct_implied_classes), and the open
   histories' asks (ver_named_facts). A builtin's callbacks are not among
   them yet: their rows do not say which operand an asked callback lands on,
   nor with what arguments. */
struct IcCall;
struct IcCall *call_node_implied_names(Compiler *c, int id, struct IcCall *buf, int cap, int *count);
/* The name call node id finally calls: its own, or a send-family call's
   literal first argument (a send of a send unwound); *used is the number
   of arguments the sends took. NULL when that name is computed or absent. */
const char *call_sent_name(const NodeTable *nt, int id, int *used);
/* The names a send's name argument v may be where every value it can answer is a Symbol or String literal
   (`f ? :a : :b`: an if, unless or else of such, in parentheses or a statements list's last): at most cap of them
   into out from out[n], their count, or -1 for any other argument */
int sent_literal_names(const NodeTable *nt, int v, const char **out, int n, int cap);
/* The method a reopened Random or Enumerator (rt) gives call id's receiver
   ahead of the builtin: public, and surely defined when the call runs; -1
   otherwise, where the call stays the builtin's arms' to answer. */
int cplan_handle_reopen_mi(Compiler *c, int id, TyKind rt, const char *name);
/* The visibility word call node id runs (private, module_function, private_class_method, ...): its own name, or a
   literal send's (`K.send(:private, :m)`, `public_send` only of the public class-method words), also once the
   lowering retargeted it (send_blind, vis_enforce); *skip the
   arguments the send took ahead of the names. NULL for none: one a receiver other than self cannot call
   (`K.private :m`), or a send of a send. */
const char *vis_word_call(const NodeTable *nt, int id, int *skip);
/* A visibility word taking exactly one literal Symbol or String.
   When requested, *arg receives the argument node past any send. */
const char *vis_word_literal(const NodeTable *nt, int id, int *arg);
/* What call_target answers besides the scope. kind: ML_METHOD, a method the
   record proves (a placed version, or a name with one version that no call
   runs ahead of); ML_ENTRY, the scope of an entry (or the copies' entry)
   whose cells tell at run time; ML_NONE, no method, or a call the record
   proves runs before every version (and the builtin an entry's else arm
   pins); ML_OBJECT, a call on main's ask (CT_TOP) that meets a version of
   Object's (ct_top_chain): no method of its own, as the call's ask on
   Object binds it, with self as receiver; also a class capture that meets
   the inherited root before a singleton def. ML_TABLE, the record gave no
   proof and the answer is the table's
   last definition, for the reason in why. n: how many versions the call's
   window reaches (elab_method_span), 0 when no window was asked, -1 when
   the answer is the table's for want of a version or an entry, or because
   the call is in a body that never runs; copies: the answer is the copies'
   entry. survey: set by the two passes that ask which entries the calls
   need (ver_need, cplan_sg_version), whose answer is not kept. def_class:
   the class whose table holds the method, written only where one is found,
   so a caller that presets it finds it as it was (not so for
   cplan_super_target and cplan_super_chain_mi, which set *ml whole). from:
   the class a super's lookup started from, written by those two only.
   bowner: where no program method answers a super, the builtin class or
   module whose method it reaches (builtin_super_owner: its table's name),
   NULL for none; written by cplan_super_target only.
   kind is read by cplan_resolve_super, cplan_presence, cplan_implied_target,
   cplan_boxed_to_ary_classes and cplan_main_singleton_call, and ML_OBJECT by
   cplan_missing and method_obj_lookup, ML_BUILTIN by cplan_missing; why by the method-table check
   (mtab_table), and an ML_NONE's (MLW_RECORD) by cplan_presence.
   ML_SINGLETON: a call on main that main's own singleton answers by the
   core's method it has from the start (`to_s`, `inspect`:
   elab_main_singleton_at), ahead of Object's table; no method of the
   program's. ML_ATTR: an attribute answers (attr_reader, attr_writer, a
   Struct member) and no method of the instance side's chain ranks ahead of
   it, as CRuby's lookup finds the nearer definition (a def of the same
   class wins a tie); the scope is -1, def_class the class that declares
   the attribute. Asked with CT_WRITER, the writer. ML_BUILTIN: the call
   binds the builtin's own method of the name it asks (cplan_builtin_call),
   whatever the program defines under it; the scope is -1. A reader that
   proves a method absent (cplan_missing) reads it as answered. Never for a
   CT_REACH, CT_CAPTURE or CT_IMPLIED ask, or a name the call does not call
   itself. */
typedef enum { ML_METHOD, ML_ENTRY, ML_NONE, ML_OBJECT, ML_TABLE, ML_SINGLETON, ML_ATTR, ML_BUILTIN } MlKind;
/* why the table answers: no window, an unplaced capture, or a hook none
   beside a def the record does not place (UNPLACED); the
   chain moves inside the window (MOVES); two or more versions, or a window
   with no version, and no entry (MANY); a version the plan cannot map
   (UNMAPPED); the record says no version while the table answers one,
   or the window's version is not the one an explicit call of the name
   binds (DISAGREE); a body that never runs (NEVER); a versioned name answered
   without asking the record, as for a call with no node or a name the node
   does not itself call (UNASKED); a Method's arm on a class whose accessor
   the tables have and whose capture meets neither a version of it nor a
   def (cplan_capture_class_arms: ACCESSOR); a visibility the plan
   answers from the tables, for a name whose visibility the record may tell
   apart where it has no answer at the call (cplan_method_vis: VIS). For ML_NONE: the record's none
   (RECORD): for a method, none is live at the call's point and the call
   takes no version entry to tell a later run, so it raises there wherever
   it runs, as nothing proves it runs after a def; for a name the tables
   hold no method scope of (an accessor's), asked only under CT_REACH, the
   record proves the call runs before every version of it
   (ct_before_versions). Any other why on an ML_NONE (0, or UNASKED from
   cplan_hook_target) is a none the tables give. HELD, on cplan_hook_target's
   ML_TABLE with no method: the tables hold none for the class, but its
   constant is also written with a value (const_writes_hold_value), the
   class at run time, whose method they need not hold */
typedef enum { MLW_UNPLACED = 1, MLW_MOVES, MLW_MANY, MLW_UNMAPPED, MLW_DISAGREE, MLW_NEVER, MLW_UNASKED, MLW_ACCESSOR, MLW_RECORD, MLW_VIS, MLW_UNDEF, MLW_HELD } MlWhy;
/* unsure: the answer is one for a body the fixpoint has not reached yet,
   which asked no entry; the plan keeps no memo of it (ct_version). behind:
   a super's, the scope + 1 of the method CallPlan.nil_mi names */
typedef struct { MlKind kind; unsigned char why, copies, survey, unsure; short n; int def_class, from, behind; const char *bowner; } MethodLookup;
#if !defined(SP_CODEGEN_TU) || defined(SP_CODEGEN_ALLOW_CALL_TARGET)
/* ml (NULL for a caller that wants the scope only) */
int call_target(Compiler *c, int id, int cls, const char *name, unsigned flags, MethodLookup *ml);
#endif
/* The method the tables give cls for `name`, for a question about the program
   and not about a call of it (may the method run at all, does a word name
   one): there is no point of the program to ask the record at. */
int cplan_table_method(Compiler *c, int cls, const char *name, unsigned flags);
/* May an instance of cls answer `name` with a method of the program's, or meet
   an undef of it? 0 lets a pass that asks every class of the program skip the
   lookup at the call (cplan_implied_target). */
int cplan_may_answer(Compiler *c, int cls, const char *name);
/* the method `recv.instance_method(:sym)` on a boxed receiver captures for the Class object of k (analyze_util.c) */
int boxed_class_instance_method_target(Compiler *c, int id, int k, const char *sym, MethodLookup *ml);
/* Does an attribute (attr_reader, attr_writer, a Struct member) answer this
   ask: call_target's answer has no scope and its kind is ML_ATTR? *out
   (optional) is call_target's, so def_class names the class declaring it. */
int call_attr_target(Compiler *c, int id, int cls, const char *name, unsigned flags, MethodLookup *out);
/* Does a method or an attribute answer this ask (call_target's scope, or
   ML_ATTR)? Its negation is "nothing of the program's answers". */
int call_answers(Compiler *c, int id, int cls, const char *name, unsigned flags, MethodLookup *out);
/* Does the program give every object `name`, as call id asks it (-1: as the
   load phase ends): a method of Object's or Kernel's (with basic,
   BasicObject's too), or of a module one of them mixes in, by call_answers
   with flags (CT_METHODS: the method alone; 0: an attribute too)? */
int cplan_object_side_answers(Compiler *c, int id, const char *name, unsigned flags, int basic);
/* Does call id of `name` on a receiver typed as class cls dispatch on the
   receiver's run-time class: cls cannot answer the name as a call asks it
   (an attr_writer's `x=` is no method of it), while a subclass can? The
   static type is only what the receiver was typed as (`self` in an
   inherited method is any subclass's instance), so the call is a poly
   dispatch, and its value what the arms answer. */
int cplan_subclass_dispatch(Compiler *c, int id, int cls, const char *name);
/* The scope that receives a block through a chain of bare `target(...)`
   bodies, or -1 if the chain cannot be followed to a yielding method or
   one with a named block parameter. */
int cplan_forwarded_yield_target(Compiler *c, int mi);
/* A super's parent-chain target, asked from class par under name; ml (NULL
   for the scope only) is call_target's, with from par (the lookup's start,
   whatever class answered: ml->def_class) */
int cplan_super_chain_mi(Compiler *c, int id, const Scope *s, int par, const char *name, MethodLookup *ml);
/* The method `super` in s reaches (its prepend chain's next, else the parent
   chain's); ml as call_target's, and ml->from the class the lookup started
   from (-1: a prepend chain with no next) */
int cplan_super_target(Compiler *c, int id, const Scope *s, MethodLookup *ml);
/* The class a super in instance method scope s starts its chain at: the parent (Object for a root class), but
   none for a class with no program superclass that sits under a builtin answering the name ahead of Object (an
   exception, an Array, a Struct): the builtin's method is the answer, and a reopening of Object's is behind it.
   Every reader of a super's target starts here. */
int cplan_super_start(Compiler *c, const Scope *s);
/* The native class's binding (an index into Compiler.native_methods) a super node id whose arm is BSUP_NATIVE runs:
   of the name and count the plan found, and of the arguments' kinds; -1 for any other super */
int cplan_super_native(Compiler *c, int id);
/* The shape of the argument list super node id in scope s passes, spelled as a call's (an explicit one's own, a bare
   super's the method's parameters, as lower_builtin_supers spells them): SAS_SPLAT for a spread (a `*`, a `(...)`
   passed on, a rest parameter), SAS_KW for keywords (a keyword hash, a `**`, keyword parameters), SAS_FWD for a
   `(...)` passed on, SAS_UNSPELLED for a bare super whose parameters no call spells (a destructured one, `**nil`, a
   `(...)` beside a keyword), SAS_BARE for a super that passes what a bare super does: a bare one, and a `super(...)`
   from a method whose parameters are its `...` alone (the shape is then the bare super's) */
enum { SAS_SPLAT = 1, SAS_KW = 2, SAS_FWD = 4, SAS_UNSPELLED = 8, SAS_BARE = 16 };
unsigned cplan_super_args_shape(Compiler *c, int id, const Scope *s);
int cplan_def_forwards(Compiler *c, const Scope *s);   /* is the method of scope s a `(...)` forwarder? */
/* The shape of a bare super's argument list in scope s: the method's parameters, as a call spells them (SAS_* above,
   always SAS_BARE but for a destructured or unnamed positional). With mixed, a `(...)` whose calls pass different
   counts is SAS_UNSPELLED too: its slots hold the most any passes, which a call that passed fewer did not. The one
   decider of whether super_zsuper_args (analyze.c) can spell them. */
unsigned cplan_zsuper_shape(Compiler *c, const Scope *s, int mixed);
/* Does super node id's arm (CallPlan.bsuper) answer from the object itself: its address (BSUP_SAME), its frozen bit
   (BSUP_FROZEN), the object (BSUP_SELF), or Kernel's row over it (BSUP_KERNEL_ROW)? A by-value object
   (an_phase_value_types) has none of them. */
int cplan_super_reads_self(Compiler *c, int id);
/* Does super node id, in a class method, raise CRuby's NoMethodError that names its receiving class: no method of the
   program's and no builtin's arm answers it (BSUP_NONE), no builtin row is left above the definition,
   and it is no method_missing's (whose super is BasicObject#method_missing's, naming the call) nor a
   defined?'s operand (never called)? The message, built when it is read, asks the class its name, then its inspect,
   so none of those methods of its class's ancestors and descendants may itself super into Module's with no arm. */
int cplan_super_names_class(Compiler *c, int id);
/* For a bare or parameter-preserving super replacing a builtin, how
   to report the missing call with the forwarded arguments. */
enum { FSE_NONE, FSE_MISSING, FSE_SUPER };
int cplan_forwarded_super_error(Compiler *c, int id);
/* Is super node id, in a class method, the call of a definition hook (`inherited`, `method_added`) that only a builtin's no-op answers? */
int cplan_core_hook(Compiler *c, int id);
int cplan_kernel_def(Compiler *c, const char *name);   /* a version of the name's top-level history is a program Kernel def */
/* Is the one value of id (past parentheses and statement lists, vp_one:
   `(eff; throw :t)`, the form desugar_diverging_args builds, too) a call
   to a Kernel function that never returns: a receiverless raise, fail,
   throw, exit, exit! or abort that no method of the program answers (a
   class's own `exit`, a top-level def: cplan_kernel_shadowed; a
   descendant's, which the plan binds: cplan_user_in's CPX_BOUND)? The row's flag
   (is_diverging_call) names the functions; iec and emc are the classes the call is read in, -1 for the
   tree's own. The owner of "this call never returns" for inference, the
   plan and the emitters; only the load record (analyze_elab.c lr_stmt_leaves and
   lr_body_leaves, built before any plan exists) reads the row flag alone. */
int cplan_kernel_diverges(Compiler *c, int id, int iec, int emc);
/* ...of those, a raise or fail */
int cplan_kernel_raise(Compiler *c, int id, int iec, int emc);
/* Does the one value of id never come: a Kernel function that never returns (cplan_kernel_diverges) or a bare call
   the owner raises for where it runs (cplan_bare_raises_at)? The owner of "this arm gives no value" for the joins of
   inference (a branch, a rescue modifier, a method's tail) and the emitters that place a value. */
int cplan_diverges(Compiler *c, int id, int iec, int emc);
/* Keep (on) the whole program's facts cplan_scope_runs_only_inherited reads
   as first gathered, or gather them again at the next edit (off), for a pass
   whose edits only take away code that never runs (desugar_diverging_args):
   every fact is a name or form that may be there, so facts gathered before
   such an edit still hold, and answer no narrowing the program lost. The
   pass's edits leave the table marked, so the first ask after it gathers
   them again. */
void cplan_hold_self_only_facts(Compiler *c, int on);
/* Does the Class row for call id, named name, on the class value recv answer
   the call? Not where a class method of the program's does (the plan binds
   it a target), nor where the row is a private method's and the call names
   an explicit receiver and does not ignore visibility (a send does): that is
   NoMethodError. */
int cplan_class_row(Compiler *c, int id, int recv, const char *name);
/* How many positionals call id's trailing keyword hash adds for a callee
   whose keyword fact is kwpos (builtin_kw_positional): 0 for none, a hash
   that spreads nothing (`**{}`, `**nil`) or keywords the callee takes; 1 for
   one it passes as a Hash (a key, or the full branch split_kwsplat_calls
   made, whose hash is not empty); -1 where the run time decides (an open
   `**` the split left: under defined?, beside a splat, or one whose callee
   no fact speaks for). 0 for a call with no keyword hash. */
int cplan_hash_positionals(Compiler *c, int id, int kwpos);
/* The same for builtin cls's method `name` (its class method where cside),
   by its keyword fact (builtin_kw_positional). A method that takes the one
   keyword builtin_kw_taken names and passes a hash with any other key on
   counts that hash: 1 where a literal key is another or the hash is the
   full branch of a split (split_kwsplat_calls tests for another key), 0
   where every element is that keyword or spreads nothing or the hash is
   the split's other branch, -1 where a `**` operand is the run time's
   (the split, which runs from the method's most positionals on, gives each
   of its branches a count). */
int cplan_builtin_hash_positionals(Compiler *c, int id, const char *cls, const char *name, int cside);
/* Does the keyword hash or Hash literal h hold a key other than `key`: 1
   where a literal key is another (in a `**{...}` literal too); 0 where
   every element is `key:` or spreads nothing; -1 where a key or a `**`
   operand is the run time's (`k => v`, `**h`). */
int cplan_hash_holds_key_past(Compiler *c, int h, const char *key);
/* A generic builtin entry has a separate call for every argument
   count the builtin rows cover. Its receiver and operands are boxed. */
#define BI_GENERIC_MAX 4
typedef struct {
  int lo, hi, most, maxn;
  int self, el[BI_GENERIC_MAX], call[BI_GENERIC_MAX + 1];
} BuiltinEntry;
int cplan_bind_builtin_entry(Compiler *c, int id, const char *name);
void cplan_record_builtin_entry(Compiler *c, int id, const char *name, BuiltinEntry entry);
int cplan_is_entry_call(const Compiler *c, int id);
int cplan_builtin_entry(const Compiler *c, int id, const char *name, BuiltinEntry *out);

/* The fallback of a program dispatch can spread a source splat at
   zero, one or two arguments. Keep those shapes local to the site.
   kw: the written keywords after the splat (spread_written_keywords), which each
   shape keeps as its last argument, or -1. */
typedef struct {
  int call, recv, block, kw, lo, hi, el[2], args[3];
  const char *name;
  TyKind result[3];
} BuiltinSpread;
void cplan_record_spread(Compiler *c, BuiltinSpread spread);
BuiltinSpread *cplan_spread_at(Compiler *c, int index); /* analysis writer */
const BuiltinSpread *cplan_spread(const Compiler *c, int id);
BuiltinSpread an_spread_operands(Compiler *c, int id);
int spread_written_keywords(const NodeTable *nt, int id);
int spread_keywords_count(const char *name);

/* Results of the builtin side of a call that also reaches program
   methods. Analysis records the unjoined answers before codegen. A view
   with a different signature cannot use the original call's result. */
typedef struct { TyKind answer, bare, hash, array, conversion, class_value; } CallArmResults;
void cplan_record_arm_results(Compiler *c, int id, TyKind rt, CallArmResults results);
int cplan_class_builtin_arm(Compiler *c, int id, const char *name);
int cplan_json_class_ret_disagrees(Compiler *c, int id);
TyKind cplan_class_arm_result(Compiler *c, int id);
TyKind cplan_splat_conversion(Compiler *c, int id);
TyKind cplan_builtin_result(Compiler *c, int id, int omit_block);
TyKind cplan_builtin_default(Compiler *c, int id, const char *name, int argc, int omit_block, int count_arm);

/* Match the builtin row at the supplied receiver family's emission stage.
   A negative stage accepts any stage and only unguarded rows. When argcp
   is supplied, it receives the call's operand count when the family has rows. */
const struct BuiltinOp *cplan_builtin_op_row(Compiler *c, int id, TyKind rt, const char *name, int stage, int *argcp);
/* Classify an Array#push / #<< / #append call in the current call view. */
typedef enum {
  CP_PUSH_NONE = 0,     /* not an Array push builtin call (or answered by user method) */
  CP_PUSH_ONE,          /* single positional value onto Int/Float/Str/Poly Array */
  CP_PUSH_LIFT_LITERAL, /* typed Array literal pushed a heterogeneous element */
  CP_PUSH_SPECIAL       /* multi-arg, splat, block, ptr-array, or fresh-widened receiver */
} ArrayPushKind;
ArrayPushKind cplan_array_push(Compiler *c, int id, TyKind rt);
/* The boxed display or Symbol fallback when it can answer the given slot. */
const struct BuiltinOp *cplan_boxed_fallback_row(Compiler *c, int id, const char *name, TyKind slot, int *argc);
/* The boxed receiver of a call that can use builtin display bytes at an
   immediate text consumer, or -1 if it needs the ordinary result. */
int cplan_builtin_display_operand(Compiler *c, int id);
/* The builtin operation selected for this call when it returns a String
   handle directly. User dispatch and declinable builtin rows have their own
   result representations. */
const struct BuiltinOp *cplan_builtin_handle_row(Compiler *c, int id);
/* Fresh variant for inference: resolves user dispatch without writing to the
   per-node call-plan memo. */
const struct BuiltinOp *cplan_builtin_handle_row_fresh(Compiler *c, int id);
/* The class-side row (bop_class_find) call id takes on builtin class cls,
   its constant receiver: NULL where none of cls's singleton chain has one,
   or where a class method the program gives a class of the chain, up to
   the row's own, stands in front of it (`class IO; def self.select` is
   what File.select runs). A Class.new or Module.new row is the call's
   only where the plan answers the call (cplan_class_new). */
const BuiltinClassOp *cplan_builtin_class_row(Compiler *c, int id, const char *cls);
/* Is program class ci the site class of classes made at run time
   (ClassInfo.rt_site): its instances carry the class each was made from,
   and a value of its class may be any of them? A site with no block is one
   only where the program answers class identity per evaluation
   (Compiler.rt_identity_per_eval). ci -1: does the
   program have any such class? */
int cplan_rt_site(const Compiler *c, int ci);
/* Do the presence flags of the program's classes hold the order they were made in, so Class#subclasses lists them
   newest first (g_cgp.subclass_order)? */
int cplan_subclass_order(Compiler *c);
/* ...is ci or a class below it one (ClassInfo.rt_family)? */
int cplan_rt_family(const Compiler *c, int ci);
/* What a Class.new or Module.new evaluated more than once answers
   (desugar_class_new_blocks noted it, EB_RT_SITE / EB_RT_BARE), and in
   *site (NULL: not asked) its site class: CNEW_RUNTIME, a class of its own
   at each evaluation; CNEW_STATIC, the site class itself, where its family
   or its block cannot have records (register_rt_sites) and the call has a
   block, as every evaluation answered before; for a call without a block
   whose site is no run-time site (cplan_rt_site), refused (feature_limit):
   CNEW_MIXED where that is only because the program does not answer class
   identity per evaluation (Compiler.rt_identity_per_eval), CNEW_REFUSED
   where its family or its body cannot have records; CNEW_NONE for any
   other call. */
enum { CNEW_NONE, CNEW_RUNTIME, CNEW_STATIC, CNEW_REFUSED, CNEW_MIXED };
/* May the class value at node (-1: one no node gives) be a class made at
   run time, its id a record's: a site class's Class object is in its class
   fact, or the fact is not bounded, in a program that has one? A constant
   that names a class (the program's or a builtin's, elab_class_ref_at) is
   that class, never a record's; one that holds a class value is asked as
   any value is. */
int cplan_class_value_may_be_rt(Compiler *c, int node);
/* `k.instance_method(:m).bind_call(o, ...)` whose target k's class picks
   at run time (class_value_instance_method_sym) or whose one target a site
   class owns (cplan_rt_site), and that bind_call lowers (an obj that is no
   splat, an arm for each class, cplan_bind_call_gap): k's node, -1 for any
   other call. The call binds through emit_bind_call_boxed, each arm checking o against the class
   k holds, which may be made at run time, so the lookup is no use that runs
   the site class's method in that class's place (cplan_rt_class_method_object). */
int cplan_bind_call_rt_owner(Compiler *c, int id);
/* A miss keeps a String until the spelling has an ID. A nonempty
   cell tracks whether an eval or definition has supplied one. */
void cplan_symbol_proc_id(Compiler *c, int id, int body, int bind);
const LocalVar *cplan_next_computed_ivar_id(Compiler *c, int *cursor, const char **name);
const LocalVar *cplan_ivar_id_write(Compiler *c, int id);
int cplan_method_string_name(Compiler *c, int id, int arg, const char *name, char cell[32]);
int cplan_class_new(const Compiler *c, int id, int *site);
/* Is node a statement of a site class's body, of a site whose classes are
   made at run time, that each evaluation runs on the class it makes
   (emit_op_class_new) and the body does not: the call of the block's
   statements that run again (cn_rt_body)? cplan_rt_site_body: the class
   method those statements of site class ci moved to, which each evaluation
   calls; -1 for none. */
int cplan_stmt_at_evaluation(Compiler *c, int node);
int cplan_rt_site_body(Compiler *c, int ci);
/* A call that builds an instance of an Array or Hash subclass (or, with
   `[]`, of a Struct or Data class: cplan_as_new) from its arguments through
   a Class value known only at run time (a parameter, an element, a call's
   answer): `k[..]` while no class of the program defines a class method
   `[]` (in any program: Array and Hash themselves answer it), or
   `k.new(..)` with arguments. The one place that says
   so; inference, the kind evidence, the instantiation pass and the emitters
   read it. */
typedef enum { CVC_NONE, CVC_AREF, CVC_NEW, CVC_NEW_VECTOR } CvCtor;
CvCtor cplan_cv_ctor(Compiler *c, int id);
/* ...the same on the call's shape alone, for the census ahead of the type
   fixpoint (compute_instantiated): it reads no type (a constant receiver is
   judged by its writes, class_recv_may_be_dynamic), and a `[]` it answers
   CVC_AREF is one whose receiver may hold a Class value, which
   cplan_cv_ctor then asks the receiver's type to settle */
/* Does class k define instance_eval / instance_exec (call id's name) itself,
   in a class of the program's (not a reopened builtin)? A boxed receiver
   that may be one of its instances calls that method, not the builtin's
   splice. */
/* Is call id, an instance_eval or instance_exec, to be compiled as if only the methods of the program's own classes counted
   (the queries below answer so)? It is where it may run a method of the program's that has no use for its block, is not
   marked by cplan_ie_note_defs, has a super that is the builtin's, may hand its block an Array or Hash on an unboxed self,
   or is one of Comparable, Enumerable or an exception class beside exception classes of the program's. */
int cplan_ie_plain(Compiler *c, int id);
/* Mark each def of the two names, before a pass rewrites it, that stands in a class or module body or a class_eval's block
   at the top level, in no condition, loop, method or other block, and takes no parameter apart: a call that may run another
   one is plain (cplan_ie_plain), and so is one whose block has keyword parameters. */
void cplan_ie_note_defs(Compiler *c);
/* ...has the program such a method of the name? (a boxed receiver's call) */
int cplan_ie_plain_name(Compiler *c, const char *name);
/* ...the method such a call is proven to run on class k, -1 for none and
   for a builtin class's that only a run-time condition puts there */
int cplan_ie_target(Compiler *c, int id, int k, const char *name, unsigned flags, MethodLookup *out);
int cplan_ie_bo_mi(Compiler *c, int id, const char *name);
/* ...with the ones Object and BasicObject give it */
int cplan_ie_own_mi(Compiler *c, int id, int k, const char *name);
int cplan_ie_own_class(Compiler *c, int id, int k);
/* May a class of the program have an instance_eval or instance_exec (name) of its own? */
int cplan_ie_has_own(Compiler *c, const char *name);
/* The classes that can be such a class for a method name, ascending: the
   classes with a method or an alias of the name and the classes under
   them, or every class where a module has one. Made once while the
   classes and the scope index stand still; the callers ask
   cplan_ie_own_class of these only. */
const int *cplan_ie_own_cands(Compiler *c, const char *name, int *n);
/* ...is there any such class (takes_block: bit 1 where one's method takes
   the call's block, by a block parameter or a yield; bit 2 where one's
   method forwards all its arguments or calls super and has no block
   parameter to be handed the block through)? */
int cplan_ie_own_any(Compiler *c, int id, int *takes_block);
/* ...and is the call split by class (emit_ie_own_split)? Not where the
   block cannot be handed to the class's method as a Proc reading its self
   at run time (ie_own_split 2, build_ie_map): the builtin's splice then
   runs for every value. */
int cplan_ie_poly_own(Compiler *c, int id);
/* 1 when a boxed receiver resolves to a program-defined instance_eval or
   instance_exec across BasicObject and Object (BasicObject defines the method,
   or Object defines the method and each BasicObject subclass defines it too). */
int cplan_ie_poly_all_own(Compiler *c, int id);
/* 1 when a typed non-object receiver of type rt resolves to a program-defined
   instance_eval or instance_exec (a class method, a reopen of the receiver's
   builtin class, or a reopen of Numeric, Object, or BasicObject). */
int cplan_ie_nonobj_own(Compiler *c, int id, const char *name, int recv, TyKind rt);
/* 1 when a non-literal TY_BOOL receiver calls instance_eval or instance_exec
   and exactly one of TrueClass and FalseClass defines the method, or a
   TY_EXCEPTION one does and a class below Exception defines it: rebox so
   emit_ie_own_split runs the program method for that side and BasicObject's
   builtin for the other. */
int cplan_ie_typed_split(Compiler *c, int id, const char *name, int recv, TyKind rt);
/* What an instance_eval or instance_exec call runs on a receiver of type rt: the builtin's method, one of the
   program's for each value, or one or the other by the value's class (a boxed receiver, a Boolean one side
   has the method for, an object a subclass overrides it for). recv is the receiver's node, -1 for self. */
enum { IE_RUN_BUILTIN = 0, IE_RUN_OWN, IE_RUN_SPLIT };
int cplan_ie_recv(Compiler *c, int id, int recv, TyKind rt);
/* Integer's own instance_eval or instance_exec (name) for a boxed Bignum at call id (-1: any call's): none, one that does
   not read self, which the dispatch's Integer arm runs, or one that does, which no arm can. */
enum { IE_BIG_NONE = 0, IE_BIG_FREE, IE_BIG_SELF };
int cplan_ie_big(Compiler *c, int id, const char *name);
CvCtor cplan_cv_ctor_shape(Compiler *c, int id);
/* ...whether a call of form f builds an instance of class k when its
   receiver holds k: a subclass of Array or Hash that runs no constructor of
   its own for the call (`new` reaches an initialize or a self.new; `[]`
   skips an initialize, as CRuby's does); the initialize is the one in force
   where call id runs (cplan_hook_target; -1, the table's, for a survey) */
int cplan_cv_ctor_class(Compiler *c, int id, CvCtor f, int k);
/* ...and whether class k is one call id builds: one cplan_cv_ctor_class
   takes that the receiver may hold (poly_cls_value_reaches) */
int cplan_cv_ctor_builds(Compiler *c, int id, int k);
/* Does `x[...]` (id) on a boxed value build an instance of class k, an Array
   or Hash subclass, where x holds k itself? Only where the class fact knows
   the values of x: an index of a value from anywhere builds none. */
int cplan_boxed_aref_builds(Compiler *c, int id, int k);
/* Does call id construct class k, when its receiver holds k, as `new`
   does (the class's initialize or a record's generated constructor taking
   the arguments)? A `new`, and a Class value's `[]` (cplan_cv_ctor) on a
   Struct or Data class, whose `[]` is its `new` (CRuby's Struct::[] and
   Data::[], which never run a `new` the program defines). With k < 0: on
   some class of the program. Which classes the receiver may hold is the
   reach facts' (dynamic_new_may_reach, new_recv_classes). */
int cplan_as_new(Compiler *c, int id, int k);
/* Does call `id`, which has no receiver, take the BOP_KERNEL row of its name: an internal row for a call the compiler made, any other where no method of the program's own (a top-level function or the enclosing class's) answers the name? */
int cplan_kernel_row(Compiler *c, int id, const char *name);
/* 1 when call id, on a boxed receiver, has the class value's arm of a
   reflection that answers an Array (ancestors, included_modules,
   subclasses: poly_class_reflect_arm) */
int cplan_poly_reflect_array_arm(Compiler *c, int id);
/* 1 when name is a reflection a boxed class value may answer (codegen_poly_plan.c) */
int poly_is_cls_reflect_name(const char *name);
/* Does the call id on a known class (recv) run the program's own class
   method of a Class or Module reflection name (superclass, ancestors,
   instance_methods, ...) in place of the builtin? Not when that method, and
   each above it its `super` reaches, only hands its parameters on to a
   `super` that reaches the builtin: the builtin path answers the same. */
int cplan_own_class_reflection(Compiler *c, int id, int recv, const char *name);
/* Is name one of the reflections cplan_own_class_reflection asks about? */
int cplan_class_reflection_name(const char *name);
/* Is class value recv, of call id, proven a Class and not a Module: a program
   class (not a module) it names, a core class, `Class.new`, `self` in a class
   body, or a superclass reference of a class made (the fired hook's receiver)?
   A Class-only row (BOPF_CLASS_ONLY) answers a call on such a receiver only. */
int cplan_recv_class(Compiler *c, int id, int recv);
/* the classes a call of a versioned name (ct_version_named) may run on,
   each handed to fn with the flags call_target is asked with */
int ct_version_named(Compiler *c, const char *nm);
/* The classes of a name with several versions, as pairs of a class and its side (1: the class side), *n of them:
   those that hold two or more, the ones a call on an unknown receiver may bind an entry for. Good until the next ask. */
const int *ver_holders(Compiler *c, const char *nm, int *n);
int ct_version_marked(Compiler *c, const char *nm);
void ver_hold_free(Compiler *c);
void ver_active_free(Compiler *c);
void main_chain_free(Compiler *c);   /* the main-chain fact's memo (ct_main_chain) */
void ver_chain_free(Compiler *c);
void new_inits_free(Compiler *c);
void new_sites_free(Compiler *c);
void attr_facts_free(Compiler *c);
void exc_writers_free(Compiler *c);
/* the method call id reaches when it can reach only main's own method of
   name, -1 for none (a call on main where main's method is defined) */
int ct_main_target(Compiler *c, int id, const char *name);
typedef void (*CtClassFn)(Compiler *c, int id, const char *nm, int k, unsigned flags, void *arg);
void ct_version_classes(Compiler *c, int id, const char *nm, CtClassFn fn, void *arg);
/* ...for each call node id makes that the plan binds by version
   (call_node_implied_names) of a name `versioned` answers (ct_version_named,
   ct_version_marked): the classes the operand its row names may be, on the
   instance side, asked with CT_IMPLIED. The receiver walk above and this one
   resolve where a call lands in one place (ct_landing_classes) */
void ct_implied_classes(Compiler *c, int id, int (*versioned)(Compiler *, const char *), CtClassFn fn, void *arg);
/* the version entries a call whose version is known only at run time
   reaches, and the run-time cells they read (#9898) */
void ver_entries_build(Compiler *c);
void ver_prepend_cell_name(int cell, char out[32]);
/* Once the last reachability has run: which version cells no emitted code
   reads, so the C writes none of them (Compiler.ver_cell_dropped) */
void ver_cells_settle(Compiler *c);
/* The global holding the visibility of the history a guarded call reads
   (CallPlan.vis_cell): an Integer, SP_VIS_PRIVATE where the live version is private. NULL
   for a call with no guard, and for a cell no emitted code reads (ver_cells_settle) */
const LocalVar *cplan_vis_cell_var(Compiler *c, const CallPlan *p);
/* The global holding the version cell of the undef of `name` that class cls inherits from below class `above` (or makes
   itself): the undef has run where it holds *n. NULL where there is none, where the method has another version there,
   and for a cell no emitted code reads. */
const LocalVar *cplan_undef_cell_var(Compiler *c, int cls, int above, const char *name, int *n);
/* The cells of the undefs a super_method of a Method of scope mi passes on its way to the class of the method it names
   (cplan_super_method_target): one that has run, its cell g[i] holding n[i], stops the lookup, and the super_method is
   nil. How many, at most max. */
int cplan_super_undefs(Compiler *c, int mi, const LocalVar **g, int *n, int max);
/* Does a module Object includes have a method `name` of its own, which answers a call on any object while a private
   top-level def of the name has not run? */
int cplan_object_mixin_answers(Compiler *c, const char *name);
/* Is global g such a cell? */
int cplan_cell_dropped(const Compiler *c, const LocalVar *g);
/* Is node id a write of such a cell the plan made (ver_cell_node), which the
   C leaves out? A write of the program's own to a global of a cell's name is
   written. */
int cplan_cell_write_dropped(Compiler *c, int id);
/* The k-th (from 0) of the visibility cells visibility word `id` writes as
   its own call runs (*g), and the value it writes there (*v): where the
   word stands inside an expression (`c && public(:m, :n)`), which may not
   run when its statement does, so no write beside the statement can stand
   for it (ver_cells_put). *g is NULL for a cell no emitted code reads. 0
   past the last, and for any other node. The cells of an include that
   brings Kernel into a class come after the visibility cells, each written
   as 1; *only is the class whose cell it is where the include writes the
   cells of several classes by the class it ran on (_sp_cls), else -1. *elem is the element of the word whose name it is,
   for a name the word changes only where the names ahead of it the run's cells decide are present (written between the
   tests of those names, emit_vis_word_absent), else -1. */
int cplan_vis_cell_after(Compiler *c, int id, int k, const LocalVar **g, int *v, int *only, int *elem);
/* The name of class cls's Kernel cell, `$__spinel_kern_<cls>`, which a blank slate's readers test where an include
   brings Kernel into it at run time (cplan_class_kernel: KERN_CELL), and whether the class method of scope index
   scope holds an include that writes the cells of several classes by the receiving class, which the method then
   takes (cmethod_takes_self_cls). */
int cplan_kern_site_by_class(Compiler *c, int scope);
/* elab_class_kernel with the cells: KERN_CELL for a class whose chain lacks Kernel and holds a class or module an
   include of the program may bring Kernel into at run time */
int cplan_class_kernel(Compiler *c, int cls);
/* `cell = v` put in statement list `list` at its statement `at` (after it
   when after): the write, for the caller to record (elab_record_write) */
int ver_cell_put(Compiler *c, const char *cell, int list, int at, int after, int v);
/* ...the write `cell = v` alone, in at's scope and line, for the caller to place */
int ver_cell_node(Compiler *c, const char *cell, int at, int v);
/* statements g[0..ng) put ahead of statement list `list`'s first, in that order, one rebuild of the list */
void ver_list_put_ahead(NodeTable *nt, int list, const int *g, int ng);
int ver_cell_put_first(Compiler *c, const char *cell, int list, int at, int v);
int ver_cell_put_unless(Compiler *c, const char *cell, const char *unless_cell, int list, int at, int v);
void ver_cell_unless(Compiler *c, int list, int st, const char *unless_cell);
int ver_cell_put_if(Compiler *c, const char *cell, const char *if_cell, int list, int at, int v);
void ver_cells_write(Compiler *c);
/* The version a lone hook must have reached before it can answer at id.
   Zero when there is no single-definition guard to add. */
int cplan_hook_definition_cell(Compiler *c, int id, int mi, int always, char cell[32]);
/* The test, a new node, that the method_missing class k's instances fall to has been defined, where call id may run
   ahead of its def (id -1: some call may): -1 where it is there at each, the class has none, or no one cell tells */
int cplan_late_hook_guard(Compiler *c, int id, int k);
/* ...and whether there is such a test */
int cplan_hook_may_be_late(Compiler *c, int id, int k);
/* ...and the test for class k's own class-side method_missing */
int cplan_late_class_hook_guard(Compiler *c, int id, int k);
/* ...the version cell it reads, into cell, and the value it must have reached; 0 where there is no such test */
int cplan_late_class_hook_cell(Compiler *c, int id, int k, char cell[32]);
/* ...and whether that class-side method_missing is there at each run of call id, as the tables tell it */
int cplan_class_hook_ran(Compiler *c, int id, int k);
/* forgets the versions the calls were answered (Compiler.ver_memo), for a
   fact they read that changed */
void ver_memo_drop(Compiler *c);
/* ...for n calls whose blocks were marked kept (an_mark_kept_blocks). The mark is asked of a call by its own place
   (elab_in_kept_block), so of the target answers only those of the calls in the blocks are dropped, and those a fresh
   answer may differ from: a program marks blocks over many rounds, and answering every call anew at each was 5% of a
   Rails app's analysis */
void ver_memo_drop_kept(Compiler *c, const int *calls, int n);
int ver_entries_demand(Compiler *c);
/* Pure Layer 1 dispatch / reader-override / conversion queries (call_plan.c) */
int dispatch_arm_scope(Compiler *c, int kmi);
static inline int arm_takes_blk(const Scope *s) {
  return s->blk_param && s->blk_param[0] && !s->yields;
}
int reader_override_plan(Compiler *c, int id, int cid, const char *name, TyKind reader_ty,
                         CplanAccessorArms *out);
int obj_no_to_str(Compiler *c, TyKind t);
/* Is call id the builtin an entry's else arm runs on self (VK_BUILTIN)? It
   renders the class by the builtin's own table, not by a class method the
   program defines: that method is the one the entry has not reached */
int cplan_pinned_builtin(const Compiler *c, int id);
/* Is call id the builtin's own method of its name, whatever def or undef the program gives the name: one bound to it
   (cplan_builtin_call: a lowered super, or the == by which a version entry reads its cell), or the call that entry
   makes while no version is in force (cplan_pinned_builtin)? What asks the class again, by the name or by a box of
   the receiver, would come back to the same method or entry. */
int cplan_builtins_own(const Compiler *c, int id);
/* Is call id an entry's arm (or else arm) call, pinned to the method it
   runs or to the builtin (ver_entry_targets lists the methods)? */
int cplan_pinned(const Compiler *c, int id);
/* ...the method it runs, -1 for none (an arm that raises, the builtin's,
   any other node) */
int cplan_pin_scope(const Compiler *c, int id);
/* ...and the visibility (SP_VIS_PRIVATE or SP_VIS_PROTECTED) that a face
   entry's arm for that version raises with, instead of running it; 0 for
   an arm that runs, and for any other node */
int cplan_pinned_vis(const Compiler *c, int id);
/* the methods entry scope e's arms call, its else arm's last: at most
   VER_MAX_ARMS + 1; an open history's else arm, which calls none, as its
   last version (the method a Method object of it captured before) */
enum { VER_MAX_ARMS = 64 };
/* Whether a private top-level def whose liveness at `call` is only known at
   run time is live, so visibility-refusal raises distinguish "undefined
   method" from "private method": its history's version cell
   (`$__spinel_ver_N`, 0 until a version is placed), and for each version
   that is a conditional def's dispatcher, which the cell names once its
   statement ran whether or not an arm's branch did, its number in the cell
   and the selector global its arms test (live only where some arm ran).
   0 (cell NULL) when surely live, surely absent, or the cell is dropped. */
typedef struct {
  const LocalVar *cell;
  int nd;
  struct { int n; const char *selector; } disp[VER_MAX_ARMS];
} CplanTopLive;
int cplan_top_def_live(Compiler *c, int call, const char *name, CplanTopLive *out);
int ver_entry_targets(const Compiler *c, int e, int *out, int *tests);
/* Does target t of a call run method mi: t itself, or one of the methods
   the arms of t call where t is a version entry (ver_entry_targets), or
   one an entry among those runs (a guard entry over a versioned copy's)? */
int cplan_target_runs(const Compiler *c, int t, int mi);
/* The methods a Method made of entry e can hold, one for each arm that
   may run at the bind (call_plan.c); tests, when asked: 2k and 2k + 1 the
   tests of arm k and of its inner arm, -1 for none. cap: the capture the
   Method came from (CallPlan.method_node), -1 for none known. An arm
   where that capture finds no method is CPLAN_ARM_NONE: no Method is
   made there, the capture raises CRuby's NameError */
enum { CPLAN_ARM_NONE = -1 };
int cplan_method_arms(Compiler *c, int e, int cap, int *out, int *tests);
/* ...those of them a Method made there holds: all but CPLAN_ARM_NONE's
   (entry e itself where no other is left), each by the function the
   Method calls (cplan_arm_fn) */
int cplan_method_held(Compiler *c, int e, int cap, int *out);
/* Is arm, a method such a Method may hold, the method behind a guard's copies (Scope.super_behind) whose super reaches
   no method of the program's, where a builtin's method answers, or an entry whose else arm runs Kernel's text
   (cplan_arm_text_else)? A Method of it is the builtin's: its owner is the
   builtin's (*owner, the super's bowner, comp_super_bowner; NULL where no fact names it); its source_location is nil
   where CRuby writes the builtin in C (*pos_nil, the BAP facts' C column; 0 where they do not list it), and otherwise
   an `<internal:...>` pair no fact tells, no position in the program (*pos_nil 0 too where a class body may not run the
   mixin, which master refused, call_plan.c); and a super_method whose arms hold it is nil, as one that reaches a
   builtin answers. owner and pos_nil may be NULL */
int cplan_arm_builtin(Compiler *c, int arm, const char **owner, int *pos_nil);
/* ...is it a version entry whose else arm's super reaches no method of the program, Kernel's text (an entry of
   inspect or to_s whose versions may none have run)? The Method of it a capture makes where no version is live is
   Kernel's, which CRuby's inspect writes after the receiver's class, with no position */
int cplan_arm_text_else(Compiler *c, int arm);
int cplan_bool_sides(Compiler *c, int id, int *tmi, int *fmi);
void cplan_check_missing(Compiler *c, int id, int mi, int ci, const char *name, int cmeth, const char *site);
/* The same plan resolved afresh and never kept, for a reader that runs in
   the analysis, before the memo is codegen's to fill (the nil facts,
   analyze_nil.c): it answers from the types as they stand. */
CallPlan cplan_user_fresh(Compiler *c, int id);
/* Set while the type inference asks a super's plan (super_builtin_type), so answers whose type it fixes are kept
   for the emission (struct_conv_to_h_taken) */
extern int g_cplan_inferring;
/* Does call id bind the builtin's own method of its name, whatever the program
   defines? A call a desugar wrote for the compiler's own use, an alias that
   captured the builtin (nt_mark_builtin_call), or the builtin transform
   under a String bang during emission. Reads the node and active view
   without resolving types or methods. The plan of such a call is empty. */
int cplan_builtin_call(const Compiler *c, int id);
/* ... by its mark alone: what the class facts are built from, which may not ask them */
int cplan_marked_builtin(const Compiler *c, int id);
/* ...or is one the class facts alone leave the builtin's? */
int cplan_facts_builtin(const Compiler *c, int id);
/* Does the program's own method answer `name` on every value call id's receiver can hold, but a nil that has no method
   of the name? Then no builtin of the name has a say in the call's type, whatever it answers on its own class. No,
   unless the class facts list every class the receiver may be, none of them a builtin, a class value or a class
   without a def of the name; nor for a name nil answers (`to_r`, `class`), nor for an operator but `[]`. */
int cplan_recv_all_own(Compiler *c, int id, const char *name);
/* ...and is the call's type one the builtin of the name does not answer? Its boxed dispatch then has no arm of a
   builtin: no value takes it, and its answer does not fit the slot. A box takes any answer, and a builtin that answers
   the same type keeps its arm. */
int cplan_poly_own_only(Compiler *c, int id, const char *name, int argc);
/* Does a class of the program give `name` (at `argc`) an arm of a boxed
   receiver's dispatch, a def or a reader? Then a boxed call of it runs the
   dispatch, whose default arm keeps the builtin's answer for every other
   value, and is typed by its arms; no builtin emission answers it first.
   False inside a builtin-only reading (a super's, a dispatch's default
   arm). Inference and emission both ask this one answer. */
int cplan_boxed_own_arm(Compiler *c, const char *name, int argc);
/* The same for call `id`: its receiver is boxed and cplan_boxed_own_arm. */
int cplan_boxed_own_call(Compiler *c, int id);
/* Does main's own singleton answer call id by the core's `to_s` or
   `inspect` (ML_SINGLETON), so that the call is main's text, not a method of
   Object's table? For `method(:to_s)`, does it answer the capture? */
int cplan_main_singleton_call(Compiler *c, int id);
/* Is call id main's own `to_s` or `inspect`, as desugar_main_singleton_calls
   recorded the plan's answer (cplan_main_singleton_call): its receiver is
   main, so its value is main's text. Every phase may ask it. */
int cplan_main_text_call(const Compiler *c, int id);
/* Plain receiver calls whose builtin can supply a String value.
   A to_s with targets still needs the narrowed-receiver check in Repr. */
typedef enum { CSV_NONE, CSV_ITSELF, CSV_DUP, CSV_CLONE, CSV_TO_S, CSV_TO_S_TARGETS } CplanStringValue;
CplanStringValue cplan_string_value(Compiler *c, int id);
/* Object's fallback for receivers no class arm took. A rewritten
   builtin super bypasses the program method. Returns its scope or -1. */
int cplan_object_default(Compiler *c, int id, const char *name);
/* Does a builtin class with a row of its own, one a boxed value can be of, answer name ahead of Object? */
int cplan_root_rows(Compiler *c, const char *name, const char **ahead, int cap);
int cplan_builtin_row_ahead(Compiler *c, int id, const char *name);
/* Whether a reopening on Object or Kernel supplies a fallback for
   values outside the boxed builtin's domain. */
int cplan_poly_root_override(Compiler *c, int id, const char *name);
/* The program's method that call id's lookup meets on builtin class `core`
   (CORE_*): a reopening's, or one it inherits, as call_target answers it
   for the name; -1 where the builtin answers, and where the program has no
   such class. A top-level def is not in a class's table: it is asked with
   CT_TOP (or cplan_root_method, which asks both). */
int cplan_core_method(Compiler *c, int id, int core, const char *name);
/* Does class_id or Object answer, including generated readers? */
int comp_call_reaches_own(Compiler *c, int id, int class_id, const char *name);
/* For argument and block rewrites: the builtin a constant resolves to,
   including aliases, unless the call binds a program class method. */
const char *cplan_const_builtin(Compiler *c, int id, int recv);
/* A call on a constant receiver recv: the program's singleton method it
   binds (fresh: resolved as cplan_user_fresh is), or, where it binds none,
   a plan of no method (mi -1). */
CallPlan cplan_const_user(Compiler *c, int id, int recv, int fresh);
/* The class's own method, or -1, that call id on a class method's self (recv, or -1 for a bare call) runs, for a name the
   compiler answers for every class otherwise (is_a?, then, instance_method, ...) */
int cplan_self_user(Compiler *c, int id, int recv);
/* Does the record prove that visibility blocks this builtin constructor? */
int cplan_builtin_new_closed(Compiler *c, int call, int recv);
/* A deferred constructor can still supply its layout. Emission must
   retain the guard instead of constructing the destination directly. */
const LocalVar *cplan_builtin_new_guard(Compiler *c, int id, int *cls);
/* The visibility cell of `new` on class ci where the call at id may meet ci and only the run tells it, NULL otherwise;
   k > 0: the cell of the k-th class above that is read while the nearer ones hold SP_VIS_ABOVE. */
const LocalVar *cplan_new_vis_cell(Compiler *c, int id, int ci, int k);
/* ...and may the caller at id call a `new` the class of that cell made protected? */
int cplan_new_vis_protected_open(Compiler *c, int id, int ci, int k);
int cplan_builtin_new_fast(Compiler *c, int call, int recv);
/* A constant receiver (including aliases) resolved to the accessible
   builtin Hash.new. Use a fresh lookup during rewrites. */
int cplan_hash_new(Compiler *c, int call, int fresh);
/* The direct allocation paths accept only a single optional default. */
int cplan_plain_hash_new(Compiler *c, int call, int fresh);
/* The user methods whose return is call node id's value, into out (at
   most cap): its plan's method and, for a switch, each member. A reader of
   what the call answers asks this; a reader of what the call enters (the
   methods its arguments and block reach) asks cplan_entries, which differ
   for a builtin `new`: it enters initialize but answers the object it
   builds, which no method returns (0 here). Answered from the types
   as they stand, never kept past cplan_targets_drop.
     n >= 0      the methods, 0 for none (a builtin, a CP_REFUSE plan, a
                 node that is no call): follow nothing
     CPT_UNKNOWN too many members (more than cap or CPT_MAX), or a call
                 whose receiver type is not settled: the caller must treat
                 the call as reaching code it cannot see, never as a
                 shorter list
   The answers are held until cplan_targets_drop, which the caller calls
   when a type may have changed (once per round of a fixpoint); a held
   answer is not carried across a drop, because a later round may widen a
   receiver and add members, and nothing here promises a set only grows. */
enum { CPT_UNKNOWN = -1, CPT_MAX = 64 };
int cplan_targets(Compiler *c, int id, int *out, int cap);
/* 1 when the last cplan_targets answered CPT_UNKNOWN for a receiver not yet typed (not held: a later
   ask may answer) */
int cplan_targets_unsettled(void);
/* cplan_targets' answer to one question: is mi among them (1, 0, or CPT_UNKNOWN), with no copy */
int cplan_targets_has(Compiler *c, int id, int mi);
/* The method the implied call `name` node id makes on operand op runs on
   an instance of cls (side 0; CT_CMETHOD its class object, CT_OWN its own
   method, CT_TOP the top-level function of the name, cls not read):
   the version the record proves there where a row of tools/implied_calls.yml is planned for the call (a multiple assignment's
   to_ary of its value), else an entry whose every state finds a method;
   anything else the table's method (*ml ML_TABLE, or ML_METHOD where the
   name has one version), so a reader of the implied call asks here and
   reads no table of its own: a builtin's callback, a row not planned yet.
   -1 with ML_NONE where the table has no method or an undef on the chain
   provably ran before the site (an undef the record cannot place there leaves
   the table's method, ML_TABLE). *ml may be NULL */
int cplan_implied_target(Compiler *c, int site, int op, int cls, const char *name, unsigned side, MethodLookup *ml);
/* The method an implied `===` on an object of class cls runs (op the operand of the row at site: a `when` value, a
   pin, a pattern's value): the plan's `===`, else Kernel#===, which is rb_equal, so the class's `==` (*via_eq 1:
   rb_equal matches the same object before it calls `==`). -1 for none; *ml's why MLW_RECORD where the record proves
   the method undefined at the site: an undefined `===` raises, an undefined `==` (*via_eq 1) raises for any but
   the same object. The case lowering calls it, and make_yield_proc_forms clones a yielding one it answers. *ml and
   via_eq may be NULL */
/* The === an object of class cls runs: its class chain's, else one the program
   gives Object or Kernel. -1: none of the program's. */
int cplan_eqq_method(Compiler *c, int site, int op, int cls, MethodLookup *ml);
int cplan_case_eqq_target(Compiler *c, int site, int op, int cls, MethodLookup *ml, int *via_eq);
/* The scope the display of operand node site (the part, argument or
   receiver a call or interpolation displays, ic_operand_host; -1 for a
   dispatcher or a survey of the program's classes) runs for an instance of
   class cls: its to_s, or its inspect with inspect set. One that takes
   parameters, all of them optional, is called through its `__noarg `
   sibling, which passes the defaults (desugar_noarg_display_wrappers).
   *defcls (may be NULL) the class that defines it; -1 for none. *undef
   (may be NULL) set where the record proves the method undefined there
   (MLW_RECORD): CRuby's call of it raises NoMethodError. */
int cplan_display_target(Compiler *c, int site, int cls, int inspect, int *defcls, int *undef);
/* The scope the display (inspect when set) of an instance of class cls runs
   where the plan answers method mi for its to_s (inspect): mi, or for one
   that takes parameters its `__noarg` sibling (the table's method's for an
   entry, whose parameters the display has none to pass). *defcls holds
   mi's defining class on entry, the answer's on return. -1 for none. */
int cplan_display_method(Compiler *c, int cls, int mi, int inspect, int *defcls);
/* One arm of the display switch on an object held as a class others
   inherit from (cplan_display_arms): the classes with one group number
   share an arm, the display of method mi (CDA_METHOD), the generated
   Struct or Data one, which names its class (CDA_STRUCT, its own group), or
   the NoMethodError of a method the record proves undefined (CDA_UNDEF). */
enum { CDA_METHOD, CDA_STRUCT, CDA_UNDEF };
typedef struct { int cls, mi, def_class, kind, group; } CplanDisplayArm;
/* The arms of the display (inspect when set) of an object held as class
   cls at operand node site, when the classes the operand may hold (the
   class facts: cls and the classes below it that reached code makes) do
   not all display through cls's method: one per class that runs a method
   of its own, a generated one or an undefined one, cls first, grouped by
   what they run. A class that prints the default, or whose display a
   reopened Object answers, has none: the switch's default arm displays the
   boxed object by its class id. Answers -1 where no switch is needed (the
   direct display of cls is every object's), else the arm count, with *out
   an array the caller frees. */
int cplan_display_arms(Compiler *c, int site, int cls, int inspect, CplanDisplayArm **out);
/* The classes a box may hold (comp_poly_candidates) whose implied call
   `name`, made by node id on operand op (a row of tools/implied_calls.yml),
   runs there another method than the program-wide one a run-time
   dispatcher calls for them (the table's): the version the window proves,
   or the entry over the versions (cplan_implied_target's ML_METHOD,
   ML_ENTRY). Into out[0..cap), with that method into mis[0..cap); the
   count. The lowering calls it in an arm of the class ahead of the
   dispatcher. Array patterns also get arms for no-block clones and
   answers requiring validation. Hash patterns get every user method
   since the keys and the return check belong to the pattern. */
int cplan_boxed_implied_arms(Compiler *c, int id, int op, const char *name, int *out, int *mis, int cap);
/* The classes the switch of call id's dispatch of name on an object held
   as cid takes its hot arms for (cplan_held_classes at its receiver; every
   other class takes its arm in the cold switch in the default), or -1
   where every class below cid takes its arm in the one switch: a call whose dispatch is not
   its own (a conversion, an operator's delegate), one on self or with no
   facts at its receiver, and a program whose exception reopening may lend
   a method to any class. */
int cplan_dispatch_held(Compiler *c, int id, int cid, const char *name, int *ks);
/* The def of `name` that holds for an instance of cls at every state node
   id may run in (a def that ran there for sure, the version the window
   proves; an alias or a reader too with `aliased`; sg for the singleton):
   its scope, or -1 where the record cannot prove one, because the def comes
   after a point the node may run at, is under a condition, or has several
   versions. The call plan's site answer for a method a node asks without
   making a call of its own (method_missing for a splat's implied to_a). */
enum { CWV_ALIASED = 1, CWV_MADE = 2 };   /* cplan_window_version's aliased: an alias or a reader too; a define_method too */
int cplan_window_version(Compiler *c, int id, int cls, const char *name, int sg, int aliased);
/* The program's def an instance of class cid meets for `name` where call id
   runs: the class's chain, then the roots as cplan_root_method walks them
   (Object with the top-level defs, Kernel, BasicObject; a blank slate's
   chain ends at BasicObject). -1 where a builtin answers or none does. */
int cplan_instance_method(Compiler *c, int id, int cid, const char *name);
/* The method an implicit conversion `conv` (to_int, to_str, to_path) of an instance of program class cid reaches at
   the roots where cid's own chain has none: a top-level def or a reopened Object's, as CRuby's rb_check_funcall finds
   it whatever its visibility. cid -1 is a plain Object (main, Object.new). Only a method the conversion can call
   with no argument and no block; -1 for none, and for a blank slate, whose chain ends at BasicObject. */
int cplan_conv_root_method(Compiler *c, int site, int cid, const char *conv);
/* Where the program's def of `name` that an instance of cid meets (cplan_instance_method) stands at
   site id: the scope of the version that holds at every state the site may
   run in (cplan_window_version, not the table's, which a later reopening
   may have replaced), CPH_ABSENT when it comes after every run of the
   site (the instance answers as if the program had none), CPH_UNKNOWN when
   the window holds states with it and without it, or the record cannot place
   the site, and CPH_NONE when the program defines none. A hook the site asks
   without making a call of its own (respond_to? and respond_to_missing? for a
   splat's implied to_a). */
enum { CPH_NONE = -1, CPH_ABSENT = -2, CPH_UNKNOWN = -3 };
int cplan_hook_at(Compiler *c, int id, int cid, const char *name);
/* The plain positional arity of version s (a def, or a define_method's
   block): its count of required parameters, -1 for any other shape (an
   optional, a rest, a keyword; a block parameter unless blk_ok, which asks
   Method#arity's question: a block parameter does not count). */
int ver_plain_arity(Compiler *c, int s, int blk_ok);
/* Is method mi the to_ary, or the `__missing to_str`, desugar_missing_to_ary makes of a class's method_missing? */
int cplan_made_to_ary(const Compiler *c, int mi);
/* Is a value of type `at` converted only by the synthesized `to_ary` of its class's method_missing? */
int cplan_type_made_to_ary(Compiler *c, TyKind at);
/* Which classes participate in the runtime conversion switch, and
   whether a wrapped concat operand can depend on that switch. */
int cplan_to_ary_hook_class(Compiler *c, int cid);
int cplan_concat_boxed_conversion(Compiler *c, TyKind t);
/* The #to_ary a call node id makes on its operand op, an instance of class
   cid (rb_check_array_type), as cplan_implied_target answers it: -1 for an
   Array subclass, which is an Array already and never calls its own. */
int cplan_to_ary_method(Compiler *c, int id, int op, int cid);
/* The same Array exclusion, but the table's method. Desugaring checks
   its shape separately from the version that runs at the site. */
int cplan_to_ary_table_method(Compiler *c, int site, int op, int cid);
/* Does a splice need checked conversion? mi is -1 for a boxed source. */
int cplan_splice_boxed(Compiler *c, int id, int mi);
/* The method the builtin runs for node id on class ci: with name
   "initialize", the initialize Class#new runs when id (a `new` the
   program's `new` does not answer, a `raise K`) builds an instance of
   class ci; with "initialize_copy", the hook a dup or clone id runs on the
   copy of an instance of ci (no entry is made for it). The version the
   record proves where id runs (*ml ML_METHOD),
   else the table's method (ML_TABLE); ML_NONE and -1 where ci has no
   initialize of the program's, or the record proves none where id runs (a
   def that comes later): the builtin construction. Every reader of a
   static construction site asks it, so the site's arity, arguments, block
   and call name one method; the arms of a `new` on a Class value, and its
   block decisions, ask cplan_new_arm_initialize, which may answer the
   table's for a class no run of the site can build. A none is ML_NONE
   only where the class's constant holds nothing else, else ML_TABLE
   (MLW_HELD), and where no class of its chain defines the name in a body
   the record does not place, else ML_TABLE (MLW_UNPLACED): -1 still, as
   no answer of the tables proves BasicObject's runs. A reader whose
   receiver is a self in a class method asks with id -1, the table's
   answer: self may be a class under ci. ml may be NULL; its def_class is
   the class that holds the method, as comp_method_in_chain gives it. */
int cplan_hook_target(Compiler *c, int id, int ci, const char *name, MethodLookup *ml);
/* A reopened Object#dup can reach a copy hook through an indirect name
   or through a receiver whose settled class can include cls. */
int cplan_copy_called_by_name(Compiler *c);
int cplan_copy_may_reach_class(Compiler *c, int cls);
/* Callable copy hook, including the proc form when the hook can yield.
   Pass NULL for a path that calls initialize_copy directly. */
int cplan_copy_hook_fn(Compiler *c, int id, int cls, const char *specific, int *defcls);
/* The version entry of name at ar arguments on class ci (the chain's, of no
   face), for a hook the runtime runs at any time (sp_gen_obj_hash,
   sp_gen_obj_eql, sp_obj_cmp_dispatch, sp_obj_eq_dispatch,
   sp_user_binop_dispatch, sp_user_eql_dispatch, sp_user_coerce_dispatch,
   sp_user_aset_dispatch): its arms tell there which version has run, as a
   call's do; -1 where none was made, and the hook keeps the table's method. */
int cplan_hook_entry(const Compiler *c, int ci, const char *name, int ar);
/* Does the program reopen or mix in == on BasicObject, Kernel, Object or NilClass (including top-level def ==)? */
int cplan_nil_eq_reopened(Compiler *c);
/* The scope of nil's own == when it is surely live at every run of call id, else -1. */
int cplan_nil_eq_live(Compiler *c, int id);
/* Does a core superclass of class cls (String, Array, Hash, Struct, Data, Exception) have its own == ahead of Object's? */
int cplan_core_eq_runs(Compiler *c, int cls);
/* Arity of a runtime operator/protocol hook for `name` (0 for hash, 1 for
   binary operators/eql?/coerce, 2 for []=), or -1 when `name` is not one. */
int cplan_hook_op_arity(const char *name);
/* How construction id of class ci runs initm, the initialize the plan
   binds it (cplan_hook_target, or cplan_new_arm_initialize for an arm of
   a `new` on a Class value): CTOR_NEW, by the class's constructor
   sp_<ci>_new (emit_class_new), which runs the one the plan answers with
   no site (the table's, or the version entry of the constructor's
   count); CTOR_ALLOC, on an object the construction allocates itself,
   where it binds another version or entry; CTOR_BASIC, on that object
   with no initialize of the program's run (initm -1), where the
   constructor runs one; CTOR_REFUSE, where the plan has no answer: the
   table's, unproved, of an initialize whose versions the constructor
   cannot stand for (optional parameters, defined more than once), which a
   construction no entry was made for binds. */
typedef enum { CTOR_NEW, CTOR_ALLOC, CTOR_BASIC, CTOR_REFUSE } CtorRun;
CtorRun cplan_ctor_run(Compiler *c, int id, int ci, int initm);
/* Settled Layer 1 constructor plan for building an instance of program class
   `ci` at call site `id`. Consolidates the precedence between reopened
   builtins, Struct/Data records, user exception subclasses, user `def self.new`,
   native subclasses, modules (NoMethodError), and ordinary user classes. */
typedef enum {
  CK_NONE = 0,       /* invalid class id */
  CK_REOPEN_BUILTIN, /* reopened builtin with no user self.new -> builtin ctor */
  CK_RECORD,         /* Struct / Data class with no user self.new */
  CK_EXC,            /* user exception subclass with no user self.new */
  CK_USER_NEW,       /* user-defined def self.new (user_new >= 0) */
  CK_NATIVE_SUB,     /* subclass of a native class with no site initialize */
  CK_MODULE,         /* module: raises NoMethodError */
  CK_OBJECT          /* ordinary user class (sp_<cn>_new or alloc+init) */
} CtorKind;
typedef struct {
  CtorKind kind;
  CtorRun run;          /* CTOR_NEW / CTOR_ALLOC / CTOR_BASIC / CTOR_REFUSE */
  int user_new;         /* user `def self.new` scope id, or -1 */
  int initm;            /* site `id` `initialize` scope id, or -1 */
  int table_initm;      /* class table `initialize` scope id, or -1 */
  unsigned is_value:1;  /* by-value user class */
  unsigned is_native:1; /* native (C-backed) class */
  unsigned is_struct:1; /* Struct / Data record class */
  unsigned is_exc:1;    /* user exception subclass */
  unsigned is_module:1; /* module (not instantiable via Class#new) */
} CtorPlan;
CtorPlan cplan_ctor(Compiler *c, int id, int ci, int allow_reopen_builtin);
/* The ar = -1 (`*r, **k`) version entry for class ci's initialize, if one was
   built (used by boxed Data#with dispatch); -1 if none. */
int cplan_init_poly_entry(Compiler *c, int ci);
/* The initialize the arm for class ci of a `new` on a Class value (call
   id) runs: the site's (cplan_hook_target), else the table's where ci
   is opened at no statement the call may run at (its window): no run
   takes that arm, which keeps the constructor's own */
int cplan_new_arm_initialize(Compiler *c, int id, int ci);
/* The classes that hold an initialize which yields, a version entry's among
   them, into out[0..cap): how many, or -1 where the list would not bound the
   classes whose arm may run one (more than cap, a module's, or an alias
   named initialize, whose body has another name). cplan_new_arm_initialize
   answers one that yields, at any call, only for a class listed and those
   below it. Read off the methods as they are when asked, so a def, include
   or reopening made since the last ask is in it */
int cplan_yielding_initializers(Compiler *c, int *out, int cap);
/* Is class ci one a `new` on a boxed Class value recv dispatches over: a
   class of the program's own (not a reopened builtin, not a class bound to
   C) that recv's class fact does not rule out? The boxed dispatch builds its
   arms over these (codegen_call_class.c), and the nil marking binds the
   initialize each one's arm runs (mark_nullable_params_of_new). */
int cplan_new_arm_class(Compiler *c, int recv, int ci);
/* Every initialize a builtin `new` of class ci may run, wherever it runs:
   the table's method, then each other version of it the record holds (a
   replaced one, in the history of the class that defines it, or one of a
   class above, before that class had its own) that an instance of ci may
   meet, into out[0..cap). How many: 0 where ci has none
   of the program's. *whole says whether that is every one: it is 0 where
   the record cannot list the versions, a met version is a removal, an
   undef or one the record does not map to a method, or past cap, and
   then out holds the table's method and the versions it could map. A
   fact of every construction of ci (which ivars it leaves set) holds
   where *whole is 1 and it holds for each; a flow into every initialize a
   construction binds (analyze_cls.c, cf_inits) takes the list either way.
   The record is made by the time the analysis asks (elab_program runs
   before the passes that ask these facts); asked before, it answers the
   table's method alone with *whole 0, which a memo of the facts
   (ivar_assigned_in_initialize) would keep as "not set". */
int cplan_new_initializers(Compiler *c, int ci, int *out, int cap, int *whole);
/* The lists kept through a loop of the fixpoint: forgotten, and whether each is still what an ask afresh answers. */
void cplan_new_initializers_drop(void);
int cplan_new_initializers_hold(Compiler *c);
/* The initialize a Kernel `raise K` or `raise K, msg` (call id) runs, K a
   constant naming an exception class of the program's: K.new's there
   (cplan_hook_target); -1 for any other call */
int cplan_raise_initialize(Compiler *c, int id);
/* Is call id a Kernel#raise whose first argument is a value that may hold
   an exception class at run time (not a constant naming one)? Its arm for
   each exception class runs cplan_new_arm_initialize's initialize. */
int cplan_raise_class_value(Compiler *c, int id);
/* Does the constant at node hold its class as a value the analysis does not name (`E = pick(classes)`)? A raise of
   it then reads the value, as for a local: the constant's name is no class. */
int cplan_raise_const_value(Compiler *c, int node);
/* Is call id an explicit call of initialize (`o.initialize`, the
   `o.send(:initialize)` desugared to it, a bare `initialize` in an
   instance method) that binds — or on a boxed receiver, may reach — an
   initialize of the program's compiled as a constructor body, with no
   value to answer (repr_method_ret_ty TY_VOID), and that neither its
   visibility nor its parameter arity refuses? */
int cplan_init_call_void(Compiler *c, int id);
/* The to_ary of the program's through which a value of type t converts
   where node `at` takes it apart (the implied to_ary call a row makes on
   operand op: a multiple assignment's value, the element a nested target
   takes), rb_check_array_type's, where the lowering can take its answer
   typed: the version the plan answers (cplan_implied_target) when it and
   the table's method answer an Array type; -1 otherwise. Only the one the
   load record proves the object answers there: a to_ary defined, or
   brought in by an include, after the assignment is not answered yet.
   Where the plan answers a version that may give another value (nil, a
   non-Array, or Arrays of another type than the table's), *boxed (may be
   NULL) is 1: the site converts the value boxed
   (cplan_boxed_to_ary_classes), its targets taking what that conversion
   gives. */
int cplan_typed_to_ary(Compiler *c, TyKind t, int at, int op, int *boxed);
/* The same, for a caller that holds the value in a temp where the typed
   answer may be nil (a PolyArray): the scope is answered with *hold set to
   1 for it to do so, and the destructure reads the temp for the one
   element a nil answer leaves. */
int cplan_typed_to_ary_held(Compiler *c, TyKind t, int at, int op, int *boxed, int *hold);
/* 1 when the multiple assignment mw takes apart its right side value, of
   kind t, as CRuby takes apart an Array or a value that answers to_ary: an
   Array kind; a boxed or not yet known value, which may hold an Array when
   it runs; or a value whose class's to_ary the plan answers there
   (cplan_typed_to_ary), typed or boxed. Any other value is whole: the
   first target takes it and the others nil (`a, b = 1..2`). The widening
   walk's target step and the emitter's arm for such a value both ask it. */
int cplan_masgn_takes_apart(Compiler *c, int mw, int value, TyKind t);
/* How a class's boxed to_ary runs where the plan answers it: the method
   table's method (the one sp_obj_to_ary calls), the version entry, or
   another version its window proves; for the program's String, the
   scope the plan answers called directly behind the String kind's test
   (a box of a String carries no class id of the program's) */
typedef enum { CTA_TABLE, CTA_ENTRY, CTA_VERSION, CTA_EXACT_STRING, CTA_KIND } CtaHow;
/* A missing conversion keeps the original value. A version entry
   supplies its own test, a single class hook uses the conversion cells. */
typedef enum { CTA_ALWAYS, CTA_ENTRY_LIVE, CTA_CONVERSION_LIVE } CtaLive;
/* A wrong arity changes the action after the receiver and version
   match. The same kind or class test still selects the arm. */
typedef struct CplanToAry { int mi; CtaHow how; CtaLive live; int arity_error; } CplanToAry;
/* The classes whose to_ary that call reaches on a boxed operand, where
   the record proves it: into out[0..cap), with the method each runs
   there and how into ans[0..cap) (may be NULL); the count */
int cplan_conv_zero_enters(Compiler *c, int mi);   /* a to_ary or to_a the conversion's zero-argument call can enter */
int cplan_boxed_to_ary_classes(Compiler *c, int id, int op, int *out, CplanToAry *ans, int cap);
/* The class a value of type t converts as: a program object's class, the
   program's String (CORE_STRING) for a String of either face, -1 for any
   other type */
int cplan_to_ary_class_of(Compiler *c, TyKind t);
/* Does an operand of type t convert through the to_ary of class k, one of
   cplan_boxed_to_ary_classes': a TY_POLY operand through any, a program
   object through its class or a subclass of it, a String through the
   program's String or a String subclass, anything else through none */
int cplan_to_ary_takes(Compiler *c, int k, TyKind t);
/* Has the program a class whose objects a box may hold that converts through
   a no-argument to_ary of its own (a value of unknown class may be one)? */
int cplan_any_to_ary(Compiler *c);
/* Can a value of type t convert through a to_ary of the program's that
   takes no argument, a block of several parameters then taking the Array
   it answers apart? The early census the analysis asks before the
   fixpoint settles which classes have instances; the emission's sites ask
   cplan_boxed_to_ary_classes. */
int cplan_value_to_ary(Compiler *c, TyKind t);
/* The classes a boxed site's implied to_ary may answer by their version
   entry, through the program's one switch of them (sp_obj_to_ary_entry):
   each class a box can hold whose to_ary has an entry made and reachable,
   cls[0..n) ascending, with that entry in scope[0..n). The entry is the
   same function at every site, as its key holds the class, the name and
   an arity no node gives, so the set is the program's: built on the first
   ask, after the analysis (codegen asks), and freed with the Compiler. */
typedef struct CplanToAryEntries { int n; int *cls; int *scope; } CplanToAryEntries;
const CplanToAryEntries *cplan_to_ary_entries(Compiler *c);
void cplan_to_ary_entries_free(Compiler *c);
/* The program's `[]=` an index store on an instance of class cls calls:
   its method scope, with the class defining it in *cdef when cdef is
   given; -1 when the chain has none that takes a key and a value. */
int cplan_index_writer(Compiler *c, int cls, int *cdef);
/* Whether a directly typed attribute target dispatches to a descendant's writer. */
int cplan_target_writer_switch(Compiler *c, int tgt, int cls, const char *name);
/* What storing into attribute or index target tgt (`o.x`, `a[i]` of a
   multiple assignment) does besides the store: CPS_CODE when it may call
   a method of the program -- a store on a receiver typed at run time, a
   writer that is a method of the program, including a descendant's
   override of a plain attr_writer, the program's `[]=` (cplan_index_writer),
   or a builtin
   `[]=` whose callbacks on the keys it is handed (the builtin-callback
   rows: a Hash's #hash and #eql?, an Array's #to_int) reach a method of
   the program; CPS_CHANGES_ARRAY when it is a builtin `[]=` on an Array,
   which changes its receiver in place (the name's mutation row). 0 for
   any other target. */
enum { CPS_CODE = 1u, CPS_CHANGES_ARRAY = 2u };
unsigned cplan_target_store_effect(Compiler *c, int tgt);
/* cplan_entries, for a reader that wants the code the call's emission
   names (reachability): the same answer, but for a call on a boxed receiver
   the methods of the arms its dispatch has, which the receiver's class
   facts bound, not every class's method of the name; and for a send on one,
   the top-level method it falls back to (send_fallback). */
int cplan_emitted_targets(Compiler *c, int id, int *out, int cap);
/* May call node `call` run user method mi, a method of its name, so that
   mi's return may be the call's value? 0 only where the receiver's class
   facts (cls_fact_node) prove it cannot -- for a receiverless call, the
   selves the tree lists for it (cplan_bare_selves) -- every class the
   receiver or self may be, or every class value, is unrelated to mi's
   class (neither above nor below it) or on the other side (an instance
   for a class method, a class value for an instance method), and no arm
   of the call's boxed dispatch names mi (cplan_emitted_targets). 1 for
   anything the facts do not bound: a top-level def, a module's method, a
   reopened builtin's, a receiver whose facts are not bounded, a self the
   tree cannot list. A deny-only
   bound, for a reader that takes the methods of the call's name and
   drops those it proves unreached (an_unread_returns); not a list of the
   call's targets, which cplan_targets gives as inference bound the call
   and which may miss a method a dispatch path runs. The deny also needs
   cls_fact_excludes (cls_fact_excludes_class_value for a class method) to
   rule out mi's class and each class above or below it. Elsewhere the
   facts only order a dispatch's arms (a class outside them keeps a cold
   arm); a deny here rests on that widening to related classes and on the
   arms the dispatch emits. arms, when not NULL, holds the call's arms
   between asks about one call's methods (set its call to -1 before the
   first): a reader that asks of every method of the name builds them once
   per call. */
typedef struct { int call, n, tg[CPT_MAX]; } CplanValueArms;
int cplan_value_may_reach(Compiler *c, int call, int mi, CplanValueArms *arms);
/* The methods a reader may ask cplan_value_may_reach about, past a name's
   every method: open[k] (nclasses) set for each class k whose methods it
   keeps for any call (a module's, a builtin's, a class past the facts or
   related to one they do not bound), and, for call, the classes related to
   one its receiver or self may be marked in rel (bit 1, listed in list,
   *nlist of them; the caller clears them) with the call's arms in arms. A
   method of the name whose class is neither open nor marked, and that is no
   arm, is one cplan_value_may_reach answers 0 for. 0 (nothing marked) where
   the call cannot be narrowed so: every method is to be asked. rel and list
   hold nclasses. */
void cplan_value_reach_open(Compiler *c, unsigned char *open);
int cplan_value_reach_classes(Compiler *c, int call, unsigned char *rel, int *list, int *nlist, CplanValueArms *arms);
/* Why cplan_targets answers CPT_UNKNOWN for call id: its members are more
   than cap (CPT_WHY_CAP), or its receiver is of a type the analysis did not
   settle (CPT_WHY_RECV_UNTYPED) -- the two ct_resolve gives up on, whose
   members are still the program's methods of the call's name or a
   builtin's. CPT_WHY_NONE where it lists the members. */
enum { CPT_WHY_NONE = 0, CPT_WHY_CAP, CPT_WHY_RECV_UNTYPED };
/* The user methods call node id enters, into out (at most cap): the
   methods its arguments bind to and its block is handed to, which a call
   graph, a parameter's or a block's facts follow. For a builtin `new`
   (no program `new` answers it), the initialize methods it runs: the class
   it builds and, for a `new` on the class its method runs for, each
   subclass's; none for a builtin class; CPT_UNKNOWN for a receiver the
   plan cannot name a class of, which may run any initialize of the
   program. So for a super, bare or not, in a program `new` that reaches
   the builtin Class#new: the initialize methods of the method's class and
   its subclasses, CPT_UNKNOWN for a module's `new`. For any other call,
   its cplan_targets. Same answers as cplan_targets otherwise (n >= 0,
   CPT_UNKNOWN). Never what the call answers: that is cplan_targets'. */
int cplan_entries(Compiler *c, int id, int *out, int cap);
/* 1 when call id's cplan_entries may be more than its targets (held
   until cplan_targets_drop): a `new` call's, whose initializers follow the
   types inference gives its receiver now, or a super's */
int cplan_entries_typed(Compiler *c, int id);
/* Can call `call` reach its target `mi`? Not a class method a boxed
   receiver's call lists for the class objects a box may hold, where no
   class reaching it by that name can be a value (comp_class_may_be_value):
   no box ever holds that class object. */
int cplan_target_reachable(Compiler *c, int call, int mi);
/* Does this boxed forwarding call on class k bind the inherited root
   at capture, leaving the singleton arm out of the dispatch? */
int cplan_boxed_capture_inherits(Compiler *c, int call, int k, const char *name);
/* Is user method mi, a target cplan_targets lists for boxed call `call`,
   one its dispatch arms: does a class the receiver's class fact keeps reach
   it (comp_poly_candidates_at)? */
int cplan_target_armed(Compiler *c, int call, int mi);
/* What a builtin class's `new` call id (Array.new, Hash.new, Fiber.new) reduces
   to where a program initialize stands ahead of the builtin's own, a prepend's or
   the reopening's (CRuby's chain order, ct_behind_builtin_init): BNF_OWN the
   builtin's own initialize runs (every initialize ahead only forwards its
   parameters to it); BNF_EMPTY the first that does not is empty, and the builtin
   has an empty value (builtin_empty_new): the call evaluates its arguments, then
   the defaults the forwards leave unfilled where one has an effect
   (cplan_builtin_new_fills), and builds it; BNF_REFUSE any other, which the builtin construction does not run.
   BNF_NONE for any other call, and a builtin exception's `new`, which runs the
   program's. BNF_FILL: the builtin's own runs, given the values of the defaults
   the forwards leave unfilled after the call's arguments, as a bare `super`
   passes them (cplan_builtin_new_fills; desugar_builtin_new_init_args places
   them on the call, which is then BNF_OWN; rmi: the forward without a keyword rest whose binding
   checks the keys a `**` passes, before the defaults run, or for a BNF_EMPTY after them where rlate is set: every default
   with an effect is then filled ahead of that forward). BNF_RAISE: a forward without a keyword rest is given a literal keyword it
   does not name, and CRuby's binding raises `unknown keyword` before its body runs: the call evaluates what BNF_EMPTY's
   does, then raises (rmi: that forward's scope). */
enum { BNF_NONE, BNF_OWN, BNF_EMPTY, BNF_REFUSE, BNF_FILL, BNF_RAISE };
int cplan_new_class(Compiler *c, int id, int *own);
int cplan_builtin_new_form(Compiler *c, int id);
/* ...and for BNF_FILL, BNF_EMPTY and BNF_RAISE those defaults, in the order CRuby runs them: parameter
   pi[k] of method scope mi[k], each the next positional argument. kwat: where a
   forward without a keyword rest made the call's literal keywords one more
   positional Hash, the count of defaults ahead of that Hash, which every later
   one follows; -1 where none did. Then the keywords a bare `super` passes that
   the call does not: keyword parameter kp[k] of method scope kmi[k], each one
   more keyword, ahead of the call's `**`. */
enum { NEW_FILLS_MAX = 16 };
typedef struct NewFills { int n, kwat, nk, rmi, rlate, mi[NEW_FILLS_MAX], pi[NEW_FILLS_MAX], kmi[NEW_FILLS_MAX], kp[NEW_FILLS_MAX]; } NewFills;
void cplan_builtin_new_fills(Compiler *c, int id, NewFills *f);
/* Where cplan_entries cannot list them (CPT_UNKNOWN), the names whose
   program methods hold every method call node id may enter, into names (at
   most 2), and how many: the call's own name (a super's, its method's),
   and for a `new` initialize too (cplan_name_bound_names). A superset, for a reader that must see every body the
   call may run (a call graph, the blocks or arguments a method may be
   handed); a reader that needs the exact set takes CPT_UNKNOWN as it is. */
int cplan_entries_bound_names(Compiler *c, int id, const char *names[2]);
/* The same bound for a call of method name `name` that no node shows (a
   Method or an UnboundMethod of it, a send): name, and initialize for
   `new`. */
int cplan_name_bound_names(const char *name, const char *names[2]);
void cplan_targets_drop(void);
/* Counts the drops (and a new compiler's first ask): an answer held at one
   count is the answer while it stands. */
unsigned cplan_targets_drops(void);
/* Can target method mi of call id bind the call's arguments? 0 only when
   their count is known at compile time -- plain positional arguments and a
   trailing keyword hash, no splat or `...` -- and mi's parameters refuse
   them (poly_arm_count, whose keyword plan judges the hash): that target
   can only raise ArgumentError, and answers nothing. */
TyKind cplan_poly_operator_ret(Compiler *c, int id);
int cplan_target_binds(Compiler *c, int id, int mi);
/* Does a program's comparison operator `name` answer a box or an object, in whichever class? The builtin comparison of
   a boxed receiver then answers boxed too. */
int cplan_cmp_answers_box(Compiler *c, int id, const char *name);
/* May ordered comparison id of a boxed receiver, read for more than its truth, answer what a coerced pair's operator
   does, where that is no bool: its operand may have a #coerce, and an operator of the program's answers another type? */
int cplan_boxed_cmp_coerces(Compiler *c, int id, const char *name);
/* Can method mi run with argc plain positional arguments (no keyword hash)?
   A def the program writes says (cplan_target_binds' judgement); anything
   else -- a define_method block, an accessor, a wrapper the compiler made --
   takes every count. */
int cplan_def_takes_argc(Compiler *c, int mi, int argc);
/* The program's initialize a reopened builtin class ci (Array, Hash, String,
   Object) runs in place of the builtin's own, where it is empty, takes plain
   positional parameters and yields to nothing: its `new` builds the
   builtin's empty value from any arguments its parameters take. -1 for any
   other class or initialize. */
int cplan_builtin_init_empty(Compiler *c, int ci);
/* Can class method mi be the arm of call id, a call with argc arguments
   (splat of them splats) on a Class value known only at run time? A
   candidate that cannot is not a possible receiver for THAT call site --
   CRuby raises ArgumentError there -- so it must not veto the whole dispatch
   (#4129). Without a splat this is cplan_target_binds' judgement, which
   takes a trailing keyword hash as the callee's keywords: counted as one
   more positional argument against parameters that count the keywords,
   `def self.answer(id:, input:)` refused `k.answer(id: 1, input: {})`. With
   a splat the count is known only at run time: each may spread to nothing,
   so a candidate the other arguments leave room in may take it, and its arm
   binds through the gather, which judges the count there. Codegen's arms
   and the inference of their answer both ask this. */
int cplan_cls_arm_takes(Compiler *c, int id, int mi, int argc, int splat);
/* Object or top-level default for a dynamic class value. Only a callable
   arm contributes to the result type and its nullability. */
typedef struct {
  int mi, vis;
  enum { CF_NONE, CF_VISIBILITY, CF_UNSUPPORTED, CF_TOP_SELF, CF_ARITY, CF_CALL } kind;
} CplanClsFallback;
CplanClsFallback cplan_cls_value_fallback(Compiler *c, int id, const char *name, int argc, int splat);
/* Is call id respond_to?'s own ask of respond_to_missing? (desugar_respond_to_missing), which a class with no such
   hook answers false, Kernel's? (Not where a class's own respond_to? may have answered already.) */
int cplan_asks_respond_to_missing(Compiler *c, int id);
/* The alias that captures the original [] on this class, or -1. */
int cplan_record_index_alias_node(Compiler *c, int cls, const char *name);
int cplan_inherited_record_alias(Compiler *c, int id, int cls, const char *name);
/* Once the alias is live, -1 for a statically denied call, otherwise
   the visibility bits (1 << SP_VIS_*) that need a runtime denial.
   *bound_open is -1 for a single decision. Otherwise it gives the
   protected access decision for instance_exec, opposite to yield. */
int cplan_record_alias_denials(Compiler *c, int id, int ci, const char *name, int an, int *bound_open);
/* Is this the fallback of a guarded record constructor call whose alias
   cannot yet be live on cls? */
int cplan_before_record_alias(Compiler *c, int id, int cls, const char *name);
/* A known class cannot answer this call, even through a hook or a
   runtime definition. in_proc marks a deferred call on class-method self. */
int cplan_const_cmethod_unanswered(Compiler *c, int id, int cls, const char *name, int argc, int in_proc);
/* Does every class value answer name by a method of CRuby's own: Object's, Class's, Module's or Kernel's? */
int cplan_class_builtin_answers(const char *name);
/* No class value answers name at this call, including through a builtin
   or method_missing. The call raises after evaluating its operands. */
int cplan_cls_value_unanswered(Compiler *c, int id, const char *name);
int cplan_cls_value_builtin_untaken(Compiler *c, int id, const char *name);
/* Does this class need the saved constructor rewrite before a call
   on a class value can be retargeted to method_missing? */
int cplan_record_alias_pending(Compiler *c, int id, int ci, const char *name);
/* A closed set covers every receiver. Even a set without the owner
   can contain a subclass that must dispatch to its own hook. */
typedef struct {
  int classes[VER_MAX_ARMS], closed, inherited;
} CplanRecordHooks;
/* Number of fallback arms, zero if no hook can run, -1 to leave
   dispatch alone. */
int cplan_record_hook_classes(Compiler *c, int id, int recv, CplanRecordHooks *out);
/* The arms of the class-valued dispatch of a class method call (a Class value held in a variable, a
   parameter or a constant that names no one class): the classes it has one for into *cls and the
   class method each calls into *mi (malloc'd, the caller frees; NULL for a direct call), their number.
   *lower (may be NULL): CLS_LOWER_SWITCH where the call is lowered as the switch of these arms, CLS_LOWER_PROC
   where a candidate takes the block as a proc. The emitter writes these arms and reachability keeps
   the versions they name. */
enum { CLS_LOWER_SWITCH = 1, CLS_LOWER_PROC = 2 };   /* how cplan_cls_value_arms says the call is lowered */
int cplan_cls_value_arms(Compiler *c, int id, const char *name, int argc, int **cls, int **mi, unsigned *lower);
/* obj.class.m on a statically typed instance. The first arm is the
   receiver's class, followed by its reachable descendants. The caller
   frees arms. A single target can still have multiple receiving classes. */
typedef struct CplanClassSwitch {
  struct { int cls, mi; } *arms;
  int n, multiple, yields, wants_block;
} CplanClassSwitch;
CplanClassSwitch cplan_class_switch(Compiler *c, int id, int obj, int cid, const char *name);

/* Exception class methods selected by runtime class name. The direct
   String reader needs every answer to be a String. The caller frees the
   arms, NULL when none apply. */
typedef struct { int cls, mi; } CplanExcClassArm;
CplanExcClassArm *cplan_exc_class_arms(Compiler *c, int id, const char *name, int strings_only, int *n);
/* Does class k answer call `call`'s `name` by a `class << self` accessor, not a class method? */
int cplan_cls_own_sg_answers(Compiler *c, int call, int k, const char *name, int argc);
/* Is call id a class body's call on self (receiverless or `self.`) that
   the plan binds to one method of the body's class (UC_CMETH, CP_DIRECT)?
   That binding is the one method the call runs, so reachability follows it
   instead of the name: a same-name method the class's lookup does not find
   there (a module method a singleton def shadows) is no target of it. */
int cplan_cbody_direct(Compiler *c, int id);
/* Does a user method on either side answer the name for an explicit receiver? */
int cplan_recv_user_defines(Compiler *c, const char *name);
/* Can a boxed setter in value position use the synthesized writer switch?
   On success, base holds the attribute name without the trailing equals. */
int cplan_boxed_writer(Compiler *c, int id, const char *name, const char **base);
/* Does call id send an attribute writer's name with a fixed count other than one, which each class whose writer is an
   attribute's refuses? */
int cplan_writer_misses(Compiler *c, int id, const char *name);
/* Conservative guards before choosing a boxed builtin. A class method
   may answer even when a literal block rules out the class-tag switch. */
int cplan_any_cmethod_at(Compiler *c, int id, const char *name);
int cplan_poly_user_answer(Compiler *c, int id, const char *name, int argc);
int cplan_poly_query_instance(Compiler *c, int id, const char *name, int argc);
int cplan_boxed_cmethod(Compiler *c, int id, const char *name);
/* Does call id on a boxed receiver reach a `class << self` accessor of `name`
   at argument count `argc` (with plain positional arguments) ahead of any
   class method of `name`? */
int cplan_boxed_sg_reaches(Compiler *c, int id, const char *name, int argc);
/* The same regardless of argument count (any non-splat call, including wrong
   arity so the dispatch raises ArgumentError instead of NoMethodError). */
int cplan_boxed_sg_reaches_any(Compiler *c, int id, const char *name);
int cls_value_sg_accessor_named(Compiler *c, const char *name, int argc);   /* call_plan.c */
/* Can call id's boxed receiver hold a Class value whose class method of the
   call's name the dispatch arms? The builtin shortcuts for a boxed receiver
   then stand aside for the dispatch, whose arm for any other value takes
   them (g_cls_tag_skip), and the call's type joins the method's answer. */
int cplan_cls_value_arm(Compiler *c, int id);
/* The non-Class side of a boxed Class dispatch. Only a builtin
   result needs the type recorded before the class methods joined it. */
typedef enum { CP_TAG_CALL, CP_TAG_WRITER, CP_TAG_BUILTIN } CplanTagKind;
typedef struct { CplanTagKind kind; TyKind result; } CplanTagFallback;
CplanTagFallback cplan_cls_tag_fallback(Compiler *c, int id);
int poly_round_half_call(const NodeTable *nt, int id, const char *name, int pos_argc);   /* round(half: m) / round(n, half: m) on a poly receiver */
/* Can class method encl run with descendant class k as its receiving class?
   0 only when k's singleton chain unconditionally shadows encl (and any
   singleton alias along k..owner) with a method strictly below encl's class
   that does not reach encl via super or a version entry. */
int cplan_cmethod_may_run_on(Compiler *c, const Scope *encl, int k);
/* Object fallback behind a class-gated exception accessor, or -1. */
int cplan_exc_object_method(Compiler *c, int call, const char *name);

/* The runtime picks the nearest defining IO, File or socket class. Keep
   non-public arms in the pick even for respond_to?. Caller frees arm. */
typedef enum { IO_TARGETS, IO_RESPONDS, IO_TYPED_CALL, IO_BOXED_CALL } CplanIOUse;
/* At each class, an active undef hides even a builtin. Removing the
   class's own method instead lets the lookup continue up the chain. */
typedef struct {
  const char *name;
  char removed[32], version[32];
  int builtin, nundef, undef[VER_MAX_ARMS];
} CplanIOPick;
/* mi is the Ruby method. fn is its callable scope, or -1 until a
   yielding method has a live proc form. */
typedef struct { int cls, mi, vis, fn; CplanIOPick pick; } CplanIOArm;
typedef struct {
  CplanIOArm *arm;
  int n, npick;   /* n Ruby arms, followed by npick - n builtin or undef slots */
  int has_undef;
  int builtin;    /* typed fallback for uncovered streams, nearer builtin owners, or File::Stat */
  int block, yields;
} CplanIOArms;
void cplan_io_names(Compiler *c, SpNameList *names);
CplanIOArms cplan_io_arms(Compiler *c, int id, const char *name, CplanIOUse use);
/* For a call with a block, distinguish accepting the block (yield or
   &blk) from overriding a builtin, which may simply ignore it. */
typedef struct { int present, takes, overrides, yields; } CplanIOBlock;
CplanIOBlock cplan_io_block(Compiler *c, int id, const char *name);
typedef struct { int mixed, leaves_builtin; } CplanIOResult;
CplanIOResult cplan_io_result(Compiler *c, int id, const char *name);

/* Builtin exception reopenings in declaration order. For super omit its
   own class (skip), otherwise pass -1. The caller frees the returned
   arms, NULL when none. The runtime picks the nearest ancestor. */
typedef struct CplanExcArm { int cls, mi; } CplanExcArm;
typedef enum { EXC_CALL, EXC_SUPER, EXC_INIT, EXC_TEXT } CplanExcUse;
CplanExcArm *cplan_exc_arms(Compiler *c, int id, const char *name, CplanExcUse use, int skip, int *n);
/* Does call `id` on a receiver typed rt, an exception or an instance of a program's exception class, run a
   reopened builtin exception's method of the name (or raise NoMethodError)? */
int cplan_exc_recv_reopened(Compiler *c, int id, TyKind rt, const char *name);
/* ... and may that method take the call's block? *pf is the scope whose yields the block sees, a yielding method's
   proc form, or -1 where several methods may run, an override (cplan_exc_override) among them. */
int cplan_exc_block_arms(Compiler *c, int id, TyKind rt, const char *name, int *pf);
/* The methods whose yields the block of such a call, or of a self-call in a reopened exception, may see (the caller
   frees); NULL where the call is neither, or is a self-call that no class of the program overrides */
int *cplan_exc_block_targets(Compiler *c, int id, const char *name, int *n);
/* May the super of s, a method of an exception class, reach a reopened builtin exception's method that takes a block? */
int cplan_exc_super_takes_block(Compiler *c, const Scope *s);
int cplan_exc_reopened(Compiler *c, const char *name, int skip);
int cplan_exc_missing_name(Compiler *c, const char *name);
int exc_subclass_defines(Compiler *c, const char *name);
int exc_own_eq_name(Compiler *c, const char *name);
int exc_own_object_call(Compiler *c, int id, const char *name);
/* What `e.respond_to?(:name)` on a rescued value asks of the program's classes, by the final tables: the classes as C
   text (`"A", "B", `), NULL for none. Kept by name. */
typedef struct {
  char *arms_priv;   /* for each arm of cplan_exc_arms, 1 where include_all alone counts it; NULL where none is so */
  char *hidden;      /* the classes that make the name private or undefine it, hiding a reopening's method */
  char *own[2];      /* the classes that have a method of the name: public, and those include_all alone counts */
  int from;          /* the first top-level statement whose queries find it so (exc_order_from) */
} ExcRespond;
typedef struct {
  CplanExcArm *arms;   /* freed by the caller */
  int n, held;
  const ExcRespond *table;
} CplanExcRespond;
/* Does a literal respond_to? use the exception tables instead of version cells?
   Pass NULL when only the choice of plan is needed. */
int cplan_exc_respond_plan(Compiler *c, int id, const char *name, int argc, CplanExcRespond *out);
void exc_order_note(Compiler *c);   /* reads the program as written, ahead of each pass */
void exc_order_free(Compiler *c);
void exc_responds_free(Compiler *c);
int cplan_exc_object_reopened(Compiler *c, int id, int k, const char *name);
/* Does an exception class of the program's, or a reopened builtin one, have a to_str? String#== then asks the
   exception's ==. */
int exc_has_to_str(Compiler *c);
int exc_subclass_writes(Compiler *c, const char *name);
int exc_attr_written(Compiler *c, const char *name, int argc);
const int *exc_writer_classes(Compiler *c, const char *base, int *n);   /* the exception classes whose writer of attribute base a write on a rescued value reaches, ascending; the memo's */
int exc_class_writes(Compiler *c, int k, const char *base);
int exc_user_method_name(Compiler *c, int id, const char *name, int argc);
int exc_state_reader(Compiler *c, int id, const char *name, int argc);   /* backtrace or cause, called with nothing */
int exc_class_defines(Compiler *c, int id, const char *name);
int exc_reopen_initialize_above(Compiler *c, const char *from, int inclusive, int skip_ci);
int exc_init_takes_own_args(const char *name);
const char *exc_init_own_args_name(int i);
int exc_reopen_initialize(Compiler *c, int id, int ci);
int exc_builtin_reopen_initialize(Compiler *c, int id, const char *cn, int argc, const int *argv);

/* ---- CP_REFUSE: a call the compiler refuses ----
   Whether codegen refuses the call node id, and in which words, decided
   from the node, scope and class tables and the settled types alone. The
   plan names the node the refusal is reported at: a refusal codegen
   raises for an outer call at its receiver is the receiver's plan. The
   answer is dispatch CP_REFUSE with rkind, rfrom and msg, or CP_NONE (no
   refusal the plan can decide; codegen may still refuse on its own state).
   It never runs inference and never emits. Kept per node where the node is
   read as itself; elsewhere computed afresh. Codegen raises the plan's
   refusal where it meets it; --plan-check holds the plan against the
   refusals codegen reports (refuse_observe, codegen_util.c). */
CallPlan cplan_refuse(Compiler *c, int id);
/* Does emit_call_object_arms resolve this extend / define_singleton_method
   call onto a compile-time singleton subclass (sg_activates / sg_resolved)? */
int cplan_singleton_edit_resolved(Compiler *c, int id);
int cplan_runtime_text_eval(Compiler *c, int id);

/* Shared classifiers and reopen predicates used by both cplan_call_shape_why
   (CP_REFUSE) and the matching emitters so plan and emission cannot drift. */
typedef enum {
  CHR_ENC_RUNTIME,
  CHR_ENC_UTF8,
  CHR_ENC_BINARY,
  CHR_ENC_ASCII,
  CHR_ENC_UNSUP
} ChrEncKind;
ChrEncKind cplan_chr_enc_kind(const NodeTable *nt, int enc);
/* Hash#compare_by_identity target hash kind for `Hash.new(...).compare_by_identity`
   when the call writes into a holder of another hash variant; sets *fresh_out = 1
   and returns the holder's hash TyKind in that case, else sets *fresh_out = 0
   and returns rt. */
/* Why Hash#compare_by_identity call id on recv (of hash type rt, argc arguments) is not followed, or NULL */
const char *cplan_cbi_why(Compiler *c, int id, int recv, TyKind rt, int argc);
TyKind cplan_cbi_hash_target(Compiler *c, int id, int recv, TyKind rt, int *fresh_out);

typedef enum {
  RGU_MULTI = 0,       /* multi-operand loop over ops[0..nops-1] */
  RGU_ARRAY_EXPR,      /* single Array/splatted runtime expr: sp_re_union_array(...) */
  RGU_BOXED_ARG,       /* single non-splat boxed arg: sp_re_union_boxed(ua) */
  RGU_LIT_PAT,         /* single regex literal operand: emit_regex_pat_to_buf(ops[0]) */
  RGU_REGEX_EXPR,      /* single non-boxed runtime Regexp operand: emit_expr(ops[0]) */
  RGU_BOXED_OP,        /* single boxed operand from unwrapped array/splat */
  RGU_OTHER_OP,        /* single non-String, non-splat operand: sp_re_union_one(boxed) */
  RGU_GATHER           /* a splat among the ops: gathered at run time, splat where they are the call's arguments */
} RegexpUnionKind;

typedef struct {
  RegexpUnionKind kind;
  const int *ops;
  int nops;
  int ua;              /* unwrapped runtime arg for RGU_ARRAY_EXPR / RGU_BOXED_ARG */
  int splat;           /* 1 if RGU_ARRAY_EXPR came from a SplatNode */
} CplanRegexpUnion;

CplanRegexpUnion cplan_regexp_union_plan(Compiler *c, int argc, const int *argv);

/* Reopened-builtin dispatch decisions (Layer 1 -> Layer 2): whether a call
   takes a program reopening of a primitive / Array / Hash ahead of builtin arms. */
typedef enum { REOPEN_NONE, REOPEN_PRIMITIVE, REOPEN_COLLECTION, REOPEN_EMPTY } CplanReopenKind;
typedef struct {
  CplanReopenKind kind;
  int mi, ci;
  TyKind recv_ty;  /* the boxed collection type for an empty literal */
} CplanReopenArm;
CplanReopenArm cplan_reopen_arm(Compiler *c, int id);
int array_hash_reopen_mi(Compiler *c, int id, TyKind rt, const char *nm, int *aci_out);

/* the documented-limit family: the node's message or NULL; *stop 0 when
   a limit down the receiver chain is the one to report */
const char *cplan_feature_why(Compiler *c, int id, int *stop, char *buf, size_t cap);
/* Has diagnose_unsupported_call walked call id's receiver chain and met no
   documented limit or plan refusal on it? Each link of a chain of n calls is
   diagnosed as it is emitted, with the chain below it, so walked again each
   time the chain cost n^2/2 (test/scale/str_chain.sh). cplan_limits_clear
   records a walk that met none. */
int cplan_limits_cleared(Compiler *c, int id);
void cplan_limits_clear(Compiler *c, int id);
/* the limit's text for a mixin call that raises where it runs instead (late_mixin_limit), or NULL */
const char *cplan_late_mixin_why(Compiler *c, int id, char *buf, size_t cap);
int cplan_late_sclass(Compiler *c, int sclass);
/* Module#undef_method's and Module#remove_method's limits in feature_limit's words (codegen's refusal of a
   run-time undef or remove says the same) */
const char *cplan_undef_method_why(void);
const char *cplan_remove_method_why(void);

/* The plan of the same call read in a context the node does not carry
   itself: its self, or its receiver, is an instance of self_ci. That is an
   instance_exec self (CPX_IE), a body emitted for an inheriting class
   (CPX_EMIT), or a poly arm's receiver class (CPX_ARM). The plan is that
   class's own lookup of the name (chain, UC_INST, a switch when a
   descendant overrides it); a miss is no plan, except under CPX_IE, where
   the call resolves as its own (the instance_exec receiver is asked first).
   It is computed afresh and never kept: only cplan_user memoizes. A
   self_ci < 0 is the node's own context, cplan_user (afresh under CPX_BOUND). */
/* CPX_TARGET reads only the direct chain target under its name view, respecting builtin-only aliases.
   CPX_BOUND, with a self_ci < 0: the node's own plan (cplan_user_fresh's), asked only for the method it
   binds: its target, owner and way are the full plan's, its dispatch form is no answer (a switch over
   the descendants, whose form walks every one, is left CP_SWITCH, a chain call CP_DIRECT).
   CPX_OWN, with CPX_TARGET: under the call's own name, not an emission view's (a `!=` the emitter lowers
   through `==` reads `!=`): the method the call as written runs. */
enum { CPX_IE = 1, CPX_EMIT = 2, CPX_ARM = 4, CPX_TARGET = 8, CPX_BOUND = 16, CPX_OWN = 32 };
CallPlan cplan_user_in(Compiler *c, int id, int self_ci, int flags);
/* Is the node codegen is at read as itself: no view, no instance_exec scope
   move or class, no inline splice? Only there may a memo per node answer
   (cplan_user). */
int cplan_plain_ctx(void);
/* --plan-check: a codegen site that took its target from a plan counts it
   (site: a short constant name); cplan_served_report prints the counts */
void cplan_served(const char *site);
void cplan_served_report(void);

/* The form call `call`'s dispatch of instance method `name` on class cid
   takes (call -1: a dispatch no call makes): CP_DIRECT for one
   implementation, CP_SWITCH when cid's subtree has more than one (or any,
   without a base method: has_base 0), CP_PER_ARM for a switch whose arms
   disagree on the argument layout; CP_NONE for neither a base method nor a
   descendant's. */
/* Whether a descendant defines its own method of this name. */
int cplan_overridden(Compiler *c, int cid, const char *name, int cmeth);
/* Can a method of the program's own (a reopening of builtin class cls, or
   a module a prepend or an extend can put ahead of it) stand in for cls's
   method name where the call plan does not see it? Asked of the whole
   program, with no call site: a class the plan keeps (cplan_overridden,
   cplan_builtin_reopen_def) answers for one site or one receiver class,
   and user_defines_or_reads for any class. elab_reopen_answers asks about
   the same thing from the load record (a reopening of cls or of an ancestor
   it inherits the name from, a mixin of one, version by version, the
   unsure ones answering yes), where this reads the method candidates by
   name (a class named cls, or a module a prepend or an extend can put
   ahead, whenever the program runs it): the answers differ for a
   reopening of an ancestor and for a version that never runs, and callers
   of either keep the one they were written against. */
int cplan_builtin_overridden(Compiler *c, const char *cls, const char *name);
/* Does every to_s that the program defines in each reopened builtin class come from a def
   that runs ahead of all of the program's code? */
int cplan_builtin_to_s_all_first(Compiler *c);
/* Does a module, a native stream class (a reopened StringIO) or a class
   below one have a puts, print, write, <<, printf or putc of the
   program's? Such a method (for example in a module prepended into
   StringIO, or a subclass's write) may see a value before StringIO's own
   write converts it, so the display hook stays off. */
int cplan_stream_writer_own(Compiler *c);
int cplan_dispatch_form(Compiler *c, int call, int cid, const char *name, int has_base);
/* A bare call in an instance method of class scls whose own chain has no
   method of `name`, so it reaches root_mi: a top-level def or a method the
   program adds to Object. When a descendant of scls has a method of the
   name, CRuby runs that method for an instance of the descendant. 1 when the
   call is then a switch on self's class whose default arm runs root_mi
   (CP_PER_ARM: each arm binds the arguments by its own parameters). Only
   for a bare call or `self.m` (inside a block or a lambda too, not one
   instance_exec runs), in an instance method of a class (not a module). A
   call's block goes to the arms as a proc, a yielding method's to its proc
   form. The old path stays for a descendant's reader, for a yielding
   top-level def or override below one when the call has no block, and for
   a descendant's super into a top-level def when the call is in a block.
   A call with a block to a top-level def, or to a name every object
   answers (`tap`), keeps it too where a descendant's super reaches the
   top-level def, or a yielding method of Object's with its value read or
   a block of its own; where the block has a redo of its own; where a
   descendant removes the name; and where an override may run after the
   call. An override that is undefined again has an arm that raises
   NoMethodError. */
int cplan_self_root_override(Compiler *c, int id, int scls, int root_mi);
/* Does class cls have a descendant? Reads no method table. */
int cplan_class_has_below(Compiler *c, int cls);
/* Is super node id run for its effect, with no block of its own? */
int cplan_super_dropped(Compiler *c, int id);
/* The same switch for a call on another receiver, one typed as an instance
   of scls (`x.m` with x a Base, where Ints < Base defines m and the chain
   of Base reaches root_mi only at Object): CRuby runs the descendant's
   method for an instance of the descendant. Not for a self receiver
   (cplan_self_root_override) or a builtin's own. */
int cplan_recv_root_override(Compiler *c, int id, int scls, int root_mi);
/* Is call id's plan that switch on class scls (cplan_self_root_override,
   cplan_recv_root_override), its default arm a top-level def or Object's
   method? Read off the plan. */
int cplan_root_switch(Compiler *c, int id, int scls);
/* ...the same read off a plan already in hand (the analysis's fresh one,
   cplan_user_fresh). */
int cplan_plan_root_switch(Compiler *c, const CallPlan *p, int scls);

/* The most candidate classes the statement-level block dispatch takes
   (poly_block_dispatch_cands refuses a program with more). */
enum { CPB_MAX_CANDS = 64 };

/* The targets of a list of candidates (of, n), kept over the tests of many methods against one plan */
typedef struct { const PolyCand *of; int *t; int n; } CandArms;

/* The methods a boxed native-block call's statement-level dispatch reaches
   (each arm's method and its proc form), asked once for a call and kept
   here: a caller testing many methods against one plan owns one, zeroed
   in `state`, `inst` and `cmeth` (whose `t` it frees), and passes it to every cplan_virtual_member, so the poly-block
   plan is built once, not once per method. */
typedef struct {
  int state;       /* 0: not asked, 1: no native-block dispatch, 2: mi[0..n), 3: too many to hold, ask the plan */
  int n;
  /* a method and its proc form for each candidate's arm, and room for
     the two a default or trial arm would add if one ever had a method */
  int mi[2 * CPB_MAX_CANDS + 2];
  /* the targets of the name's candidates, by the instance methods and by the class methods, each asked at the first
     method tested against it */
  CandArms inst, cmeth;
} PolyBlockMembers;

/* whether mi is the plan's method or, for a switch, one of its arms; blk
   is the caller's PolyBlockMembers for one plan tested against many
   methods, or NULL for a single test */
int cplan_virtual_member(Compiler *c, int id, const CallPlan *p, int mi, PolyBlockMembers *blk);

/* ---- CP_POLY: the arms of a dispatch on a boxed (poly) receiver ----
   One arm per runtime class (or, later, builtin kind) the switch can take:
   what answers there, the arm's value type, and how that value reaches the
   call's own type. Nothing reads the list to emit yet; --plan-check holds
   it against the arms emit_poly_method_dispatch writes (pa_begin /
   pa_observe / pa_end, codegen_poly_plan.c). */
typedef enum {
  PA_USER,        /* the class's method */
  PA_PROC_FORM,   /* a yielding method, through its proc-form clone */
  PA_READER,      /* an attr reader's ivar load */
  PA_NATIVE,      /* a native class's C binding */
  PA_ARITY,       /* the call's count is refused: ArgumentError */
  PA_UNFIT,       /* a declared parameter cannot hold the argument: TypeError */
  PA_UNDEF,       /* an undef below Object stops the lookup ahead of Object's method: NoMethodError */
  PA_VIS,         /* the target's visibility refuses the explicit receiver: NoMethodError */
  PA_SYNTH_ENUM,  /* a Struct's synthesized each/each_pair: an Enumerator */
  PA_STRUCT_SET,  /* a Struct's builtin member write */
  PA_BUILTIN,     /* a builtin value's arm (key PA_KEY_BUILTIN + its PolyFamily) */
  PA_TRIAL,       /* an arm only an emission can decide: the call re-entered as the
                     builtin it is, kept unless it raises (key PA_KEY_TRIAL + its
                     PolyTrial); the plan offers it, codegen observes the outcome
                     in conv (1 kept, 0 dropped; the generic default's tail: what
                     answered) */
  PA_NO_SEND      /* a call a literal send or public_send was rewritten to, on a
                     blank slate without the send: NoMethodError for the send
                     (mi stays the method the call names) */
} PolyArmKind;

/* the trial arms */
typedef enum {
  PT_STR,             /* a String in a slot a user class's name owns (emit_poly_str_prearm) */
  PT_CONTAINER,       /* a container read, zero arguments (emit_poly_cases0) */
  PT_ARRAY_FALLBACK,  /* the Array transforms' default, for another builtin */
  PT_DEFAULT0,        /* the builtin surface, the zero-argument dispatch's last default */
  PT_GENERIC_TAIL,    /* the generic default's block arm, element assignment, builtin surface */
  PT_DEFAULT_N,       /* the builtin surface, the last default with arguments */
  PT_BD_DEFAULT       /* the block dispatch's default: a String or IO iterator (1), the
                         builtin surface (2), or the raise (0) */
} PolyTrial;

/* The builtin arm families of a poly dispatch, each one the arm (or run
   of arms) one condition in emit_poly_method_dispatch writes. */
typedef enum {
  /* the tag pre-arms of a zero-argument dispatch (emit_poly_prearms0) */
  PB_LEN, PB_EMPTY, PB_CLASS_NAMED, PB_CLASS_REFLECT, PB_OSTRUCT, PB_TO_A, PB_IO_REWIND,
  PB_IO_PUTS, PB_IOZ, PB_REDUCE, PB_INT_CHR, PB_STRT, PB_SPLIT,
  /* ... and the rest of its pre-arms (emit_poly_prearms0_blk) */
  PB_ENUM_PROC, PB_SYNC, PB_CALLABLE, PB_CLS_MEMBERS,
  /* its builtin cases after the class arms (emit_poly_cases0) */
  PB_LEN_CASES, PB_CLEAR, PB_EMPTY_CASES, PB_CMP_BY_ID,
  /* its builtin `default:` arms, the first that applies, and the named
     cases after them (emit_poly_defaults0) */
  PB_D_EXC_ACC, PB_D_ENUM_EACH, PB_D_TO_S, PB_D_CASE_CONV, PB_D_NUM, PB_D_DIGITS, PB_D_ARRAY_TRANSFORM, PB_D_PRED,
  PB_D_TO_IF, PB_D_ANY_NONE, PB_D_TO_H, PB_D_DISPLAY, PB_D_HASH,
  PB_N_EACH_INDEX, PB_N_JOIN, PB_N_ALIVE, PB_N_KILL, PB_N_STATUS, PB_N_QUEUE, PB_N_IO_READ,
  PB_N_IO_FLUSH, PB_N_IO_CLOSE, PB_N_ENUM_TO_A, PB_N_CONDVAR, PB_N_THREAD_READER,
  /* the tag pre-arms of a dispatch with arguments (emit_poly_prearms_n) */
  PB_COVER, PB_TRY_CONVERT, PB_GCDLCM, PB_UNPACK1, PB_INCLUDE, PB_STR_DELETE, PB_STR_PARTITION,
  PB_STR_SETOP, PB_STORE, PB_STR_ENCODE, PB_STR_SPLIT_N, PB_INT_BITREF,
  /* a String's element store, ahead of the switch (emit_poly_str_aset_prearm) */
  PB_STR_ASET,
  /* its builtin cases after the class arms (emit_poly_cases_n) */
  PB_INDEX_CASES, PB_IO_READ_NB, PB_IO_READPARTIAL, PB_IO_READPARTIAL_BUF, PB_IO_SETSOCKOPT, PB_IO_WRITE, PB_IO_SYSWRITE, PB_IO_PRINT, PB_IO_PUTC, PB_IO_PRINTF, PB_IO_SEEK_READ,
  PB_UNSHIFT, PB_PUSH, PB_PACK, PB_JOIN_N, PB_INCLUDE_CASES, PB_ARR_INDEX, PB_INTERSECT, PB_STRFTIME,
  PB_AREF_STR, PB_AREF_SYM, PB_AREF_POLY, PB_PRED_N,
  /* its `default:` arm (emit_poly_defaults_n): the generic one and what it
     answers first, or a name's own */
  PB_ND_GENERIC, PB_ND_REPLACE, PB_ND_ROUND, PB_ND_NUM, PB_ND_STR_INDEX, PB_ND_FIND_INDEX,
  PB_ND_UPTO,
  PB_ND_FIRSTN, PB_ND_KEYS, PB_ND_MERGE, PB_ND_AREF2, PB_ND_AREF,
  /* the statement-level block dispatch's builtin default
     (emit_poly_recv_block_dispatch): map!/collect! over a builtin array */
  PB_BD_MAP_BANG,
  /* a call on an object whose static class cannot answer the name while a
     subclass can: re-entered with the receiver boxed (#4023) */
  PB_SUBDISPATCH,
  /* a sort_by, comparator, grouping or zip call re-entered as an Array call
     over the receiver's elements (emit_array_call, #2935), answering the
     receiver itself for the block forms of each_slice and its kin */
  PB_REDISPATCH, PB_REDISPATCH_RECV,
  /* a String value-form mutator through the face table (emit_face_str_bang) */
  PB_FACE_STR_BANG,
  PB_IO_TIMEOUT,
  /* SizedQueue#max= on a boxed Queue beside a program's own max= */
  PB_QUEUE_SET_MAX,
  /* a boxed receiver's `each { }` beside a program's own each: the kinds
     PB_ENUM_PROC serves walk inline at the call (cplan_each_split) */
  PB_ENUM_INLINE,
  PB_IO_IOCTL,
  /* fcntl, sysseek, flock or advise of a boxed IO beside a program's own */
  PB_IO_DESC,
  PB_NFAMILIES
} PolyFamily;

typedef enum {
  PC_SAME,        /* the value as it is */
  PC_BOX,         /* boxed into a poly result */
  PC_UNBOX,       /* a poly value unboxed into a scalar result */
  PC_VOID,        /* no value (a void method, a raise) */
  PC_NUM,         /* a Bignum converted into an Integer or Float result */
  PC_COPY,        /* a shared-mutable String copied into a String result */
  PC_BOX_OR_NIL,  /* an Integer ivar boxed with its nil (its nil byte) */
  PC_BOX_HANDLE   /* emission observation: PC_BOX retains the String handle */
} PolyConv;

typedef struct {
  unsigned char kind;   /* PolyArmKind */
  unsigned char conv;   /* PolyConv */
  unsigned char vty;    /* the arm's value TyKind */
  short key;            /* the runtime class id, or PA_KEY_DEFAULT */
  short def;            /* the class the arm reads from: the method's defining
                           class (an exception reopening's for its definer), the
                           reader's ivar class; -1 for others */
  unsigned char vis;    /* a PA_VIS arm's SP_VIS_*: the visibility that refuses */
  unsigned char unsettled;  /* a class-value trial arm's: what of its class
                               the record cannot prove settled before the
                               call (ELAB_GAIN_*, elab_class_unsettled),
                               which an emitter reading it cannot answer from */
  unsigned char untold;     /* a class-value trial arm's: its class's method
                               list reads what the record leaves unsettled
                               before the call (cpoly_cls_value_untold:
                               CU_MIXIN, a mixin that may not have run;
                               CU_DEF, any other change); where the emission
                               drops the arm, it raises NotImplementedError
                               for that class */
  int mi;               /* the user method scope, or -1 */
} PolyArm;
enum { CU_MIXIN = 1, CU_DEF = 2 };   /* PolyArm.untold */

/* the switch's `default:` arm (any receiver no class arm took) */
#define PA_KEY_DEFAULT 0x7fff
/* a builtin family's arm: above every class id */
#define PA_KEY_BUILTIN 0x4000
/* a trial arm */
#define PA_KEY_TRIAL 0x6000
/* a face owner's arm (the face table, types.h): key PA_KEY_FACE + the
   owner bit's index (face_kind_index); a probe, so a trial, or an
   argument's misfit TypeError (PA_BUILTIN) */
#define PA_KEY_FACE 0x5000
static inline int face_kind_index(unsigned kind) {
  int i = 0;
  while (kind > 1) { kind >>= 1; i++; }
  return i;
}
/* a class value's class-side arm, by its class (the pre-arm ahead of the
   instance switch) */
#define PA_KEY_CLASS_VALUE 0x2000
/* a class-value trial arm's class (cplan_poly_cmeth: the builtin Module /
   Class answer for a Class value no class method takes), or -1 */
static inline int pa_class_value_trial(const PolyArm *a) {
  return a->kind == PA_TRIAL && a->key >= PA_KEY_CLASS_VALUE && a->key < PA_KEY_BUILTIN
         ? a->key - PA_KEY_CLASS_VALUE : -1;
}

/* Class keys for a boxed numeric dispatch. -1 leaves that representation
   on its ordinary builtin path. A NULL name asks for the generic switch. */
typedef struct {
  int integer, floating, bigint, rational, complex_key;
} CplanNumericKeys;
CplanNumericKeys cplan_numeric_keys(Compiler *c, const char *name);

/* how the dispatch holds its receiver and keys its switch */
enum {
  PPF_ROOT     = 1,   /* the receiver temp is rooted: an arm can allocate */
  PPF_KEY_CLS0 = 4,   /* class 0 has an arm: a non-object value is kept off it */
  PPF_KEY_PRIM = 8,   /* a primitive reopening has an arm: the tag maps to its class */
  PPF_KEY_EXC  = 16,  /* a user exception class answers: the exception is re-keyed */
  PPF_KEY_CLSV = 32,  /* a class whose Class object may be a value has an arm: a Class
                         value, which carries its class's index, is kept off it */
  PPF_SURFACE  = 64,  /* the name is one the builtin emission of Object's own surface answers
                         for a boxed receiver, ahead of the dispatch: a reopened builtin's arm
                         is no emission of the call (emit_send_blind keeps its values off it) */
  PPF_SEEN     = 256  /* (--plan-check) the flags were observed */
};

typedef struct PolyPlan_s {
  TyKind ret;           /* the call's type the arms answer into */
  TyKind ntype;         /* the node's type it was resolved for */
  unsigned long edits;  /* comp_ty_edits when it was resolved: the arms read
                           the receiver's type and the candidates' fields,
                           which change with the tables, not with the node */
  unsigned flags;       /* PPF_* */
  unsigned char splat_refuse; /* 1: splat cannot be gathered by a reachable user arm; 2: splat before other args into a callable (CRF_POLY_SPLAT) */
  int native_block;     /* a block plan contains a native Ruby user arm */
  int full;             /* every arm, not only the class arms (cplan_poly_arms) */
  int n;
  PolyArm *arm;
} PolyPlan;

/* Does the program open again, with the name, the builtin class whose own loop a poly dispatch called with a block
   runs ahead of its switch (Array's each_index, Integer's times, String's each_char and its like)? The switch has the
   arm of its method then, and that loop is left out. */
int cplan_iter_arm_reopened(Compiler *c, int id, const char *name);

/* The user-class arms of a call on a poly receiver, with or without
   arguments, the Object reopening's default arm, and how the receiver is
   held and keyed (the plan's slice of emit_poly_method_dispatch so far).
   Pure; kept per node where the node is read as itself. */
PolyPlan cplan_poly(Compiler *c, int id);
/* Does emit_poly_callable_invoke decline call id to the general poly method
   dispatch because a program class defines a matching method, class method,
   or zero-arg attr reader of the same name? */
int cplan_poly_callable_declines(Compiler *c, int id, const char *name, int is_aref0, int argc, const int *argv);
/* The same plan, as far as emission reads it: the class arms (and the
   receiver form). Cheaper: the builtin families and trials, which only the
   --plan-check shadow compares, are left out. */
PolyPlan cplan_poly_arms(Compiler *c, int id);
int cplan_poly_has_family(const PolyPlan *p, int fam);
int cplan_send_split_owners(Compiler *c, int recv, const char *name, const char **out, int max);   /* the classes a boxed send of name tests: the builtin ones recv may be, and the program's under them */
int cplan_struct_aset(Compiler *c, int cid, const char *name, int argc);
/* The arms of the statement-level block dispatch (#2448) of the same call:
   each candidate class's method spliced with the block, and its default.
   Computed afresh: the same node may take this dispatch or the method
   dispatch. */
int cplan_cand_target(Compiler *c, int id, const char *name, const PolyCand *pc, unsigned flags);
/* Is mi a method an arm of call id's boxed dispatch on name reaches: a
   candidate class's table method or, for a name with versions, the
   version or entry call_target binds on that class, which the arm calls
   (cplan_cand_target); that method's private face twin, which the arm
   binds where the call enforces visibility; a reader candidate's; or the
   same for a class value's class methods. inst 0 asks the class-method
   arms alone. */
int cplan_cand_arm(Compiler *c, int id, const char *name, int mi, int inst);
PolyPlan cplan_poly_block(Compiler *c, int id);
/* Does blank-slate class k lack `name` where call id calls it, so the call
   raises NoMethodError on one of its objects: no Kernel, no method or reader
   of its own, and no method_missing (*mm, when given, is set where one
   answers instead)? */
int cplan_blank_slate_lacks(Compiler *c, int id, int k, const char *name, int *mm);
/* A boxed receiver's `each { }` that the run-time dispatch serves because a
   class of the program takes a block for `each`: one arm, PB_ENUM_INLINE,
   when the call splits on the receiver's kind, the builtin kinds walking
   inline and any other value taking the dispatch; none when it does not. */
PolyPlan cplan_each_split(Compiler *c, int id);
/* The arms of the class-method tag switch of a call on a poly receiver
   that may hold a Class (emit_unresolved_call): each class's class method
   of the name, or its proc form. Computed afresh.
   cplan_cmethod_arm: the class method a value of class k answers `nm` with
   in a boxed class-method dispatch of call `call` (cplan_poly_cmeth, and
   emit_unresolved_call's), or -1 when it has no arm there. A yielding class
   method has no symbol of its own; its proc-form clone is the arm, taking
   the block as a proc (#3399), through *pfk. *vis (where given): the
   visibility the arm raises NoMethodError for, a private or protected
   method the call may not call (cplan_cmethod_visible, cplan_method_vis);
   SP_VIS_PUBLIC where it calls the method, an entry whose face arms raise
   for the visibility the run gives the version (ct_face_for) included. */
int cplan_cmethod_arm(Compiler *c, int call, int k, const char *nm, MethodLookup *ml, int *pfk, int *vis);
/* Boxed Class dispatch, in class order. Keep inaccessible methods and
   methods of the wrong arity so only their own arm raises. A singleton
   accessor shadows a method. The caller frees arm. */
typedef struct {
  int cls, method, owner, proc_form, vis;
} CMethodArm;
typedef struct {
  CMethodArm *arm;
  int n, has_accessor;
  int left_out;   /* a class with a method of the name that the receiver never holds has no arm */
} CMethodArms;
CMethodArms cplan_boxed_cmethods(Compiler *c, int id, const char *name, int argc, const int *argv);
PolyPlan cplan_poly_cmeth(Compiler *c, int id);
/* cplan_poly_cmeth's class-value trial arms alone (pa_class_value_trial),
   without the cost of asking every class for a class method of the name.
   Computed afresh. */
PolyPlan cplan_poly_cls_values(Compiler *c, int id);
int cplan_visibility_class(Compiler *c, int id, int ci);
/* The instance method_missing class k falls to (cplan_mm_owner's hook) that the split and a conditional write can
   call (mm_chain) where it has run or its cells tell (cplan_mm_lowers), or where nothing tells (MM_UNTOLD: the
   lookup's def, as master's split calls it), or -1 */
int mm_user(Compiler *c, int id, int k);
/* What answers a call that finds no method (cplan_mm_owner, of call id on class ci, its class side when cmethod,
   main for -1), the one place that answers it: kind MM_HOOK, a method_missing of the program's the call runs, hook its
   scope (the hook a lowering calls: the split's, mm_user, a guard's, an entry's or a version's else arm, a bare call's
   arm); MM_BASIC, a `class BasicObject` reopen's, which every object reaches past its chain's, Object's and the top
   level's, and which no lowering has a form to call yet (hook -1); MM_NONE, none, BasicObject's own raise. run, asked
   only by the call plan's readers of it (MM_UNASKED otherwise): whether the hook the call's lookup reaches has run
   where the call runs, MM_RAN (there throughout), MM_NOT_RUN (at no point; also where there is none), MM_UNKNOWN
   (both, or only its version cells tell: a def under a run-time condition asked with no call, or where the record
   cannot place the call; a reader that does not read the cells, a reflection list's, cannot answer for such a hook)
   or MM_UNTOLD (both, at a call, of a hook found past ci's chain, Object's or main's: a call of it by name binds its
   def, which reads no cell, so nothing at the call tells; not a conditional def's dispatcher, whose selector tells,
   as the dispatcher raises where its branch did not run).
   call: whether a call of the hook by name on the receiver (`r.method_missing(...)`, the split's) reaches it, a
   method of ci's chain or Object's, or a top-level def, a function of main's, where the call's receiver is self,
   written or not (the split's call is then on self, which reaches it), or, asked with no call (id -1), for some
   call. The ask is a query: the late entries its lookup finds the chain needs are kept for the call, noted only
   by a reader that lowers through the hook's cells (cplan_mm_request). cells: the hook is its history's entry, whose version cells answer at run time, its else arm BasicObject's
   raise with the call's arguments where no version ran. A lowering to the hook reads them all (cplan_mm_lowers):
   the hook where it has run or its cells tell, the call's own route where it has not; where nothing tells, the
   bare call's arm holds and the split calls the def (mm_user) */
typedef struct { int kind, hook, run, call, cells; } MmOwner;
enum { MM_NONE, MM_HOOK, MM_BASIC };
enum { MM_UNASKED, MM_RAN, MM_NOT_RUN, MM_UNKNOWN = MM_RAN | MM_NOT_RUN, MM_UNTOLD };
MmOwner cplan_mm_owner(Compiler *c, int id, int ci, int cmethod);
int cplan_has_method_missing(Compiler *c, int id, int ci, int cmethod);
/* Is a def of `name` (on a class side when sg) the method_missing hook, whose answer for a call that finds no method
   the call plan's owner gives (MmOwner): an instance-side method_missing */
int cplan_mm_hook_def(const char *name, int sg);
/* A builtin of core slot core (CORE_STRING, CORE_ARRAY, CORE_RANGE, ...) may be undefined.
   *hook is the Ruby hook's scope or -1, and *undef is one for proved absence or negative for a live test. */
int cplan_builtin_missing(Compiler *c, int id, int core, const char *name, int *hook, int *undef);
/* Can an undef make a call to String's builtin name miss: String has a class
   id, the name has versions, and String's chain holds an undef of it in the
   record's version index (which places no node). 0 lets a pass skip the
   call without asking where it runs; the one test of it, which
   cplan_builtin_missing asks first. */
int cplan_string_may_undef(Compiler *c, const char *name);
/* ...the same for the builtin class of core slot core */
int cplan_builtin_may_undef(Compiler *c, int core, const char *name);
/* Does this call's String arm reach the original builtin before a reopen,
   or after a guard has excluded the undef? */
/* The pre-arm a boxed base String can take at this call. */
typedef enum { CP_STR_NONE, CP_STR_BUILTIN, CP_STR_UNDEF } PolyStringArm;
int cplan_super_needs_method_missing(Compiler *c, int id);
int cplan_cmethod_visible(Compiler *c, int id, int ci, const char *name);
int cplan_cmethod_statically_closed(Compiler *c, int id, int k, const char *nm, int mi, const MethodLookup *ml);
/* What the arms of call id on a class value share when they ask whether class method nm is closed to it: may is 0 where
   none can be; w is the window the call runs over (analyze.h). Asked once for the call */
struct ClassValueVis;
void cplan_class_value_vis(Compiler *c, int id, const char *nm, struct ClassValueVis *q);
/* ...and class k's arm, whose method is mi: the visibility that refuses the call wherever it runs, SP_VIS_PUBLIC where the
   call reaches the method, or may (a word that stands after a run of the call, or one the record cannot place) */
int cplan_class_value_closed(Compiler *c, int id, int k, const char *nm, int mi, const struct ClassValueVis *q);
/* An inherited Class#new on a constant receiver: SP_VIS_PUBLIC when
   admitted, the refusing visibility otherwise, -1 for any other target.
   Ask fresh during rewriting, as for cplan_const_user. */
int cplan_inherited_new_access(Compiler *c, int id, int recv, int cid, int fresh);
/* The visibility of the method call id binds on class ci's chain (its class
   method's with CPV_CMETHOD), at the call's point: the plan's one answer of
   it, which every visibility refusal reads. Per version, as the record has
   it at the point, where the call is bound to the version live there: one
   the roots' lookup bound (CPV_ROOT, cplan_root_method, which answers a
   lazy chain's block and a call with no place itself), or where the name
   has versions (ct_version_named) whose visibility may differ between
   points (elab_method_vis_varies), the call runs at its point (not later,
   nor in a block a target may keep) and the version the plan binds it to
   is the record's there, so a call that meets a module's version behind a
   later own def takes the module's; else the declared one
   (comp_method_vis_declared, comp_cmethod_vis_declared), whose declaring
   class goes to *at either way. Where no point answers, a face entry picks
   the version at run time: each of its arms raises with its own version's
   visibility (cplan_pinned_vis), an arm's fact rather than a call's. */
enum { CPV_CMETHOD = 1, CPV_ROOT = 2 };
int cplan_method_vis(Compiler *c, int id, int ci, const char *name, int flags, int *at);
/* ...and the visibility a class-side list (singleton_methods) at call id on class cls shows its candidate `name`
   by, which cplan_list_candidates gave with vis: where cls's side declares it so, the one cplan_method_vis has at
   the list's point (a class-method word a method body runs may have set it); vis otherwise. */
int cplan_cmethod_list_vis(Compiler *c, int id, int cls, const char *name, int vis);
/* ...and of an instance method a list of cls's own instance methods (`K.private_instance_methods(false)`) at call id
   shows by vis: the one a method body's word gives it where the list runs, where the record tells it there
   (cplan_program_method_vis asks the same), else vis */
int cplan_own_list_vis(Compiler *c, int id, int cls, const char *name, int vis);
int cplan_guarded_call_visibility(Compiler *c, int id, int cls, const char *name);
/* Is an instance of class caller kind_of? module: does the class or a superclass include it (also through another
   module's include), or prepend it in its first body unconditionally? A conditional prepend or a later reopening's
   cannot prove it for every call, which may run before it. */
int cplan_caller_includes_module(Compiler *c, int caller, int module);
/* The class of the self call id runs with, for a protected method's caller
   (cplan_protected_owner_open): in an instance_eval or instance_exec block,
   an instance of the class its receiver spells (`K.new` where the program
   defines no `new` on K's chain, a bare `new` in a class method of a class
   no class of the program's subclasses; -1 for a builtin class's, or for
   an eval block on a constant, whose self is the class value); caller, the
   scope's self, outside any block that may run with another self
   (ct_block_self_call) and in one with no receiver or on self.
   CPLAN_SELF_UNKNOWN where nothing tells (a local or any other receiver, a
   lambda, a define_method's block, one handed to a method of the
   program's): there the scope's self is the caller, both for the record's
   versions and for the table's visibility, and the record keeps a method
   body's protected word or def of the call's name unplaced
   (cplan_block_self_untold) */
enum { CPLAN_SELF_UNKNOWN = -2 };
int cplan_protected_caller(Compiler *c, int id, int caller);
extern int g_prot_declared;
extern int g_prot_rself_open;
/* Both halves of ||= and &&= bind at the write's load point. Inference
   needs the targets before the caller's visibility can be decided. */
typedef struct {
  int reader, writer;
  MethodLookup read, write;
} CplanAttrPair;
CplanAttrPair cplan_attr_pair(Compiler *c, int id, int cls, const char *attr);
typedef struct {
  CplanAttrPair pair;
  int read_vis, write_vis;
  int read_guard, write_guard;  /* protected owner to test against self, or -1 */
  int missing_reader, missing_writer;
} CplanCondWrite;
int cplan_cond_write(Compiler *c, int id, int cls, const char *attr, CplanCondWrite *plan);

/* Does call `call`, `obj.x = v` (receiver class arc, writer base name `x`,
   setter name `x=`), reach an attr writer field rather than an explicit
   `def x=` at an equal-or-more-derived class? Sets *defc to the writer's
   defining class, or -1 for the receiver's own. */
int cplan_attr_writer_field(Compiler *c, int call, int arc, const char *base, const char *name, int *defc);
/* Count classes defining call `call`'s writer `wn` (`x=`, base name `base`)
   themselves; sets *mi to the last explicit `def x=` (-1 for attr writer /
   Struct member) and *cls to its class. */
int cplan_boxed_writer_defs(Compiler *c, int call, const char *wn, const char *base, int *mi, int *cls);
/* True when every explicit `def x=` (`wn`) at call `call` takes exactly one
   plain positional parameter (no rest, kwrest, or block parameter). */
int cplan_boxed_writer_plain_one_param(Compiler *c, int call, const char *wn);
/* Writer `base=` that a boxed receiver of class k reaches at `call` (-1 for
   no site): sets *mi to the explicit `def base=` (-1 if none) and *def_class
   to the defining class. Returns 1 if an attr writer wins, 0 if an explicit
   def wins, -1 if k has no writer of the name. */
int cplan_boxed_writer_of(Compiler *c, int call, int k, const char *base, int *mi, int *def_class);
/* True when an attr writer for `base=` answers class k at call `site`
   (wrapping cplan_boxed_writer_of with site's method-table frame). */
int cplan_boxed_writer_attr_wins(Compiler *c, int site, int k, const char *base);

/* Is OWNER, a protected method's class, a proper descendant of call id's caller (a method of an instance, an explicit
   receiver): the caller's self may be an instance of OWNER at run time. RCV is the receiver's class (-1: not
   told), whose method_missing takes the refused call. */
int cplan_protected_self_below(Compiler *c, int id, int owner, int rcv);
/* The version of class owner's protected method `name` that call id, made from a class above owner, may run ahead of,
   where the method the call reaches until then is open to it: its number, with the cell that tells it in cell; 0 where
   the protected one is there at the call, or no kept cell tells */
int cplan_protected_from(Compiler *c, int id, int owner, const char *name, char cell[32]);
/* The facts of the tree alone cplan_block_self_untold asks of its caller:
   takes, may the program define a method nm (or a method_missing);
   subclassed, may a class of the program's have the class whose class
   method holds node as its superclass (yes for a node in no class
   method) */
typedef struct CplanTreeFacts {
  int (*takes)(const void *ctx, const char *nm);
  int (*subclassed)(const void *ctx, int node);
  const void *ctx;
} CplanTreeFacts;
/* Does nothing tell the self node runs with (CPLAN_SELF_UNKNOWN), asked of
   the tree and its parent map par of n nodes alone, with tf's facts, as
   the load record's bars ask it? For a call of the tree the record walks,
   it answers yes wherever the call plan finds its self unknown, while tf
   holds every name the program defines and every class it subclasses */
int cplan_block_self_untold(Compiler *c, const int *par, int n, int node, const CplanTreeFacts *tf);
TyKind cplan_poly_arg_storage(Compiler *c, int id);
int cplan_poly_arg_is_handle(Compiler *c, int id);
/* The re-entry of a call on an object whose static class cannot answer the
   name while one of its subclasses can (#4023). Computed afresh. */
PolyPlan cplan_poly_sub(Compiler *c, int id);
/* a nil-able String/Integer/Float receiver whose name the program's
   NilClass answers, and for the other values nothing or Object's public
   method: dispatched boxed (PB_SUBDISPATCH) */
int cplan_nil_scalar_reach(Compiler *c, int id);
/* May v, a String, Integer or Float by its type t, be nil? */
int cplan_nil_scalar_value(Compiler *c, int v, TyKind t);
/* Structural lookup for argument binding and dispatch shape. The live
   operator also accounts for a reopening that still runs the builtin. */
typedef struct { int mi, via_eq; } CplanMatchOp;
int cplan_matchdata_target(Compiler *c, int id, const char *name);
CplanMatchOp cplan_matchdata_live_op(Compiler *c, int id, const char *name);
/* a call on a nullable MatchData receiver (not `self` inside MatchData,
   not safe-navigation) whose name a reopening of MatchData defines:
   dispatched boxed (PB_SUBDISPATCH) so a NULL receiver runs NilClass's
   method (or raises NoMethodError) instead of the MatchData reopening */
int cplan_matchdata_reopen_boxed(Compiler *c, int id);
int cplan_matchdata_reopen_boxed_rt(Compiler *c, int id, const char *name, int recv, TyKind rt);
/* a call on an object typed by a class some instantiated descendant of
   which gives the name another visibility for this caller (a private
   override, a public one of a private method, a protected one the caller
   is outside of): dispatched boxed (PB_SUBDISPATCH), whose per-class check
   (emit_poly_vis_precheck) raises for the classes that refuse, where the
   typed call took the static class's visibility for every object. A name
   with one visibility across them keeps the typed call (its refusal names
   the object's class at run time: emit_vis_refusal_x) */
int cplan_subclass_vis_differs(Compiler *c, int id);
/* a call on an object typed by a class whose builtin superclass (an Array
   or a Hash subclass's, or Object) answers the name, while a descendant
   overrides it: dispatched boxed (PB_SUBDISPATCH), where the typed call ran
   the builtin's for every object */
int cplan_sub_over_builtin(Compiler *c, int id);
/* the same, for a receiver of type rt (the inference's) */
int cplan_sub_over_builtin_rt(Compiler *c, int id, TyKind rt);
/* The same, any subclass counted, instantiated or not: asked before
   instantiation is known (pf_wanted's proc-form clone). */
int cplan_subclass_vis_may_differ(Compiler *c, int id);
/* Does a class value (recv, typed Class) answer `name` with a method of
   CRuby's before Object's instance method: its class's singleton chain
   (File.basename), or Class's and Module's own? A constant names the class;
   a class held in a variable could be any builtin one. id is the call, for
   the named class's singleton accessor (cplan_sg_accessor). */
int cplan_class_value_answers(Compiler *c, int id, int recv, const char *name);
/* Does a class value with no class method of `name`, which some class of the program has, answer call id by the builtin
   every class has (hash, dup, methods), with no method of the program's on what a class is an object of in the way?
   Not new, nor the name readers, nor instance_variables, whose list of a class's own is not made. */
int cplan_class_value_falls_back(Compiler *c, int id, const char *name);
int cplan_class_reader_overridden(Compiler *c, TyKind type, const char *name);
/* ...and the analysis' reading of it, before the nullability settles: call
   id of name on recv (type rt) is answered boxed, NilClass's method for nil
   and Object's for the rest (cplan_nil_scalar_form_ok, NilClass's public
   method, and a String, an Integer or Float beside Object's public one or
   that may be nil) */
int cplan_nil_scalar_boxed(Compiler *c, int id, const char *name, int recv, TyKind rt);
/* Public NilClass method scope index that may intercept a String/Integer/Float
   call `id` when the receiver is nil at runtime (same eligibility as
   cplan_nil_scalar_reach, without checking receiver nullability), or -1. */
int cplan_nil_scalar_target(Compiler *c, int id, const char *name, TyKind rt);
/* ...and the same for an == on an object (type rt) where NilClass's public == of the program has another type than
   the object's own: both answers are boxed. The _target variant also returns the object's own == scope (or -1). */
int cplan_nil_object_eq_boxed(Compiler *c, int id, const char *name, TyKind rt);
int cplan_nil_object_eq_target(Compiler *c, int id, const char *name, TyKind rt, int *own_out);
/* the most splats the boxed default arm spreads into Object's method */
#define POLY_OBJ_SPREAD_MAX 8
/* How a receiverless call id in a builtin class's reopening hands its
   block to mi, the reopening's own method it reaches (emit_reopen_own_call):
   ROB_NONE, it has none; ROB_PASS, as mi's `&blk` argument, as the
   explicit-receiver reopen call passes it; ROB_DROP, unused by mi, which
   takes none (a literal block, a forwarded local); ROB_DECLINE, not by that
   call: a yielding mi is reached through its proc form, and a forwarded
   expression is evaluated by the general call. */
enum { ROB_NONE, ROB_PASS, ROB_DROP, ROB_DECLINE };
int cplan_reopen_own_block(Compiler *c, int id, int mi);
/* Does the boxed enumerable driver answer the forwarded block call id on a boxed
   receiver (with the callable allowed to be nil, in which case the driver answers
   an Enumerator): no object of a program class with its own `each` is among the
   receiver's values, so the call's value is the receiver or an Enumerator, boxed. */
int cplan_driver_answers_boxed(Compiler *c, int id);
/* The re-entry of a call on a poly receiver as an Array call (#2935).
   Computed afresh. */
PolyPlan cplan_poly_redispatch(Compiler *c, int id);
/* The face arms of a call on a poly receiver (emit_poly_call): one owner's
   re-entry, a switch over several, or a String's value-form mutator.
   Computed afresh. */
PolyPlan cplan_poly_face(Compiler *c, int id);

/* --plan-check: the arms one emitted switch wrote, held against the plan.
   pa_resume(frame) drops frames a probe abandoned above it, before the
   switch observes again. */
int  pa_begin(int id);
void pa_resume(int frame);
void pa_drop(int frame);     /* a dispatch that declined after opening its frame */
void pa_flags(unsigned flags);
void pa_box_text(TyKind ty);
void pa_observe(int kind, int key, int mi, TyKind vty, int conv);
/* the same, only into node id's own frame: for a helper more than one
   dispatch shares */
void pa_observe_at(int id, int kind, int key, int mi, TyKind vty, int conv);
void pa_end(Compiler *c, int frame, PolyPlan p);
void pa_report(void);

/* ---- CN_*: a call's nil target (#7444) ----
   Whether call id's receiver may be nil where the call is emitted for a
   builtin of its type, and what nil answers there. Decided from the
   settled types, the representation (repr_of) and the nil fact
   (analyze_nil.c) alone; pure. A receiver qualifies when it is a typed
   pointer of a String, an Array, a Hash, an IO or a Method, and the fact says it may
   be nil from a nil the program writes (NFW_NIL, NFW_NO_ELSE,
   NFW_SAFE_NAV, NFW_UNSET). An ivar keeps cplan_ivar_nil_recv_guard's policy;
   a local or a global qualifies when its slot holds the pointer or a
   shared String's handle, where the test reads it. An optional Integer or
   Float local also qualifies for a call with arguments that nil does not
   answer. Inside the call's own emission the receiver is seen as tested
   (Repr.nil_tested, a view), so the call is armed once. */
typedef enum {
  CN_NONE,     /* not nil here, a `&.` call, or a method the program gives nil */
  CN_RAISE,    /* nil has no such method: NoMethodError, after the operands */
  CN_ANSWER,   /* nil has it (is_nil_method, or respond_to_missing? where the
                  call ignores visibility): NilClass answers, where its
                  answer has the call's type (nil_answer_text); a call whose
                  answer has not is emitted as before, untested */
  CN_PROGRAM   /* the program gives nil the method (NilClass's or Object's,
                  cplan_nil_lookup), and the receiver's class runs
                  another or none: nil runs nil's, where its answer has the
                  call's type (cplan_nil_program_served) */
} CplanNil;
const char *cplan_call_name(const NodeTable *nt, int id);
int cplan_nil(Compiler *c, int id);
/* Is t a Queue, a Mutex, a ConditionVariable, a Thread, a Fiber or a Random,
   whose nil slot a call tests? */
int cplan_nil_thread_kind(TyKind t);
int cplan_nil_answer_served(Compiler *c, int id);   /* codegen_call.c: nil's answer has the call's type */
typedef enum {
  CNL_NONE = 0,
  CNL_NILCLASS,
  CNL_OBJECT,
  CNL_KERNEL,
  CNL_BASIC_OBJECT,
  CNL_TOP
} CplanNilOwner;

typedef struct {
  int mi;              /* resolved Scope index on NilClass's chain, or -1 */
  CplanNilOwner owner; /* owning class/module (or CNL_TOP for top-level def) */
  int visibility;      /* SP_VIS_PUBLIC / SP_VIS_PRIVATE / SP_VIS_PROTECTED, or -1 if dynamic/unknown */
} CplanNilLookup;

/* Resolve the program method call `call` reaches on a nil receiver across
   NilClass -> Object (and top-level defs) -> Kernel -> BasicObject, reporting
   its Scope index, owner, and visibility independently of the receiver's
   physical representation. */
CplanNilLookup cplan_nil_lookup(Compiler *c, int call, const char *name);
/* Does class k answer call `call`'s `name` itself: a def, an attr_reader,
   or an alias (`alias to_a children`), which would otherwise run for a nil
   receiver as the method it names? */
int cplan_class_answers_name(Compiler *c, int call, int k, const char *name);
/* The program method (NilClass's or Object's) that runs for a nil value in
   an optional Integer/Float slot at call `id`, when the number's own class
   (Integer/Float or Numeric) does not already resolve to the same method
   (and for Object's method, only when the number overrides the name). Sets
   `*nilcls` (when non-NULL) to 1 for NilClass's method, 0 for Object's;
   returns the Scope index or -1. */
int cplan_onum_nil_program_target(Compiler *c, int id, TyKind rt, const char *name, int *nilcls);
/* nil's answer to respond_to?(name) by the first method of the program's
   on NilClass, Object, Kernel or BasicObject (-1 for none; 0 when an undef
   hides it). include_all is 1 or 0 when known, -1 when only the run time
   knows it: a private method then gives 2 (the include_all decides). */
int cplan_nil_program_responds(Compiler *c, int call, const char *name, int include_all);
/* The visibility (SP_VIS_*) of main's top-level def `name`, Object's method,
   where call `call` runs, as the root lookup has it (cplan_root_method): a
   def is private until a word makes it public. -1 where the program has no
   such def, or the record cannot tell. The question of the reflection readers
   (respond_to?). */
int cplan_top_def_vis(Compiler *c, int call, const char *name);
/* Does cls, a class of the program's, or one above it below Object have an undef of name in the record? Object's
   method of the name, or the top level's, is then no answer past the plan's own: call_target has told whether it
   is live at the call. */
int cplan_undef_below_object(Compiler *c, int cls, const char *name);
/* ...so does call id, on self or a receiver of class cls, find no method of Object's? Not one pinned to a version, which
   a version entry calls once the run has told the undef is not yet there. */
int cplan_undef_stops_object(Compiler *c, int id, int cls, const char *name);
/* Is main's def `name`, Object's private method, closed to call `call`: a call with an
   explicit receiver that is not self, which reaches no private method, where the record
   has the def private at it, or where every version of its history is private, run or
   not (cplan_top_def_live_hist)? Such a call does not find the def: the receiver's
   method_missing answers it, or the private-method raise (or, with no version run, the
   undefined-method raise) does. */
int cplan_top_def_closed(Compiler *c, int call, const char *name);
/* Is Kernel's function `name`, a private method of every object, closed to call `call` on an instance of class k
   (-1: of any class): a public_send, or a call with an explicit receiver that is not self, unless a word on k's
   chain makes it public (`public :putc`), or past that chain a public method of the roots every object has answers
   the name (cplan_root_answers: a reopened `class Object`'s or a module's Object includes, not a top-level def,
   which is private)? CRuby's lookup finds it and refuses it, so the receiver's method_missing answers the call, or
   BasicObject's raises the private-method error. */
int cplan_kernel_fn_closed(Compiler *c, int call, int k, const char *name);
/* Is Kernel's function the target of call id, a send's retargeted call (`o.send(:format, ...)`, `o.__send__`):
   o is an object of a program class with Kernel above it, and neither that class, a class below it that may have
   instances (the classes the dispatch on o's class gives arms), nor a top-level def has a method of the name; or o
   is of a builtin type (nil, an Integer, a String, ...) whose class's chain has none, by CRuby's tables and the
   program's methods? Or, where a class below o's has one, is the call being read for the
   default arm of the dispatch on o's class (the builtin reading: an_builtin_reading, the arm's g_poly_builtin_arm),
   which takes the receivers without one? The send reaches the private function, which does not read its receiver
   (not one that reads the calling frame): inference types it as the bare call, and Kernel's emitters render it so
   (emit_kernel_fn), the receiver run first for its effect. */
int cplan_send_kernel_fn(Compiler *c, int id);
/* Is send call id of a Kernel function that IO has a method of too (`v.send(:puts, x)`), on a boxed receiver that
   no class of the program answers? Then an IO takes IO's method and every other value Kernel's function: the IO arms
   of a boxed receiver split it by the value's class, and emit the Kernel arm with g_kernel_send_arm naming the call,
   which cplan_send_kernel_fn answers there. */
int cplan_send_kernel_io_split(Compiler *c, int id);
/* The same of a function that Thread and Fiber have a method of, `v.send(:raise, KeyError)`: one of those takes its
   own, every other value Kernel's. */
int cplan_send_kernel_fiber_split(Compiler *c, int id);
/* Do the builtin cases of a boxed call of name read its keywords, the last of argc arguments, as a Hash operand
   (`x.include?(k: 1)` on an Array)? The dispatch then holds that Hash beside the keyword values. */
int cplan_poly_kwh_operand(const char *name, int argc);
/* The classes of the program the boxed receiver recv may be an instance of that lack Kernel's `name`: blank slates
   (`< BasicObject`) and classes that undefine it, into out (their count), or -1 where they are more than cap. A
   BasicObject made directly is not among them: emit_boxed_blank_slate_guard raises for it ahead of the call. */
int cplan_kernel_lacking_classes(Compiler *c, int recv, const char *name, int *out, int cap);
extern int g_kernel_send_arm;
/* The send call whose dispatch's default arm is being written (emit_poly_builtin_default), or -1: the classes of
   the program that define the name have arms of their own there, so cplan_send_kernel_io_split asks for none. */
extern int g_kernel_send_default;
/* Is method_missing scope mi only a super that reaches BasicObject's (desugar_method_missing_super marks it)?
   Then it adds nothing to the lookup's own raise: a call closed to its receiver raises its private-method
   error whether or not the class has it. */
int cplan_mm_is_default(Compiler *c, int mi);
/* The visibility class k's own entry gives `name` (`public :pv`, `private :pv` in k or an ancestor below Object), -1
   for none. A public one makes k answer a call of it, which its method_missing does not; another leaves the call
   to the visibility rules that split it as they did. */
int cplan_class_name_entry(Compiler *c, int call, int k, const char *name);
/* The cell that holds a top-level def's visibility where only the run tells
   (cplan_top_def_vis answers -1): main's def `name`, its one version, has run
   where call `call` runs, with a word whose order against the call the run
   decides. The global holds SP_VIS_* (CallPlan.vis_cell); NULL for any other
   def, and for a cell no emitted code reads. The respond_to? readers ask it */
const LocalVar *cplan_top_def_cell(Compiler *c, int call, const char *name);
/* The program's method CRuby's lookup of `name` on an instance of
   builtin class cls reaches first at the roots (NilClass, Numeric,
   Object -- a top-level def is Object's from where it runs, and the later
   of the two defs answers --, Kernel, BasicObject; a root's def the record
   proves runs after the call is passed over), for call `call`: its
   scope, with *vis (may be NULL) its visibility at the call (-1 where the
   record cannot tell), or -1 when a builtin's method answers first (*vis
   then its visibility), a reopened builtin below the roots has one, none
   does, or the record cannot order a top-level def and Object's. */
int cplan_root_method(Compiler *c, int call, const char *cls, const char *name, int *vis);
/* The version a boxed Method captures when no nearer receiver arm
   answers and lookup reaches Object, including top-level definitions. */
int cplan_capture_root_target(Compiler *c, int site, const char *name);
/* May any version of the top-level defs named `name`, or the def an alias of that name stands for, read self? Asked
   before the lookup, so a def that stays private to a receiver costs nothing more. A top-level def's lowering takes
   main's self, so a call that runs it with another self holds or refuses where it does. */
int cplan_top_name_reads_self(Compiler *c, const char *name);
/* ...run on a Class value: as cplan_top_name_reads_self, but a bare call of a Kernel function that ignores self
   (`raise`), which a builtin below Object also answers (Thread#raise), is none */
int cplan_top_name_reads_class_self(Compiler *c, const char *name);
/* nil's method for the call when it is closed to it (private, or
   protected to this caller): cplan_root_method's from NilClass; -1
   otherwise, or where a method_missing answers */
int cplan_nil_closed_method(Compiler *c, int call, const char *name, int *vis);
/* Does an instance of class k answer `name` ahead of Object's method:
   by a method of its chain's other than Object's, a reader or a writer
   (attr_*, a Struct member), a visibility the chain declares below Object
   (`public :top`), or a method_missing? 0 for Object itself. */
int cplan_class_answers_ahead_of_object(Compiler *c, int call, int k, const char *name);
/* May call id of name on a value of type rt run a program's method of Numeric: on an Integer or a Float, and on a
   Rational or a Complex whose class neither defines nor undefines the name, where the method is open to the call? */
int cplan_numeric_reach(Compiler *c, int id, TyKind rt, const char *name);
/* The method an explicit-receiver call id reaches, when it is the
   program's method at the roots (cplan_root_method, from the receiver's
   builtin class) and it, or a builtin's own method found ahead of it, is
   closed to the call: private, or protected to this caller (public_send's
   too); *vis gets which. -1 where the receiver's own class answers first
   (cplan_class_answers_ahead_of_object: a program object's class or a
   subclass the value may be of, a builtin value's reopened class), the
   method is open, a call skips visibility or calls on self, or a
   method_missing of every object answers. A boxed receiver's lookup is
   Object's: its arms ask the value's own class at run time (the program's
   classes by cplan_class_answers_ahead_of_object, the builtin ones by
   cplan_send_split_owners). The plan binds no method for such a call; its
   arms raise CRuby's NoMethodError. It binds and builds nothing and makes
   no version demand (cplan_root_method asks the top-level def of the
   tables), but the lookups it reads record the inference's memo
   dependencies (a class's method_missing, its chain), so a type that
   rests on its answer is asked again when they move. */
int cplan_root_closed(Compiler *c, int id, int *vis);
/* A private word on Object or Kernel can be reopened independently on
   TrueClass and FalseClass. A conditional word also needs its version and
   visibility cells checked at run time. */
typedef enum { CRW_OPEN, CRW_TRUE, CRW_FALSE, CRW_CLOSED = CRW_TRUE | CRW_FALSE } CplanRootRefusal;
CplanRootRefusal cplan_root_word_refusal(Compiler *c, int id, const LocalVar **ver, const LocalVar **vis);
/* The program's classes whose instances refuse call id, on a boxed explicit receiver, though they have no method of the
   name but the builtin's: one a `private :name` word of the class (or of one above it) closed, or one it undefined
   (gone[i] 1), where the word surely ran before the call; and the builtins the program opened with such an undef.
   Into out[0..cap), their number. The builtin arms of such a
   call answer by the value and ask no class (emit_boxed_word_refusal). */
int cplan_boxed_word_classes(Compiler *c, int id, int *out, char *gone, int cap);
/* Is the call closed for every possible receiver? The method_missing
   split asks this before handing a refused call to the program's hook. */
int cplan_root_word_closed_x(Compiler *c, int id, int mm_aside);
int io_given_count(Compiler *c, int id, const char *name);
int io_library_count_refused(Compiler *c, int id, const struct BuiltinOp *op, const char *name);
enum {
  PSI_CALL_RECV = 1 << 0,
  PSI_STR_ITER  = 1 << 1,
  PSI_IO_ITER   = 1 << 2
};
uint8_t poly_stream_iter_flags(const char *s);
int fwd_typed_ary_to_driver(Compiler *c, int id);
/* Is a nil fact's source `why` (nil_fact_why) a nil the program writes --
   a literal, a missing else, a safe navigation, a slot read before its
   write, an element of an Array the program stores nil into -- which a
   receiver's nil test answers for? One the fact cannot bound (any element,
   a global, an ivar, an unseen caller) is not. */
int cplan_nil_written(int why);

/* Only the builtin Enumerator.new hands a yielder to its block. */
int cplan_core_generator(Compiler *c, int gen);

/* Direct calls on the active Enumerator.new block parameter. Without
   an active parameter, classify only pushes needing argument handling. */
typedef enum { CY_NONE, CY_PUSH, CY_YIELD } YielderCall;
YielderCall cplan_yielder_call(Compiler *c, int id, const char *param);

/* ---- CB_*: what a call's `&` argument does ----
   A `&fe` argument is bound as written (a Proc, Method, Symbol, Hash, an
   object with to_proc, nil), or cannot become a block and raises TypeError
   after the receiver and the arguments have run (a value whose type is
   none of those and cannot be nil), or may be either, known where it runs
   (a boxed value, or a typed one that may be nil). Only the builtins
   convert: a program that defines to_proc, respond_to? or
   respond_to_missing? binds every one as written. *cn is the class the
   TypeError names ("" for a Boolean), set for CB_RAISE and for a typed
   CB_CHECK; NULL for a boxed one. */
typedef enum {
  CB_BINDS,    /* bound as written */
  CB_RAISE,    /* TypeError: no implicit conversion of *cn into Proc */
  CB_CHECK     /* decided where it runs */
} CplanBlockArg;
int cplan_block_arg(Compiler *c, int id, const char **cn);
/* The same, judged where the call runs: a `&.` call's value as well, which
   cplan_block_arg binds as written whatever it is, for the receiver may be
   nil. An emitter that runs the call only on a receiver that is not nil
   checks the value as CRuby converts it there. */
int cplan_block_arg_value(Compiler *c, int id, const char **cn);
/* What converts the `&` argument fe of block argument blk, an instance of
   class cls, as the plan answers the implied to_proc there, the one answer
   the block argument's lowering (desugar_to_proc_block_arg) and its
   binding (cplan_block_arg) read: BTP_CONVERTS a to_proc of the
   program's, cls's own or one Object's chain holds (a Kernel or top-level
   def) for a class that is no blank slate, which the lowering calls;
   BTP_NONE none, the record proves, for cls, Object or a subclass (a
   method_missing of the program's, cls's or a subclass's, answers no
   none: ct_implied_at), so CRuby's TypeError; BTP_UNKNOWN neither, bound
   as written */
enum { BTP_UNKNOWN, BTP_CONVERTS, BTP_NONE };
int cplan_block_arg_to_proc(Compiler *c, int blk, int fe, int cls);
/* CB_BINDS where only the builtins convert: no program method runs on the
   way to the block (cplan_block_arg_value) */
int cplan_block_arg_builtin_binds(Compiler *c, int id);

/* ---- CM_*: a call that finds no method where it runs ----
   Whether call id -- receiverless, on self, or on a constant naming a
   program class -- runs at a load point where the program's method of its
   name is not defined yet (call_target answers none there, from the load
   record) and no builtin of self's answers it: the raise CRuby makes,
   NameError for a bare name, NoMethodError otherwise; self_text how the
   message names the receiver ("class U", "module M", "main"), or, for an
   anonymous class, which names itself at run time, *anon its index (-1
   otherwise; anon may be NULL). CM_NOMETHOD_SELF for a define_method or
   attr_* whose self is an object (an_object_definer_missing): the
   NoMethodError names that object, as the run time describes it (self_text
   empty). Pure. */
typedef enum { CM_NONE, CM_NAMEERROR, CM_NOMETHOD, CM_NOMETHOD_SELF, CM_PRIVATE_SELF, CM_PROTECTED_SELF } CplanMissing;
/* Does an undef stand on class ci's class side where call id runs, the version of name the call meets there
   (elab_call_meet): an undef of a module ci extends, made after the extend, among them? The tables keep the
   module's method for the calls before it. */
int cplan_cmethod_undef_at(Compiler *c, int id, int ci, const char *name);
/* The class method `name` that a removal or an undef has taken from cls where call id runs, so that the call raises: the
   raise keeps the type the method's call had. -1 where the call raises for no such reason. */
int cplan_cmethod_gone(Compiler *c, int id, int cls, const char *name);
int cplan_missing(Compiler *c, int id, char *self_text, size_t cap, int *anon);
/* Does an undef of `name` on class cls's chain stop call id, an instance
   call on a cls receiver (comp_is_undeffed_in_chain), with no version entry
   whose cells tell at run time whether the undef has run (its undef arm
   raises: ver_entry_make), nor a version the record proves in force at
   every state the call may run in (ct_every_span)? The call then raises
   NoMethodError where it is. */
int cplan_undef_stops(Compiler *c, int id, int cls, const char *name);
/* May `self.class.new` at id, whose self.class is class k, answer a value that is no instance of k: 1 where a `new` of the
   program's gives one, 2 where a module brings that `new` and the call may run before the mixin (refused); 0 no. */
int cplan_self_class_new_kind(Compiler *c, int id, int k);
/* Can a caller pass a block to this method, including through ... forwarding? */
int method_may_get_block(Compiler *c, const char *m);
/* Whether the load record places an active undef on the chain before this call. */
int cplan_undef_before(Compiler *c, int id, int cls, const char *name);
/* ...or before an instance of cls can run it? */
int cplan_undef_first(Compiler *c, int id, int cls, const char *name);
/* Does the record prove an undef of name on cls's chain has run where call id runs, with no def of the name
   since (cplan_undef_before, or cplan_undef_at's 1)? */
int cplan_undef_proved(Compiler *c, int id, int cls, const char *name);
/* A conversion runs after the operator's argument. Can the load
   record rule it out for the whole evaluation? */
int cplan_conversion_removed(Compiler *c, int site, int cls, const char *name);
/* Require the selected singleton definition to be live when a kept alias runs. */
int cplan_guard_kept_alias(Compiler *c, int node, int cls, const char *target, int def);
/* BasicObject#method_missing's message for `name` on an instance of class
   cls whose private or protected def may not have run: the run's version
   cells pick the nearest live version on cls's chain, and its visibility
   picks a copy of node priv, prot or plain (an undef's, a public one's,
   or none: plain). -1 where the cells do not tell it (a word's version,
   one a body makes), which the caller answers otherwise; with plain -1,
   only whether they tell it (0), making nothing. Asked in the
   desugaring, before the cells settle: the tests are the hook's reads. */
int cplan_mm_hidden_vis(Compiler *c, int cls, const char *name, int priv, int prot, int plain);
/* ...the same for the builtin class of core slot core */
int cplan_builtin_undef_guard(Compiler *c, int id, int core, const char *name);
/* A cell test for a conditional String#method_missing. A clear cell
   reaches the default hook. -1 when this test does not apply. */
int cplan_string_hook_guard(Compiler *c, int id, int hook);
/* Does class or module k itself answer `name` at its own level of call id's
   instance lookup: a def of its own (not a copy an include made), a reader
   its own body declared, or an alias? As the record proves it where the
   call runs (elab_call_own_method), where the record is complete for the
   level: its none stands only where it places every entry the tables hold
   there (not a prepend's copy, nor an alias an include copied); elsewhere,
   and for no call (-1), the tables' answer. The Enumerable- and Comparable-first level walk
   asks it (comp_enum_answers_first). */
int cplan_level_answers(Compiler *c, int id, int k, const char *name);
/* ---- CU_*: a builtin name CRuby answers that no route of the compiler took ----
   cplan_missing's mirror: that one proves CRuby raises for a program's
   name; this one reads CRuby's tables for a builtin's. Whether call id --
   receiverless, on self, on a constant or on a typed value -- names a method
   its receiver's class answers with the visibility the call's shape reaches
   (an explicit receiver reaches public methods, send and a receiverless call
   any, public_send public), at an argument count the arity facts have a row
   for and admit, when no builtin-op row takes the call (a row's decline is
   that route's rejection of an operand, which CRuby raises over too):
   CU_GAP, with owner the CRuby method ("Kernel#local_variables",
   "Module#instance_methods", "Kernel.global_variables"). CU_RAISES: the
   tables hold the receiver and it does not answer the name that way, so
   the gate's raise stands. CU_NONE: the plan cannot tell the receiver's
   class (a boxed value, a self the record does not settle, a module's
   instance side), or the arity facts have no row, and the gate behaves as
   before. *nil_answers (when asked) is whether NilClass has the method too:
   a receiver that may be nil is then one gap, else nil is the NoMethodError
   for nil. CU_RAISES_NAME: a lookup by a literal name (Module#instance_method,
   method) whose name the record proves is nowhere, which raises CRuby's
   NameError, with owner holding its message. Not a CP_REFUSE: read only where codegen's last fallback is
   reached (emit_unresolved_call), as cplan_nil's answers are. Pure. */
typedef enum { CU_NONE, CU_RAISES, CU_RAISES_NAME, CU_GAP } CplanUnrouted;
CplanUnrouted cplan_unrouted(Compiler *c, int id, char *owner, size_t cap, int *nil_answers);
int refl_explicit_vis(const ClassInfo *k, const char *m);
/* Does program class ci inherit qm from a reopened Object's own def, which its chain's tables do not reach (a class
   that names no superclass)? 0 where an undef, a remove or a visibility word on the name makes it depend on the run. */
int cplan_object_def_reaches(Compiler *c, int ci, const char *qm);
int refl_builtin_vis(Compiler *c, int ci, const char *m, int inherit, int own, const char **owner);
/* The builtin class at the root of program class ci's chain, whose rows answer the methods the program defines none of
   (refl_builtin_vis): Object unless the root names another, Struct or Data for theirs; NULL for a builtin or a module at
   the root, "" for a superclass the rows cannot read */
const char *refl_builtin_root(Compiler *c, int ci);

/* The visibility bit (1 public, 2 protected, 4 private) CRuby gives
   instance method m of a builtin class where reflection call node runs,
   for a name the program's own methods of the class leave open: of class
   cls by name when ci < 0 (core_method_vis), of program class ci from the
   builtin classes and modules in its chain otherwise (refl_builtin_vis);
   with inherit 0 its own only. For Object itself, main's own method of
   the name where node runs counts first (elab_main_method_vis_at): a
   top-level def is Object's; where main's history and Object's are one
   entry, its later version (cplan_program_method_vis), an alias in Object
   of a builtin's name among them. 0 for none; -1 where the rows do not
   hold the class. `own` 0 asks CRuby's rows alone, for a reopened builtin
   whose def of the name the record proves has not run where the call runs:
   the visibilities the program's defs and words gave its classes do not
   count. */
int cplan_builtin_method_vis(Compiler *c, int node, int ci, const char *cls, const char *m, int inherit, int own);
/* Does node run once, where it stands: at once (ct_before_versions' proof for a call) and not again, as the record's
   repetition fact has it (a loop's body, an iterator's block, a retried begin)? Where the record cannot tell, no. */
int cplan_runs_once(Compiler *c, int node);
/* ...at once alone (ct_before_versions' proof for a call: in no method body, lambda or block that may run later), the
   repetition left to the caller. */
int cplan_runs_at_once(Compiler *c, int node);
/* Has the undef_method of `name` that builtin class cls itself holds run where call id runs: 1 where the record
   proves it has (the call runs once, at a point after the undef), 0 where it proves it has not, -1 where it cannot
   tell (the table's undef then stands for a reader that always took it). */
int cplan_undef_at(Compiler *c, int id, int cls, const char *name);
int cplan_template_self_yields(Compiler *c, int id);
/* Has a remove_method of `name` run where call id runs, taking the method away: for side CT_OWN, class cls's own
   def (an own list's ask); for an instance side, every method of the chain (none is left behind it), as the record
   proves at the call. 0 where it has not, or the record cannot tell. */
int cplan_removed_at(Compiler *c, int id, int cls, unsigned side, const char *name);
/* Has a remove_method taken a builtin's own method from class cls, which the program opened, where call id runs? The def
   it takes stood in the builtin's place (`class String; def b = 6; remove_method :b; end`), so nothing answers the name,
   unless a class or module above the builtin has one too (Array#first, Enumerable's). As the record proves. */
int cplan_builtin_removed(Compiler *c, int id, int cls, const char *name);
/* ...may one, or an undef, take the method `name` from some class, anywhere in the run (the cheap gate before it)? */
int cplan_builtin_may_remove(Compiler *c, const char *name);
/* The method a module Object includes (or the top level includes) answers name with, as the plan reads its copies
   (comp_object_include_method, asked inside the plan's bracket); -1 for none. */
int cplan_object_include_method(Compiler *c, const char *name);
/* The visibility (SP_VIS_*) a reflection call node that finds program
   method m of class ci (its own, or along its chain with inherit) reads:
   for Object's reopening, where main's history of m and Object's are one
   entry (elab_main_object_one_entry), the later version of either, as the
   load record orders them; with inherit, where a method body's word sets
   the visibility (elab_method_body_word), the record's answer where node
   runs; else the class's table's. */
int cplan_program_method_vis(Compiler *c, int node, int ci, const char *m, int inherit);
/* The visibility bits (core_bit_of_vis) of the instance method that module_function scope s leaves in its own module k,
   which no instance scope holds; -1 where s is no such scope, or the module holds an instance method of the name */
int cplan_module_function_bits(Compiler *c, int k, int s);
/* Whether an entry found on ci counts as local for method_defined?.
   Excludes inherited-only words and copies hoisted from Kernel. */
int cplan_method_query_local(Compiler *c, int ci, const char *m);
/* A method_defined? answer where a visibility word at the call differs
   from the reflection table, or -1 to use the table. */
int cplan_method_query_override(Compiler *c, int id, int ci, const char *m, int inherit, int mask, int once);
/* The raise of call id's dispatch on self from class cid when cid's chain
   holds no method of its name and only descendants do: the switch's arms
   are theirs, and self of any other class (cid's own instance, a
   descendant without one, an object no singleton definition reached) gets
   CRuby's NameError for a bare name, NoMethodError otherwise. CM_NONE when
   cid's chain, a builtin of every object or a builtin module cid includes
   (Comparable, Enumerable) answers, a builtin superclass may, or the
   program defines a method_missing. A bare call's is its owner's arm for
   self of cid (cplan_bare_arm): the raise where it gives BA_RAISE, a
   public_send's of a private or protected method CM_PRIVATE_SELF or
   CM_PROTECTED_SELF. Pure. */
CplanMissing cplan_dispatch_miss(Compiler *c, int id, int cid);
/* Does bare vcall id raise NameError on every self a boxed self's dispatch
   default may run with: the owner gives the undefined raise for main
   (standing for a builtin value's self: Kernel's and Object's rows, the
   top-level defs, Object's method_missing) and for every program class
   that has no arm of its own (BA_CLASS) in the dispatch? 0 where one gives
   method_missing, a privacy raise, a row or a held answer: the default
   keeps the dispatch's NoMethodError. */
int cplan_bare_default_nameerror(Compiler *c, int id);
/* Does that dispatch's default arm take a builtin Kernel row (BOP_KERNEL) of
   the call's name in place of the raise: the row answers self of any class
   without a method of the name (Kernel#respond_to_missing?'s false)? */
int cplan_dispatch_row(Compiler *c, int id);
/* What a bare call answers for one self, in CRuby's lookup order: the
   one owner of that fact. A bare call is receiverless, on `self.`, or a
   send / public_send the desugar retargeted onto self. A self is an
   instance of program class k (k >= 0), the class k itself
   (bare_self_of_class), or main (BARE_SELF_MAIN). The call form is read
   once: a bare call, `self.` and a send reach a private method, a
   public_send a public one alone.
     BA_CLASS  a method or accessor of self's chain (mi, -1 for an accessor)
     BA_TOP    a top-level def, Object's private method (mi)
     BA_ROW    a builtin of every object or of self's class: a Kernel row,
               Object's or Module's method
     BA_BUILTIN a method of the builtin class above self's chain (String#length
               for a String subclass's instance)
     BA_MM     self's method_missing, which the desugar's split renders (mi)
     BA_RAISE  CRuby's NameError (vcall) or NoMethodError, or for a
               method the form cannot reach the private (priv 1) or
               protected (priv 2) one
     BA_HELD   a def of the name or of method_missing the record does not
               place before the call can first run (cplan_bare_settled): the
               answer may change while the program runs, which one site's
               lowering cannot follow, so the emitters keep their own answer
   Tree-only: call_target, the tables, the rows and the record. Pure. */
typedef enum { BA_CLASS, BA_TOP, BA_ROW, BA_BUILTIN, BA_MM, BA_RAISE, BA_HELD } BareKind;
typedef struct { BareKind kind; int mi; unsigned char vcall, priv, held, own; } BareArm;
enum { BARE_SELF_ANY = -1, BARE_SELF_MAIN = -2, BARE_SELF_CLASS0 = -16 };
/* Program class index encoded by a class-side bare-call self sentinel, or -1 for any other self. */
int bare_self_class_side(int self);
BareArm cplan_bare_arm(Compiler *c, int id, int self);
/* Does the bare form of call id render self right: by a method of the program's the call's name finds
   (BA_TOP, or BA_CLASS with a method scope), no accessor (the dispatch arms none), no builtin above self's chain
   that answers ahead of Object (an Array subclass's size), no undef of the name on self's chain? A `self.` call
   is rewritten to its bare form only where this says yes. */
int cplan_bare_renders(Compiler *c, int id, int self);
/* The same lookup with no BA_HELD: the answer the tables give as they
   stand, held (a def runs late) or not; own is 1 where self's chain answers
   by a method or accessor of the program's (main's: a module main extends,
   or Object prepends or includes, where the call meets it). Memoised once
   the scopes are settled, as cplan_bare_arm. */
BareArm cplan_bare_lookup(Compiler *c, int id, int self);
/* The self bare call id runs with in the code being made: an instance_eval
   arm's receiver class iec (an instance of it, in a class method too),
   else the class emc a copy of the method is made for (a module's per
   includer), else the scope's class; a class or module body's or a class
   method's class itself; BARE_SELF_MAIN at the top
   level; BARE_SELF_ANY where none. Inference passes the typed instance_eval
   map's class and no copy (-1). */
int cplan_bare_self_at(Compiler *c, int id, int iec, int emc);
/* The one self bare call id runs with, where the code is made for one: an
   instance_eval arm's receiver class iec, a class or module body's class,
   main in a file's top-level statements and their blocks (a block given to
   a method of the program's too, whose code runs with main unless an
   instance_eval arm makes it); BARE_SELF_ANY in a method, which runs on its
   class's descendants and includers too (cplan_bare_selves lists them), and
   in a block an instance_eval, a define_method or a class builder runs, or
   a lambda, outside an arm. */
int cplan_bare_one_self(Compiler *c, int id, int iec);
/* Main's singleton method (`def self.m` at the top level) that bare call id
   answers where its self is main, when the call is written in an instance
   method of Object (a reopening's), whose self may be main or any other
   object: CRuby's lookup on main meets main's singleton first, and
   on another self Object's chain answers, or the raise. -1 where the call is
   no such site, main's singleton holds no method of its name at the call, a
   def may be made after the call first runs, or the call is an arm of a split
   already. The desugar splits the call on self (desugar_bare_main_split):
   `(self.equal?(main) ? m(a) : m(a))`, the first arm marked main_split
   MSPLIT_MAIN, which runs on main (call_target looks on main's chain), the
   other MSPLIT_OTHER, whose self is never main. */
enum { MSPLIT_MAIN = 1, MSPLIT_OTHER = 2 };
int cplan_main_split(Compiler *c, int id);
/* Does self's chain own receiverless call id (cplan_bare_lookup's own), so
   that a Kernel arm, below the chain in CRuby's order, stands down? 0 for a
   call with a receiver or one the compiler made (cplan_builtin_call). */
int cplan_bare_owned(Compiler *c, int id, int self);
/* The selves the tree lets bare call id run on: a class's instance
   method's, the class and its descendants' instances, less those whose
   lookup of the method's name is another method (cplan_scope_runs_on); a
   module's, its
   includers' (each class whose chain includes it) and their descendants';
   a class method's, the class and its descendants themselves; main's at
   the top level, and in a `module Kernel` reopening's def hoisted to the
   top level, whose calls bind its copy in Object's reopening. -1 where the tree cannot list them (an instance_eval
   block, a top-level def, a block whose self the record cannot place, more
   than cap). Readers narrow the set (a copy emitted per includer, a typed
   receiver), never widen it. */
int cplan_bare_selves(Compiler *c, int id, int *out, int cap);
/* Is method scope e an instance method of the roots every object's chain
   has: a reopened `class Object`'s or `module Kernel`'s, or a module
   Object includes? A program class's lookup does not walk on to them. */
int cplan_root_scope(Compiler *c, int e);
/* The program objects bare call id may run on where it is in a root method
   (cplan_root_scope), which cplan_bare_selves cannot list (main and the
   builtins' values are selves too): the instances of every program class
   that reaches Object, `Object.new`'s among them, less a class whose own
   method of the name answers first (cplan_scope_runs_on), into *out (grown
   to the count and one more), those whose chain has a method_missing
   first, *nmm of them; once per method scope while the scopes and classes
   stand. Main and the builtins' values are not listed. -1 for any other
   call, and in a block whose self the method_missing split does not place
   (an instance_eval's, ie_class_of), as for a class's own method. */
int cplan_root_selves(Compiler *c, int id, int **out, int *cap, int *nmm);
/* Does a method of the roots every object has answer nm for self past its
   own chain, as the bare-call owner finds it: a top-level def, a method of a
   reopened Object or Kernel or an accessor of Object's, a module Object
   includes; none for a blank slate, nor where an undef_method on an
   instance's chain hides the name. Self is a class (an instance of it), a
   class value's side, main, or BARE_SELF_ANY for every object that reaches
   Object. The method's scope into *mi (-1 for an accessor). */
int cplan_root_answers(Compiler *c, int id, int self, const char *nm, int *mi);
/* Does self's chain reach Object, whose methods, top-level defs and the
   modules the top level includes every object of the program answers? Not a
   class under BasicObject's (a blank slate); main, a class itself and a self
   no code names (BARE_SELF_ANY) do. */
int cplan_self_reaches_object(Compiler *c, int self);
/* ...for every self bare call id runs on (cplan_bare_selves, an instance_eval
   block's receiver included as inference types it; where the tree lists none,
   the one self the code names, cplan_bare_self_at). 1 for no call. */
int cplan_bare_reaches_object(Compiler *c, int id);
/* Does bare call id raise on every self the tree lists for it: no method,
   row or method_missing answers any of them (BA_RAISE, a public_send's
   private-method raise among them where the raise renders it)? */
int cplan_bare_misses(Compiler *c, int id);
/* Does bare call id raise on some self it runs with: the owner gives one
   of the selves the tree lists (or the one self the code names) CRuby's
   NameError or NoMethodError (BA_RAISE), a public_send's of a private or
   protected method among them? 0 where it answers each of them by a
   method or a builtin; -1 where it is no bare call, the owner can name no
   self, or one's answer is held (BA_HELD) or method_missing's. The raise facts
   read it (an_raise_facts): a rescue around a call that raises keeps its
   frame. So does a public_send's visibility refusal (emit_vis_refusal):
   the owner's answer stands where it gives no self the raise. */
int cplan_bare_may_raise(Compiler *c, int id);
/* The self bare call id's raise names, the one it runs on as far as the
   owner can tell, which every reader of that self asks: an
   instance_eval's or instance_exec's block's receiver (a lambda's in it
   too), an instance of the class the typed map holds (BARE_SELF_ANY where
   it holds no one class), never the self the code is written with; else
   the self the code is written with (cplan_bare_self_at), fixed where the
   owner lists it alone (cplan_bare_selves) or the code is made for it
   (cplan_bare_one_self), not where a block or a lambda around it may run
   with another self. cls is the class whose instance the raise may name
   (the value types): self's class where self is an instance, the class of
   the instance method around it where self is not fixed, else -1. Fixed
   text (cplan_bare_fixed_self_text) names only a fixed self. */
typedef struct { int self, cls; unsigned char fixed; } BareRaiseSelf;
BareRaiseSelf cplan_bare_raise_self(Compiler *c, int id);
/* Does bare call id's raise name the self it runs on as its receiver:
   some self the owner lists misses it (cplan_bare_may_raise), or it is in
   a block or a lambda that may run with another self, whose selves the
   owner cannot list, and the self its raise names (cplan_bare_raise_self)
   misses it or is one the owner cannot name? A proc holding it captures
   self (proc_body_uses_self). */
int cplan_bare_raise_names_self(Compiler *c, int id);
/* Can call id raise a NameError or NoMethodError that names the self it
   runs on as its receiver: a bare call (cplan_bare_raise_names_self), or a
   face entry's arm that raises for its version's visibility
   (cplan_pinned_vis)? The exception holds that object, so self escapes
   there (detect the value types, from the class cplan_bare_raise_self
   names). */
int cplan_raise_names_self(Compiler *c, int id);
/* Does method mi answer bare call id's name on a self the tree lists for it, by that self's lookup: a call
   the emitter makes of mi there runs where the owner says the call misses (an arm of a switch over the
   runtime self that names another class runs on none of them)? */
int cplan_bare_self_runs(Compiler *c, int id, int mi);
/* Does the bare call miss without a possible core answer, or raise
   because every self undefines the Kernel or Enumerable method?
   Excludes compiler-generated names (is_compiler_call_name). */
int cplan_bare_raises(Compiler *c, int id);
/* Does bare call id raise where it runs, so it gives no value: a
   public_send's privacy raise on the self the code runs with
   (cplan_bare_vis_raise, iec the instance_eval arm's class or -1), or a
   block-less call that misses on every self (cplan_bare_raises)? */
int cplan_bare_raises_at(Compiler *c, int id, int iec);
/* Bare call id, which an emitter takes as a miss: does the owner give every
   self the tree lists the raise (BA_RAISE)? 0 where it cannot list them or a
   def runs late (BA_HELD); a self another arm answers is a disagreement,
   which --plan-check reports as a cplan-conflict. */
int cplan_bare_all_raise(Compiler *c, int id);
/* For an unresolved call on self, a send or an explicit rescue of a
   missing method (BARE_FALL_PROBE), or a miss the owner proves on every self
   (BARE_FALL_OWNER, named for the instance_eval arm where there is one). Leave
   BARE_FALL_NONE to the receiver's routes, including subclass readers. */
typedef enum { BARE_FALL_NONE, BARE_FALL_PROBE, BARE_FALL_OWNER } BareFallback;
BareFallback cplan_bare_fallback(Compiler *c, int id, int ci, int in_eval, int untyped_self);
/* The text naming the self bare call id's raise runs on (its owner's raise,
   cplan_bare_all_raise), into buf, where that self is a value fixed when
   the program is compiled (cplan_bare_raise_self): a named class or
   module, *cls (a class method no subclass inherits), or main, *cls
   BARE_SELF_MAIN. NULL otherwise: the raise names self as it runs. */
const char *cplan_bare_fixed_self_text(Compiler *c, int id, char *buf, size_t cap, int *cls);
/* A public_send retargeted onto self (call id, vis_enforce): the
   visibility raise the owner gives it on the self the code runs with
   (cplan_bare_one_self of the instance_eval arm's class iec, or every self
   it lists), CM_PRIVATE_SELF or CM_PROTECTED_SELF, as the selves that are
   objects find it (inst) and the classes and modules (cls), CM_NONE for a
   side no self is on; with classes, the nx class sides whose reason is
   another than cls's, their class and reason in x, which the caller
   frees. Both CM_NONE where a self has another arm, two objects' reasons
   differ, the owner cannot list them, or a method's block may run with
   another self. The plan refuses no such call. */
typedef struct { int cls; unsigned char why; } BareVisCls;
typedef struct { unsigned char inst, cls; int nx; BareVisCls *x; } BareVisRaise;
BareVisRaise cplan_bare_vis_raise(Compiler *c, int id, int iec, int classes);
/* Can instance method scope e run only with a self whose class looks its
   name up to e itself: no other method of the name calls super, and no
   alias, alias_method, remove_method or instance_method names it (or a
   name computed at run time)? */
int cplan_scope_runs_only_inherited(Compiler *c, int e);
/* Does method scope e run with an instance of class k as self: k's lookup
   of e's name answers e, or e may run on another class's instances
   (cplan_scope_runs_only_inherited does not hold)? The owner's selves of
   a bare call in e are narrowed by it, and so is the dispatch on self. */
int cplan_scope_runs_on(Compiler *c, int e, int k);
/* Does Kernel's function of bare call id's name answer it, not a method of
   the program's: the owner's arm is Kernel's row on every self it lists;
   where it cannot list them (or holds the name), no top-level def of the
   name and no method of the enclosing class's chain answers it. */
int cplan_bare_kernel(Compiler *c, int id);
/* What Kernel's function of bare call id's name answers for the code being
   made (name: the one the emission calls it by, which a view may retarget).
   Kernel's emitters ask it (kernel_fn_reaches, emit_kernel_fn); cplan_bare_kernel,
   cplan_kernel_row and the eval refusal read the walk over the selves alone
   (kernel_reach, KF_MISS to KF_HELD), which does not depend on the emission:
     KF_NONE  the enclosing chain of the self the code names (cplan_bare_self_at
              of iec and emc) owns the name: a method of the program's answers,
              and Kernel's arms stand down (cplan_kernel_owned)
     KF_TOP   a top-level def of the name answers
     KF_MISS  the owner lists the selves and answers Kernel's row on none of
              them (each has a method of the program's, a builtin or the raise)
     KF_ALL   the owner answers Kernel's row on every self it lists
     KF_SOME  on some of them and not on the others (a descendant overrides the
              name); master lowers the call by the class being emitted
     KF_HELD  the owner cannot list them, or holds the name (a def that runs
              late, a class self, a raise no emitter renders): each emitter's own
              lowering decides
   A caller switches on the answer. */
typedef enum { KF_NONE, KF_TOP, KF_MISS, KF_ALL, KF_SOME, KF_HELD } KernelFn;
KernelFn cplan_kernel_fn(Compiler *c, int id, const char *name, int iec, int emc);

/* What `block_given?` call `id` (bare or `self.block_given?`, no arguments)
   answers with over the selves it may have in the current context (iec/emc),
   as cplan_kernel_fn reads them:
     KF_ALL   Kernel's on every one: not a class's, subclass's, top-level or
              mixed-in definition, not undefined, not a blank slate without
              Kernel. Only then may a caller fold the call away (safe
              navigation and a block argument it rejects itself)
     KF_MISS, KF_SOME  not Kernel's on any, on some, of the selves listed
     KF_HELD  the selves cannot be listed and a class of the program has the
              name, or its undef: no fold, and the call is still made
     KF_NONE  no such call */
KernelFn cplan_kernel_block_given(Compiler *c, int id, int iec, int emc);
/* The same where the call stands in the tree, with no emission to ask of: the
   typing folds a `block_given?` arm away where this is KF_ALL, as the emitter does. */
KernelFn cplan_kernel_block_given_in_tree(Compiler *c, int id);
/* Does node id itself call or send `name` (not a method the language or a builtin calls for it)? */
int cplan_node_calls(Compiler *c, int id, const char *name);
/* Does a bare output call `id` (puts, print, p, pp, printf, warn, putc) reach
   Kernel rather than a method on self's chain, an undef, a top-level def, or
   an Object/main mixin? */
int cplan_kernel_output_reaches(Compiler *c, int id, const char *name, int iec, int emc);
/* Is Kernel function call `id` (with receiver `recv`) unshadowed by self's
   chain, an undef, or a block-carrying top-level def? */
int cplan_kernel_fn_unshadowed(Compiler *c, int id, int recv, int iec, int emc);
/* The top-level def that bare blockless non-yielding call `id` dispatches to
   directly: unshadowed by self's chain, a class method's own Module#name, an
   undef, or a root-override subclass switch. */
typedef struct {
  int mi;             /* the def's scope */
  int ecls;           /* the class whose self makes the call, or -1 */
  int run_time;       /* whether the def is live there is only known at the run: `live` tells it */
  CplanTopLive live;
} CplanBareTop;
/* Does call `id` reach one (*out)? iec and emc are the classes the emitter
   evaluates the call on (an instance_eval'd block's, a copied method's), or -1. */
int cplan_bare_top_def(Compiler *c, int id, int iec, int emc, CplanBareTop *out);
/* Does a bare call of `snm` inside singleton class body `sclass_node` reach a
   program method (top-level def, Object/Kernel/Module/Class/BasicObject
   reopening or mixin, or singleton def/extend/define_singleton_method inside
   the body)? */
int cplan_sclass_body_reaches_user(Compiler *c, int sclass_node, const char *snm);
/* Does the self the code names own receiverless call id (cplan_bare_owned of
   cplan_bare_self_at), a method of the program's on its chain? That chain sits
   ABOVE Kernel in the ancestry, so its member wins and Kernel's arm must stand
   down (`class K; def puts(v); def run = puts(1)` ran Kernel#puts); the
   top-level table is asked ahead of the arms (emit_call_body's head). The half
   of cplan_kernel_fn that each Kernel arm asks alone, without the walk over the
   selves. iec and emc as cplan_bare_self_at; inference asks cplan_kernel_owned_in_tree. */
int cplan_kernel_owned(Compiler *c, int id, int iec, int emc);
/* The same question for a reader that has no emission (inference): iec is the block's receiver class the tree gives
   (ie_class_of), as emission's g_ie_class_id is, so a block an instance_eval runs on another class asks that class's
   chain, not the lexical one; the class being emitted is not known to it (emc -1). */
int cplan_kernel_owned_in_tree(Compiler *c, int id);
/* Does the self the code names explicitly undefine receiverless call id on its
   chain so it raises NoMethodError / hits method_missing instead of reaching
   Kernel? Shared by cplan_kernel_fn and the output/kernel emitters. */
int cplan_kernel_undef_at(Compiler *c, int id, int iec, int emc);
/* Does Kernel's conversion `name` (Integer, Float, ...) answer a call whose receiver has type rt: an object of the
   program whose chain defines no method of the name, or a nil, boxed or untyped receiver where no class of the
   program and no top-level def defines it (for a send, which reaches private methods: no top-level def does)?
   Emission (kernel_fn_reaches) and inference (infer_kernel_conv_recv) answer the call by it. */
int cplan_kernel_conv_reaches(Compiler *c, int id, TyKind rt, const char *name);
/* Does Kernel's function or conversion `name` answer call `id` (with receiver
   `recv`, or -1 for bare calls in emitting/instance_eval class `iec`/`emc`)? */
int cplan_kernel_fn_reaches(Compiler *c, int id, int recv, const char *name, int iec, int emc);
/* ...or does a top-level def of the name (cplan_kernel_fn's KF_NONE or KF_TOP)? */
int cplan_kernel_shadowed(Compiler *c, int id, const char *name, int iec, int emc);
/* May an object of the program lack Kernel's function nm, where a self.nm
   whose selves the owner cannot list runs it: an instance of a blank slate
   or of BasicObject itself (the program names it), or of a class whose
   chain undefs nm? */
int cplan_self_may_lack_kernel(Compiler *c, const char *nm);
/* Is call id Kernel#loop with a block (cplan_bare_kernel)? */
int cplan_kernel_loop(Compiler *c, int id);
/* Does a top-level def of bare call id's name read self, where the call
   may run with another self than main? A top-level def's lowering passes
   it no self yet (#12845 is to give it main's or the caller's), so the
   owner does not answer the name there. The Kernel readers (cplan_bare_kernel)
   give the def where the code runs with main (cplan_bare_one_self), leave
   the call to its arms where the gap answers (cplan_top_self_raises), and
   elsewhere keep each emitter's own lowering: Kernel's loop by the name,
   where an emitter asks the top-level table first (a loop's value form, the
   String-buffer route, File.open for open) the def. */
int cplan_top_self_held(Compiler *c, int id);
/* Is such a held call Kernel's loop with a block, in a top-level block
   an instance_eval runs, where a program class has its own method of the
   name or a late def may give it one (BA_HELD), left to its arms: the
   receiver's own method where the arm settles it, the def for main, and
   NotImplementedError where it runs for any other self (emit_top_self_gap)? */
int cplan_top_self_raises(Compiler *c, int id);
/* Is id such a bare call: receiverless, on literal self, or retargeted
   onto self by the send desugar? Not a call the compiler made for a
   builtin (cplan_builtin_call), which reaches no method of self's. */
int cplan_bare_site(Compiler *c, int id);
/* Does the subtree at id hold a call cplan_missing answers, in a block or
   an operand alike? */
/* Does any call of the program find no method where it runs
   (cplan_missing)? Asked once, then remembered. */
int cplan_program_missing(Compiler *c);
/* The class mixes in Enumerable, and neither it nor a reachable
   subclass supplies the requested method, each or method_missing. */
int cplan_enum_missing_each(Compiler *c, int id, int ci);
/* Only valid behind an exact-class guard. A subclass may provide each. */
int cplan_enum_missing_each_exact(Compiler *c, int id, int ci);
/* An exact receiver can use the builtin or its undef history even
   when a subclass supplies the iterator. Exclude custom missing hooks. */
int cplan_enum_builtin_lookup(Compiler *c, int id, int ci);
int cplan_enum_may_undef(Compiler *c, int ci, const char *name, int descendants);
/* The test, over the version cells, that a method of the program's (or its undef) answers `name` ahead of Enumerable's
   on an object of class cls, for a name whose def, alias or undef on the chain up to the include may run after an object
   of the class is made and after call id may first run. -1 where every one runs before, there is none, or the cells do not tell;
   without EVG_BUILD, 0 where there is a test. For a boxed receiver's arm (EVG_BOXED) an undef that runs before every
   object is one too, as the arm has no other place that raises. With EVG_UNDEF only where every one is an undef. */
/* With EVG_MODULE the versions a reopening of Enumerable itself has, and those alone (cls is not read); with EVG_CLASS
   the classes' alone, for a call told to run ahead of any reopening. One told to run after it (enum_reopen_ran) asks
   for no more than the classes' either. */
enum { EVG_BUILD = 1, EVG_BOXED = 2, EVG_UNDEF = 4, EVG_MODULE = 8, EVG_CLASS = 16 };
int cplan_enum_version_guard(Compiler *c, int id, int cls, const char *name, int how);
/* Is the Enumerable name itself undefined when this call runs? */
int cplan_enum_undefined(Compiler *c, int id, int cls, const char *name);
/* The node value v runs last when it holds a call cplan_missing answers,
   walking v in CRuby's order for a call (the receiver, then the
   arguments left to right, into nested calls; an operator is a call too):
   that call, or the operand holding it that runs whole -- one that is no
   call (an Array, a Hash, an interpolation), or a call whose order this
   does not follow (`&.`, a splat, keyword, forwarded or block argument, a
   literal block). -1 when v holds no such call. This is evaluation
   order, which the value-position walker does not answer: it says where
   a value comes from. Asked once per node, then remembered. */
int cplan_missing_in_order(Compiler *c, int v);
/* The class call id's constant receiver recv names where the call runs, as
   the load record resolves the reference there (elab_class_ref_at): -1 for
   none of the program's (Object's top level), below -1 for one it does not
   know; *core (when asked) is the core class's slot when the name stands
   for a builtin class or module, also one the program reopens, else -1 */
int cplan_const_recv_class(Compiler *c, int id, int recv, int *core);
/* The self where call id runs, as the load record has it there
   (elab_self_at), asked in the plan's frame: a program class or module,
   -1 for main, below -1 for one it does not know */
int cplan_self_class(Compiler *c, int id);
/* The Ruby owner of a captured method, shared by the descriptor,
   Method#owner and a class-value arm. A builtin is named in *bname. */
int cplan_method_owner(Compiler *c, int mn, int mi, int unbound, int *sg, const char **bname);
/* A literal instance_method capture on a dynamic Class or on a boxed
   value outside the bounded class-value walk. Pass the receiver type in the current
   view. A statically resolved capture takes precedence. */
const char *cplan_boxed_instance_name(Compiler *c, int id, const char *name, TyKind rt, int argc);
/* An immediate bind_call can use an addressable accessor body on
   either path. Replace the lookup only when the accessor wins. */
int cplan_instance_bind_call(Compiler *c, int id);
/* Does the builtin lookup on a fixed receiver have a known outcome?
   Where a removal leaves no target, the class named by NameError, else -1. */
int cplan_fixed_instance(Compiler *c, int id, const char *sym);
int cplan_missing_instance_class(Compiler *c, int id);
/* Latch whole-program call-plan summaries once repr_seal() has finalized
   analysis types, before any codegen view, yield-site hook, or ie_body_retype
   mutation runs. */
void cplan_seal(Compiler *c);
/* Is capture id a `method` / `public_method` of a name no object has
   (an_name_never_made): CRuby's NameError whatever the receiver is? */
int cplan_capture_never_made(Compiler *c, int id);
/* Is the method that `obj.method(:m)` id names gone where it runs, obj an object of class cls that nothing
   inherits from (an undef or a removal ahead of it leaves the chain none)? */
int cplan_missing_method(Compiler *c, int id, int cls);
int cplan_bind_attr_target(Compiler *c, int ci, const char *sym, int mi, MethodLookup *ml);
/* Shared by capture and immediate bind_call. The latter also handles
   attribute helpers and has its own policy for version entries. */
int cplan_instance_target(Compiler *c, int id, int cls, const char *sym, MethodLookup *ml);
typedef enum { CP_IM_ABSENT, CP_IM_UNDEF, CP_IM_UNTOLD, CP_IM_ENTRY, CP_IM_COPIED, CP_IM_GUARD, CP_IM_BUILTIN, CP_IM_METHOD } CplanInstanceKind;
/* In lookup order. A nonempty cell selects this arm at capture time.
   CP_IM_GUARD adds a required cell to the following builtin arm.
   One without a cell ends the list: the method where no arm ahead of it was.
   An undef stops lookup, a remove falls through to the next owner.
   The first arm records whether falling off the chain reaches a builtin. */
typedef struct {
  CplanInstanceKind kind;
  int mi, own, version, builtin_fallback, nforwards;
  char cell[32];
  const char *selector;  /* a conditional definition within this version */
  int choice;
} CplanInstanceArm;
/* Each body takes a prefix of the same forwarding chain. Callers
   with a fixed body take the first nfixed entries. Those interested
   only in the targets may omit owners. Otherwise reuse
   the buffer across classes and free its items after the last one. */
typedef struct { int owner, from; char cell[32]; } CplanInstanceForward;
typedef struct { CplanInstanceForward *items; int cap, nfixed; } CplanInstanceOwners;
int cplan_boxed_instance_arms(Compiler *c, int id, int cls, const char *sym, CplanInstanceArm *out, CplanInstanceOwners *owners);
/* Functions a dynamic class capture can hold. The caller frees *out. */
int cplan_instance_targets(Compiler *c, int id, TyKind rt, int **out);
/* The lookup must raise before a reader can evaluate its arguments. */
int cplan_instance_lookup_closed(Compiler *c, int id);
/* Does this scope have a function once reachability has settled? */
int scope_is_emitted(Compiler *c, int s);
/* What a call of method mi's C function goes by: its signature, and what the signature does not say. Whether the
   function may collect is poll_plan.h's to answer (scope_cannot_collect), which reads this. */
typedef struct {
  ScopeAbi abi;
  unsigned has_function:1;    /* scope_is_emitted; a method that yields is written into its callers instead */
  unsigned yields_by_proc:1;  /* its yield calls the Proc in its block parameter (scope_yields_by_proc) */
  unsigned forwards:1;        /* a `def m(...)` whose call binds the arguments of the method it reaches */
  unsigned by_entry:1;        /* an entry of a versioned method, which takes its arguments its own way */
  unsigned takes_name:1;      /* it reads __callee__, so an alias hands it the spelled name in sp_callee_name */
  unsigned plain:1;           /* positional parameters alone, no extra channel: a direct C call */
} CplanCallee;
CplanCallee cplan_callee(Compiler *c, int mi);
/* The name a call spelled `name` of method mi writes to sp_callee_name, or NULL. */
const char *cplan_callee_name(Compiler *c, int mi, const char *name);
/* Does call `id` run its method with no test ahead of it: none of the method's
   visibility, of whether the name is there yet, or of the receiver's class,
   and is it no call the compiler refuses? */
int cplan_call_unguarded(Compiler *c, int id);
/* Which builtin scalar operator a call or op-assign names, or CSOP_NONE.
   CSOP_ADD..CSOP_BASIC_LAST (through CSOP_NEG) are the core arithmetic,
   comparison, and negation operators returned by cplan_scalar_operator; the
   remaining entries are extended scalar operators recognized by
   cplan_scalar_op_kind. */
typedef enum {
  CSOP_NONE = 0,
  CSOP_ADD, CSOP_SUB, CSOP_MUL, CSOP_DIV, CSOP_MOD,
  CSOP_EQ, CSOP_NE, CSOP_LT, CSOP_LE, CSOP_GT, CSOP_GE,
  CSOP_NEG,
  CSOP_BASIC_LAST = CSOP_NEG,
  CSOP_POW, CSOP_CMP, CSOP_BAND, CSOP_BOR, CSOP_BXOR, CSOP_SHL, CSOP_SHR,
} CplanScalarOp;
CplanScalarOp cplan_scalar_op_kind(const char *name, int argc);
const char *cplan_scalar_op_name(CplanScalarOp op);
/* If call `id` is a kept, unguarded builtin arithmetic (`+ - * / %`, `-@`) or
   ordering (`< <= > >=`) operator on plain non-nil non-big Integers/Floats, or
   equality (`==`, `!=`) on two plain non-nil non-big Integers/Floats or two
   booleans, returns its CplanScalarOp; otherwise CSOP_NONE. */
CplanScalarOp cplan_scalar_operator(Compiler *c, int id);
/* Which builtin zero-arg object test (`nil?` or `!`) call `id` runs when kept,
   unguarded, not undefined or removed on any class, and (for `nil?`) on a
   non-BasicObject/non-blank-slate receiver; otherwise COT_NONE. */
typedef enum {
  COT_NONE = 0,
  COT_NIL_P,
  COT_NOT,
} CplanObjectTest;
CplanObjectTest cplan_object_test(Compiler *c, int id);
/* The functions a boxed UnboundMethod can hold, each with a capture
   that supplies its calling convention. Shared by bind and bind_call. */
typedef struct { int mi, capture, forwarded, singleton_ci; } CplanHeldMethod;
/* Is mi the singleton definition installed throughout capture mn? */
int cplan_singleton_capture_fixed(Compiler *c, int mn, int mi);
/* The concrete functions a typed singleton bind_call may hold, with
   their attached class indices plus one. Space for 2*(VER_MAX_ARMS+1). */
int cplan_singleton_bind_targets(Compiler *c, const CallPlan *p, CplanHeldMethod *out);
/* The prefix through mi, if it can be the receiver's current entry. */
int cplan_bind_call_entry(Compiler *c, int id, int cls, int mi, CplanInstanceArm *arms);
void cplan_record_held_methods(Compiler *c);
const CplanHeldMethod *cplan_held_methods(const Compiler *c, int *n);
int cplan_fn_compared(const Compiler *c, int mi);   /* a held UnboundMethod is told by mi's function: one definition */
/* The class capture id's receiver is, which CP_ABSENT_RECV's NameError names, or -1 where it cannot tell: self in an
   instance method (ie_receiverless_self_class), or a receiver held as an object pointer (repr_of: RK_PTR); the
   class its type names where nothing inherits from it, else, with *read, the class read from the head of the object
   at the run (Repr.dyn_cls: no value type, no exception, no Array subclass), on a chain that stands on Object, not a
   builtin's (a String subclass's object starts with its String). Not where the object may have a singleton class,
   which CRuby names by the object. A nil receiver's class the emitter tests first. */
int cplan_capture_recv_class(Compiler *c, int id, int *read);
/* Does the plan route call id, a class body's call on self the desugar
   spelled with the class (`rand(2)` -> `U.rand(2)`), to Kernel's module
   function of the name: the class's own method of it is not defined where
   it runs (call_target), as in a class with no def of it. Kernel's are
   private, so route_self_builtin_calls makes such a call bare again; a
   builtin the class itself answers (`U.name`) keeps its receiver and
   reaches the builtin through call_target's answer. */
int cplan_self_builtin(Compiler *c, int id);
/* The class an alias that node id meets as cls's `name` (singleton when sg)
   was made in, as Method#owner names it (*own_sg: on its singleton); -1 for
   none or not known. It asks for the versions ct_version_at does
   (elab_call_meet) and answers only where that meets one. */
/* The def node of the one version of class method `name` that call id meets on class cls (its own or a class
   above it), as the record answers where id runs: -2 where it surely meets none, -1 where the record cannot tell. */
int cplan_cmethod_met_def(Compiler *c, int id, int cls, const char *name);
/* Is reader `name`, which the tables give cls (its class side when sg), made wherever call id may meet it: from the first
   instance of cls on, or from the first statement the call may run in? 0 where the record shows none there (an attr_*
   call that runs later, or a removal ahead of the call); 1 where it cannot tell. CT_ATTR's ask reads the record only
   for a name of more than one version. */
int cplan_reader_live(Compiler *c, int id, int cls, const char *name, int sg);
/* Is mi, what call_target finds for call id of instance method `name` on class cls, the method made of an attr_* call
   that has not run at any run of the call (elab_inst_attr_late, elab_call_meet), with no other method of the name in a
   class below cls, or, for a send that passes arguments, may not have (cplan_reader_live)? The name is then still a
   builtin's to answer. */
int cplan_accessor_unmade(Compiler *c, int id, int cls, const char *name, int mi);
int cplan_alias_holder(Compiler *c, int id, int cls, const char *name, int sg, int *own_sg);
/* Does a method no version of the program's gives answer `name` on cls's side
   sg (LR_MAIN's, -1, is Object's): a builtin's, a Struct or Data member, a
   builtin mixin's? may (certain 0) or must (certain 1) an answer exist: see the
   definition. Once the accessors are registered. */
int cplan_other_answers(Compiler *c, int cls, int sg, const char *name, int certain);
int cplan_other_answers_at(Compiler *c, int cls, const char *name, int at);   /* ...an instance, where statement at runs: no builtin module a later include brings */
/* What node id, a Method's maker, meets as an instance of cls's accessor
   `name` (a writer's as `x=`), as its Method answers #owner and
   #source_location: node, the attr_* call it meets (-1: none); owner,
   the class or module #owner names (-1: not known); pos, 1 for node's
   line, 0 for none (nil). Where the record cannot tell which accessor
   id meets, node is the last attr_* call on cls's chain sure to run
   (elab_accessor_node) and owner the class whose body makes it. */
typedef struct { int node, owner, pos; } CplanAccessor;
void cplan_accessor_met(Compiler *c, int id, int cls, const char *name, CplanAccessor *a);
/* What call id of class method `name` on program class ci runs where ci
   has a `class << self` accessor of the name: CP_SG_NONE where it has none
   (the call is an ordinary class method's); CP_SG_SLOT, the slot, named
   into slot (the writer's base, the reader's name past an alias), where
   the call binds to no method or to the accessor's own version (one a
   later def replaces, Scope.attr_version) or where the record tells no
   version; CP_SG_METHOD where it binds to that def or to the entry that
   chooses between them at run time, which the call's emitter calls (an
   accessor no def follows has no method: its calls take the slot). */
enum { CP_SG_NONE, CP_SG_SLOT, CP_SG_METHOD, CP_SG_UNTOLD };
int cplan_sg_accessor(Compiler *c, int id, int ci, const char *name, const char **slot);
/* Is singleton method `name` on class ci absent at call site id because of a
   class-side `remove_method` (1) or `undef_method` (2), or present/unknown (0)? */
int cplan_sg_cm_absent_at(Compiler *c, int id, int ci, const char *name, int own);
/* Does class ci's singleton accessor `name` NOT answer at call site id
   (removed/undeffed with no accessor behind it, or removed so lookup falls
   through to an inherited non-accessor method)? */
int cplan_sg_accessor_gone_at(Compiler *c, int id, int ci, const char *name);
/* Does call node id, written with `name` (not a send or a capture of it)
   and bound to version mi, run no method on class ci: mi is a class side's
   accessor version and the plan's answer for the call is the class's
   accessor slot (cplan_sg_accessor). The reach pass then reaches no scope
   from it, though the version it binds to is the accessor's own. An
   instance side's accessor version is a method the call reaches. */
int cplan_sg_slot_call(Compiler *c, int id, int ci, const char *name, int mi);
/* The class whose own class methods `respond_to?` call id asks about: a
   constant receiver's, or self's in a class method or a class body; -1 for
   any other receiver, an instance's, and for a call of another shape
   (respond_to_cells_shape). */
int cplan_presence_class(Compiler *c, int id);
/* The builtin class of rt where a conditional include or a version entry
   may supply the presence cells for qm. Otherwise -1. */
int cplan_builtin_presence_class(Compiler *c, TyKind rt, const char *qm);
/* The version cells that answer whether class cls has its class method
   `name` where respond_to? call id runs: the cells of the version entry a
   call of the name there would take, where the record cannot order the
   call against a version (a method body's def, which may run any number
   of times). Each cell holds one of the chain's versions while that
   version is the method, in the chain's order, nearest history first;
   ans[k], what the method's presence is while cell k's version is live: 1
   for a def, 0 for an undef, which says the method is gone whatever a
   farther history holds, and for a def 0 where the visibility its arm
   takes (elab_version_vis: a later `private :s` counts) is none the
   reader's mask counts (1 public, 2 protected, 4 private, as
   core_bit_of_vis; respond_to? asks 1, or 7 with include_all, a
   method_defined? kin its own, method_defined_vis_mask); where that
   visibility is known only at run time (-1) vis[k] names the visibility
   cell the live version's answer is read from (a visibility the mask
   counts: 1; ans[k] 0), written beside the version's cell, and mask the
   reader's mask; and els,
   whether the entry's else arm, which the call runs while none is live,
   finds the method so (cplan_entry_finds). 1 with the
   cells in *out, 0 where the answer is the table's or the record's at the
   point (cplan_cmethod_later), for a chain whose entry arms a remove, and
   in a program that defines respond_to_missing?
   (respond_to_missing_defined). */
typedef struct CplanCells { int n; char cell[VER_MAX_ARMS][32]; char vis[VER_MAX_ARMS][32]; int val[VER_MAX_ARMS]; unsigned char ans[VER_MAX_ARMS]; int els, mask; } CplanCells;
/* A builtin instance's respond_to? answered by version cells. One
   answer for a known include_all, two (public, all) for a runtime flag.
   Zero if the cells cannot answer. Pass NULL to check without keeping them. */
int cplan_builtin_respond_cells(Compiler *c, int id, int cls, const char *name, CplanCells *out);
/* Each step is a version match, optionally gated by the prepend that
   makes a wrapper visible. The first live step wins. A prepend may
   activate a wrapper without installing another Enumerable copy. */
typedef struct { char cell[32], gate[32]; int val, hidden; } CplanEnumStep;
typedef struct { CplanEnumStep *steps; int n, cap; } CplanEnumUndef;
/* 1 for a live test (caller frees steps), 0 for no undef, -1 for a
   mixed history requiring ordinary method dispatch. */
int cplan_enum_undef_cells(Compiler *c, int cls, const char *name, CplanEnumUndef *plan);
int cplan_enum_testable(Compiler *c, const CplanEnumUndef *plan);
/* cplan_enum_undef_cells for an implicit conversion (to_str, to_int) on cls: 0 also where cls's chain holds no undef
   of the name (cplan_undefined), a mixin may answer it ahead of the undef (a prepend, or an include below the
   undeffing class), or the program gives cls a method_missing. */
int cplan_conv_undef_cells(Compiler *c, int cls, const char *name, CplanEnumUndef *plan);
/* Has class cls an instance method of name for a respond_to? the runtime asks (Array#== of to_ary, Hash#== of
   to_hash), a def or a reader whatever its parameters, public, and no undef that ran before each instance was made? */
int cplan_conv_responds(Compiler *c, int cls, const char *name);
/* All undef versions in the deferred alias source's single cell.
   The caller frees values. This is a membership test, not a dispatch. */
typedef struct { char cell[32]; int *values, n; } CplanAliasUndef;
CplanAliasUndef cplan_alias_undef(Compiler *c, int id);
/* One name removed or undefined by a versioned method-body remove_method,
   undef_method or `undef`: its cell presence test (before the action;
   ans==1 means the method is currently defined, else raise NameError),
   the target history's cell global to write (NULL if none), the value to
   write (0 for remove_method, the undef version number for undef), and
   whether this is remove_method (1) or undef / undef_method (0). */
typedef struct {
  const char *name;
  int cls, sg, is_remove, string_name;
  char eval_cell[32];   /* when set, string_name holds only while this cell is zero */
  CplanCells present;
  int prepend[VER_MAX_ARMS];   /* a module version is visible only after this prepend */
  const LocalVar *write_gvar;
  int write_val;
  const LocalVar *retire_builtin;
} CplanBodyRemove;
/* A class-body name needing a presence check or a runtime edit. */
int cplan_class_remove_step(Compiler *c, int id, int cls, int arg, CplanBodyRemove *out);
int cplan_body_remove_targets(Compiler *c, int id, int *tgts, int cap);
int cplan_body_remove_step(Compiler *c, int id, int cls, int k, CplanBodyRemove *out);
int cplan_env_per_class_ok(Compiler *c, int id);
/* Physical presence for a conditional prepend, for a later prepend
   whose module's version takes a visibility only the run tells (a word in
   a body: its visibility cell), or for a later include or prepend with no
   method behind its copies (guard_behind_finds_none), which is present
   only where the mixin has run. Answers are visibility masks (public 1,
   protected 2, private 4), or 0 for an absent method. A null output asks
   only whether the selector decides the answer. */
/* Is method mi an instance method's version entry that ver_late_make builds again after the class facts, its
   else arm then the absent fallback (Object's builtin, where no version has run)? */
int cplan_entry_remade_late(const Compiler *c, int mi);
int cplan_guarded_presence(Compiler *c, int cls, const char *name, int own, CplanCells *out);
/* The visibility bit main's top-level def `name` has where call id runs, for a call in a body at every place the body
   may run: 0 where it has not run there; -1 where only the run tells, or the record does not know. */
int cplan_main_def_bits(Compiler *c, int id, const char *name);
/* ...and its versions in out, as cplan_guarded_presence gives a class's: the answer wherever the reader runs. 0 where
   main's history of the name has no cells. */
int cplan_main_def_cells(Compiler *c, const char *name, CplanCells *out);
/* The versions, undefs among them, that class cls (and its superclasses, unless own is non-zero) has of instance method
   `name`, which one of them undefines, in out in the same way: a live undef answers 0. 0 where a mixin's history has
   one of them, or one has no cell or no known visibility. A def of main's is not among them. */
int cplan_undef_cells(Compiler *c, int cls, const char *name, int own, CplanCells *out);
/* What class cls answers for that name where call id runs, all the versions of its chain having surely run before it can:
   1 the undef, -1 a def nearer than it (a prepended module's); 0 where one may not have run. */
int cplan_undef_settled(Compiler *c, int id, int cls, const char *name);
/* The module of a conditional include of class k's, one that may not run, whose def of sym is the copy the class
   has of it (`class String; include M if c`); -1 where there is none, or a prepend that may not run defines it too */
int cplan_guarded_include_module(Compiler *c, int k, const char *sym);
/* ...of class cls's class method name, where a mixin that may not have run brings it: the cells a reader with no site
   tests (the switch a respond_to? of a run-time name takes, emit_class_value_responds_helper), for the visibilities
   mask counts; 0 where none are to be read, and the table answers */
int cplan_class_guarded_cells(Compiler *c, int cls, const char *name, int mask, CplanCells *out);
/* A send by a computed name, a Method capture, or its fused call.
   Only an ordinary send can fall back to the runtime dispatch table
   or to the synthesized method_missing arm. */
typedef enum { CP_SEND_NORMAL, CP_SEND_CAPTURE, CP_SEND_CAPTURE_CALL } CplanSendKind;
typedef enum { CP_SEND_NO_TABLE, CP_SEND_TABLE, CP_SEND_TABLE_WITH_MM } CplanSendTable;
typedef struct {
  CplanSendKind kind;
  int table;
  int arm, name_arg, guard, mi;  /* missing arm, symbol operand, guard and shareable method, or -1 */
  int top;   /* arm is the call of the top-level defs' helper: the default, the table's too (dtb_top_route) */
} CplanSendFallback;
typedef struct { int skip, predicate, hold; const char *cls; } CplanSendRoute;  /* hold: the write the predicate reads, or -1 */
CplanSendKind cplan_send_kind(Compiler *c, int id);
/* block is the operand after resolving forwarding. A literal that
   arrives through &block still belongs to the inlining site. */
CplanSendFallback cplan_send_fallback(Compiler *c, int id, CplanSendKind kind, int block, CplanSendTable table);
CplanSendRoute cplan_send_route(Compiler *c, const CplanSendFallback *p, int arm);

/* A send by a run-time name has one answer per class and side, without
   a call site. A null row asks only whether a class outside the table
   could answer, including a guarded method or an attribute. */
enum { CP_SEND_NONE, CP_SEND_METHOD, CP_SEND_ATTR, CP_SEND_SITE };
typedef struct {
  int kind, mi, vis, guarded, writer;
} CplanSendRow;
int cplan_send_row(Compiler *c, int cls, const char *name, int singleton, CplanSendRow *row);

/* A computed send's names excluded by arity. The constant guards and
   the ArgumentError arms must agree on which names these are. */
typedef struct {
  char *storage;
  SpNameList names;  /* borrowed slices of storage */
  int given, keywords, public_only;
} CplanSendArity;
CplanSendArity cplan_send_arity(Compiler *c, int id);
void cplan_send_arity_free(CplanSendArity *p);
/* For a method, mi names the scope whose count and keywords apply.
   For an accessor, mi is -1 and expected is its fixed count. vis is the
   private or protected word that closes the method to a public_send, else
   SP_VIS_PUBLIC. Caller frees. */
typedef struct { int cls, singleton, mi, expected, vis; } CplanSendTarget;
CplanSendTarget *cplan_send_arity_targets(Compiler *c, int id, const CplanSendArity *p, const char *name, int *n);
/* The type of `node`, for a rule both the analysis and codegen ask. Codegen may
   hold the node boxed (view_push), and inferring it there puts its own type back
   over the box: the type it holds then, inferred only where it has none. */
TyKind cplan_held_type(Compiler *c, int node);
/* Does send id, by a run-time name, with no call it may make, only raise? Its names are known and no method of any takes
   its count, or it is the inner send of the shared top-level defs' function, which may all refuse the arguments. */
int cplan_send_only_raises(const NodeTable *nt, int id);
/* Whether a dynamic send's receiver may be an OpenStruct whose missing-member
   dispatch should run before raising NoMethodError. */
int cplan_send_may_ostruct(Compiler *c, int recv);

/* Guard cell numbers gating class `ci`'s singleton-ancestry membership in
   module `mod` via method-body `extend`: returns 0 if `ci` (or a superclass)
   extends `mod` unconditionally or has no guarded extend for `mod`, else
   fills `out[0..min(n, cap))` (when `out != NULL`) with the distinct
   `mixin_anc_cell` numbers whose OR decides whether `ci.is_a?(mod)` /
   `mod === ci` holds at run time, and returns the exact total count `n`
   (which may exceed `cap`). */
int cplan_extend_guard_cells(Compiler *c, int ci, int mod, int *out, int cap);
/* Does module `em` reach `mod`, itself included, through any chain of
   included or prepended modules (cycle-safe, no fixed depth)? */
int cplan_mod_reaches(Compiler *c, int em, int mod);
/* Does class `ci` (or a superclass) statically or conditionally extend module
   `mod` (including via a guarded conditional non-body `extend` / singleton
   `prepend` whose runtime cell `cplan_extend_guard_cells` returns)? */
int cplan_class_singleton_has_module(Compiler *c, int ci, int mod);
int cplan_class_extends_any(Compiler *c, int ci);
/* Whether an implied callback has a live definition in its version entry.
   The caller supplies its own fallback when there is no definition, and
   where a cell of the entry is one no reader kept (ver_cells_settle: the
   entry reached only from code the plan does not see, a dynamic send's
   arm), whose writes the C leaves out. Asked by codegen, after the cells
   settle. */
int cplan_implied_entry_cells(Compiler *c, int mi, int undefined, CplanCells *out);
/* ...the cells under which a call of version entry mi counts its arguments
   (CRuby finds the method first): a version that is a def, but a private
   face twin's private one (VerEntry.face), whose arm raises or calls the
   hook ahead of any count; and els, whether the else arm the call runs
   while none is live runs a method it finds (VerEntry.finds). 1 with them in
   *out; 0 where the count is always taken (every answer 1) or the cells are
   not there to read (as cplan_implied_entry_cells): the check is then
   unguarded. */
int cplan_count_cells(Compiler *c, int mi, CplanCells *out);
/* A lowered conditional dispatcher's selector. It holds a positive arm
   number once any of its definitions has run. A twin of the dispatcher
   (a variable-like call's, a private face's) answers the dispatcher's,
   which its arms test. NULL for other scopes. */
const char *cplan_conditional_entry_selector(Compiler *c, int mi);
/* ...the selector values whose arm runs a definition, in vals (cap of them): a private face twin's arms but those
   that raise the private method's NoMethodError, ahead of any count as CRuby's lookup is (ver_disp_face_twins): how
   many; -1 for every arm (any other dispatcher) */
int cplan_disp_count_arms(Compiler *c, int mi, int *vals, int cap);
/* ...and for boxed call id's receiver of class k, where it reaches a dispatcher with a private face twin that k does
   not make public: the selector values whose arm is private, in vals (cap of them), and in *open whether another
   arm is public: how many; -1 for any other method */
int cplan_disp_face(Compiler *c, int id, int k, const char *name, int *vals, int cap, int *open);
/* ...and where it reaches a version entry's private face twin that does not take the call's arguments, so that the
   dispatch has no arm to run it: the twin, whose cells tell whether the private method is there ahead of the count, and
   in *behind whether the lookup finds a private method behind them, in *always whether each of them is private too, so
   that no cell need be read; -1 for none, for a count only the run tells (a splat), or where a method_missing of the
   program's takes the call */
int cplan_entry_face_uncalled(Compiler *c, int id, int k, const char *name, int *behind, int *always);
/* Is method mi a private face twin, an entry's or a dispatcher's? */
int cplan_private_face(const Compiler *c, int mi);
int cplan_cmethod_presence(Compiler *c, int id, int cls, const char *name, int mask, int own, CplanCells *out);
int cplan_capture_presence(Compiler *c, int id, int cls, int sg, const char *name, int mask, CplanCells *out);
/* The same cells for an instance of cls where presence site id runs, which
   a call of the name there finds through the entry (PR_CELLS; side as
   cplan_presence's, CT_OWN for cls's own versions): 0 for any other answer,
   and in a program that defines respond_to_missing? */
int cplan_presence_cells(Compiler *c, int id, int cls, unsigned side, const char *name, int mask, CplanCells *out);
/* The version cell and the visibility cell of cls's one version of instance method `name` whose visibility only
   the run tells (elab_version_vis -1: `private :m if c` in the class body), where both are kept: a reader with
   no call (the reflection table) reads the visibility the run gave it. 0 for any other. */
int cplan_table_vis_cells(Compiler *c, int cls, const char *name, const LocalVar **ver, const LocalVar **vis);
/* The class whose def of `name` class cls's chain reaches, where a word that a method body runs may set the visibility
   of its one version, and no word of a class below it stands before: the class the cells of cplan_table_vis_cells are
   of. -1 for none */
int cplan_body_word_class(Compiler *c, int cls, const char *name);
/* Does every version of cs answer as none live does (els), each known now: the answer reads no cell */
int cplan_cells_fixed(const CplanCells *cs);
/* Do the cells hold Integer slots the run-time test reads (repr_slot_kind), each visibility cell kept? */
int cplan_cells_testable(Compiler *c, const CplanCells *cs);
/* Version-cell liveness guard for a runtime operator/protocol hook arm on class
   ci for `name` at `ar` arguments when absence cannot be delegated to an
   entry's else arm (coerce, or a late override over a builtin where
   ver_entry_make kept VK_KEEP). Returns 1 and fills `out` when the hook must
   guard its arm with emit_cells_answer(c, out, b). */
int cplan_hook_live_cells(Compiler *c, int ci, const char *name, int ar, CplanCells *out);
/* The version cells that tell whether an instance of class ci has the implicit conversion method `name` (#to_proc,
   #to_hash, ...) where the run is: a def answers 1, an undef 0, and a remove the version behind it, 0 with none.
   1 and *out where the method can be absent, including before the first to_str definition. The bridge tests
   these cells at the conversion. 0 where the method needs no guard. */
int cplan_conv_live_cells(Compiler *c, int ci, const char *name, CplanCells *out);
/* A pattern asks its subject respond_to?(:deconstruct) or respond_to?(:deconstruct_keys) and matches none that answers
   no: a private or a protected method is no answer, nor is a Struct's that an undef takes away. Does an instance of
   class cls hide `name` (one of the two) so? CPH_NO; CPH_YES, wherever a pattern meets one; CPH_RUN, where a visibility
   word that names it may run after an object of the class is made, or not run: the words' cells tell
   (cplan_pattern_cell). CPH_NO too where a respond_to? or a respond_to_missing? of the program has the say. */
enum { CPH_NO, CPH_YES, CPH_RUN };
int cplan_pattern_hides(Compiler *c, int cls, const char *name);
/* ...may one held as class cls, of it or of a class below it? */
int cplan_pattern_may_hide(Compiler *c, int cls, const char *name);
/* ...the next class or module, from cls up, whose words of `name` keep a cell, for CPH_RUN: a C int that holds the
   visibility the last word that ran gave, plus 1, or 0 before any has (*init, what it starts as). *next: where to ask on
   from (-1: nowhere, and the visibility where every cell is 0 is public). -1 past the last one, with *vis that
   visibility; -2 where a later def, undef or remove changes what no cell tells (CPH_NO). */
int cplan_pattern_cell(Compiler *c, int cls, const char *name, int *init, int *vis, int *next);
/* ...does class or module cls keep a cell of its own? */
int cplan_pattern_own_cell(Compiler *c, int cls, const char *name, int *init);
/* ...the k-th cell visibility word node writes as it runs, by its operand elem alone (-1: by any): the class and the
   name, and the visibility; *one 0 where the word runs on several classes, each of which writes its own. 0 for none */
int cplan_pattern_cell_write(Compiler *c, int node, int elem, int k, int *cls, const char **name, int *vis, int *one);
/* Does the program have a pattern that calls `name`? */
int cplan_pattern_calls(Compiler *c, const char *name);
/* May an instance of class cls be without the implicit conversion method `name` its chain has a def of: one a later
   statement makes, or an undef or a remove takes away? */
int cplan_conv_may_be_gone(Compiler *c, int cls, const char *name);
/* The method_missing, respond_to? or respond_to_missing? (`name`) of the program that a conversion of an instance of
   cls asks, by its chain or Object's: its scope, the last def's, or -1. In *live, where not NULL, a test of the version
   cells that tells whether there is one when the test runs; -1 where there always is. Asked in the desugaring, as
   cplan_mm_hidden_vis is */
int cplan_conv_asked(Compiler *c, int cls, const char *name, int *live);
/* Does that method (a respond_to?) take one argument alone, so that the conversion gives it no second? Where its
   versions differ in that, *test tells it of the one that stands when the test runs; -1 where they do not */
int cplan_conv_takes_one(Compiler *c, int cls, const char *name, int *test);
/* The answers of presence reader id by the classes its receiver may be,
   where the version cells answer for one of them: a respond_to? of a
   literal Symbol with a literal include_all on an instance (receiver
   type rt, a program class's object; self in an instance method, which a
   `defined?(m)` of a receiverless call asks too, include_all), or a
   method_defined? (public_method_defined?) of one on a class value. Each
   arm is a class with its answer: PRA_YES, PRA_NO, or PRA_CELLS (cells,
   which a call of the name there finds through the entry,
   cplan_presence_cells and cplan_list_cells). form PRL_OBJECT: the
   receiver is an object of one of the arms' classes (those the slot may
   hold, cplan_slot_may_hold; any other answers 0), or nil, which answers
   nil (nil -1: self, never nil); PRL_BOXED: a boxed receiver's classes
   whose cells answer, the others' answer the reader's own; PRL_CLASS: a
   class value's classes whose cells answer, any other class the
   reflection table's; PRL_CLASS_VALUE (cplan_class_value_presence); PRL_MAIN: self is main, one arm (cls -1)
   whose cells are its top-level def's or its singleton def's, which the run may or may not have made, where no
   respond_to_missing? or respond_to? of the program's answers on Object (pres_main_hooked). 0,
   with no arms, where no cell answers, and where a class the receiver may
   be answers by its own respond_to?. Freed with
   cplan_presence_list_free. */
enum { PRA_NO, PRA_YES, PRA_CELLS };
enum { PRL_OBJECT, PRL_BOXED, PRL_CLASS, PRL_CLASS_VALUE, PRL_MAIN };
typedef struct { int cls, ans; CplanCells cells; } CplanPresArm;
/* For a boxed runtime flag, all[i] counts nonpublic methods for arm[i]. */
typedef struct { int form, nil, n; CplanPresArm *arm; int other; CplanPresArm *all; } CplanPresList;
int cplan_presence_list(Compiler *c, int id, TyKind rt, CplanPresList *out);
/* A literal class's method_defined? answer for one value of inherit,
   with the visibility bits in mask. Zero if no table covers the class. */
int cplan_method_defined(Compiler *c, int id, int recv, const char *qm, int inherit, int mask, CplanPresArm *out);
/* What a class value answers to respond_to?(qm) at call id, of the
   visibilities it counts (public, or every one where a literal `true`
   follows the name), form PRL_CLASS_VALUE: an arm for each program class,
   PRA_YES, PRA_NO or PRA_CELLS (its class method's version cells,
   cplan_cmethod_presence, whose els is the builtin's answer where none is
   live); a program class with no arm answers false. The table answers a
   class whose name the record cannot order (the builtin's where the
   record proves none of its class methods of the name live there,
   cplan_presence), with the visibility the record has where the reader
   runs, or the table's where the name's does not vary; and other the answer of a class value the program does
   not define (the Class surface, a `class Class` reopening's method). 0,
   with no arms, where none answers true but by Class's own surface, which
   the caller's builtin answers. Freed with cplan_presence_list_free. */
int cplan_class_value_presence(Compiler *c, int id, const char *qm, CplanPresList *out);
int cplan_class_value_presence_mask(Compiler *c, int id, const char *qm, int mask, CplanPresList *out);
/* Does class ci answer qm through its builtin class methods alone
   (class_object_builtin_responds, of the class's kind, without its program's class methods)? */
int cplan_class_builtin_responds(Compiler *c, int ci, const char *qm);
/* The builtin class nearest above class ci of the program (`class S < String`, one above a parent of its own), whose
   public class methods ci inherits; NULL for a module, a builtin class's own entry, and a class Data.define makes
   (it undefines define) */
const char *cplan_class_builtin_above(Compiler *c, int ci);
/* The visibility name, a class method class ci has from a builtin, ends with on ci's class side; -1 where an
   undef_method takes it away or may */
int cplan_class_builtin_vis(Compiler *c, int ci, const char *name);
/* ...or with a builtin method of any visibility of its class side: its builtin superclass's singleton methods,
   Class's (a module's Module's) instance methods and those of their ancestors, Object's, Kernel's and
   BasicObject's (`inspect`, `puts`, `private`), as CRuby's lookup on the class side finds them (cu_class_value_vis),
   and the builtin ones it answers respond_to? with */
int cplan_class_builtin_has(Compiler *c, int ci, const char *name);
/* Does a name that an element of visibility word id takes have a method where the word runs, in class vcid (the one
   the word acts on): PRA_YES or PRA_NO, also in *out as a presence arm of vcid. The word's own lookup, as CRuby's
   rb_export_method makes it: a method (a def, or a reader or writer whose attr_* has run by the word), a module
   function a class body's word made, module_function's own, a class method's for a class-side word, and, where
   builtin (a class body's word, or an Array given as its operands), a builtin method of the class. The renderer
   raises NameError for PRA_NO (emit_vis_word_absent). A name the run's version cells decide (elab_word_elem_cell, the word's
   k-th element) is PRA_CELLS, with the cells of its versions as a respond_to?(name, true) reads them there: present where one
   has run. decl: the word stands as a declaration of a class's body (a bare statement), which tests no name the table does not find
   that some code makes: the record cannot place its provider, a mixin or an attribute under a condition or in a block */
int cplan_word_elem_presence(Compiler *c, int id, int k, int vcid, const char *mn, int builtin, int decl, CplanPresArm *out);
/* Does call id, a visibility word, surely run on main: at the top level, or in blocks there that keep its self, a
   builtin's or one given to a method of the program's that only yields to it or calls it (elab_name_keeps_block_self)? */
int cplan_word_runs_on_main(Compiler *c, int id);
/* Has Object surely no method mn anywhere in the program, so that a visibility word of main (`private :nosuch`) raises NameError? */
int cplan_main_word_name_absent(Compiler *c, const char *mn);
void cplan_presence_list_free(CplanPresList *l);
/* What an instance of program class cid answers to Object#respond_to?(qm) where call id runs (-1: no call): 2
   true, 1 only to include_all (a private or protected match), 0 false; the method-table reading, without the
   class's own respond_to? */
int cplan_obj_responds(Compiler *c, int cid, const char *qm, int id);
/* Whether a slot typed as class cid may hold an instance of class k */
int cplan_slot_may_hold(Compiler *c, int k, int cid);
/* The class whose own or inherited class methods class-side list call id lists, when the cells may answer it
   (a `C.singleton_methods` on a constant, list_cells_shape; *own for the `(false)` form); -1 for any other. The
   survey asks each name it may list the entry a call there would take (cplan_presence_asks), so that
   cplan_list_cells gives its cells. */
/* The class self is at node id, as a site of the program's body of code: the class of the class method it is in (that
   method's scope in *cm), or the class whose body holds it where no block rebinds self (an instance_eval or class_eval
   block's self is its receiver, self_class_body); -1 for an instance method, a block the plan cannot prove keeps the
   enclosing self, and any other site. The one answer a reader that needs a site's self asks (a method list, a
   respond_to?'s cells reader); it names no reader. */
int cplan_site_self_class(Compiler *c, int id, const Scope **cm);
/* The class a class-valued receiver names where a method list reads it: the class a constant, a constant path or a
   class body's self names (class_recv_static_ci), else, with reads (the ELAB_GAIN_* the emission reads of it), the class
   a class-tag arm's receiver stands for (view_class_is); -1 for any other. A receiverless or `self.` list resolves
   its self in a class method or a block by cplan_self_list_class instead. */
int cplan_class_receiver(Compiler *c, int recv, unsigned reads);
/* The class a receiverless or `self.` instance-method list at id (recv: its receiver node, -1 for none) lists the
   methods of: the class self is there (cplan_site_self_class) unless that class has a class method of the name, or is a
   module and the list is in a class method of it; -1 for none. *cm is the class method it is in, or NULL. Inference types the list by it and the emitter lists it. */
int cplan_self_list_class(Compiler *c, int id, int recv, const char *name, const Scope **cm);
/* ...and the classes it lists, into ks (sized nclasses), in class order: that class, and where the method takes its
   receiving class (CSL_DYN: the list switches on it) or is spliced into each subclass (CSL_SPLICE: the receiving
   class is the one emitted), the classes below it; *ci is the class itself, *form the CSL_* flags (CSL_CMETHOD for a
   class method). The survey asks each name of these classes (presence_asks), and the emitter lists each. */
enum { CSL_CMETHOD = 1, CSL_DYN = 2, CSL_SPLICE = 4 };
/* The CSL_* form of the class method *cm a list is in (0 for a class body or no method). */
int cplan_self_list_classes(Compiler *c, int id, int recv, const char *name, int *ks, int *ci, unsigned *form);
/* The cells that answer whether list id lists method `name` of cls on side (CT_CMETHOD for a class-side list,
   CT_OWN for its own versions), or a method_defined? kin there finds it: the cells cplan_cmethod_presence
   (cplan_presence_cells) gives for the visibilities mask counts (a list shows public and protected methods, 3;
   a method_defined? kin, its own), whose els for a list is 0 (where no version has run it does not list the
   name) and for a method_defined? kin what a call there finds; 0 where the table answers it, and for an
   instance-method list of another shape than list_cells_shape's, whose names the survey does not ask. */
int cplan_list_cells(Compiler *c, int id, int cls, unsigned side, const char *name, int mask, CplanCells *out);
/* Of the classes cand[0..ncand) a boxed receiver may hold, those whose chain list at id (`x.methods`) reads the cells of
   some name, into out: they are listed at the site, where the cells are the call's, the rest by the shared tables */
int cplan_list_site_classes(Compiler *c, int id, const int *cand, int ncand, int *out);
/* Each (name, class) the survey asks of respond_to? call id of a name only the run knows (a respond_to?'s cells of a
   name are read for no other pair, cplan_respond_runtime_cells); the receiver's classes are walked once for a name. */
typedef void (*CplanRespondFn)(Compiler *c, int id, const char *name, int cls, void *arg);
void cplan_respond_runtime_each(Compiler *c, int id, CplanRespondFn fn, void *arg);
/* The cells that answer whether class cls's instances respond to `name` at respond_to? call id, of a name only the
   run knows: the cells cplan_presence_cells gives for each name the survey asked of this reader (presence_asks),
   for the public visibility, or with `all` every one (the include_all argument: the caller reads which of the two
   the call asks, or both where the run decides); 0 where the table answers it */
int cplan_respond_runtime_cells(Compiler *c, int id, int cls, const char *name, int all, CplanCells *out);
/* ...and the class side: each (name, class) whose class object the respond_to? may ask, of a name with versions
   (kept by presence_asks), with the arm a literal respond_to? of the name there takes for that class
   (cplan_class_value_arm) for the public visibility, or with `all` every one; 0 where it has none */
void cplan_respond_runtime_cside_each(Compiler *c, int id, CplanRespondFn fn, void *arg);
int cplan_respond_runtime_cside_arm(Compiler *c, int id, int cls, const char *name, int all, CplanPresArm *out);
/* Does a value of class ci (a module's when mod) answer respond_to?(qm, true) by a builtin private method: Class's or
   Module's own, or Object's (Kernel's puts), where neither the class's singleton nor Object undefines it? */
int cplan_class_value_private_answers(Compiler *c, int ci, const char *qm, int mod);
/* Does the record hold an undef of qm on the class side of ci's chain (a singleton's undef_method), wherever it runs? */
int cplan_cside_undef_recorded(Compiler *c, int ci, const char *qm);
/* Whether name answers on cls's chain where presence site id runs, as a
   call of the name there finds it, from call_target with CT_REACH (side: 0
   for an instance's chain, CT_CMETHOD for the class side, with CT_OWN for
   cls's own methods alone). PR_PRESENT: a method or an accessor; PR_ABSENT:
   none (the builtin tiers may answer), as the tables have it or because the
   record proves none is live where id runs (call_target's MLW_RECORD);
   PR_TABLE: the record gives no proof and the reader keeps the final
   tables' answer, as in a block a call on a receiver of no one type may
   run later; PR_CELLS: on the instance side, the call there takes the
   entry of the name's versions, whose cells tell (cplan_presence_cells),
   the table's answer where a reader cannot read them. out->table is that answer for every kind (a hidden method, a
   Struct's or Data class's generated iterator and, under CT_OWN, a
   module's copy are no method of the class's; an alias, a prepend's
   renamed body and a class-side accessor are, as the class's own entries);
   out->vis the visibility the call checks of it: the final table's, public
   where it declares none, until visibility is per version; the class's own
   entry's under CT_OWN. out->undef is 1 where an `undef_method` or
   `undef` of the name stands on the class's chain (the final tables'; a
   list leaves the name out), 0 otherwise. out->implied is 1 where the instance
   side answers the name with no entry in its table, by what a mixin or a core
   class brings: the names an Enumerable includer with an `each`, a Comparable
   includer with a `<=>`, a Struct or a Data carry (builtin_names.c's
   predicates). It is asked beside `table`, which holds the entries only.
   out->sg_only is 1 where the name is in the instance's chain only as the alias
   a `class << self; alias a b` made: a class method's, no method of the
   instance's. */
typedef enum { PR_PRESENT, PR_ABSENT, PR_TABLE, PR_CELLS } PresenceKind;
typedef struct { int table, vis, undef, implied, sg_only; } CplanPresence;
PresenceKind cplan_presence(Compiler *c, int id, int cls, unsigned side, const char *name, CplanPresence *out);
int root_reopen_defines(Compiler *c, int id, const char *qm);
/* ...and the ask with no site: do the tables of an Object, Kernel or BasicObject reopening hold or undefine qm at all
   (root_reopen_defines is 0 for every call where they do not) */
int root_reopen_holds(Compiler *c, const char *qm);
PresenceKind presence_at(Compiler *c, int id, int cls, unsigned side, const char *qm, CplanPresence *pr);   /* what class cls holds of qm where call id runs (the call plan: cplan_presence; the final tables alone for a super or no id) */
int root_guard_classes(Compiler *c, const char *qm, const char **out);   /* the guard classes Object's marked method qm is for, or those whose own def it holds as a branch, into out (8 at most) */
int root_name_both(Compiler *c, const char *qm);   /* the program defines qm in a builtin class or a module and in Object, Kernel or BasicObject too: a boxed call of it keeps to the plain default where Object's method holds the class's def (cplan_root_split0) */
int root_guard_admits_def(const Compiler *c, int def, const char *bcls);   /* as below, for the definition already selected at a load point */
int root_guard_admits(Compiler *c, int k, const char *qm, const char *bcls);   /* may a value of builtin class bcls (NULL: a program object) call Object's method qm, which a guard class's reopening gave Object */
int root_guard_serves(Compiler *c, int oc, const char *qm, const char *cls);   /* Object's method qm is guard class cls's: moved from its reopening, or holding its def as a branch */
int root_guard_marked(Compiler *c, const char *qm);   /* Object's method qm was moved from a guard class's reopening */
/* Does Object's mo_guard method `name` admit instances of program class `cid`?
   Returns 1 when `name` is not mo_guard-marked. */
int cplan_root_guard_admits_class(Compiler *c, int cid, const char *name);
int root_reopen_method_vis(Compiler *c, int id, int cid, const char *qm, const char *bcls);   /* an Object, Kernel or BasicObject reopening's method qm: its visibility, or -1 */
/* The table part of that answer alone, with no site (table, vis and undef;
   the record is not asked): what a list holds before any point is asked. */
void cplan_table_presence(Compiler *c, int cls, unsigned side, const char *name, CplanPresence *out);
/* The undef part of that answer alone (out->undef of cplan_table_presence, which is built from it): does an
   undef_method of name stand on cls's chain, on the instance side (0 on the class side and for cls < 0)? */
int cplan_undefined(Compiler *c, int cls, unsigned side, const char *name);
/* Does method-list call id leave out name, a candidate the final tables
   list for cls's side (side as cplan_presence's: CT_CMETHOD for
   singleton_methods, CT_OWN for a `false` form): where the question proves
   that no method of it is live there although the tables hold one? A name
   with no version on cls's chain and side is a row's or a member's
   (version 0), which the row answers: it is not asked. Every other answer
   is the tables', the list's own visibility and undef filter among it,
   until visibility is per version and an undef answers at the point. On
   the instance side, a list call keeps every name exempt from the record's
   order (refl_any, lr_late_asked), so call_target answers there from the
   tables, the list with it: only the class side answers at the point. */
int cplan_list_omits(Compiler *c, int id, int cls, unsigned side, const char *name);
/* The names class cls's instances may answer by an entry of its chain, as the final tables hold them, with no site
   (the reader asks each cplan_table_presence): the methods the chain's lookup finds (a scope per name, in the order
   the scopes were made), the native bindings the chain inherits, and per class up the chain its accessors and aliases
   (a class method's alias left out). A name may be noted more than once. */
typedef void (*CplanNameFn)(void *ud, const char *name);
void cplan_chain_names(Compiler *c, int cls, CplanNameFn fn, void *ud);
/* The names a reflection site may find on the chain, including ones a
   later statement takes away. */
void cplan_method_query_names(Compiler *c, int id, int ci, CplanNameFn fn, void *ud);
/* Presence arms a repeated method_defined? can read, by name and depth. */
typedef void (*CplanQueryFn)(void *ud, const char *name, int chain, const CplanPresArm *arm);
void cplan_method_query_cells(Compiler *c, int id, int inherit, int mask, CplanQueryFn fn, void *ud);
/* The instance methods class cls itself holds (a def of its own, an accessor no def of its own shadows), as the final
   tables hold them: its defs in order, then its readers, then its writers (`x=`). The set is the one Object's, Kernel's
   and BasicObject's reopenings contribute to the run-time lists, which is not cplan_list_candidates': that one lists
   the class's aliases and keeps only what the question holds. */
void cplan_own_names(Compiler *c, int cls, CplanNameFn fn, void *ud);
/* The names a run-time-name respond_to? may leave out of its shared lists for a call: the program's top-level defs
   (root -1) and the methods of its Object, Kernel and BasicObject reopenings (root: the class holding it) that have
   versions, which no class of the program defines besides the roots, no builtin answers and no private Kernel
   function is, and that the tables hold as the top-level def or the root's own. Built once while the tables are as they
   were (the key of cplan_rtr_lists); the names are the plan's, and so are the facts of a name no call changes (chain:
   the class a top-level def's record ask runs on; mi: the scope the tables hold it as; self_main: whether main
   answers it as a builtin self method). Which of them a call leaves out is the record's, asked per call
   (cplan_omit_absent). */
typedef struct { char *name; int root, chain, mi, self_main; } CplanOmitCand;
const CplanOmitCand *cplan_omit_candidates(Compiler *c, int *n);
/* ...and for one with no root (a top-level def): the cells of main's def of it, every visibility counted, where a
   respond_to? id of a name only the run knows may run before or after the def (main_unsure_hist); 0 for none */
int cplan_respond_runtime_main_cells(Compiler *c, int id, const char *name, CplanCells *out);
/* Does the record prove candidate k has not run where call `call` runs (cplan_top_def_absent
   without the table asks the candidate already answers)? */
int cplan_omit_absent(Compiler *c, int call, const CplanOmitCand *k);
/* The lists a run-time `respond_to?` tests per class (emit_respond_to_runtime_name): class cls's public names and the
   private ones include_all adds, as the C text `"a", "b", `, and the Object private names its undef_method takes
   away (entries of object_private_method_names, in its order); cls -1 is the Object reopening's. They are built
   from the final tables with no site (every name is asked cplan_table_presence: no program class's instance side is
   absent at a point, as cplan_presence proves), so the plan keeps them while nothing they read has moved: the scope
   index frozen, with its epoch, the scope and class counts, the class shape, the reader and writer tables and the
   visibility and undef tables as they were. The caller fills an entry (the lists when `built` is 0, the undef
   names when `undef_built` is, the held names when `held_built` is). Where the tables may move (the scope index is not frozen) each ask hands out a
   fresh entry, valid until the next ask. */
typedef struct {
  char *pub, *priv; const char **undef_priv; int nundef_priv;
  /* held_priv: the Object private names some root reopening's table holds or undefines (the Object reopening's entry
     only, `held_built` when filled), the ones a call's record ask must still decide */
  const char **held_priv; int nheld_priv;
  unsigned char built, undef_built, held_built;
} CplanRtrLists;
CplanRtrLists *cplan_rtr_lists(Compiler *c, int cls);
/* The names a method list on cls's side asks about, as the final tables
   hold them (a class's scopes, aliases and accessors, and for the class side
   those of its superclasses and extended modules unless CT_OWN), in the
   order a list shows them, a name once per sighting (the caller keeps its
   first). Each is asked cplan_presence's question with no site
   (cplan_table_presence) and handed on, with the visibility the question gives it
   (SP_VIS_*), where the question says cls holds it as a method: under CT_OWN
   its own entry. Instance side without CT_OWN: one class's methods, the
   copies included; a chain's walk is its caller's, which lists the core
   surfaces between classes. What a list leaves out of what it holds (the
   compiler's synthesized helpers, a class-side private method) is the
   list's, not the question's. With CT_REACH, the names a call can run
   rather than the ones a reflection list shows: the generated iterators
   of a Struct or a Data class are among them (the compiler's helpers
   still are not). */
typedef void (*CplanCandFn)(void *ud, const char *name, int vis);
void cplan_list_candidates(Compiler *c, int cls, unsigned side, CplanCandFn fn, void *ud);
/* Does class cls give method nm, which it inherits, a visibility word and no definition of its own? */
int cplan_word_on_inherited(Compiler *c, int cls, const char *nm);
/* Do version cells tell whether class cls's own method list at call id holds name, which a visibility word of cls
   names over a method it does not define? 1 with the cells in *out, of the visibilities mask counts. */
/* Does a visibility word of cls name a method cls does not define itself, inherited or a module's? */
int cplan_word_on_unowned(Compiler *c, int cls, const char *nm);
/* Each name a visibility word of cls gives. */
void cplan_word_names_each(Compiler *c, int cls, void (*fn)(void *ud, const char *nm), void *ud);
/* ...and do cells tell? */
int cplan_own_word_cells(Compiler *c, int id, int cls, const char *name, int mask, CplanCells *out);
/* The visibility words on inherited methods that a query on self at id, in a class method of ci, may run before: for
   each class the query may run on, the name and whether the superclass's method answers mask. The caller's to free. */
typedef struct { int cls; const char *name; int ans; } CplanLaterWord;
int cplan_query_later_words(Compiler *c, int id, int ci, int mask, CplanLaterWord **out);
/* Is class method `nm` of class cls a module's alias, bound to the class's copy (alias_sg 2)? */
int cplan_module_alias_bound(const Compiler *c, int cls, const char *nm);
/* The initialize a `super` from the initialize of exception class `ci` reaches
   among reopened builtin exception classes, or -1. */
int exc_super_reopen_initialize(Compiler *c, int ci);
/* Exception-only readers (`tag`, `reason`, `exit_value`) when no program method
   or `method_missing` shares the name. */
int exc_own_acc(Compiler *c, const char *name);
/* True if any reachable user exception subclass or reopen overrides #message /
   #to_s, #inspect, or returns a non-String from #message / #to_s. */
int exc_has_user_msg_override(Compiler *c);
int exc_has_user_inspect(Compiler *c);
int exc_has_nonstring_msg_override(Compiler *c);
int exc_has_nonstring_inspect_override(Compiler *c);
/* 1 when class `cid` or an ancestor unconditionally includes/prepends `mod`. */
int class_includes_module(Compiler *c, int cid, int mod);
/* Reopened builtin-primitive class predicate and cached class-id lists. */
int class_is_prim_reopen(Compiler *c, int k);
const int *comp_exc_subclasses(Compiler *c, int *n);
/* Is class method `nm` of class cls (its own alone with own) defined only by defs that never run: each written in
   the body of a top-level method nothing calls, with no alias or accessor of the name. A list made after the
   analysis leaves such a name out, which no version cell of it says is live */
int cplan_cmethod_never_defined(Compiler *c, int cls, int own, const char *nm);
/* ...and an instance method nm: every def of it is in the body of a method no call reaches, and nothing else (an
   alias, a define_method, an accessor, a method_missing) makes it */
int cplan_method_never_defined(Compiler *c, const char *nm);
/* Is module m's instance-method list (`Mod.instance_methods`, `Mod.instance_methods(false)`, their public, private and
   protected forms) listable ahead of time: the module and the modules it includes are defined by `module` bodies
   and mix in nothing but each other through statements of the body itself, no two of them that are not one
   another's ancestor define, undefine or give a visibility to the same name, and the module has no class-level method
   of `name` of its own or from a module it extends (name NULL: the builtin's own list, which a super of the module's
   own class-level method reaches)? Then each name's answer is the nearest module's. */
int cplan_module_listable(Compiler *c, int m, const char *name);
/* The names of module m's instance-method list, each with the visibility its answer gives it (SP_VIS_*, -1 for a
   name the nearest answering module undefines, which hides it); with own, the names m itself answers for: its own
   definitions and the visibility lines it gives an included method. Only for a module cplan_module_listable passes. */
void cplan_module_methods(Compiler *c, int m, int own, CplanCandFn fn, void *ud);
/* What version entry scope e's else arm finds while no version of its
   chain is live, as respond_to? and a Method's maker see it
   (VerEntry.finds): a public, a private or a protected method, or none
   (NoMethodError, method_missing); -1 for a scope that is no entry */
enum { VER_FINDS_NONE, VER_FINDS_PRIVATE, VER_FINDS_PUBLIC, VER_FINDS_PROTECTED };
/* What a version entry tells apart (Compiler.ver_entries, VerEntry.guard):
   the versions a chain holds for a call whose version is known only at
   run time; a later mixin's guarded copies (Scope.mixin_guarded); an open
   history's versions, for a call that may meet none yet; the versions of
   a layer of a mixin's copies, the entry over its versions (pos_entry): a guard's
   arm, a super that reaches it (super_layer_entry) or a call that takes it as
   the class's first position (pos_front) runs it */
enum { VER_ENTRY_CHAIN, VER_ENTRY_GUARD, VER_ENTRY_HISTORY, VER_ENTRY_LAYER };
/* The program's `self.new` a `new` call id on class ci runs, -1 for
   none: for an arm of a version entry, its pin (call_target); for a
   Struct or Data class, the one call_target finds where the
   call runs (its version entry, or the def where the record proves it made
   there, or made over all the statements a call in a method or a block may
   run in), its builtin constructor answering a call before the def and one
   the record cannot place (as the constructor answered every call
   before); for any other class the one call_target finds where the call
   runs, its version entry where the call may reach two or more of the
   class's `self.new`, so that inference, the emitter and the call plan
   name one method. With id -1, the table's `self.new` (a reader that
   answers for every call of a class, as cplan_hook_target's). */
int cplan_user_new(Compiler *c, int id, int ci);
/* A bare `new` at id in class method encl reaches base, the `self.new` of
   ci, the class encl runs for. encl runs on self, which may be a descendant
   of ci whose own `self.new` is another (one whose super reaches encl, as
   cplan_cmethod_may_run_on asks), and CRuby calls that one. Fills ks with
   each such descendant and ts with its `self.new`, and answers their
   number: 0 when every class encl may run for reaches base, where the call
   stays one call. A pinned call (a version entry's arm) answers 0. */
int cplan_bare_new_overrides(Compiler *c, int id, const Scope *encl, int ci, int base, int *ks, int *ts);
/* Does the `[]` call id, on a boxed value that may hold the class ci,
   build an instance of ci itself: a Struct or Data class of the program
   (not a builtin's reopening, not a native class) with no `[]` of the
   program's where the call runs? CRuby's `[]` on a record class does not
   call a program's `new`, so none is asked. */
int cplan_aref_builds(Compiler *c, int id, int ci);
/* Does call id (-1: any) of `allocate` on class or module ci reach a class
   method `allocate` of the program's own that is in force where the call
   runs: on ci, its singleton class, a parent or a module it extends, and
   not Class#new's own allocation (cnew_alloc)? */
int cplan_own_allocate(Compiler *c, int id, int ci);
/* `x.class.allocate`: a class value no constant names, which the generated
   sp_cls_allocate answers; none where a class of the program has an
   `allocate` of its own. */
int cplan_class_value_allocate(Compiler *c, int id);
/* ...the same call in a program where some class has: that class's method
   answers for it, by class id, and sp_cls_allocate for every other class. */
int cplan_class_value_allocate_own(Compiler *c, int id);
/* Is the call an `allocate` typed and built as the method's own class
   (allocate_on_own_class), with no dispatch on a class value? */
int cplan_builds_own_class(Compiler *c, int id);
/* The class method of program class ci that call id, named name, runs:
   for a `new` the one cplan_user_new answers (none where the builtin
   constructor answers a call before the class's `def self.new`), for any
   other name the one call_target finds there, with flags (CT_OWN: only the
   class's own method, for a `new` too: one a superclass or an alias
   defines is not its own) added to its side. */
int cplan_cmethod_target(Compiler *c, int id, int ci, const char *name, unsigned flags);
/* Does the builtin class name reader answer this call in a class method? */
int call_is_cmethod_class_name(Compiler *c, int id);
/* The method scope call `id` reaches for `name` on class `cls` under the
   lookup `flags` (0 for the instance chain, CT_OWN for cls's own table,
   CT_CMETHOD for the class side, CT_TOP for top-level defs, CT_INCLUDED
   for top-level included modules, CT_IMPLIED for an implied call,
   CT_NOFACE to omit visibility faces); `ml`, when non-NULL, receives the
   lookup metadata. Returns the scope index, or -1 for none. */
int cplan_method_target(Compiler *c, int id, int cls, const char *name, unsigned flags, MethodLookup *ml);
/* Number of distinct implementations of call `call`'s `name` across cid's
   subtree (cid + all descendants). */
int dispatch_impl_count(Compiler *c, int call, int cid, const char *name);
/* Is proc-form clone `s` one some call can reach? */
int proc_form_live(Compiler *c, int s);
/* The scope whose function a call of method mi with no block runs where the
   call is not spliced in: mi, a yielding one's live proc-form clone, or -1. */
int scope_unspliced_fn(Compiler *c, int mi);
int scope_needs_proc_form(Compiler *c, int s);
int scope_has_callable_symbol(Compiler *c, int s);
/* Does call `id` reach a method of `name` on class `cls` under the lookup
   `flags` (cplan_method_target >= 0)? */
int cplan_has_method(Compiler *c, int id, int cls, const char *name, unsigned flags);
/* Does class `rcls` or any proper descendant of `rcls` reach a program
   instance method of `name` at call `id`? */
int cplan_class_or_sub_defines(Compiler *c, int id, int rcls, const char *name);
/* Does class constant node `const_node` resolve to a class with a custom
   class-level `===` method at `const_node`? */
int cplan_const_has_custom_eqq(Compiler *c, int const_node);
/* The comma-separated `$mark` guard string ("mo_proc_ran") on Object's own
   guarded Proc method `name` for call `id`, or NULL if none applies. */
const char *cplan_proc_guard_ran(Compiler *c, int id, const char *name);
/* Does re-entering call `id` land on a program-defined method on Object
   whose name no builtin has (so its binder already spreads a splat)? */
int cplan_poly_default_obj_spreads(Compiler *c, int id, const char *name);
/* Is block-carrying call `id` (`name`, receiver `recv`) a call to an
   instance_eval/exec trampoline method (1 = eval, 2 = exec, 0 = none)?
   For receiverless calls inside an instance method, sets *self_cls_out to
   the enclosing class id when non-NULL and returning non-zero. */
int cplan_ie_trampoline(Compiler *c, int id, int recv, const char *name, int *self_cls_out);
/* Does `[]` on an Array reach a method of the program's? Only one in the
   chain of the program's own reopening of Array can be: a `[]` another class
   defines (a Grid's) is never what an Array receiver calls. */
int cplan_array_index_is_own(Compiler *c);
/* How a NameError or NoMethodError of call id names self, into buf:
   "class U" or "module M" in a class or module body and "main" at the top
   level (the record's self where the call runs, elab_self_at), else "an
   instance of" the class ci the body is emitted for, else "main". NULL
   for an anonymous class, which names itself at run time. */
const char *cplan_self_text(Compiler *c, int id, int ci, char *buf, size_t cap);

int cplan_reopen_runs_builtin(Compiler *c, int id, int mi);
/* The program's method of the name a boxed Array's or Hash's lookup finds at
   call id (the class reopened, or a module it prepends or includes), or -1
   (analyze_infer.c). */
int an_poly_builtin_owner(Compiler *c, int id, const char *name);
/* The same for one builtin class (CORE_ARRAY, CORE_HASH). */
int an_builtin_reopen_owner(Compiler *c, int id, int core, const char *name);
/* Does a boxed receiver's call with a block at id, of a name String has (scan, match), run the builtin alone: no class
   of the program has the name, or none the receiver may hold has it (comp_poly_candidates_at) and no String reopening
   does (analyze_infer.c)? */
int an_poly_str_block_builtin(Compiler *c, int id);
/* Does call id run, as the load record proves it, ahead of the def node dn
   at the program's top level (not in a method body, a block or a lambda
   run later)? */
int cplan_runs_before_def_node(Compiler *c, int id, int dn);

/* Visibility decision helpers owned by call_plan (formerly in codegen_call.c). */
int method_vis_for_caller(Compiler *c, int id, int vcid, const char *vnm);
int cplan_builtin_reopen_vis_class(Compiler *c, int id, TyKind rt, const char *name);
/* Does an unkeyed builtin class (one whose values a boxed dispatch's key does not tell
   from the other builtins', emit_poly_dispatch_key) own vnm ahead of Object's reopen? */
int cplan_object_reopen_unkeyed_owns(Compiler *c, int id, int own, const char *vnm);
int cplan_class_value_builtin_answers(Compiler *c, const char *vnm, int is_class);
int cplan_object_reopen_class_value_owns(Compiler *c, int id, int oci, const char *vnm, int any_class, int cls);

typedef enum {
  CVR_NONE = 0,
  CVR_INSTANCE, /* refuse instance or top-level main call: vis, vcid, at_main */
  CVR_CMETHOD,  /* refuse class-method call: vis, vcid, optional receiver cname */
  CVR_ROOT      /* refuse root/Object-reopening call: vis, mi, vcid, boxed, named, any_class, cname */
} CplanVisRefusalKind;

typedef struct {
  CplanVisRefusalKind kind;
  int         vis;
  int         vcid;
  int         mi;              /* CVR_ROOT: closed root method scope id */
  int         protected_guard; /* runtime protected-self owner class id, or -1 */
  int         at_main;
  int         plain;
  int         vrecv;
  int         boxed;     /* CVR_ROOT: receiver class named at runtime */
  int         named;     /* CVR_ROOT: cname already includes "class"/"module"/"main"/"nil" */
  int         any_class; /* CVR_ROOT: poly receiver that may be BasicObject */
  const char *vnm;
  const char *cname;     /* CVR_ROOT: static name or points into cvname */
  char        cvname[256];
} CplanVisRefusal;

enum {
  CVIS_GUARD      = 1 << 0, /* guard path (vis_cell or protected-self check) */
  CVIS_SN_PENDING = 1 << 1, /* safe-navigation nil guard still pending */
  CVIS_SKIP_ROOT  = 1 << 2  /* skip CVR_ROOT check (protected_self_closed) */
};

/* Settle call visibility refusal for call `id` into `out` in-place (do not
   copy `out` by value when `out->kind == CVR_ROOT`, as `out->cname` may point
   into `out->cvname`). */
void cplan_call_vis(Compiler *c, int id, int flags, CplanVisRefusal *out);
/* A private or protected refusal of call id on class cls that a word on an inherited method makes, in a reopening or
   under a condition, where a run of the call may come before the word: the run-time tests of the word's cells (the
   forwarding entry is made and private) into cond, and (made and protected, where the caller's self is no kind_of
   the word's class) into pcond, each "" where it cannot refuse, 1; 0 where the table's answer holds for every run,
   or nothing tells a protected word's caller. *pself: the class whose instance self must be for pcond to hold
   too, where a superclass's method makes the call (protected_self_cond), else -1 */
int cplan_forwarding_vis_cond(Compiler *c, int id, int cls, const char *name, char *cond, size_t cap, char *pcond,
                              size_t pcap, int *pself);
/* ...and of a class method's call on class cls (private_class_method on a superclass's class method) */
int cplan_cforwarding_vis_cond(Compiler *c, int id, int cls, const char *name, char *cond, size_t cap, char *pcond,
                               size_t pcap, int *pself);

/* Is call id in a def's body: the nearest definition around it a def,
   not a class, module or `class << x` body (a block between them counts
   as the def's or the body's)? */
int call_in_def_body(const NodeTable *nt, int id);

/* Static `respond_to?` resolution plan (call_plan.c):
   `ans` is 0 or 1 when folded statically, or -1 when runtime dispatch is
   needed. When `ans < 0`, `by_cls >= 0` selects per-subclass dispatch under
   class id `by_cls` and `exc` selects per-exception-class dispatch. When
   `ans >= 0` or `by_cls >= 0`, `nil_obj` marks a nullable heap/String slot
   whose nil value answers nil's own surface. */
typedef struct {
  int ans;
  int nil_obj;
  int by_cls;
  int exc;
  int split_flag;  /* a typed builtin needs both literal include_all plans */
} CplanRespondTo;

int respond_to_self_boxes(Compiler *c, const char *cn);
int rt_declares_plainly(Compiler *c);
int cplan_respond_to_user_defined(Compiler *c, int id, int recv);
/* First capture whose live visibility answers this builtin probe, or -1. */
int cplan_record_alias_presence(Compiler *c, int id, int recv, int ci, const char *name, int table_only);
int cplan_respond_to_runtime_reaches(Compiler *c, int id, TyKind rt);
int cplan_respond_to_guard_class(Compiler *c, TyKind rt, int cls);
int cplan_respond_to_guard_reaches(Compiler *c, TyKind rt, const char *name);
int cplan_respond_to_exact_class(Compiler *c, int cid, const char *qm, int include_all, int foldable, int id);
int cplan_respond_to_bool_sides(Compiler *c, int id, const char *qm, int include_all, int foldable, int *ta, int *fa);
int cplan_builtin_class_lacks_cmethod(Compiler *c, int k, const char *qm);
int cplan_builtin_ancestor_def_ran(Compiler *c, int id, int k, const char *qm);
int cplan_is_enum_cursor_name(const char *n);
CplanRespondTo cplan_respond_to_static(Compiler *c, int id, int recv, TyKind rt, const char *qm,
                                       int argc, const int *argv, int force_ia);
/* Nil's answer is 0, 1 or 2 (the runtime include_all). *prog says
   whether a program entry determined it, including visibility edits. */
int cplan_nil_responds_static(Compiler *c, int id, const char *qm, int argc, const int *argv, int *prog);
int cplan_static_respond_to_cond(Compiler *c, int pred);
/* The name of the nearest builtin class on class ci's chain, ci itself first: a reopened one, or one a package
   defines (Set). NULL for none. */
const char *cplan_near_builtin(Compiler *c, int ci);
int cplan_enum_subs_edited(Compiler *c);   /* does the program change Enumerator's, Enumerable's or its subclasses' methods */
int cplan_enum_subs_hide(Compiler *c);     /* ...in a way that may take away or hide one of their methods */
int cplan_respond_to_enum_split(Compiler *c, int id, TyKind rt, const char *qm, int argc, int base, int ans[5]);   /* respond_to? read from an Enumerator's subclass flags */
int cplan_matchdata_may_be_nil(Compiler *c, int recv, TyKind rt);

/* Settled runtime protocol/hook dispatch target for a program class:
   `mi` is the callable method scope (-1 for none), `def_class` the defining
   class (or receiver class when a module method was copied in). */
typedef struct {
  int mi;
  int def_class;
} CplanClassHook;
/* The method a run-time switch's row of class ci calls for `name`: the entry
   over the versions of ci's chain (cplan_hook_entry), which runs the one that
   stands when the row runs, where one is made, else h, the table's */
CplanClassHook cplan_live_hook(Compiler *c, int ci, const char *name, CplanClassHook h);

/* Core runtime protocol hooks (`to_io`, `succ`, Range linear `to_int`, `write`,
   operator/comparison/hash hooks, plain `[]=` absence, `attr_reader :hash`). */
CplanClassHook cplan_to_io_hook(Compiler *c, int host, int op, int k);
CplanClassHook cplan_succ_hook(Compiler *c, int k);
CplanClassHook cplan_unary_hook(Compiler *c, int k, const char *name);
int cplan_range_linear_hook(Compiler *c, int k, CplanClassHook *out);
CplanClassHook cplan_write_hook(Compiler *c, int k);
/* The method_missing of the program's that answers write for an object of class k, which has none; mi -1 where the class,
   a builtin it descends from or a version the program makes later has the write, or no one method_missing stands. */
CplanClassHook cplan_write_missing(Compiler *c, int k);
/* May conversion `name` of operand op at site meet an instance of cls that has no such method then: the site stands in
   a body that runs both before and after it is made or taken away? The run-time conversion, which tests the version that stands, answers for it. */
int cplan_conv_may_lack(Compiler *c, int site, int op, int cls, const char *name);
/* ...or does the program take that method away (remove_method, undef_method, undef) anywhere? Then the runtime's hook converts a cls object: its row knows which
   version stands, and what answers where none does. */
int cplan_conv_by_hook(Compiler *c, int site, int op, int cls, const char *name);
/* The versions of class k's #write, where a program that stores its objects in $stdout or $stderr makes it more than
   once or takes it away: each arm's method and the value its cell has while it stands, oldest first. They may take
   different counts of arguments, which decide how a line is handed over (emit_user_write_dispatch), so no one entry
   serves them. 0 where the table's method is the only answer (cplan_write_hook), or the record cannot order them. */
typedef struct { int n, cell; struct { int scope, value; } arm[VER_MAX_ARMS]; } CplanWriteVersions;
int cplan_write_versions(Compiler *c, int k, CplanWriteVersions *out);
int cplan_native_write_through(Compiler *c, int k);   /* puts, print and << of class k go through its write */
CplanClassHook cplan_op_hook(Compiler *c, int k, const char *op, int ar);
int cplan_aset_plain_nomm(Compiler *c, int k);
int cplan_hash_reader_ivar(Compiler *c, int k, int *rdcls);
/* Comparisons that use value equality, including delegated === and
   structural eql?. The Struct plan returns the class whose fields are
   compared, or -1 when the comparison needs another dispatch. */
typedef enum { CVE_NONE, CVE_EQ, CVE_NE, CVE_STRICT } CplanValueEq;
CplanValueEq cplan_value_equality(Compiler *c, int id, TyKind rt, const char *name);
int cplan_bsub_singleton_ne_arg(Compiler *c, int id);
int cplan_bsub_desc_overrides_ne(Compiler *c, int id, TyKind rt);
int cplan_time_compares(Compiler *c, int id, int cid, const char *name);
CplanValueEq cplan_reopen_nil_equality(Compiler *c, int id, CplanReopenArm arm, int recv, const char *name);
int cplan_struct_equality(Compiler *c, int id, TyKind rt, TyKind at, CplanValueEq op);
/* Do rt and at name classes of one Struct family, one above the other or the same, with a class below the upper that
   the program makes? The members alone do not tell their equality then: the objects' classes are compared too. */
int cplan_struct_family_equality(Compiler *c, int id, TyKind rt, TyKind at, CplanValueEq op);
int cplan_core_eq_overridden(Compiler *c, int id, int core);
typedef enum { CNE_BUILTIN, CNE_OBJECT, CNE_NUMERIC } CplanNilEq;
CplanNilEq cplan_boxed_nil_equality(Compiler *c, int id, int eq);

/* Equality after protocol delegation. A boxed comparison consults the
   receiver's == hook, a direct comparison uses the requested operator. */
typedef struct {
  int boxed;
  int mi, def_class;
} CplanObjectEq;
CplanObjectEq cplan_object_equality(Compiler *c, int id, TyKind rt, const char *name,
                                     int boxed_operands, int boxed_result);
/* Does `!=` id on a receiver of class cls ask through the boxed comparison, as a class below cls takes Comparable's ==
   ahead of eq, cls's own? */
int cplan_ne_asks_comparable(Compiler *c, int id, int cls, int eq);

int cplan_class_opens_cmp(Compiler *c, int k);
/* The program mixes Comparable into Hash: a typed Hash's between? and clamp are
   Comparable's, which compare through the boxed <=> hook */
int cplan_hash_comparable(Compiler *c);
/* clamp(x) on a builtin Comparable or a program's, where x is no Range whatever it holds: CRuby's TypeError, raised by
   the boxed clamp, so the call is typed boxed. */
int cplan_clamp_arg_no_range(TyKind recv, TyKind arg);

/* Conversion, Enumerable, `dig`, `to_str`, `instance_variables_to_inspect`,
   and `to_json` protocol hooks. */
int conv_takes_no_args(Compiler *c, int mi);
/* Does Kernel#Hash of an object leave its #to_hash mi to the run time (sp_kernel_hash), which fills its defaults,
   raises for a parameter that has none, and checks what it answers? Where that is known to be a Hash and there is no
   parameter, it is called where it stands. */
int cplan_hash_conv_at_run(Compiler *c, int mi);
/* Does Kernel#Hash (call id) of argument arg, of type at, which has no #to_hash of its own class's, reach the program's
   at the roots (a reopened Object's)? Not for nil and a Hash, which it answers first. */
int cplan_hash_conv_roots(Compiler *c, int id, int arg, TyKind at);
int conv_takes_one_arg(Compiler *c, int mi);
/* A conversion can also reach a generated attribute reader. Its
   resolved attribute name and owner identify the field to read. */
typedef struct { int owner; const char *name; } CplanConvReader;
CplanClassHook cplan_conv_bridge_hook(Compiler *c, int i, const char *mname, TyKind want, int any_shape, CplanConvReader *reader);
/* Is method mi of a conversion bridge's hook the one that calls a method_missing of the program for the conversion
   (desugar_conv_method_missing), whose answer :__mmc_none is no conversion? */
int conv_hook_is_mm(Compiler *c, int mi);
/* That method of class cls for conversion `name`, or mi -1. With a `?` at its end, the one that answers
   respond_to?(`name`) for the class where it has no such method (conv_mm_question) */
CplanClassHook cplan_conv_mm_helper(Compiler *c, int cls, const char *name);
/* Has a pass made that method, reached or not? */
int cplan_conv_mm_made(Compiler *c, int cls, const char *name);
CplanClassHook cplan_to_ary_hook(Compiler *c, int cid, char *err_msg, size_t err_cap);
CplanClassHook cplan_to_a_hook(Compiler *c, int host, int op, int cid, char *err_msg, size_t err_cap);
CplanClassHook cplan_enum_helper_hook(Compiler *c, int cid, const char *helper_name);
/* Enumerable's #to_a for class cid, by its __enum_to_a, or mi -1. A class with an #each alone has that helper too, for
   the builtins that walk it, but no #to_a. */
CplanClassHook cplan_enum_to_a_hook(Compiler *c, int cid);
/* Does class cid have Struct's own #to_a, the members, beside an #each the program writes, which that does not walk? */
int cplan_struct_to_a_members(Compiler *c, int cid);
CplanClassHook cplan_dig_hook(Compiler *c, int cid, int *out_nfixed);
void cplan_to_str_probe(Compiler *c, int ci, CplanCells *out);
CplanClassHook cplan_to_str_hook(Compiler *c, int k, int *probe_only, CplanConvReader *reader);
CplanClassHook cplan_inspect_ivars_hook(Compiler *c, int i);
/* The marshal_dump or marshal_load (`name`) Marshal calls on an object of
   class i, and the class its self is an object of; mi -1 for none. */
CplanClassHook cplan_marshal_hook(Compiler *c, int i, const char *name);
/* The _load class method Marshal calls for a `u` record of class i, -1 for none. */
int cplan_marshal_load_hook(Compiler *c, int i);
int cplan_to_json_kwonly(Compiler *c, Scope *m);
/* The parameter of #to_json method m that takes the one argument json's
   generate passes, its State: the required positional, else the first
   optional one, else the rest; -1 where it has none. */
int cplan_to_json_state_param(Compiler *c, Scope *m);
/* Does the hook's call of #to_json method m leave a parameter to its default
   or raise for one it does not give: a named keyword, or a positional beside
   the State's? */
int cplan_to_json_binds(Compiler *c, Scope *m);
int cplan_to_json_root(Compiler *c);
int cplan_to_json_guarded(Compiler *c, const char *cn);
CplanClassHook cplan_to_json_hook(Compiler *c, int cid);
int cplan_to_json_in_chain(Compiler *c, int cid);

/* Reopened builtin `#inspect`, Exception `#message`/`#to_s`, Struct/Data
   class-side default methods, and blank-slate universal-name checks. */
int cplan_builtin_inspect_hook(Compiler *c, int core_slot);
CplanClassHook cplan_exc_text_hook(Compiler *c, int i, int want_message);
/* The #inspect of exception class i that the program defines and the run can reach; mi -1 for none. */
CplanClassHook cplan_exc_inspect_hook(Compiler *c, int i);
int cplan_struct_default_cmethod(Compiler *c, int cid, const char *name);
int cplan_class_answers_universal(Compiler *c, int k, const char *name);
/* Which #each a Range walk meets at this site. Only the Ruby method
   can supply a streaming helper. An undef takes the missing-call path. */
typedef enum { RANGE_EACH_NATIVE = 1, RANGE_EACH_RUBY, RANGE_EACH_MISSING } RangeEachPlan;
RangeEachPlan cplan_range_each(Compiler *c, int id);
/* Each version of Range's iterator reached by a shared Enumerable helper.
   The caller uses a packed collector when more than one shape can run
   and frees arms after synthesizing the helpers. */
typedef struct {
  int n, cell;
  struct { int scope, value; } *arms;
} RangeEachVersions;
void cplan_range_each_versions(Compiler *c, int ci, RangeEachVersions *out);
int cplan_each_yield_scopes(Compiler *c, int ci, int **out);
int cplan_range_each_call(Compiler *c, const RangeEachVersions *plan, int call);
int cplan_range_each_source(Compiler *c, int mi);
int cplan_range_each_deferred(Compiler *c, int id);
/* Return the missing test and set *native to the native test, each -1
   when absent. *live is the remaining implementation. A direct call can
   have a native test alone. A deferred walk can outlive its
   creation span and checks the iterator again when resumed. */
int cplan_range_each_guards(Compiler *c, int id, int deferred, int *native, RangeEachPlan *live);

/* Whether an empty `{}` passed to Array#zip can take the builtin Hash arm:
   no program `each` on Hash's chain, and no `to_ary` or `method_missing`
   reachable by Hash (its chain, Object/Kernel/BasicObject, or top-level). */
int cplan_zip_hash_arm_builtin(Compiler *c);
/* Whether a program method of `name` can take splat mutator call `id`: any
   program method for a boxed/non-Array receiver; for a typed Array, a
   non-builtin method on Array's chain. */
int cplan_splat_mutator_user_reachable(Compiler *c, int id, const char *name);
/* Does any reopened builtin class or builtin method host define `nm` (method
   or attr_reader in its chain)? Used to prove a side-effect-free call on a
   builtin receiver cannot run user code. */
int cplan_builtin_reopened_defines(Compiler *c, const char *nm);

/* Whether the program gives the builtin class `cn` (e.g. CORE_ARRAY or
   CORE_HASH) a non-builtin `[]=` of its own (a reopen, or a module it
   includes or prepends): the value form of `x[k] = v` then answers that
   method's value, not `v`. */
int cplan_program_defines_builtin_aset(Compiler *c, int cn);

/* Whether `recv` is a non-empty Array literal with no splat and at least one
   non-static element (what CRuby's VM answers min/max of via opt_newarray_send
   without building an array). */
int cplan_array_lit_plain(Compiler *c, int recv);

/* Does the program read the class Array or Hash (bit 1) or Dir (bit 2) as a
   value anywhere (`@cls = Array`, `[Array, Hash]`, `make(Dir)`), other than
   as a call's receiver, a class test's operand or a superclass? Memoized per
   node table. */
int cplan_core_aref_class_valued(Compiler *c);

/* Leading statement count of block `body` that belongs to parameter setup
   (`bp_rebind`, `destr_splice`, `bs_prologue`) and must be skipped on `redo`. */
int cplan_block_param_rebind_len(const NodeTable *nt, int body);

/* Layer 1 ivar/receiver nil-guard policy: whether call id requires a nil
   guard on its ivar (or parenthesized-ivar) receiver under the release/debug
   policy, and whether that receiver must be evaluated once into a temp. */
int cplan_ivar_nil_recv_guard(Compiler *c, int id, int *recv_out);
int cplan_nil_recv_guard(Compiler *c, int id, int *recv_out);
int cplan_nil_guard_reads_once(const NodeTable *nt, int grecv);

/* The binding of native class nk's method name that takes any arguments, all of them :rest; NULL for none */
const NativeMethod *cplan_native_all_rest(const Compiler *c, int nk, const char *name);
/* The bindings a native call with a splat chooses from by its count of arguments: one per fixed count, and the :rest one */
typedef struct {
  NativeMethod *rest, *arm[16];
  int counts[16], nc, mn, mx;
} NativeSplat;
int cplan_native_splat_bindings(Compiler *c, int cid, int kind, const char *name, NativeSplat *s);
int cplan_native_splat_slot_ok(const char *spec);
int cplan_native_splat_switch_ok(const NativeSplat *s, int self_cls, int kind, TyKind ret, int voidret, int boxed);
int cplan_poly_native_splat_fits(Compiler *c, int k, int nk, const char *name, TyKind ret, int voidret);
/* Do a call's splat arguments and keywords (kwh, -1 for none) go to a native class's bindings as one list? Keywords
   do as its last element, a Hash, where the one splat is the last positional: the dispatch holds that list. */
int cplan_native_splat_listed(const NodeTable *nt, const int *argv, int pos_argc, int kwh);

/* Pure builtin-only answer type for an Enumerable arm marked `enum_own` whose
   joined call type widened to TY_POLY alongside user class arms, or TY_UNKNOWN. */
TyKind cplan_arm_enum_own_type(Compiler *c, int id);

/* Layer 1 plan for a plain float-returning Math.* operation: resolves the
   catalog C helper and whether any argument may be a Bignum or boxed value
   requiring the sp_poly_math_* log helper. */
typedef struct {
  const char *c_fn;
  const char *poly_c_fn;
  unsigned char argc;
  unsigned char poly_big_log;
} CplanMathCall;
int cplan_math_op(Compiler *c, const char *name, int argc, const int *argv, CplanMathCall *out);

/* Does class `cls` own an instance method `name` whose def runs before `call_node`? */
int cplan_own_def_before(Compiler *c, int cls, const char *name, int call_node);

/* Does self at bare call `call` (the operand of `defined?`) have method `name`
   defined directly on a reopened Object (including private)? */
int cplan_defined_object_method(Compiler *c, int call, const char *name);

/* Does any program class define instance method, reader, writer, or native
   binding `qm`? */
int any_class_defines(Compiler *c, const char *qm);

/* Does the program give a Hash a default block anywhere (`Hash.new { }`,
   `default_proc=`)? Only such a Hash runs code on a missing key. */
int prog_has_hash_default_block(Compiler *c);
/* Is Kernel's function uname one a super reaches by its bare call: not one that reads its caller's frame, which the
   method's is not, nor one an emitter of its own iterates but loop and catch, which take the method's block */
int kernel_fn_super_path(const char *uname);
/* Is name a method of Exception's own, not its text (message, to_s) nor ==, that a call on self with ar arguments (-1: any
   count) answers on an instance of a program's exception class? */
int exc_own_method_name(const char *name, int ar);

/* Shared wrapper depth bound and synthetic `$__spinel_ver_* = <int>` write
   predicate for guarded method-body mixin/extend tail checks across call_plan
   and codegen_stmt. */
enum { CPLAN_BODY_MIXIN_MAX_DEPTH = 256 };
int cplan_is_ver_cell_write(const NodeTable *nt, int st);

/* Pure poly-dispatch, keyword-splat, and exception-reentry queries (call_plan.c). */
/* A `**` operand of a kind that is no Hash but can still be nil at run time
   -- a nilable Integer or Float slot's nil, a pointer-backed kind's
   NULL -- or that is true or false, which CRuby's TypeError names by value:
   its conversion is checked on the boxed value, as a boxed one is. */
int kw_splat_checked_boxed(Compiler *c, int node);
/* A `**` operand that raises its TypeError whatever it holds: true or
   false, or a kind that is no Hash and cannot be nil. */
int kw_splat_raises(Compiler *c, int node);
int kw_splat_operand_nilable(Compiler *c, int node, TyKind t);
LocalVar *poly_anon_kwrest(Compiler *c, int node);
int poly_kw_empty_literal(const NodeTable *nt, int src);
int poly_kw_brings_none(Compiler *c, int src);
int exc_um_skip_swap(int id);
int reopen_yields_container(Compiler *c, Scope *m);
int reopen_yields_known_container(Compiler *c, Scope *m);

/* Numeric default arms for poly dispatch (shared with codegen_poly_plan.c). */
typedef enum {
  NPA_BOXED,
  NPA_PAIR,
  NPA_FLOAT,
  NPA_INT_ARRAY,
  NPA_BOOL
} NumArmKind;
typedef struct {
  const char *nm;
  int min_argc, max_argc;
  const char *fn;
  const char *fn2;
  NumArmKind kind;
  int arg_int;
  int extra;
  TyKind box_as;
} NumPolyArm;
int poly_num_arm(const char *name, int argc);
const NumPolyArm *poly_num_arm_at(int i);

/* Boxed IO dispatch arm table (shared with codegen_call_io.c). */
typedef enum {
  PIO_UNARY, PIO_WRITE, PIO_SYSWRITE, PIO_READ, PIO_LINE_READ, PIO_CLOSE,
  PIO_PRINT, PIO_PUTC, PIO_PATH, PIO_BM_GETC, PIO_BM_READER, PIO_BM_GETBYTE,
  PIO_BM_BINMODE, PIO_BM_CLOSE_HALF, PIO_BM_UNGET, PIO_BM_SET_ENC, PIO_TTY_CTL,
  PIO_READLINES, PIO_REWIND, PIO_READPARTIAL, PIO_BOOL_SETTER, PIO_SEEK,
  PIO_PREAD, PIO_PWRITE, PIO_IO_TIMEOUT_SET, PIO_NONBLOCK, PIO_TO_IO, PIO_REOPEN,
} PolyIoOp;
typedef enum {
  PIOG_ANY = 0, PIOG_ARGC0, PIOG_ARGC1, PIOG_ARGC1_NOSPLAT,
  PIOG_ARGC1_NO_ATTRW, PIOG_SET_ENC, PIOG_TTY_1_OR_4, PIOG_TTY_4,
} PolyIoGuard;
enum {
  PIO_ALT_Q_CLOSE   = 1 << 0, PIO_ALT_Q_CLOSED  = 1 << 1, PIO_ALT_RX_TO     = 1 << 2,
  PIO_F_ARGC0_INNER = 1 << 3, PIO_F_ARGC1_INNER = 1 << 4, PIO_F_ROOT_SETTER = 1 << 5,
  PIO_F_IS_PUTS     = 1 << 6, PIO_F_IS_GETS     = 1 << 7, PIO_F_FLAG1       = 1 << 8,
};
typedef struct {
  const char *name; PolyIoOp op; PolyIoGuard guard;
  const char *fn; const char *dir_fn; TyKind ret_ty; unsigned flags;
  const char *count;
} PolyIoArm;
const PolyIoArm *poly_io_arm_find(const char *name);

/* Run-time dynamic-send table eligibility and guarded cell queries (shared with codegen_dsend.c). */
int dt_class_ok(Compiler *c, int k, int side);
int dt_def_ok(Compiler *c, int k, int side);
int dsend_table_on(Compiler *c);
void dsend_table_cells(Compiler *c, void (*keep)(Compiler *, const char *));

/* Reflection name-set and method_defined? table planning (shared with codegen_call_refl.c / codegen_call_class.c). */
enum { REFL_SHOWN = 1, REFL_ROW = 2, REFL_OWN = 4, REFL_OBJ = 8 };
typedef struct { char **v; unsigned char *show; int n, cap, at, at_cls, vis_mask; unsigned at_side, *hash; int *slot, nslot; const char *obj; int own; } ReflNames;
int refl_find(const ReflNames *r, const char *m);
int refl_note(ReflNames *r, const char *m, int show);
void refl_free(ReflNames *r);
typedef struct { char **names; int *slot; unsigned mask; int *mark; int stamp; } MdChain;
int md_name_find(const MdChain *m, const char *name);
void md_chain_index(MdChain *m, char **names, int nn);
void md_chain_free(MdChain *m);
void md_chain_class(Compiler *c, MdChain *m, int k);
int md_chain_has(Compiler *c, const MdChain *m, int k, int i);
enum { MD_TOP_CELLS = 8 };
int refl_md_literal_call(const NodeTable *nt, int recv, int arg);
int refl_md_dynamic_used(Compiler *c);
int refl_md_table_names(Compiler *c, ReflNames *rn, ReflNames *asked);
void refl_md_top_defs(Compiler *c, int kernel, ReflNames *td, char **names, int nn);
int *refl_md_callers(Compiler *c, int *n);
int refl_md_undef_settled(Compiler *c, int k, const char *qm, const int *ids, int n);
void refl_md_table_cells(Compiler *c, void (*keep)(Compiler *, const char *));
void refl_md_version_reads(Compiler *c, void (*read)(Compiler *, int cls, const char *name));
#endif
