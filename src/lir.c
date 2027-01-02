/* lir.c -- typed steps in basic blocks: building, step tables, structure/SSA/
   type/cannot_collect verification, and dominator/RPO helpers (#20000).

   Compiler-free: links standalone with sp_buf.o + sp_xalloc.o. */
#include "lir_internal.h"

#include <stdlib.h>
#include <string.h>

/* ---- building ---- */

void *lir_grow(void *items, int need, int *cap, size_t size) {
  if (need <= *cap) return items;
  return sp_vec_grow(items, cap, need, 8, size);
}

static void lir_misuse(LirFunc *fn, const char *what) {
  if (!fn->misuse) fn->misuse = what;
}

static const char *lir_keep(LirFunc *fn, const char *s) {
  fn->strings = lir_grow(fn->strings, fn->nstrings + 1, &fn->cap_strings, sizeof *fn->strings);
  return fn->strings[fn->nstrings++] = sp_xstrdup(s);
}

static int lir_add_type(LirFunc *fn, const char *c_name) {
  fn->types = lir_grow(fn->types, fn->ntypes + 1, &fn->cap_types, sizeof *fn->types);
  fn->types[fn->ntypes] = (LirType){ lir_keep(fn, c_name) };
  return fn->ntypes++;
}

LirFunc *lir_func_new(const char *name) {
  LirFunc *fn = sp_xcalloc(1, sizeof *fn);
  fn->name = lir_keep(fn, name ? name : "");
  fn->ret = LIR_VOID;
  lir_add_type(fn, "sp_int");       /* LIR_INT */
  lir_add_type(fn, "sp_float");     /* LIR_FLOAT */
  lir_add_type(fn, "sp_bool");      /* LIR_BOOL */
  return fn;
}

void lir_func_free(LirFunc *fn) {
  if (!fn) return;
  for (int i = 0; i < fn->nblocks; i++) free(fn->blocks[i].steps);
  for (int i = 0; i < fn->nstrings; i++) free(fn->strings[i]);
  free(fn->types); free(fn->locals); free(fn->ivars); free(fn->gvars);
  free(fn->callees); free(fn->blocks);
  free(fn->value_types); free(fn->operands); free(fn->strings);
  free(fn);
}

static int lir_type_ok(LirFunc *fn, int type, int void_ok) {
  if ((type >= 0 && type < fn->ntypes) || (void_ok && type == LIR_VOID)) return 1;
  lir_misuse(fn, "a type is not one of the method's");
  return 0;
}

void lir_set_ret_type(LirFunc *fn, int type) {
  if (lir_type_ok(fn, type, 1)) fn->ret = type;
}

void lir_set_cannot_collect(LirFunc *fn, int cannot_collect) {
  fn->cannot_collect = cannot_collect != 0;
}

int lir_type_ptr(LirFunc *fn, const char *c_name) {
  if (!c_name || !c_name[0]) {
    lir_misuse(fn, "a pointer type has no C name");
    return LIR_NO_TYPE;
  }
  for (int i = LIR_FIRST_POINTER; i < fn->ntypes; i++) {
    if (strcmp(fn->types[i].c_name, c_name) == 0) return i;
  }
  return lir_add_type(fn, c_name);
}

int lir_local(LirFunc *fn, int type, const char *c_name, int is_param) {
  if (!lir_type_ok(fn, type, 0)) return -1;
  if (!c_name || !c_name[0]) {
    lir_misuse(fn, "a local has no C name");
    return -1;
  }
  fn->locals = lir_grow(fn->locals, fn->nlocals + 1, &fn->cap_locals, sizeof *fn->locals);
  fn->locals[fn->nlocals] = (LirLocal){ type, lir_keep(fn, c_name), is_param != 0 };
  return fn->nlocals++;
}

int lir_ivar(LirFunc *fn, int owner_type, int type, const char *field_name) {
  if (!lir_type_ok(fn, owner_type, 0) || !lir_type_ok(fn, type, 0)) return -1;
  if (!lir_is_pointer(owner_type)) {
    lir_misuse(fn, "an instance variable owner is not a pointer");
    return -1;
  }
  if (!field_name || !field_name[0]) {
    lir_misuse(fn, "an instance variable has no field name");
    return -1;
  }
  for (int i = 0; i < fn->nivars; i++) {
    if (fn->ivars[i].owner_type == owner_type && fn->ivars[i].type == type &&
        strcmp(fn->ivars[i].field_name, field_name) == 0)
      return i;
  }
  fn->ivars = lir_grow(fn->ivars, fn->nivars + 1, &fn->cap_ivars, sizeof *fn->ivars);
  fn->ivars[fn->nivars] = (LirIvar){ owner_type, type, lir_keep(fn, field_name) };
  return fn->nivars++;
}

int lir_gvar(LirFunc *fn, int type, const char *c_name, const char *def_flag) {
  if (!lir_type_ok(fn, type, 0)) return -1;
  if (!c_name || !c_name[0]) {
    lir_misuse(fn, "a global variable has no C name");
    return -1;
  }
  if (def_flag && !def_flag[0]) {
    lir_misuse(fn, "a global variable has an empty defined flag");
    return -1;
  }
  for (int i = 0; i < fn->ngvars; i++) {
    if (fn->gvars[i].type == type && strcmp(fn->gvars[i].c_name, c_name) == 0 &&
        ((!fn->gvars[i].def_flag && !def_flag) ||
         (fn->gvars[i].def_flag && def_flag && strcmp(fn->gvars[i].def_flag, def_flag) == 0)))
      return i;
  }
  fn->gvars = lir_grow(fn->gvars, fn->ngvars + 1, &fn->cap_gvars, sizeof *fn->gvars);
  fn->gvars[fn->ngvars] = (LirGvar){ type, lir_keep(fn, c_name), def_flag ? lir_keep(fn, def_flag) : NULL };
  return fn->ngvars++;
}

