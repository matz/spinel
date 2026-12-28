/* tools/lir_unit_test.c -- standalone compiler-free unit tests for LIR (#20000).
 *
 * Links ONLY against lir.o (+ lir_plan.o + lir_emit.o as added) + sp_buf.o +
 * sp_xalloc.o — zero types.o, builtin_ops.o, analyze*.o, or codegen*.o.
 * Every check asserts an exact error message or exact output.
 */
#include "lir.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int nchecks, nfailed; } LirTally;

static void lir_expect(LirTally *t, const char *what, const char *got, const char *want) {
  t->nchecks++;
  if (!got) got = "(nothing)";
  if (!want) want = "(nothing)";
  if (!strcmp(got, want)) return;
  t->nfailed++;
  fprintf(stderr, "lir: %s\n--- expected\n%s\n--- got\n%s\n", what, want, got);
}

static void lir_expect_int(LirTally *t, const char *what, int got, int want) {
  char g[32], w[32];
  snprintf(g, sizeof g, "%d", got);
  snprintf(w, sizeof w, "%d", want);
  lir_expect(t, what, g, w);
}

enum { POINTER = LIR_FIRST_POINTER, STRING };

static LirFunc *lir_new_method(void) {
  LirFunc *fn = lir_func_new("walk");
  lir_type_ptr(fn, "sp_Node *");
  lir_type_ptr(fn, "sp_String *");
  lir_set_ret_type(fn, POINTER);
  return fn;
}

/* Sample method exercising constants, locals, branches, loops, calls, polls,
   int_to_float, is_nil, binops, and unops. */
static LirFunc *lir_whole_method(void) {
  LirFunc *fn = lir_new_method();
  int n = lir_local(fn, LIR_INT, "lv_n", 1), node = lir_local(fn, POINTER, "lv_node", 1);
  int half = lir_local(fn, LIR_FLOAT, "lv_half", 0);
  int make = lir_callee(fn, "sp_make", POINTER, (int[]){ POINTER, STRING }, 2, 0);
  int note = lir_callee(fn, "sp_note", LIR_VOID, (int[]){ POINTER }, 1, 1);
  lir_block(fn, NULL, 0);
  lir_block(fn, (int[]){ LIR_INT, POINTER }, 2);
  for (int b = 2; b < 6; b++) lir_block(fn, NULL, 0);
  int i = lir_block_param(fn, 1, 0), kept = lir_block_param(fn, 1, 1);

  int zero = lir_const_int(fn, 0, 0, 1);
  lir_jump(fn, 0, 1, (int[]){ zero, lir_load(fn, 0, node, 1) }, 2);
  lir_branch(fn, 1, lir_binop(fn, 1, LIR_LT, NULL, i, lir_load(fn, 1, n, 2), 2), 2, 4, 2);
  lir_poll(fn, 2, "sp_poll()", 2);
  int next = lir_binop(fn, 2, LIR_ADD, "sp_int_add", i, lir_const_int(fn, 2, 1, 3), 3);
  lir_branch(fn, 2, lir_unop(fn, 2, LIR_NOT, NULL, lir_is_nil(fn, 2, kept, 4), 4), 3, 5, 4);
  int text = lir_const_str(fn, 3, STRING, "a\n\"", 3, 5);
  int made = lir_call(fn, 3, make, (int[]){ kept, text }, 2, 5);
  lir_call(fn, 3, note, &made, 1, 6);
  lir_jump(fn, 3, 1, (int[]){ next, made }, 2);
  int real = lir_int_to_float(fn, 4, i, 7);
  lir_store(fn, 4, half, lir_binop(fn, 4, LIR_MUL, NULL, real, lir_const_float(fn, 4, 0.5, 7), 7), 7);
  lir_return(fn, 4, kept, 8);
  lir_return(fn, 5, lir_const_nil(fn, 5, POINTER, 9), 9);
  return fn;
}

