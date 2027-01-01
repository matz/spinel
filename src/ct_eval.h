/* Compile-time evaluation over the node table.
 *
 * Code a class body runs once, when its file loads, often computes only
 * from what the program spells (a constant table, literal arguments):
 *
 *   StatusMessage.each { |code, message|
 *     const_set(message.gsub(/ /, ''), Class.new(code < 400 ? Success : Error))
 *   }
 *
 * This evaluator runs such code ahead of time. It is pure: given a node
 * and an environment (the block's locals, the classes the evaluation has
 * made so far) it answers a compile-time value (ct_value.h), or 0 where the
 * answer is not known for certain -- it writes nothing to the node table
 * and registers nothing. What the code does to the program (a constant it
 * sets, a class it makes, an instance variable it sets on one, an element
 * it stores into a constant's Hash) is reported as a list of effects, in
 * the order the code performs them, for the caller to apply; and every
 * core method it ran is listed, so the caller can ask whether the program
 * changes it. Today the table-loop desugar (analyze_ct.c) turns the
 * effects into class-body statements; the load-phase elaborator will
 * apply them to its class and constant model directly.
 *
 * It follows: nil, true, false, Integer, String, Symbol and Array literals,
 * interpolation, the block's locals, `if` / ternary / `unless` / `case`
 * over Integer, String and Symbol values and Integer ranges, the methods
 * ct_value.c runs (mv_call, mv_sub), constants (as references), and
 * `Class.new(Constant)`. As statements: a write of a block local, those
 * conditionals, `const_set(name, value)`, `klass.instance_variable_set(:@x,
 * value)`, `Const[key] = value` and `value.freeze`. In macro mode (a class
 * method a class body calls, run with that class as self, ct_macro_call)
 * also self's `name`, `to_s` and `inspect`; as statements,
 * `define_method(name) { ... }` and `define_singleton_method`, effects
 * whose block the caller takes as written, `attr_reader` / `attr_writer` /
 * `attr_accessor` on self or on its singleton class, `class_eval(text)` /
 * `module_eval(text, file, line)` on self with text it computes, and a call
 * of another macro, run in a frame of its own; and a statement it does not
 * follow is an effect too, left for the caller to run as written. Anything
 * else answers 0. */
#ifndef SPINEL_CT_EVAL_H
#define SPINEL_CT_EVAL_H

#include "ct_value.h"
#include "node_table.h"

typedef enum {
  CT_VALUE = 0,  /* mv */
  CT_CONST,      /* the constant the node `node` reads (ConstantRead / ConstantPath) */
  CT_CLASS,      /* the class `cls` the evaluation made (CtEnv.cls) */
  CT_CODE,       /* a value the run does not know, which hidden local `tmp` holds (CT_FX_CODE); node: the read of a constant
                    that stays (CtEnv.self_const_stays) whose value it is, or -1 */
  CT_PLACE,      /* `caller_locations(1, 1).first` in the frame call `node` runs, read only for a text's file and line */
  CT_METHOD,     /* an object the write that keeps it makes: `instance_method(name)` of self, name one the run knows, which the
                    write names (CtFx.foldv), or a lambda or a proc written there */
  CT_BLOCK       /* a macro's `&block` parameter: the block literal `node` the
                    class body's call passes (stale: no evaluation reads it;
                    a `&` argument of a statement left as written passes it) */
} CtKind;

/* A String value's object -- frozen or not, a literal's or the
   evaluation's own -- is the value's (Mv.frozen, Mv.lit). */
/* stale: a local's Array or Hash a statement left as written may have
   changed at run time: its value is not known, its object is still the one */
/* stale: an Array or Hash a statement left as written may have changed
   (ct_stale_obj). shared: a macro call's argument held by the caller's
   local or self's instance variable too, which the call's statements
   cannot write anew as a literal (ct_param_holder) */
/* tmp: the hidden local that holds the object too (CT_FX_CODE), or 0 */
typedef struct { CtKind k; Mv mv; int node; int cls; int stale, shared, inner; int tmp; } CtVal;

/* a class `Class.new(parent)` made: `parent` is the constant node; `name`
   is NULL until a const_set names it */
typedef struct { int parent; char *name; } CtClass;

/* a class or module a constant names, as the host knows it: cls the program's, or -1 and a builtin's name; mod: a module */
typedef struct { int cls; const char *name; int mod; } CtNamed;