static int lir_add_operands(LirFunc *fn, const int *list, int n) {
  int first = fn->noperands;
  fn->operands = lir_grow(fn->operands, first + n, &fn->cap_operands, sizeof *fn->operands);
  for (int i = 0; i < n; i++) fn->operands[first + i] = list[i];
  fn->noperands += n;
  return first;
}

int lir_callee(LirFunc *fn, const char *c_name, int ret, const int *param_types, int nparams, int cannot_collect) {
  if (!c_name || !c_name[0]) { lir_misuse(fn, "a callee has no C name"); return -1; }
  if (nparams < 0 || (nparams > 0 && !param_types)) { lir_misuse(fn, "a callee has invalid parameters"); return -1; }
  if (!lir_type_ok(fn, ret, 1)) return -1;
  for (int i = 0; i < nparams; i++) if (!lir_type_ok(fn, param_types[i], 0)) return -1;
  fn->callees = lir_grow(fn->callees, fn->ncallees + 1, &fn->cap_callees, sizeof *fn->callees);
  fn->callees[fn->ncallees] =
    (LirCallee){ lir_keep(fn, c_name), ret, lir_add_operands(fn, param_types, nparams), nparams, cannot_collect != 0 };
  return fn->ncallees++;
}

static int lir_new_value(LirFunc *fn, int type) {
  fn->value_types = lir_grow(fn->value_types, fn->nvalues + 1, &fn->cap_values, sizeof *fn->value_types);
  fn->value_types[fn->nvalues] = type;
  return fn->nvalues++;
}

int lir_block(LirFunc *fn, const int *param_types, int nparams) {
  if (nparams < 0 || (nparams > 0 && !param_types)) { lir_misuse(fn, "a block has invalid parameters"); return -1; }
  for (int i = 0; i < nparams; i++) if (!lir_type_ok(fn, param_types[i], 0)) return -1;
  LirBlock bb = { .first_param = fn->nvalues, .nparams = nparams,
                  .term = { .kind = LIR_OPEN, .value = -1, .node = -1 } };
  for (int i = 0; i < nparams; i++) lir_new_value(fn, param_types[i]);
  fn->blocks = lir_grow(fn->blocks, fn->nblocks + 1, &fn->cap_blocks, sizeof *fn->blocks);
  fn->blocks[fn->nblocks] = bb;
  return fn->nblocks++;
}

int lir_block_param(const LirFunc *fn, int block, int i) {
  if (block < 0 || block >= fn->nblocks || i < 0 || i >= fn->blocks[block].nparams) return -1;
  return fn->blocks[block].first_param + i;
}

static LirBlock *lir_open_block(LirFunc *fn, int block) {
  if (block < 0 || block >= fn->nblocks) { lir_misuse(fn, "a step is put in a block that does not exist"); return NULL; }
  if (fn->blocks[block].term.kind == LIR_OPEN) return &fn->blocks[block];
  lir_misuse(fn, "a step is put after the end of its block");
  return NULL;
}

static int lir_values_ok(LirFunc *fn, const int *list, int n) {
  if (n < 0 || (n > 0 && !list)) { lir_misuse(fn, "an operand list is invalid"); return 0; }
  for (int i = 0; i < n; i++)
    if (list[i] < 0 || list[i] >= fn->nvalues) { lir_misuse(fn, "a step is given an operand that is no value"); return 0; }
  return 1;
}

static LirStep *lir_add_step(LirFunc *fn, int block, LirOp op, int type, const int *operands, int n, int node) {
  LirBlock *bb = lir_open_block(fn, block);
  if (!bb || !lir_type_ok(fn, type, 1) || !lir_values_ok(fn, operands, n)) return NULL;
  bb->steps = lir_grow(bb->steps, bb->nsteps + 1, &bb->cap_steps, sizeof *bb->steps);
  LirStep *step = &bb->steps[bb->nsteps++];
  *step = (LirStep){ .op = op, .value = type == LIR_VOID ? -1 : lir_new_value(fn, type),
                     .first = lir_add_operands(fn, operands, n), .noperands = n, .node = node };
  return step;
}

int lir_const_int(LirFunc *fn, int block, long long i, int node) {
  LirStep *step = lir_add_step(fn, block, LIR_CONST_INT, LIR_INT, NULL, 0, node);
  if (!step) return -1;
  step->u.i = i;
  return step->value;
}

int lir_const_float(LirFunc *fn, int block, double f, int node) {
  LirStep *step = lir_add_step(fn, block, LIR_CONST_FLOAT, LIR_FLOAT, NULL, 0, node);
  if (!step) return -1;
  step->u.f = f;
  return step->value;
}

int lir_const_bool(LirFunc *fn, int block, int truth, int node) {
  LirStep *step = lir_add_step(fn, block, LIR_CONST_BOOL, LIR_BOOL, NULL, 0, node);
  if (!step) return -1;
  step->u.i = truth != 0;
  return step->value;
}

int lir_const_nil(LirFunc *fn, int block, int type, int node) {
  LirStep *step = lir_add_step(fn, block, LIR_CONST_NIL, type, NULL, 0, node);
  return step ? step->value : -1;
}

int lir_const_str(LirFunc *fn, int block, int type, const char *bytes, int len, int node) {
  if (len < 0 || (len > 0 && !bytes)) { lir_misuse(fn, "a String literal has invalid bytes"); return -1; }
  LirStep *step = lir_add_step(fn, block, LIR_CONST_STR, type, NULL, 0, node);
  if (!step) return -1;
  step->u.str.bytes = bytes;
  step->u.str.len = len;
  return step->value;
}

static int lir_local_ok(LirFunc *fn, int local) {
  if (local >= 0 && local < fn->nlocals) return 1;
  lir_misuse(fn, "a step names a local that does not exist");
  return 0;
}

