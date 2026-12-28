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