static const char *lir_misuse_builder(LirFunc *fn, int which) {
  int b = lir_block(fn, NULL, 0), v = lir_const_int(fn, b, 1, -1);
  switch (which) {
    case 0: lir_return_void(fn, b, -1); lir_poll(fn, b, "sp_poll()", -1); return "a step is put after the end of its block";
    case 1: lir_return_void(fn, b, -1); lir_return_void(fn, b, -1); return "a step is put after the end of its block";
    case 2: lir_poll(fn, b + 1, "sp_poll()", -1); return "a step is put in a block that does not exist";
    case 3: lir_local(fn, LIR_VOID, "lv_x", 0); return "a type is not one of the method's";
    case 4: lir_set_ret_type(fn, LIR_NO_TYPE); return "a type is not one of the method's";
    case 5: lir_block(fn, (int[]){ 99 }, 1); return "a type is not one of the method's";
    case 6: lir_callee(fn, "sp_f", LIR_INT, (int[]){ LIR_NO_TYPE }, 1, 0); return "a type is not one of the method's";
    case 7: lir_load(fn, b, 0, -1); return "a step names a local that does not exist";
    case 8: lir_call(fn, b, 0, NULL, 0, -1); return "a call names a function that does not exist";
    case 9: lir_binop(fn, b, LIR_ADD, "sp_int_add", v, -1, -1); return "a step is given an operand that is no value";
    case 10: lir_jump(fn, b, b, (int[]){ 99 }, 1); return "a step is given an operand that is no value";
    case 11: lir_ivar(fn, LIR_INT, LIR_INT, "iv_x"); return "an instance variable owner is not a pointer";
    case 12: lir_load_ivar(fn, b, 0, v, -1); return "a step names an instance variable that does not exist";
    case 13: lir_load_gvar(fn, b, 0, -1); return "a step names a global variable that does not exist";
    case 14: lir_type_ptr(fn, ""); return "a pointer type has no C name";
    case 15: lir_ivar(fn, lir_type_ptr(fn, "sp_Node *"), LIR_INT, ""); return "an instance variable has no field name";
    case 16: lir_gvar(fn, LIR_INT, "", NULL); return "a global variable has no C name";
    case 17: lir_binop(fn, b, LIR_NBINOPS, NULL, v, v, -1); return "an operator does not exist";
    case 18: lir_unop(fn, b, (LirUnop)99, NULL, v, -1); return "an operator does not exist";
    case 19: lir_local(fn, LIR_INT, "", 0); return "a local has no C name";
    case 20: lir_gvar(fn, LIR_INT, "gv_x", ""); return "a global variable has an empty defined flag";
    case 21: lir_callee(fn, "", LIR_VOID, NULL, 0, 0); return "a callee has no C name";
    case 22: lir_callee(fn, "sp_f", LIR_VOID, NULL, -1, 0); return "a callee has invalid parameters";
    case 23: lir_block(fn, NULL, -1); return "a block has invalid parameters";
    case 24: lir_jump(fn, b, b, NULL, -1); return "an operand list is invalid";
    case 25: lir_const_str(fn, b, lir_type_ptr(fn, "sp_String *"), NULL, 3, -1); return "a String literal has invalid bytes";
    case 26: lir_callee(fn, "sp_f", LIR_VOID, NULL, 1, 0); return "a callee has invalid parameters";
    case 27: lir_block(fn, NULL, 1); return "a block has invalid parameters";
    default: return NULL;
  }
}

static void lir_test_builder(LirTally *t) {
  LirFunc *fn = lir_whole_method();
  lir_expect(t, "whole method builder", fn->misuse, NULL);
  lir_func_free(fn);
  const char *want = "";
  for (int which = 0; want; which++) {
    fn = lir_func_new("misuse");
    want = lir_misuse_builder(fn, which);
    if (want) lir_expect(t, "misused builder", fn->misuse, want);
    lir_func_free(fn);
  }
}

static void lir_test_types_and_placing(LirTally *t) {
  LirFunc *fn = lir_new_method();
  lir_expect_int(t, "pointer dedup", lir_type_ptr(fn, "sp_Node *"), POINTER);
  lir_expect_int(t, "string dedup", lir_type_ptr(fn, "sp_String *"), STRING);
  lir_expect_int(t, "new pointer type", lir_type_ptr(fn, "sp_Leaf *"), STRING + 1);
  /* All four ivar and global ops must be marked LIR_STAYS. */
  lir_expect_int(t, "LIR_LOAD_IVAR stays",  (int)lir_op_info(LIR_LOAD_IVAR)->placing,  (int)LIR_STAYS);
  lir_expect_int(t, "LIR_STORE_IVAR stays", (int)lir_op_info(LIR_STORE_IVAR)->placing, (int)LIR_STAYS);
  lir_expect_int(t, "LIR_LOAD_GVAR stays",  (int)lir_op_info(LIR_LOAD_GVAR)->placing,  (int)LIR_STAYS);
  lir_expect_int(t, "LIR_STORE_GVAR stays", (int)lir_op_info(LIR_STORE_GVAR)->placing, (int)LIR_STAYS);
  lir_func_free(fn);
}

int main(void) {
  LirTally t = { 0, 0 };
  lir_test_builder(&t);
  lir_test_types_and_placing(&t);
  printf("lir-unit-test: %d checks, %d failed\n", t.nchecks, t.nfailed);
  return t.nfailed ? 1 : 0;
}