static int lir_ivar_ok(LirFunc *fn, int ivar) {
  if (ivar >= 0 && ivar < fn->nivars) return 1;
  lir_misuse(fn, "a step names an instance variable that does not exist");
  return 0;
}

static int lir_gvar_ok(LirFunc *fn, int gvar) {
  if (gvar >= 0 && gvar < fn->ngvars) return 1;
  lir_misuse(fn, "a step names a global variable that does not exist");
  return 0;
}

int lir_load(LirFunc *fn, int block, int local, int node) {
  if (!lir_local_ok(fn, local)) return -1;
  LirStep *step = lir_add_step(fn, block, LIR_LOAD, fn->locals[local].type, NULL, 0, node);
  if (!step) return -1;
  step->u.local = local;
  return step->value;
}

void lir_store(LirFunc *fn, int block, int local, int value, int node) {
  if (!lir_local_ok(fn, local)) return;
  LirStep *step = lir_add_step(fn, block, LIR_STORE, LIR_VOID, &value, 1, node);
  if (step) step->u.local = local;
}

int lir_load_ivar(LirFunc *fn, int block, int ivar, int self_val, int node) {
  if (!lir_ivar_ok(fn, ivar)) return -1;
  LirStep *step = lir_add_step(fn, block, LIR_LOAD_IVAR, fn->ivars[ivar].type, &self_val, 1, node);
  if (!step) return -1;
  step->u.ivar = ivar;
  return step->value;
}

void lir_store_ivar(LirFunc *fn, int block, int ivar, int self_val, int value, int node) {
  if (!lir_ivar_ok(fn, ivar)) return;
  int ops[2] = { self_val, value };
  LirStep *step = lir_add_step(fn, block, LIR_STORE_IVAR, LIR_VOID, ops, 2, node);
  if (step) step->u.ivar = ivar;
}

int lir_load_gvar(LirFunc *fn, int block, int gvar, int node) {
  if (!lir_gvar_ok(fn, gvar)) return -1;
  LirStep *step = lir_add_step(fn, block, LIR_LOAD_GVAR, fn->gvars[gvar].type, NULL, 0, node);
  if (!step) return -1;
  step->u.gvar = gvar;
  return step->value;
}

void lir_store_gvar(LirFunc *fn, int block, int gvar, int value, int node) {
  if (!lir_gvar_ok(fn, gvar)) return;
  LirStep *step = lir_add_step(fn, block, LIR_STORE_GVAR, LIR_VOID, &value, 1, node);
  if (step) step->u.gvar = gvar;
}

int lir_binop(LirFunc *fn, int block, LirBinop op, const char *c_fn, int a, int b, int node) {
  int pair[2] = { a, b };
  if ((unsigned)op >= (unsigned)LIR_NBINOPS) { lir_misuse(fn, "an operator does not exist"); return -1; }
  if (!lir_values_ok(fn, pair, 2)) return -1;
  int type = lir_binop_info(op)->compares ? LIR_BOOL : fn->value_types[a];
  LirStep *step = lir_add_step(fn, block, LIR_BINOP, type, pair, 2, node);
  if (!step) return -1;
  step->u.binop = op;
  step->c_fn = c_fn ? lir_keep(fn, c_fn) : NULL;
  return step->value;
}

int lir_unop(LirFunc *fn, int block, LirUnop op, const char *c_fn, int a, int node) {
  if (op != LIR_NEG && op != LIR_NOT) { lir_misuse(fn, "an operator does not exist"); return -1; }
  if (!lir_values_ok(fn, &a, 1)) return -1;
  LirStep *step = lir_add_step(fn, block, LIR_UNOP, fn->value_types[a], &a, 1, node);
  if (!step) return -1;
  step->u.unop = op;
  step->c_fn = c_fn ? lir_keep(fn, c_fn) : NULL;
  return step->value;
}

int lir_int_to_float(LirFunc *fn, int block, int a, int node) {
  LirStep *step = lir_add_step(fn, block, LIR_INT_TO_FLOAT, LIR_FLOAT, &a, 1, node);
  return step ? step->value : -1;
}

int lir_is_nil(LirFunc *fn, int block, int a, int node) {
  LirStep *step = lir_add_step(fn, block, LIR_IS_NIL, LIR_BOOL, &a, 1, node);
  return step ? step->value : -1;
}

int lir_call(LirFunc *fn, int block, int callee, const int *args, int nargs, int node) {
  if (callee < 0 || callee >= fn->ncallees) { lir_misuse(fn, "a call names a function that does not exist"); return -1; }
  LirStep *step = lir_add_step(fn, block, LIR_CALL, fn->callees[callee].ret, args, nargs, node);
  if (!step) return -1;
  step->u.callee = callee;
  return step->value;
}

void lir_poll(LirFunc *fn, int block, const char *text, int node) {
  LirStep *step = lir_add_step(fn, block, LIR_POLL, LIR_VOID, NULL, 0, node);
  if (step && text) step->text = lir_keep(fn, text);
}

void lir_jump(LirFunc *fn, int block, int target, const int *args, int nargs) {
  LirBlock *bb = lir_open_block(fn, block);
  if (!bb || !lir_values_ok(fn, args, nargs)) return;
  bb->term = (LirTerm){ .kind = LIR_JUMP, .value = -1, .node = -1,
                        .edge = { target, lir_add_operands(fn, args, nargs), nargs } };
}

void lir_branch(LirFunc *fn, int block, int cond, int yes, int no, int node) {
  LirBlock *bb = lir_open_block(fn, block);
  if (!bb || !lir_values_ok(fn, &cond, 1)) return;
  bb->term = (LirTerm){ .kind = LIR_BRANCH, .value = cond, .node = node,
                        .edge = { yes, 0, 0 }, .other = { no, 0, 0 } };
}

