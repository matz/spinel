/* lir.h -- a method as typed steps in basic blocks, between Layer 1 plans and
   the C text (#20000).

   Each step does one thing and defines at most one value, which is defined
   once and keeps one type. A block ends in one terminator, whose edges pass
   values to the parameters of the target block. Method locals stay storage of
   their own, which steps load and store, so the value a local held is told
   apart from the local.

   Air-gap invariant: this header depends ONLY on <stddef.h>, sp_buf.h, and
   sp_xalloc.h. The core (lir.c, lir_plan.c, lir_emit.c) links standalone with
   sp_buf.o + sp_xalloc.o, with zero references to types.o, Compiler, Scope,
   NodeTable, Repr, CallPlan, or legacy codegen.

   A method goes through the layer in this order:

     lir_func_new, builders          src/lir.c
     lir_verify_structure            src/lir.c
     lir_simplify                    src/lir.c
     lir_verify                      src/lir.c
     lir_plan, lir_check_plan        src/lir_plan.c
     lir_set_text (post-verify)      src/lir.c
     lir_print, lir_dump             src/lir_emit.c */
#ifndef SPINEL_LIR_H
#define SPINEL_LIR_H

#include <stddef.h>
#include "sp_buf.h"
#include "sp_xalloc.h"

/* ---- types ----
   A type is an index into LirFunc.types. The three plain scalars are always
   slots 0..2; lir_type_ptr adds a slot for each kind of managed pointer type
   (deduped by C type spelling). */
enum {
  LIR_INT = 0,
  LIR_FLOAT = 1,
  LIR_BOOL = 2,
  LIR_FIRST_POINTER = 3, /* this and every later index is a managed pointer */
  LIR_VOID = -1,         /* return type of a function without a value */
  LIR_NO_TYPE = -2       /* sentinel for an unsupported representation */
};

typedef struct {
  const char *c_name;    /* C type spelling as a declaration writes it */
} LirType;

/* ---- steps ---- */
typedef enum {
  LIR_CONST_INT = 0,
  LIR_CONST_FLOAT,
  LIR_CONST_BOOL,
  LIR_CONST_NIL,         /* the NULL of a pointer type */
  LIR_CONST_STR,         /* frozen static String literal (text set post-verify) */
  LIR_LOAD,              /* load a method local or parameter (incl. self) */
  LIR_STORE,             /* store a method local */
  LIR_LOAD_IVAR,         /* load self->iv_<name>; operand 0 is self (LIR_STAYS) */
  LIR_STORE_IVAR,        /* store self->iv_<name> = v; operands: self, v (LIR_STAYS) */
  LIR_LOAD_GVAR,         /* load gv_<name> (LIR_STAYS) */
  LIR_STORE_GVAR,        /* store gv_<name> = v (LIR_STAYS) */
  LIR_BINOP,             /* + - * / % == != < <= > >= on plain scalars */
  LIR_UNOP,              /* unary neg (-@) and boolean not (!) */
  LIR_INT_TO_FLOAT,      /* (sp_float)int */
  LIR_IS_NIL,            /* pointer == NULL */
  LIR_CALL,              /* direct call to a program function */
  LIR_POLL,              /* safe point (signal poll text attached at build) */
  LIR_NOPS
} LirOp;

typedef enum {
  LIR_ADD = 0, LIR_SUB, LIR_MUL, LIR_DIV, LIR_MOD,
  LIR_EQ, LIR_NE, LIR_LT, LIR_LE, LIR_GT, LIR_GE,
  LIR_NBINOPS
} LirBinop;

typedef enum {
  LIR_NEG = 0,
  LIR_NOT
} LirUnop;

/* Where a step may be printed. */
typedef enum {
  LIR_STAYS = 0,         /* fixed in place: side effect, memory read/write, or may raise */
  LIR_PURE,              /* may inline into its single reader: depends on operands alone */
  LIR_READS_LOCAL,       /* may inline into its single reader before next store to that local */
  LIR_COPIES             /* constant: may print at each reader */
} LirPlacing;

/* Whether a step may trigger GC collection. */
typedef enum {
  LIR_NEVER = 0,
  LIR_ALWAYS,
  LIR_AS_CALLEE
} LirCollects;

/* Single source of truth for step shape, placing, and collection effect. */
typedef struct {
  const char *name;
  signed char noperands;     /* -1: callee.nparams */
  unsigned char has_value;   /* for LIR_CALL, true iff callee.ret != LIR_VOID */
  unsigned char placing;     /* LirPlacing; callers should ask lir_placing() */
  unsigned char collects;    /* LirCollects; callers should ask lir_collects() */
} LirOpInfo;
const LirOpInfo *lir_op_info(LirOp op);