typedef enum {
  CT_FX_CLASS_NEW,   /* cls: a class made, with its parent */
  CT_FX_CONST_SET,   /* name = val in the module whose body runs; names: val is the class it names */
  CT_FX_IVAR_SET,    /* class cls's instance variable name = val */
  CT_FX_INDEX_SET,   /* recv[key] = val, recv a constant */
  /* macro mode; frame: the macro frame (CtEnv.frames) the effect ran in */
  CT_FX_DEFINE_METHOD,  /* self's method name (sg: its singleton method), its body block (the call at site's) */
  CT_FX_ATTR,        /* the attr_* method name, of self (sg: of its singleton class), for attrs[0..nattrs);
                        or the visibility word name, for the methods attrs name;
                        or self's alias_method, attrs its new name and its old one;
                        or self's remove_method of attrs */
  CT_FX_LOCAL,       /* site wrote the frame's local name = val */
  CT_FX_RESIDUAL,    /* statement site, not followed: it runs as written */
  CT_FX_EVAL,        /* site, a class_eval / module_eval on self, runs text name as self's body's code (block: the call whose file and line it takes, or -1) */
  /* with CtEnv.more */
  CT_FX_CODE,        /* hidden local cls = the value of `block`: an argument of the call's, or the call's block, run there.
                        names: the run knows the value, and the write is needed only where an effect reads the local */
  CT_FX_CVAR_SET     /* self's class variable name = val, under cond (CtCvarCond) */
} CtFxKind;
/* class_variable_set runs always, `unless defined?(@@x)`, `unless v.nil? && defined?(@@x)`, or `unless v.nil?` */
typedef enum { CT_CV_ALWAYS = 0, CT_CV_UNDEFINED, CT_CV_VALUE_OR_UNDEFINED, CT_CV_VALUE } CtCvarCond;
/* a local: its value, the statement that last wrote it (-1: a parameter)
   and how many writes ran */
typedef struct { char *name; CtVal v; int wr, nw; } CtLocal;
/* a local a define_method in a loop's block may read: its value where the
   define_method ran, how often it had been written, whether its round is over
   (done) and whether a later statement of that round wrote it (lost) */
typedef struct { char *name; Mv v; int nw, done, lost; } CtRound;

typedef struct {
  CtFxKind k; int site; char *name; int cls, names, block, frame, sg;
  int lam;     /* a define_method whose body is a lambda argument (block: the LambdaNode) */
  CtCvarCond cond;
  int vcode;   /* a macro's const_set whose value the run does not know: the value's node + 1 (0: val holds it) */
  /* ...and in that code, the name argument of each send on self the run
     knows (fold[i], a node of the macro's body), spelled foldv[i]; or the
     name instance_method takes in a local's write (val CT_METHOD, or a CT_FX_CODE in a loop's block) */
  int *fold; char **foldv; int nfold;
  char **attrs; int nattrs;
  CtVal recv, key, val;
  /* a residual or a local write: the frame's locals as they stood when
     it ran, in the frame's order (names not owned) */
  CtLocal *snap; int nsnap;
  /* a define_method, or a statement left as written, in the blocks of `loops` loops: the locals there */
  CtRound *round; int nround, loops;
  int looped;   /* it ran in a loop, of this frame or of one that called it (CtEnv.more) */
  int runs;             /* CT_FX_LOCAL: its value is made where the call stands, read or not (`item = new(name)`) */
  int in_def;           /* CT_FX_CODE: a parameter's default, code of the frame's def */
  int passed;           /* a define_method the class's own one hands on by a super: 1, its block the class body's, which reads no local
                           of a frame; 2, one of the frame (whose call of the class's own is site) */
  char *on;             /* a define_method on another class (sg 2), `Gen.define_method(name) { }`: its name in full, or NULL */
  int under;            /* CT_FX_ATTR: the condition's node + 1 it is made under, negated for an unless; 0 for none */
} CtFx;

/* a core method the evaluation ran: on an instance of `cls`, or (a class
   method) on the class itself */
typedef struct { const char *cls; const char *meth; } CtRan;
/* a name the evaluator took a call on self to reach what the record says,
   with how many effects had run before it did */
typedef struct { char *name; int after; } CtRelied;
enum { CT_SUPER_CORE = -2 };   /* (CtEnv.self_super) */
/* a macro frame: the def whose body ran for call `call` of frame parent's
   (-1: the first), its locals as the body left them */
typedef struct { int def, call, parent; CtLocal *loc; int nloc; int blk, blk_call; } CtFrame;   /* blk: the block literal the call passes, or -1; blk_call: that call in its frame, the parent, where the block is
                                               the parent's own code, else -1 */