void lir_return(LirFunc *fn, int block, int value, int node) {
  LirBlock *bb = lir_open_block(fn, block);
  if (!bb || !lir_values_ok(fn, &value, 1)) return;
  bb->term = (LirTerm){ .kind = LIR_RETURN, .value = value, .node = node };
}

void lir_return_void(LirFunc *fn, int block, int node) {
  LirBlock *bb = lir_open_block(fn, block);
  if (!bb) return;
  bb->term = (LirTerm){ .kind = LIR_RETURN_VOID, .value = -1, .node = node };
}

int lir_takes_text(const LirFunc *fn, const LirStep *step) {
  if (step->op == LIR_CONST_STR) return 1;
  if (step->op == LIR_BINOP && step->noperands == 2 &&
      (step->u.binop == LIR_DIV || step->u.binop == LIR_MOD) &&
      fn->value_types[lir_operands(fn, step)[0]] == LIR_INT && step->c_fn)
    return 1;
  return 0;
}

void lir_set_text(LirFunc *fn, LirStep *step, const char *text) {
  if (step && text) step->text = lir_keep(fn, text);
}

/* ---- step tables & queries ---- */

const LirOpInfo *lir_op_info(LirOp op) {
  static const LirOpInfo rows[LIR_NOPS] = {
    [LIR_CONST_INT]    = { "int",          0, 1, LIR_COPIES,      LIR_NEVER },
    [LIR_CONST_FLOAT]  = { "float",        0, 1, LIR_COPIES,      LIR_NEVER },
    [LIR_CONST_BOOL]   = { "bool",         0, 1, LIR_COPIES,      LIR_NEVER },
    [LIR_CONST_NIL]    = { "nil",          0, 1, LIR_COPIES,      LIR_NEVER },
    [LIR_CONST_STR]    = { "str",          0, 1, LIR_COPIES,      LIR_NEVER },
    [LIR_LOAD]         = { "load",         0, 1, LIR_READS_LOCAL, LIR_NEVER },
    [LIR_STORE]        = { "store",        1, 0, LIR_STAYS,       LIR_NEVER },
    [LIR_LOAD_IVAR]    = { "load_ivar",    1, 1, LIR_STAYS,       LIR_NEVER },
    [LIR_STORE_IVAR]   = { "store_ivar",   2, 0, LIR_STAYS,       LIR_NEVER },
    [LIR_LOAD_GVAR]    = { "load_gvar",    0, 1, LIR_STAYS,       LIR_NEVER },
    [LIR_STORE_GVAR]   = { "store_gvar",   1, 0, LIR_STAYS,       LIR_NEVER },
    [LIR_BINOP]        = { "binop",        2, 1, LIR_PURE,        LIR_NEVER },
    [LIR_UNOP]         = { "unop",         1, 1, LIR_PURE,        LIR_NEVER },
    [LIR_INT_TO_FLOAT] = { "int_to_float", 1, 1, LIR_PURE,        LIR_NEVER },
    [LIR_IS_NIL]       = { "is_nil",       1, 1, LIR_PURE,        LIR_NEVER },
    [LIR_CALL]         = { "call",        -1, 1, LIR_STAYS,       LIR_AS_CALLEE },
    [LIR_POLL]         = { "poll",         0, 0, LIR_STAYS,       LIR_ALWAYS },
  };
  return &rows[op];
}

const LirBinopInfo *lir_binop_info(LirBinop op) {
  static const LirBinopInfo rows[LIR_NBINOPS] = {
    [LIR_ADD] = { "add", "+",  0 },
    [LIR_SUB] = { "sub", "-",  0 },
    [LIR_MUL] = { "mul", "*",  0 },
    [LIR_DIV] = { "div", "/",  0 },
    [LIR_MOD] = { "mod", "%",  0 },
    [LIR_EQ]  = { "eq",  "==", 1 },
    [LIR_NE]  = { "ne",  "!=", 1 },
    [LIR_LT]  = { "lt",  "<",  1 },
    [LIR_LE]  = { "le",  "<=", 1 },
    [LIR_GT]  = { "gt",  ">",  1 },
    [LIR_GE]  = { "ge",  ">=", 1 },
  };
  return &rows[op];
}

const char *lir_runtime_fn(const LirFunc *fn, const LirStep *step) {
  (void)fn;
  if (step->op != LIR_BINOP && step->op != LIR_UNOP) return NULL;
  return step->c_fn;
}

/* An operation that calls a runtime helper may raise (overflow, zero divisor),
   so it stays fixed in place. */
LirPlacing lir_placing(const LirFunc *fn, const LirStep *step) {
  return lir_runtime_fn(fn, step) ? LIR_STAYS : (LirPlacing)lir_op_info(step->op)->placing;
}

int lir_collects(const LirFunc *fn, const LirStep *step) {
  LirCollects how = (LirCollects)lir_op_info(step->op)->collects;
  return how == LIR_AS_CALLEE ? !fn->callees[step->u.callee].cannot_collect : how == LIR_ALWAYS;
}

int lir_edges(const LirTerm *term, const LirEdge *edges[2]) {
  if (term->kind != LIR_JUMP && term->kind != LIR_BRANCH) return 0;
  edges[0] = &term->edge;
  edges[1] = &term->other;
  return term->kind == LIR_BRANCH ? 2 : 1;
}

/* ---- structure verification ---- */

static int lir_listed(const LirFunc *fn, int first, int n) {
  return first >= 0 && n >= 0 && first <= fn->noperands && n <= fn->noperands - first;
}

static int lir_all_values(const LirFunc *fn, const int *list, int n) {
  for (int i = 0; i < n; i++) if (list[i] < 0 || list[i] >= fn->nvalues) return 0;
  return 1;
}

static int lir_valid_type(const LirFunc *fn, int type, int void_ok) {
  return (type >= 0 && type < fn->ntypes) || (void_ok && type == LIR_VOID);
}