typedef struct {
  const char *name;
  const char *c_op;          /* Ruby / C operator spelling */
  unsigned char compares;    /* 1 if result is LIR_BOOL */
} LirBinopInfo;
const LirBinopInfo *lir_binop_info(LirBinop op);

typedef struct {
  LirOp op;
  int value;                 /* SSA value defined by this step, or -1 */
  int first, noperands;      /* slice in LirFunc.operands */
  int node;                  /* source AST node id for #line callback, or -1 */
  union {
    long long i;             /* LIR_CONST_INT, LIR_CONST_BOOL */
    double f;                /* LIR_CONST_FLOAT */
    struct { const char *bytes; int len; } str; /* LIR_CONST_STR */
    int local;               /* LIR_LOAD, LIR_STORE */
    int ivar;                /* LIR_LOAD_IVAR, LIR_STORE_IVAR */
    int gvar;                /* LIR_LOAD_GVAR, LIR_STORE_GVAR */
    LirBinop binop;          /* LIR_BINOP */
    LirUnop unop;            /* LIR_UNOP */
    int callee;              /* LIR_CALL */
  } u;
  const char *c_fn;          /* runtime helper for LIR_BINOP/LIR_UNOP, or NULL for C op */
  const char *text;          /* post-verify opaque C text (frozen lit / div site / poll) */
} LirStep;

/* ---- blocks ---- */
typedef struct {
  int target;
  int first, nargs;          /* slice in LirFunc.operands */
} LirEdge;

typedef enum {
  LIR_OPEN = 0,              /* unfinished block; rejected by verifier */
  LIR_JUMP,
  LIR_BRANCH,
  LIR_RETURN,
  LIR_RETURN_VOID
} LirTermKind;

typedef struct {
  LirTermKind kind;
  int value;                 /* LIR_BRANCH condition or LIR_RETURN value; else -1 */
  LirEdge edge;              /* LIR_JUMP target, or LIR_BRANCH true edge */
  LirEdge other;             /* LIR_BRANCH false edge */
  int node;
} LirTerm;

typedef struct {
  int first_param, nparams;  /* consecutive SSA value ids */
  LirStep *steps;
  int nsteps, cap_steps;
  LirTerm term;
} LirBlock;

/* ---- method descriptors ---- */
typedef struct {
  int type;
  const char *c_name;
  unsigned char is_param;    /* declared in C function signature (incl. self) */
} LirLocal;

typedef struct {
  int owner_type;            /* managed pointer type of receiver (self) */
  int type;                  /* field value type */
  const char *field_name;    /* C struct member name, e.g. "iv_x" */
} LirIvar;

typedef struct {
  int type;                  /* global value type */
  const char *c_name;        /* C global variable name, e.g. "gv_x" */
  const char *def_flag;      /* optional C defined-flag name, or NULL */
} LirGvar;

typedef struct {
  const char *c_name;
  int ret;                   /* type index, or LIR_VOID */
  int first_param, nparams;  /* parameter types slice in LirFunc.operands */
  unsigned char cannot_collect;
} LirCallee;

typedef struct {
  const char *name;          /* Ruby method name for dumps and error messages */
  int ret;                   /* type index, or LIR_VOID */
  unsigned char cannot_collect; /* Layer 1 scope_cannot_collect contract */
  LirType *types;     int ntypes, cap_types;
  LirLocal *locals;   int nlocals, cap_locals;
  LirIvar *ivars;     int nivars, cap_ivars;
  LirGvar *gvars;     int ngvars, cap_gvars;
  LirCallee *callees; int ncallees, cap_callees;
  LirBlock *blocks;   int nblocks, cap_blocks;   /* entry is always block 0 */
  int *value_types;   int nvalues, cap_values;
  int *operands;      int noperands, cap_operands;
  char **strings;     int nstrings, cap_strings;
  const char *misuse;        /* first builder misuse recorded for verifier */
} LirFunc;

/* ---- building (src/lir.c) ---- */
LirFunc *lir_func_new(const char *name);
void lir_func_free(LirFunc *fn);
void lir_set_ret_type(LirFunc *fn, int type);
void lir_set_cannot_collect(LirFunc *fn, int cannot_collect);