typedef struct {
  CtLocal loc[64]; int nloc;
  CtClass *cls; int ncls, ccls;
  CtFx *fx; int nfx, cfx;
  CtRan *ran; int nran, cran;
  CtRelied *relied; int nrelied, crelied;
  /* macro mode: a class-body macro's frame, whose self is the class named
     self_name. self_core(host, m) answers whether a call of m on self
     reaches the core method (Module's), not one of the program's: only
     then does the evaluator run it (self's name, to_s, inspect) or follow
     it (define_method with a block) */
  const char *self_name;
  int (*self_core)(void *host, const char *meth);
  /* does self answer respond_to?(meth) before the call: 1, 0, or -1 where that is not known */
  int (*self_responds)(void *host, const char *meth);
  /* ...and method_defined?(meth), of its instances, in the same way */
  int (*self_method_defined)(void *host, const char *meth, int inherit);
  /* the def a call of meth on self finds when it is a macro the frame may
     run (one of the program's), or -1 */
  int (*self_macro)(void *host, const char *meth);
  int (*self_reader)(void *host, const char *meth);   /* is meth, called on self, a reader attr_reader made? */
  char store_iv[128];   /* the variable such a reader answers (ct_store_only) */
  /* what a super in macro `def`, a method of self's, reaches: a def of the program's, Module's own method of the
     name (CT_SUPER_CORE), or -1 where that is not known */
  int (*self_super)(void *host, int def);
  /* the class or module constant read `node` names at the call, which nothing changes before it: 0 for another */
  int (*self_class)(void *host, int node, CtNamed *out);
  /* is a class b or below it: 1, 0, or -1 where that is not known */
  int (*self_class_below)(void *host, const CtNamed *a, const CtNamed *b);
  /* does class or module a answer meth by Module's own method, no singleton method of the program's? */
  int (*self_class_plain)(void *host, const CtNamed *a, const char *meth);
  /* a node that reads the class self is, or -1 */
  int (*self_read)(void *host);
  /* macro mode: the value of constant read `node` (a read in the macro's
     def, or in a constant's value this resolves in turn), when the host
     knows it as one object nothing changes before the call: its one final
     write's literal Array, Hash, Symbol, String or Integer, or a read-only
     method's answer on such a constant (`RESERVED_PARAMETERS_COMPAT.keys`,
     `%w[a b].freeze`). 0 leaves the read a name (CT_CONST). */
  int (*self_const)(void *host, int node, Mv *out);
  /* macro mode: is constant read `node` the core class or module of its name (`Symbol`), and no constant of the
     program's? eqq: and has it the core Module#===, no singleton method of its own? */
  int (*self_core_class)(void *host, int node, int eqq);
  /* ...and whether constant read `node`, left a name, reads the same object
     where the call stands, whenever the code there runs (`opt :a, String`):
     a kept block may then read it for the parameter that holds it */
  int (*self_const_stays)(void *host, int node);
  /* macro mode: may statement or code `stmt`, run as written, reach a send
     of a computed name, which may run any method of the program's: one that
     changes any object the run holds (ct_residual_opaque) */
  int (*self_sends_computed)(void *host, int stmt);
  /* ...and the instance variables a method or a kept block that `stmt` may
     run names, where self may be the class: written[i] tells a write from a
     read. Their count, or -1 where any may be */
  int (*self_touches)(void *host, int stmt, const char *const **names, const unsigned char **written);
  /* ...and how many such statements the run left as written */
  int opaque;
  void *host;
  CtFrame *frames; int nframes, cframes;
  int frame, depth;   /* the frame running, and how many run */
  /* macro mode: self's instance variables, as the class body left them
     before the call (ct_env_ivar_set) and as the run writes them; a value
     of MV_UNDEF is one not known. One not listed is unset (nil), or not
     known when ivar_open. */
  CtLocal *ivar; int nivar, civar, ivar_open;
  /* ...and how many effects had run before the last value the run took of
     one (as CtRelied.after) */
  int ivar_used;
  /* ...and the values written over that may have held a String (itself,
     or in an Array or Hash) no instance variable holds now (ivar_lost
     set when more than CT_IVAR_LOST_MAX were) */
  CtVal *lost; int nlost, clost, ivar_lost;
  /* a `return` ran in the frame running (returning), with this value */
  int give_blk;   /* the block literal + 1 the macro run next takes, a macro's own code; 0 for the one its call passes */
  CtVal ret; int returning;
  /* macro mode: the `raise` statement the run reached (its node + 1; 0:
     none). It is left as written, the last thing the call runs in any frame.
     With raise_plain it is a statement as any other, and does not end the run */
  int raised, raise_plain;
  /* ...the statement it runs in where the call stands: itself, or the call
     of a macro left as that call (ct_exec_call); and whether that macro ran
     other code the run did not follow, which may raise first */
  int raise_at, raise_unsure;
  /* macro mode, a second try where the first left the call: the run also
     follows a loop whose block does more than attr_*, `<<` on a local's
     Array or String, class_variable_set, a yield to the call's block, and an
     argument whose value it does not know, kept in a hidden local. dead: it
     met a statement these do not cover, and the call is left. */
  int more, dead;
  int steps;           /* cumulative statements / loop rounds in macro mode (bounded by CT_STEPS_MAX) */
  int ntmp;            /* the hidden locals made */
  int yields;          /* the expression running is a local's write, whose yield may be an effect */
  char **cvs; int ncvs, ccvs;     /* the class variables the run has set */
  char **gone; int ngone, cgone;  /* the names of locals a loop dropped, which a snapshot may hold */
  /* with raise_plain, where the run first reached a raise: the count of effects then + 1 (0: none). What the run
     follows past it did not happen where the raise ends the call */
  int plain_raise_fx;
  /* how many loop blocks the run is inside: a local read that many scopes
     out is the frame's (ct_exec_call's each) */
  int blk;
  int looping;   /* the loops running, those of the frames that called this one too */
  /* a `next` (1) or `break` (2) ran in the innermost of them (CtEnv.more) */
  int leaves;
  /* macro mode: a statement left as written held the Array or Hash `obj`
     (a frame's local's) in self's instance variable or the frame's local
     `into` (direct: as the value itself, not inside an Array or Hash it
     made): a later statement that may change what `into` holds makes
     every local holding obj, or sharing an Array or Hash with it, stale */
  struct CtEsc { Mv obj; char *into; int direct; } *esc; int nesc, cesc;
  /* macro mode: the Arrays and Hashes statements left as written may have
     changed (ct_stale_obj), which a caller's local restored after its
     callee ran may hold too (ct_run_macro_as) */
  Mv *stale; int nstale, cstale;
  /* macro mode: the unfrozen Strings (a frame's local's) a statement left
     as written handed on, which code running where the call stands may
     change: the run does not decide a branch on them, or on an Array or
     Hash holding one (ct_decides_on_rstr). rstr_all: an Array or Hash
     handed on was too deep to look through, so any String may be one */
  const char **rstr; int nrstr, crstr, rstr_all;
} CtEnv;