static const char *lir_verify_descriptors(const LirFunc *fn) {
  if (fn->ntypes < LIR_FIRST_POINTER) return "a method is missing its scalar types";
  for (int i = 0; i < fn->ntypes; i++)
    if (!fn->types[i].c_name || !fn->types[i].c_name[0]) return "a type has no C name";
  if (!lir_valid_type(fn, fn->ret, 1)) return "a method has an invalid return type";
  for (int v = 0; v < fn->nvalues; v++)
    if (!lir_valid_type(fn, fn->value_types[v], 0)) return "a value has an invalid type";
  for (int i = 0; i < fn->nlocals; i++) {
    if (!lir_valid_type(fn, fn->locals[i].type, 0)) return "a local has an invalid type";
    if (!fn->locals[i].c_name || !fn->locals[i].c_name[0]) return "a local has no C name";
  }
  for (int i = 0; i < fn->nivars; i++) {
    if (!lir_valid_type(fn, fn->ivars[i].owner_type, 0) || !lir_is_pointer(fn->ivars[i].owner_type))
      return "an instance variable owner is not a pointer";
    if (!lir_valid_type(fn, fn->ivars[i].type, 0)) return "an instance variable has an invalid type";
    if (!fn->ivars[i].field_name || !fn->ivars[i].field_name[0]) return "an instance variable has no field name";
  }
  for (int i = 0; i < fn->ngvars; i++) {
    if (!lir_valid_type(fn, fn->gvars[i].type, 0)) return "a global variable has an invalid type";
    if (!fn->gvars[i].c_name || !fn->gvars[i].c_name[0]) return "a global variable has no C name";
    if (fn->gvars[i].def_flag && !fn->gvars[i].def_flag[0]) return "a global variable has an empty defined flag";
  }
  for (int i = 0; i < fn->ncallees; i++) {
    const LirCallee *cal = &fn->callees[i];
    if (!cal->c_name || !cal->c_name[0]) return "a callee has no C name";
    if (!lir_valid_type(fn, cal->ret, 1)) return "a callee has an invalid return type";
    if (!lir_listed(fn, cal->first_param, cal->nparams)) return "a callee has invalid parameters";
    for (int k = 0; k < cal->nparams; k++)
      if (!lir_valid_type(fn, fn->operands[cal->first_param + k], 0)) return "a callee parameter has an invalid type";
  }
  return NULL;
}

static const char *lir_verify_step_structure(const LirFunc *fn, const LirStep *step) {
  if ((unsigned)step->op >= (unsigned)LIR_NOPS) return "a step has an unknown kind";
  int want = lir_op_info(step->op)->noperands, has_value = lir_op_info(step->op)->has_value;
  if (step->op == LIR_CALL) {
    if (step->u.callee < 0 || step->u.callee >= fn->ncallees) return "a call names a function that does not exist";
    want = fn->callees[step->u.callee].nparams;
    has_value = fn->callees[step->u.callee].ret != LIR_VOID;
  }
  if ((step->op == LIR_LOAD || step->op == LIR_STORE) && (step->u.local < 0 || step->u.local >= fn->nlocals))
    return "a step names a local that does not exist";
  if ((step->op == LIR_LOAD_IVAR || step->op == LIR_STORE_IVAR) && (step->u.ivar < 0 || step->u.ivar >= fn->nivars))
    return "a step names an instance variable that does not exist";
  if ((step->op == LIR_LOAD_GVAR || step->op == LIR_STORE_GVAR) && (step->u.gvar < 0 || step->u.gvar >= fn->ngvars))
    return "a step names a global variable that does not exist";
  if (step->op == LIR_BINOP && (unsigned)step->u.binop >= (unsigned)LIR_NBINOPS)
    return "an operator does not exist";
  if (step->op == LIR_UNOP && step->u.unop != LIR_NEG && step->u.unop != LIR_NOT)
    return "an operator does not exist";
  if (!lir_listed(fn, step->first, step->noperands) || step->noperands != want)
    return step->op == LIR_CALL ? "a call has not one argument for each parameter" : "a step has the wrong number of operands";
  if (!lir_all_values(fn, lir_operands(fn, step), step->noperands)) return "a step reads a value that does not exist";
  if ((step->value != -1) != has_value)
    return has_value ? "a step with a value defines none" : "a step without a value defines one";
  if (step->value < -1 || step->value >= fn->nvalues) return "a step defines a value that does not exist";
  if (step->op == LIR_CONST_STR && (step->u.str.len < 0 || (step->u.str.len > 0 && !step->u.str.bytes)))
    return "a String literal has invalid bytes";
  if (step->op == LIR_POLL && (!step->text || !step->text[0])) return "a safe point has no text";
  return NULL;
}

static const char *lir_verify_term_structure(const LirFunc *fn, const LirTerm *term) {
  if (term->kind == LIR_OPEN) return "a block has no end";
  if (term->kind != LIR_JUMP && term->kind != LIR_BRANCH &&
      term->kind != LIR_RETURN && term->kind != LIR_RETURN_VOID)
    return "a block has an unknown end";
  if ((term->kind == LIR_JUMP || term->kind == LIR_RETURN_VOID) && term->value != -1)
    return "a block's end reads an unexpected value";
  if ((term->kind == LIR_BRANCH || term->kind == LIR_RETURN) && !lir_all_values(fn, &term->value, 1))
    return "a block's end reads a value that does not exist";
  const LirEdge *edges[2];
  for (int i = 0, n = lir_edges(term, edges); i < n; i++) {
    const LirEdge *e = edges[i];
    if (e->target < 0 || e->target >= fn->nblocks) return "an edge leads to a block that does not exist";
    if (e->target == 0) return "an edge leads back to the first block";
    if (e->nargs != fn->blocks[e->target].nparams || !lir_listed(fn, e->first, e->nargs))
      return "an edge has not one argument for each parameter";
    if (!lir_all_values(fn, lir_edge_args(fn, e), e->nargs)) return "an edge passes a value that does not exist";
  }
  return NULL;
}