int lir_type_ptr(LirFunc *fn, const char *c_name);
int lir_local(LirFunc *fn, int type, const char *c_name, int is_param);
int lir_ivar(LirFunc *fn, int owner_type, int type, const char *field_name);
int lir_gvar(LirFunc *fn, int type, const char *c_name, const char *def_flag);
int lir_callee(LirFunc *fn, const char *c_name, int ret, const int *param_types, int nparams, int cannot_collect);
int lir_block(LirFunc *fn, const int *param_types, int nparams);
int lir_block_param(const LirFunc *fn, int block, int i);

int lir_const_int(LirFunc *fn, int block, long long i, int node);
int lir_const_float(LirFunc *fn, int block, double f, int node);
int lir_const_bool(LirFunc *fn, int block, int truth, int node);
int lir_const_nil(LirFunc *fn, int block, int type, int node);
int lir_const_str(LirFunc *fn, int block, int type, const char *bytes, int len, int node);
int lir_load(LirFunc *fn, int block, int local, int node);
void lir_store(LirFunc *fn, int block, int local, int value, int node);
int lir_load_ivar(LirFunc *fn, int block, int ivar, int self_val, int node);
void lir_store_ivar(LirFunc *fn, int block, int ivar, int self_val, int value, int node);
int lir_load_gvar(LirFunc *fn, int block, int gvar, int node);
void lir_store_gvar(LirFunc *fn, int block, int gvar, int value, int node);
int lir_binop(LirFunc *fn, int block, LirBinop op, const char *c_fn, int a, int b, int node);
int lir_unop(LirFunc *fn, int block, LirUnop op, const char *c_fn, int a, int node);
int lir_int_to_float(LirFunc *fn, int block, int a, int node);
int lir_is_nil(LirFunc *fn, int block, int a, int node);
int lir_call(LirFunc *fn, int block, int callee, const int *args, int nargs, int node);
void lir_poll(LirFunc *fn, int block, const char *text, int node);

void lir_jump(LirFunc *fn, int block, int target, const int *args, int nargs);
void lir_branch(LirFunc *fn, int block, int cond, int yes, int no, int node);
void lir_return(LirFunc *fn, int block, int value, int node);
void lir_return_void(LirFunc *fn, int block, int node);

/* Post-verification opaque compiler text (frozen literal handle or div raise site). */
int lir_takes_text(const LirFunc *fn, const LirStep *step);
void lir_set_text(LirFunc *fn, LirStep *step, const char *text);

/* ---- queries ---- */
static inline int lir_is_pointer(int type) { return type >= LIR_FIRST_POINTER; }
static inline const int *lir_operands(const LirFunc *fn, const LirStep *step) { return fn->operands + step->first; }
static inline const int *lir_edge_args(const LirFunc *fn, const LirEdge *edge) { return fn->operands + edge->first; }
int lir_edges(const LirTerm *term, const LirEdge *edges[2]);
const char *lir_runtime_fn(const LirFunc *fn, const LirStep *step);
LirPlacing lir_placing(const LirFunc *fn, const LirStep *step);
int lir_collects(const LirFunc *fn, const LirStep *step);

/* ---- verification & simplification (src/lir.c) ---- */
const char *lir_verify_structure(const LirFunc *fn);
const char *lir_verify(const LirFunc *fn);
void lir_simplify(LirFunc *fn);

/* ---- planning & independent root checking (src/lir_plan.c) ---- */
typedef enum {
  LIR_UNREAD = 0,
  LIR_INLINE,
  LIR_HELD
} LirPlace;

enum { LIR_MAX_NESTING = 32 };

typedef struct {
  unsigned char *place;      /* by value: LirPlace */
  int *home;                 /* by value: physical C temp index (_ltN), or -1 */
  int *home_types;           /* by C temp: type index */
  int nhomes;
  int *frame;                /* holders in _gcf: [0..nlocals) locals, [nlocals..) temps */
  int nframe;
  int frame_block;           /* block where _gcf is installed (outside loops) */
} LirPlan;

LirPlan *lir_plan(const LirFunc *fn);
void lir_plan_free(LirPlan *plan);
int lir_holder_type(const LirFunc *fn, const LirPlan *plan, int h);
const char *lir_check_plan(const LirFunc *fn, const LirPlan *plan);

/* ---- C printing & dump (src/lir_emit.c) ---- */
typedef void LirLineFn(void *context, int node, Buf *out);
const char *lir_print(const LirFunc *fn, const LirPlan *plan, LirLineFn *line, void *context, Buf *out);
void lir_dump(const LirFunc *fn, const LirPlan *plan, Buf *out);

#endif /* SPINEL_LIR_H */