/* the value of expression `node`, 1 when it is known */
int ct_eval(const NodeTable *nt, CtEnv *e, int node, CtVal *out);
/* run statements node `stmts` (a StatementsNode, or -1 for none), 1 when
   every statement was followed */
int ct_exec(const NodeTable *nt, CtEnv *e, int stmts);
/* May effect f of a run, a statement left as written, define a method? */
int ct_fx_may_define(const NodeTable *nt, CtEnv *e, const CtFx *f);
/* bind local `name` (the block's parameters); 0 when the table is full */
int ct_env_set(CtEnv *e, const char *name, CtVal v);
/* local `name` of macro frame `frame`, as its body left it; NULL when it
   has none */
const CtLocal *ct_frame_local(const CtEnv *e, int frame, const char *name);
/* macro mode: run class-body call `call` of a macro on self in a frame of
   its own, the def self_macro names with its parameters bound to the call's
   values; 1 when every statement was followed or left as written */
int ct_macro_call(const NodeTable *nt, CtEnv *e, int call, CtVal *value);
/* macro mode: self's instance variable `name` holds v before the call
   (an MV_UNDEF value: not known) */
void ct_env_ivar_set(CtEnv *e, const char *name, CtVal v);
void ct_env_ivar_seed(CtEnv *e, const char *name, CtVal v);   /* ... for a name the environment does not hold yet */
/* forget the locals (a new block call), keeping the classes and effects */
void ct_env_new_call(CtEnv *e);
/* do a and b hold one String object? A copy of a value (a local's read,
   String#to_s, an element) shares the String's storage, and each String the
   evaluator makes has storage of its own, so the storage is the identity */
int ct_same_string(const CtVal *a, const CtVal *b);
/* note that core method cls#meth ran */
void ct_env_ran(CtEnv *e, const char *cls, const char *meth);
/* note that a call of meth on self was taken to reach what the record says,
   with the effects that ran so far before it */
void ct_env_free(CtEnv *e);
/* With raise_plain, drop what the run did past the first raise it reached (plain_raise_fx): the raise, run as written
   where the call stands, ends the call first. Returns whether there was one */
int ct_env_drop_past_raise(CtEnv *e);

/* is nm a method that reads its receiver and changes nothing of it */
int ct_readonly_call(const char *nm);
int ct_run_value(const NodeTable *nt, int node);   /* an expression only the run time answers, of nothing of the frame's or self's */
int ct_scalar_call(const char *nm);

#endif