const char *lir_verify_structure(const LirFunc *fn) {
  if (fn->misuse) return fn->misuse;
  const char *err = lir_verify_descriptors(fn);
  if (err) return err;
  if (fn->nblocks == 0) return "a method has no block";
  if (fn->blocks[0].nparams != 0) return "the first block has parameters";
  unsigned char *defined = sp_xcalloc((size_t)fn->nvalues + 1, 1);
  for (int b = 0; b < fn->nblocks && !err; b++) {
    int first = fn->blocks[b].first_param, n = fn->blocks[b].nparams;
    if (n < 0 || (n && (first < 0 || first > fn->nvalues || n > fn->nvalues - first)))
      err = "a block has a parameter that does not exist";
    for (int i = 0; i < n && !err; i++) {
      if (defined[first + i]) err = "a value is defined twice";
      else defined[first + i] = 1;
    }
  }
  for (int b = 0; b < fn->nblocks && !err; b++) {
    const LirBlock *bb = &fn->blocks[b];
    for (int i = 0; i < bb->nsteps && !err; i++) {
      err = lir_verify_step_structure(fn, &bb->steps[i]);
      if (!err && bb->steps[i].value >= 0) {
        if (defined[bb->steps[i].value]) err = "a value is defined twice";
        else defined[bb->steps[i].value] = 1;
      }
    }
    if (!err) err = lir_verify_term_structure(fn, &bb->term);
  }
  free(defined);
  return err;
}

/* ---- CFG block order & dominator tree ---- */

int *lir_block_order(const LirFunc *fn, int *n) {
  int *order = sp_xmalloc(sizeof(int) * (size_t)fn->nblocks);
  int *stack = sp_xmalloc(sizeof(int) * (size_t)fn->nblocks);
  unsigned char *left = sp_xcalloc((size_t)fn->nblocks, 1);
  unsigned char *seen = sp_xcalloc((size_t)fn->nblocks, 1);
  const LirEdge *edges[2];
  int depth = 0, at = fn->nblocks;
  seen[0] = 1;
  left[0] = (unsigned char)lir_edges(&fn->blocks[0].term, edges);
  stack[depth++] = 0;
  while (depth) {
    int b = stack[depth - 1];
    if (!left[b]) { order[--at] = b; depth--; continue; }
    lir_edges(&fn->blocks[b].term, edges);
    int to = edges[--left[b]]->target;
    if (seen[to]) continue;
    seen[to] = 1;
    const LirEdge *next[2];
    left[to] = (unsigned char)lir_edges(&fn->blocks[to].term, next);
    stack[depth++] = to;
  }
  *n = fn->nblocks - at;
  memmove(order, order + at, sizeof(int) * (size_t)*n);
  free(stack); free(left); free(seen);
  return order;
}

int lir_common_dominator(int a, int b, const int *idom, const int *rank) {
  while (a != b) {
    while (rank[a] > rank[b]) a = idom[a];
    while (rank[b] > rank[a]) b = idom[b];
  }
  return a;
}

int *lir_find_dominators(const LirFunc *fn, const int *order, int n, int *rank) {
  int *idom = sp_xmalloc(sizeof(int) * (size_t)fn->nblocks);
  for (int b = 0; b < fn->nblocks; b++) idom[b] = -1;
  for (int i = 0; i < n; i++) rank[order[i]] = i;
  idom[0] = 0;
  for (int changed = 1; changed; ) {
    changed = 0;
    for (int i = 0; i < n; i++) {
      const LirEdge *edges[2];
      for (int e = lir_edges(&fn->blocks[order[i]].term, edges) - 1; e >= 0; e--) {
        int to = edges[e]->target;
        int d = idom[to] < 0 ? order[i] : lir_common_dominator(idom[to], order[i], idom, rank);
        if (d != idom[to]) { idom[to] = d; changed = 1; }
      }
    }
  }
  return idom;
}

void lir_find_places(const LirFunc *fn, const int *order, int n, LirPlaces *pl) {
  size_t nb = (size_t)fn->nblocks;
  int *rank = sp_xcalloc(nb, sizeof(int)), *next = sp_xcalloc(nb, sizeof(int));
  int *idom = lir_find_dominators(fn, order, n, rank);
  pl->number = sp_xcalloc(nb, sizeof(int));
  pl->size = sp_xcalloc(nb, sizeof(int));
  for (int i = n - 1; i >= 0; i--) {
    int b = order[i];
    pl->size[b]++;
    if (b) pl->size[idom[b]] += pl->size[b];
  }
  for (int i = 0; i < n; i++) {
    int b = order[i];
    if (b) { pl->number[b] = next[idom[b]]; next[idom[b]] += pl->size[b]; }
    next[b] = pl->number[b] + 1;
  }
  free(idom); free(rank); free(next);

  pl->block = sp_xmalloc(sizeof(int) * ((size_t)fn->nvalues + 1));
  pl->at = sp_xmalloc(sizeof(int) * ((size_t)fn->nvalues + 1));
  for (int v = 0; v < fn->nvalues; v++) pl->block[v] = -1;
  for (int b = 0; b < fn->nblocks; b++) {
    const LirBlock *bb = &fn->blocks[b];
    for (int i = 0; i < bb->nparams; i++) { pl->block[bb->first_param + i] = b; pl->at[bb->first_param + i] = -1; }
    for (int i = 0; i < bb->nsteps; i++)
      if (bb->steps[i].value >= 0) { pl->block[bb->steps[i].value] = b; pl->at[bb->steps[i].value] = i; }
  }
}

void lir_free_places(LirPlaces *pl) {
  free(pl->number); free(pl->size); free(pl->block); free(pl->at);
}

int lir_dominates(const LirPlaces *pl, int a, int b) {
  return pl->number[b] >= pl->number[a] && pl->number[b] < pl->number[a] + pl->size[a];
}

/* ---- SSA dominance, type, runtime-fn, and cannot_collect verification ---- */

static const char *lir_verify_reads(const LirPlaces *pl, const int *list, int n, int b, int at) {
  for (int i = 0; i < n; i++) {
    int d = pl->block[list[i]];
    if (d < 0) return "a value is read that nothing defines";
    if (d == b ? pl->at[list[i]] >= at : !lir_dominates(pl, d, b)) return "a value is read where it may not have been computed";
  }
  return NULL;
}

static const char *lir_verify_call_types(const LirFunc *fn, const LirStep *step) {
  const LirCallee *callee = &fn->callees[step->u.callee];
  for (int i = 0; i < callee->nparams; i++)
    if (fn->value_types[lir_operands(fn, step)[i]] != fn->operands[callee->first_param + i])
      return "a call passes an argument of another type than its parameter";
  if (step->value >= 0 && fn->value_types[step->value] != callee->ret)
    return "a call's value has another type than its function returns";
  return NULL;
}

static const char *lir_verify_step_types(const LirFunc *fn, const LirStep *step) {
  const int *operands = lir_operands(fn, step);
  int type = step->value >= 0 ? fn->value_types[step->value] : LIR_VOID;
  int a = step->noperands > 0 ? fn->value_types[operands[0]] : LIR_VOID;
  int want = type;

  if (fn->cannot_collect && lir_collects(fn, step))
    return "a method that cannot collect has a collecting step";
  if (step->op != LIR_POLL && step->text) {
    if (!lir_takes_text(fn, step)) return "a step that takes no text has one";
    if (!step->text[0]) return "a step has empty text";
  }
  if (step->op != LIR_BINOP && step->op != LIR_UNOP && step->c_fn)
    return "a step takes no runtime function";

  switch (step->op) {
    case LIR_CONST_INT:   want = LIR_INT; break;
    case LIR_CONST_FLOAT: want = LIR_FLOAT; break;
    case LIR_CONST_BOOL:  want = LIR_BOOL; break;
    case LIR_CONST_NIL:
      if (!lir_is_pointer(type)) return "nil has a type that holds none";
      break;
    case LIR_CONST_STR:
      if (!lir_is_pointer(type)) return "a String literal has a type that holds no pointer";
      break;
    case LIR_LOAD:
      want = fn->locals[step->u.local].type;
      break;
    case LIR_STORE:
      if (a != fn->locals[step->u.local].type) return "a store's value has another type than its local";
      break;
    case LIR_LOAD_IVAR: {
      const LirIvar *iv = &fn->ivars[step->u.ivar];
      if (a != iv->owner_type) return "an instance variable load has a receiver of another type";
      want = iv->type;
      break;
    }
    case LIR_STORE_IVAR: {
      const LirIvar *iv = &fn->ivars[step->u.ivar];
      if (a != iv->owner_type) return "an instance variable store has a receiver of another type";
      if (fn->value_types[operands[1]] != iv->type) return "an instance variable store's value has another type than its field";
      break;
    }
    case LIR_LOAD_GVAR:
      want = fn->gvars[step->u.gvar].type;
      break;
    case LIR_STORE_GVAR:
      if (a != fn->gvars[step->u.gvar].type) return "a global variable store's value has another type than its global";
      break;
    case LIR_BINOP: {
      const LirBinopInfo *op = lir_binop_info(step->u.binop);
      int equality = step->u.binop == LIR_EQ || step->u.binop == LIR_NE;
      if (a != fn->value_types[operands[1]]) return "an operator's operands have different types";
      if (a != LIR_INT && a != LIR_FLOAT && !(a == LIR_BOOL && equality))
        return "an operator does not take its operands' type";
      if (op->compares) {
        if (step->c_fn) return "a comparison step takes no runtime function";
      } else if (a == LIR_INT) {
        if (!step->c_fn || !step->c_fn[0]) return "an Integer arithmetic step has no runtime function";
      } else if (a == LIR_FLOAT && step->u.binop == LIR_MOD) {
        if (!step->c_fn || !step->c_fn[0]) return "a Float modulo step has no runtime function";
      } else if (step->c_fn) {
        return "a Float arithmetic step takes no runtime function";
      }
      want = op->compares ? LIR_BOOL : a;
      break;
    }
    case LIR_UNOP:
      if (step->u.unop == LIR_NOT ? a != LIR_BOOL : a != LIR_INT && a != LIR_FLOAT)
        return "an operator does not take its operands' type";
      if (step->u.unop == LIR_NEG && a == LIR_INT && (!step->c_fn || !step->c_fn[0]))
        return "an Integer negation step has no runtime function";
      if (step->u.unop == LIR_NEG && a == LIR_FLOAT && step->c_fn)
        return "a Float negation step takes no runtime function";
      if (step->u.unop == LIR_NOT && step->c_fn)
        return "a boolean not step takes no runtime function";
      want = a;
      break;
    case LIR_INT_TO_FLOAT:
      if (a != LIR_INT) return "a conversion to Float is given no Integer";
      want = LIR_FLOAT;
      break;
    case LIR_IS_NIL:
      if (!lir_is_pointer(a)) return "a nil test is given a type that holds none";
      want = LIR_BOOL;
      break;
    case LIR_CALL: return lir_verify_call_types(fn, step);
    case LIR_POLL: case LIR_NOPS: break;
  }
  return want == type ? NULL : "a step's value has another type than its kind gives";
}

static const char *lir_verify_term_types(const LirFunc *fn, const LirTerm *term) {
  if (term->kind == LIR_BRANCH && fn->value_types[term->value] != LIR_BOOL) return "a branch's condition is not true or false";
  if (term->kind == LIR_RETURN && fn->ret == LIR_VOID) return "a method without a value returns one";
  if (term->kind == LIR_RETURN && fn->value_types[term->value] != fn->ret) return "a method returns a value of another type than its own";
  if (term->kind == LIR_RETURN_VOID && fn->ret != LIR_VOID) return "a method with a value returns none";
  const LirEdge *edges[2];
  for (int i = 0, n = lir_edges(term, edges); i < n; i++)
    for (int k = 0; k < edges[i]->nargs; k++)
      if (fn->value_types[lir_edge_args(fn, edges[i])[k]] != fn->value_types[fn->blocks[edges[i]->target].first_param + k])
        return "an edge passes an argument of another type than its parameter";
  return NULL;
}

static const char *lir_verify_block(const LirFunc *fn, const LirPlaces *pl, int b) {
  const LirBlock *bb = &fn->blocks[b];
  for (int i = 0; i < bb->nsteps; i++) {
    const LirStep *step = &bb->steps[i];
    const char *err = lir_verify_reads(pl, lir_operands(fn, step), step->noperands, b, i);
    if (!err) err = lir_verify_step_types(fn, step);
    if (err) return err;
  }
  const char *err = bb->term.value >= 0 ? lir_verify_reads(pl, &bb->term.value, 1, b, bb->nsteps) : NULL;
  const LirEdge *edges[2];
  for (int i = 0, n = lir_edges(&bb->term, edges); i < n && !err; i++)
    err = lir_verify_reads(pl, lir_edge_args(fn, edges[i]), edges[i]->nargs, b, bb->nsteps);
  return err ? err : lir_verify_term_types(fn, &bb->term);
}

const char *lir_verify(const LirFunc *fn) {
  const char *err = lir_verify_structure(fn);
  if (err) return err;
  int n;
  int *order = lir_block_order(fn, &n);
  if (n != fn->nblocks) { free(order); return "a block is never reached"; }
  LirPlaces pl;
  lir_find_places(fn, order, n, &pl);
  for (int b = 0; b < n && !err; b++) err = lir_verify_block(fn, &pl, b);
  lir_free_places(&pl);
  free(order);
  return err;
}

/* ---- CFG simplification ---- */

static int lir_leads_on(const LirFunc *fn, int b) {
  const LirBlock *bb = &fn->blocks[b];
  return b != 0 && !bb->nsteps && !bb->nparams && bb->term.kind == LIR_JUMP;
}

static int *lir_find_lasts(const LirFunc *fn) {
  int *last = sp_xmalloc(sizeof(int) * (size_t)fn->nblocks);
  int *way = sp_xmalloc(sizeof(int) * (size_t)fn->nblocks);
  enum { UNKNOWN = -2, ON_THE_WAY = -3 };
  for (int b = 0; b < fn->nblocks; b++) last[b] = lir_leads_on(fn, b) ? UNKNOWN : -1;
  for (int b = 0; b < fn->nblocks; b++) {
    int n = 0, at = b;
    while (last[at] == UNKNOWN) {
      last[at] = ON_THE_WAY;
      way[n++] = at;
      at = fn->blocks[at].term.edge.target;
    }
    if (!n) continue;
    int end = last[at] >= 0 ? last[at] : way[n - 1];
    while (n) last[way[--n]] = end;
  }
  free(way);
  return last;
}

/* `jump b(v)` to an empty block that only returns becomes that return directly. */
static void lir_fold_return(const LirFunc *fn, LirTerm *term) {
  if (term->kind != LIR_JUMP) return;
  const LirBlock *to = &fn->blocks[term->edge.target];
  if (to->nsteps || (to->term.kind != LIR_RETURN && to->term.kind != LIR_RETURN_VOID)) return;
  int value = to->term.value, i = value - to->first_param;
  if (value >= 0 && i >= 0 && i < to->nparams) value = lir_edge_args(fn, &term->edge)[i];
  *term = (LirTerm){ .kind = to->term.kind, .value = value, .node = to->term.node };
}

static void lir_reorder(LirFunc *fn) {
  int n;
  int *order = lir_block_order(fn, &n);
  int *moved = sp_xmalloc(sizeof(int) * (size_t)fn->nblocks);
  LirBlock *blocks = sp_xmalloc(sizeof(LirBlock) * (size_t)n);
  for (int b = 0; b < fn->nblocks; b++) moved[b] = -1;
  for (int i = 0; i < n; i++) { moved[order[i]] = i; blocks[i] = fn->blocks[order[i]]; }
  for (int b = 0; b < fn->nblocks; b++) if (moved[b] < 0) free(fn->blocks[b].steps);
  for (int i = 0; i < n; i++) {
    LirTerm *term = &blocks[i].term;
    if (term->kind == LIR_JUMP || term->kind == LIR_BRANCH) term->edge.target = moved[term->edge.target];
    if (term->kind == LIR_BRANCH) term->other.target = moved[term->other.target];
  }
  free(fn->blocks); free(order); free(moved);
  fn->blocks = blocks;
  fn->nblocks = fn->cap_blocks = n;
}

void lir_simplify(LirFunc *fn) {
  int *last = lir_find_lasts(fn);
  for (int b = 0; b < fn->nblocks; b++) {
    LirTerm *term = &fn->blocks[b].term;
    if (term->kind != LIR_JUMP && term->kind != LIR_BRANCH) continue;
    if (last[term->edge.target] >= 0) term->edge = fn->blocks[last[term->edge.target]].term.edge;
    if (term->kind == LIR_BRANCH && last[term->other.target] >= 0) term->other = fn->blocks[last[term->other.target]].term.edge;
  }
  free(last);
  /* Walk backward in RPO so a nested join whose jump folded to a return lets
     its predecessors fold directly into that return too. */
  int n, *order = lir_block_order(fn, &n);
  while (n) lir_fold_return(fn, &fn->blocks[order[--n]].term);
  free(order);
  lir_reorder(fn);
}
