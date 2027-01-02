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

static void lir_change_operand(LirFunc *fn, int block, int at, int i, int value) {
  fn->operands[fn->blocks[block].steps[at].first + i] = value;
}

enum { V_I, V_KEPT, V_ZERO, V_NODE, V_N, V_LESS, V_ONE, V_NEXT, V_ISNIL, V_NOTNIL, V_TEXT, V_MADE, V_REAL, V_HALF, V_PRODUCT, V_NIL };

static const char *lir_break_structure(LirFunc *fn, int which) {
  LirBlock *bb = fn->blocks;
  switch (which) {
    case 0: fn->nblocks = 0; return "a method has no block";
    case 1: bb[0].nparams = 1; return "the first block has parameters";
    case 2: bb[4].term.kind = LIR_OPEN; return "a block has no end";
    case 3: bb[3].steps[2].u.callee = 2; return "a call names a function that does not exist";
    case 4: bb[4].steps[3].u.local = 3; return "a step names a local that does not exist";
    case 5: bb[3].steps[1].noperands = 1; return "a call has not one argument for each parameter";
    case 6: bb[2].steps[2].noperands = 1; return "a step has the wrong number of operands";
    case 7: bb[2].steps[2].first = fn->noperands - 1; return "a step has the wrong number of operands";
    case 8: lir_change_operand(fn, 2, 2, 1, 99); return "a step reads a value that does not exist";
    case 9: bb[2].steps[2].value = -1; return "a step with a value defines none";
    case 10: bb[4].steps[3].value = V_PRODUCT; return "a step without a value defines one";
    case 11: bb[2].steps[2].value = 99; return "a step defines a value that does not exist";
    case 12: bb[2].steps[2].value = V_ONE; return "a value is defined twice";
    case 13: bb[2].steps[2].value = V_KEPT; return "a value is defined twice";
    case 14: bb[4].term.value = -1; return "a block's end reads a value that does not exist";
    case 15: bb[0].term.edge.target = 6; return "an edge leads to a block that does not exist";
    case 16: bb[3].term.edge.target = 0; return "an edge leads back to the first block";
    case 17: bb[0].term.edge.nargs = 1; return "an edge has not one argument for each parameter";
    case 18: fn->operands[bb[0].term.edge.first] = 99; return "an edge passes a value that does not exist";
    case 19: bb[1].first_param = 99; return "a block has a parameter that does not exist";
    case 20: bb[2].steps[0].text = NULL; return "a safe point has no text";
    case 21: bb[2].steps[2].op = LIR_NOPS; return "a step has an unknown kind";
    case 22: bb[2].steps[2].u.binop = LIR_NBINOPS; return "an operator does not exist";
    case 23: bb[2].steps[4].u.unop = (LirUnop)99; return "an operator does not exist";
    case 24: bb[2].first_param = bb[1].first_param; bb[2].nparams = 1; return "a value is defined twice";
    case 25: fn->ntypes = 2; return "a method is missing its scalar types";
    case 26: fn->types[POINTER].c_name = ""; return "a type has no C name";
    case 27: fn->ret = 99; return "a method has an invalid return type";
    case 28: fn->value_types[V_ZERO] = 99; return "a value has an invalid type";
    case 29: fn->locals[0].type = 99; return "a local has an invalid type";
    case 30: fn->locals[0].c_name = ""; return "a local has no C name";
    case 31: fn->callees[0].c_name = ""; return "a callee has no C name";
    case 32: fn->callees[0].ret = 99; return "a callee has an invalid return type";
    case 33: fn->callees[0].nparams = 999; return "a callee has invalid parameters";
    case 34: fn->operands[fn->callees[0].first_param] = 99; return "a callee parameter has an invalid type";
    case 35: bb[3].steps[0].u.str.bytes = NULL; return "a String literal has invalid bytes";
    case 36: bb[4].term.kind = (LirTermKind)99; return "a block has an unknown end";
    case 37: bb[0].term.value = V_ZERO; return "a block's end reads an unexpected value";
    default: return NULL;
  }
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

static void lir_test_structure(LirTally *t) {
  LirFunc *fn = lir_whole_method();
  lir_expect(t, "whole method structure", lir_verify_structure(fn), NULL);
  lir_func_free(fn);
  const char *want = "";
  for (int which = 0; want; which++) {
    fn = lir_whole_method();
    want = lir_break_structure(fn, which);
    if (want) lir_expect(t, "broken structure", lir_verify_structure(fn), want);
    lir_func_free(fn);
  }
  want = "";
  for (int which = 0; want; which++) {
    fn = lir_func_new("misuse");
    want = lir_misuse_builder(fn, which);
    if (want) lir_expect(t, "misused builder", lir_verify_structure(fn), want);
    lir_func_free(fn);
  }
  /* Structure verifier checks for corrupted ivar/gvar descriptors and indices. */
  static const char *const ivg_msgs[] = {
    "a step names an instance variable that does not exist",
    "a step names an instance variable that does not exist",
    "a step names a global variable that does not exist",
    "a step names a global variable that does not exist",
    "an instance variable owner is not a pointer",
    "an instance variable has an invalid type",
    "an instance variable has no field name",
    "a global variable has an invalid type",
    "a global variable has no C name",
    "a global variable has an empty defined flag",
  };
  for (int which = 0; which < 10; which++) {
    fn = lir_new_method();
    int self_loc = lir_local(fn, POINTER, "self", 1);
    int iv = lir_ivar(fn, POINTER, POINTER, "iv_x");
    int gv = lir_gvar(fn, POINTER, "gv_x", "gvdef_x");
    lir_block(fn, NULL, 0);
    int s = lir_load(fn, 0, self_loc, -1);
    int v = lir_load_ivar(fn, 0, iv, s, -1);
    lir_store_ivar(fn, 0, iv, s, v, -1);
    int g = lir_load_gvar(fn, 0, gv, -1);
    lir_store_gvar(fn, 0, gv, g, -1);
    lir_return(fn, 0, v, -1);
    switch (which) {
      case 0: fn->blocks[0].steps[1].u.ivar = 99; break;
      case 1: fn->blocks[0].steps[2].u.ivar = -1; break;
      case 2: fn->blocks[0].steps[3].u.gvar = 99; break;
      case 3: fn->blocks[0].steps[4].u.gvar = -1; break;
      case 4: fn->ivars[0].owner_type = LIR_INT; break;
      case 5: fn->ivars[0].type = 99; break;
      case 6: fn->ivars[0].field_name = ""; break;
      case 7: fn->gvars[0].type = 99; break;
      case 8: fn->gvars[0].c_name = ""; break;
      case 9: fn->gvars[0].def_flag = ""; break;
    }
    lir_expect(t, "corrupted ivar/gvar", lir_verify_structure(fn), ivg_msgs[which]);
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

static const char *lir_break_method(LirFunc *fn, int which) {
  LirBlock *bb = fn->blocks;
  switch (which) {
    case 0: bb[2].term.other.target = 4; return "a block is never reached";
    case 1: bb[5].nsteps = 0; return "a value is read that nothing defines";
    case 2: lir_change_operand(fn, 4, 0, 0, V_PRODUCT); return "a value is read where it may not have been computed";
    case 3: lir_change_operand(fn, 4, 0, 0, V_NEXT); return "a value is read where it may not have been computed";
    case 4: lir_change_operand(fn, 4, 0, 0, V_MADE); return "a value is read where it may not have been computed";
    case 5: bb[4].term.value = V_MADE; return "a value is read where it may not have been computed";
    case 6: fn->operands[bb[0].term.edge.first] = V_NEXT; return "a value is read where it may not have been computed";
    case 7: fn->value_types[V_ZERO] = LIR_FLOAT; return "a step's value has another type than its kind gives";
    case 8: fn->value_types[V_NIL] = LIR_INT; return "nil has a type that holds none";
    case 9: fn->value_types[V_TEXT] = LIR_INT; return "a String literal has a type that holds no pointer";
    case 10: lir_change_operand(fn, 4, 3, 0, V_I); return "a store's value has another type than its local";
    case 11: lir_change_operand(fn, 2, 2, 1, V_KEPT); return "an operator's operands have different types";
    case 12: bb[2].steps[2].u.binop = LIR_LT; bb[2].steps[2].c_fn = NULL;
             lir_change_operand(fn, 2, 2, 0, V_LESS); lir_change_operand(fn, 2, 2, 1, V_LESS);
             return "an operator does not take its operands' type";
    case 13: bb[2].steps[2].c_fn = NULL; return "an Integer arithmetic step has no runtime function";
    case 14: bb[1].steps[1].c_fn = "sp_cmp"; return "a comparison step takes no runtime function";
    case 15: bb[2].steps[4].c_fn = "sp_not"; return "a boolean not step takes no runtime function";
    case 16: lir_change_operand(fn, 2, 4, 0, V_I); return "an operator does not take its operands' type";
    case 17: lir_change_operand(fn, 4, 0, 0, V_KEPT); return "a conversion to Float is given no Integer";
    case 18: lir_change_operand(fn, 2, 3, 0, V_I); return "a nil test is given a type that holds none";
    case 19: lir_change_operand(fn, 3, 1, 1, V_KEPT); return "a call passes an argument of another type than its parameter";
    case 20: fn->value_types[V_MADE] = STRING; return "a call's value has another type than its function returns";
    case 21: bb[1].term.value = V_I; return "a branch's condition is not true or false";
    case 22: fn->ret = LIR_VOID; return "a method without a value returns one";
    case 23: bb[4].term.value = V_I; return "a method returns a value of another type than its own";
    case 24: bb[4].term.kind = LIR_RETURN_VOID; bb[4].term.value = -1; return "a method with a value returns none";
    case 25: fn->operands[bb[0].term.edge.first] = V_NODE; return "an edge passes an argument of another type than its parameter";
    case 26: fn->cannot_collect = 1; return "a method that cannot collect has a collecting step";
    case 27: bb[0].steps[0].text = "bad"; return "a step that takes no text has one";
    case 28: bb[0].steps[0].c_fn = "sp_bad"; return "a step takes no runtime function";
    case 29: bb[4].steps[2].c_fn = "sp_fmul"; return "a Float arithmetic step takes no runtime function";
    case 30: bb[3].steps[0].text = ""; return "a step has empty text";
    default: return NULL;
  }
}

static void lir_test_verify(LirTally *t) {
  LirFunc *fn = lir_whole_method();
  lir_expect(t, "whole method verify", lir_verify(fn), NULL);
  lir_func_free(fn);
  const char *want = "";
  for (int which = 0; want; which++) {
    fn = lir_whole_method();
    want = lir_break_method(fn, which);
    if (want) lir_expect(t, "broken method verify", lir_verify(fn), want);
    lir_func_free(fn);
  }

  /* Verify missing c_fn on Integer negation and Float modulo, plus ivar/gvar type checks. */
  fn = lir_func_new("arith_cfn");
  lir_set_ret_type(fn, LIR_INT);
  lir_block(fn, NULL, 0);
  int neg = lir_unop(fn, 0, LIR_NEG, NULL, lir_const_int(fn, 0, 5, -1), -1);
  lir_return(fn, 0, neg, -1);
  lir_expect(t, "int neg without c_fn", lir_verify(fn), "an Integer negation step has no runtime function");
  lir_func_free(fn);

  fn = lir_func_new("fneg_cfn");
  lir_set_ret_type(fn, LIR_FLOAT);
  lir_block(fn, NULL, 0);
  int fneg = lir_unop(fn, 0, LIR_NEG, "sp_fneg", lir_const_float(fn, 0, 5.0, -1), -1);
  lir_return(fn, 0, fneg, -1);
  lir_expect(t, "float neg with c_fn", lir_verify(fn), "a Float negation step takes no runtime function");
  lir_func_free(fn);

  fn = lir_func_new("fmod_cfn");
  lir_set_ret_type(fn, LIR_FLOAT);
  lir_block(fn, NULL, 0);
  int fm = lir_binop(fn, 0, LIR_MOD, NULL, lir_const_float(fn, 0, 5.0, -1), lir_const_float(fn, 0, 2.0, -1), -1);
  lir_return(fn, 0, fm, -1);
  lir_expect(t, "float mod without c_fn", lir_verify(fn), "a Float modulo step has no runtime function");
  lir_func_free(fn);

  /* Ivar / gvar valid + mismatched types + cannot_collect on pure method. */
  fn = lir_new_method();
  lir_set_cannot_collect(fn, 1);
  int self_loc = lir_local(fn, POINTER, "self", 1);
  int iv_nxt = lir_ivar(fn, POINTER, POINTER, "iv_nxt");
  int gv_top = lir_gvar(fn, POINTER, "gv_top", "gvdef_top");
  int pure_fn = lir_callee(fn, "sp_pure", LIR_VOID, (int[]){ POINTER }, 1, 1);
  lir_block(fn, NULL, 0);
  int s = lir_load(fn, 0, self_loc, -1);
  int old = lir_load_ivar(fn, 0, iv_nxt, s, -1);
  int g = lir_load_gvar(fn, 0, gv_top, -1);
  lir_store_ivar(fn, 0, iv_nxt, s, g, -1);
  lir_store_gvar(fn, 0, gv_top, old, -1);
  lir_call(fn, 0, pure_fn, &old, 1, -1);
  lir_return(fn, 0, old, -1);
  lir_expect(t, "valid ivar/gvar cannot_collect method", lir_verify(fn), NULL);
  lir_func_free(fn);

  fn = lir_new_method();
  int str_loc = lir_local(fn, STRING, "lv_s", 1);
  int iv2 = lir_ivar(fn, POINTER, LIR_INT, "iv_v");
  lir_block(fn, NULL, 0);
  int sv = lir_load(fn, 0, str_loc, -1);
  lir_load_ivar(fn, 0, iv2, sv, -1);
  lir_return(fn, 0, lir_const_nil(fn, 0, POINTER, -1), -1);
  lir_expect(t, "ivar load wrong receiver type", lir_verify(fn), "an instance variable load has a receiver of another type");
  lir_func_free(fn);

  fn = lir_new_method();
  str_loc = lir_local(fn, STRING, "lv_s", 1);
  iv2 = lir_ivar(fn, POINTER, LIR_INT, "iv_v");
  lir_block(fn, NULL, 0);
  lir_store_ivar(fn, 0, iv2, lir_load(fn, 0, str_loc, -1), lir_const_int(fn, 0, 1, -1), -1);
  lir_return(fn, 0, lir_const_nil(fn, 0, POINTER, -1), -1);
  lir_expect(t, "ivar store wrong receiver type", lir_verify(fn), "an instance variable store has a receiver of another type");
  lir_func_free(fn);

  fn = lir_new_method();
  int self2 = lir_local(fn, POINTER, "self", 1);
  iv2 = lir_ivar(fn, POINTER, LIR_INT, "iv_v");
  lir_block(fn, NULL, 0);
  lir_store_ivar(fn, 0, iv2, lir_load(fn, 0, self2, -1), lir_const_bool(fn, 0, 1, -1), -1);
  lir_return(fn, 0, lir_const_nil(fn, 0, POINTER, -1), -1);
  lir_expect(t, "ivar store wrong value type", lir_verify(fn), "an instance variable store's value has another type than its field");
  lir_func_free(fn);

  fn = lir_new_method();
  int gv2 = lir_gvar(fn, LIR_INT, "gv_n", NULL);
  lir_block(fn, NULL, 0);
  lir_store_gvar(fn, 0, gv2, lir_const_bool(fn, 0, 1, -1), -1);
  lir_return(fn, 0, lir_const_nil(fn, 0, POINTER, -1), -1);
  lir_expect(t, "gvar store wrong value type", lir_verify(fn), "a global variable store's value has another type than its global");
  lir_func_free(fn);
}

/* Two-entry irreducible loop: dominator convergence sanity check. */
static void lir_test_two_entries(LirTally *t) {
  LirFunc *fn = lir_func_new("two");
  int flag = lir_local(fn, LIR_BOOL, "lv_flag", 1);
  for (int b = 0; b < 4; b++) lir_block(fn, NULL, 0);
  lir_branch(fn, 0, lir_load(fn, 0, flag, -1), 1, 2, -1);
  int one = lir_const_int(fn, 1, 1, -1);
  lir_branch(fn, 1, lir_load(fn, 1, flag, -1), 2, 3, -1);
  lir_branch(fn, 2, lir_load(fn, 2, flag, -1), 1, 3, -1);
  lir_return(fn, 3, one, -1);
  lir_set_ret_type(fn, LIR_INT);
  lir_expect(t, "two-entry loop non-dominating def", lir_verify(fn), "a value is read where it may not have been computed");
  lir_func_free(fn);
}

/* CFG simplification: jump threading, return folding, dead block removal,
   nested joins, empty rings, and loop-first RPO ordering. */
static void lir_test_simplify(LirTally *t) {
  /* 1. Thread empty forwarding blocks, fold bare return block, drop dead block. */
  LirFunc *fn = lir_func_new("join");
  lir_set_ret_type(fn, LIR_INT);
  int flag = lir_local(fn, LIR_BOOL, "lv_flag", 1);
  for (int b = 0; b < 5; b++) lir_block(fn, NULL, 0);
  int join = lir_block(fn, (int[]){ LIR_INT }, 1);
  int out = lir_block(fn, (int[]){ LIR_INT }, 1);
  int one = lir_const_int(fn, 0, 1, -1), two = lir_const_int(fn, 0, 2, -1);
  lir_branch(fn, 0, lir_load(fn, 0, flag, -1), 1, 2, -1);
  lir_jump(fn, 1, 3, NULL, 0);
  lir_jump(fn, 2, join, &two, 1);
  lir_jump(fn, 3, join, &one, 1);
  lir_return(fn, 4, one, -1); /* unreachable */
  int joined = lir_block_param(fn, join, 0);
  int sum = lir_binop(fn, join, LIR_ADD, "sp_int_add", joined, joined, -1);
  lir_jump(fn, join, out, &sum, 1);
  lir_return(fn, out, lir_block_param(fn, out, 0), -1);
  lir_simplify(fn);
  lir_expect(t, "threading verify", lir_verify(fn), NULL);
  lir_expect_int(t, "threading nblocks", fn->nblocks, 2);
  lir_expect_int(t, "threading edge target", fn->blocks[0].term.edge.target, 1);
  lir_expect_int(t, "threading other target", fn->blocks[0].term.other.target, 1);
  lir_expect_int(t, "threading edge arg", lir_edge_args(fn, &fn->blocks[0].term.edge)[0], one);
  lir_expect_int(t, "threading other arg", lir_edge_args(fn, &fn->blocks[0].term.other)[0], two);
  lir_expect_int(t, "threading folded ret kind", (int)fn->blocks[1].term.kind, (int)LIR_RETURN);
  lir_expect_int(t, "threading folded ret val", fn->blocks[1].term.value, sum);
  lir_func_free(fn);

  /* 2. Nested joins feeding a return fold all the way back to both arms. */
  fn = lir_func_new("nested");
  lir_set_ret_type(fn, LIR_INT);
  flag = lir_local(fn, LIR_BOOL, "lv_flag", 1);
  for (int b = 0; b < 3; b++) lir_block(fn, NULL, 0);
  int inner = lir_block(fn, (int[]){ LIR_INT }, 1), outer = lir_block(fn, (int[]){ LIR_INT }, 1);
  one = lir_const_int(fn, 0, 1, -1); two = lir_const_int(fn, 0, 2, -1);
  lir_branch(fn, 0, lir_load(fn, 0, flag, -1), 1, 2, -1);
  lir_poll(fn, 1, "sp_poll()", -1);
  lir_jump(fn, 1, inner, &one, 1);
  lir_poll(fn, 2, "sp_poll()", -1);
  lir_jump(fn, 2, inner, &two, 1);
  joined = lir_block_param(fn, inner, 0);
  lir_jump(fn, inner, outer, &joined, 1);
  lir_return(fn, outer, lir_block_param(fn, outer, 0), -1);
  lir_simplify(fn);
  lir_expect(t, "nested joins verify", lir_verify(fn), NULL);
  lir_expect_int(t, "nested joins nblocks", fn->nblocks, 3);
  lir_expect_int(t, "nested joins b1 ret", (int)fn->blocks[1].term.kind, (int)LIR_RETURN);
  lir_expect_int(t, "nested joins b1 val", fn->blocks[1].term.value, one);
  lir_expect_int(t, "nested joins b2 ret", (int)fn->blocks[2].term.kind, (int)LIR_RETURN);
  lir_expect_int(t, "nested joins b2 val", fn->blocks[2].term.value, two);
  lir_func_free(fn);

  /* 3. Empty endless ring collapses to one self-looping block. */
  fn = lir_func_new("ring");
  for (int b = 0; b < 4; b++) lir_block(fn, NULL, 0);
  for (int b = 0; b < 4; b++) lir_jump(fn, b, b == 3 ? 1 : b + 1, NULL, 0);
  lir_simplify(fn);
  lir_expect(t, "empty ring verify", lir_verify(fn), NULL);
  lir_expect_int(t, "empty ring nblocks", fn->nblocks, 2);
  lir_expect_int(t, "empty ring b0->b1", fn->blocks[0].term.edge.target, 1);
  lir_expect_int(t, "empty ring b1->b1", fn->blocks[1].term.edge.target, 1);
  lir_func_free(fn);

  /* 4. Loop body (true edge) is ordered ahead of exit (false edge). */
  fn = lir_func_new("order");
  for (int b = 0; b < 4; b++) lir_block(fn, NULL, 0);
  int truth = lir_const_bool(fn, 0, 1, -1);
  lir_jump(fn, 0, 1, NULL, 0);
  lir_branch(fn, 1, truth, 3, 2, -1);
  lir_poll(fn, 2, "sp_after()", -1);
  lir_return_void(fn, 2, -1);
  lir_poll(fn, 3, "sp_poll()", -1);
  lir_jump(fn, 3, 1, NULL, 0);
  lir_simplify(fn);
  lir_expect(t, "order verify", lir_verify(fn), NULL);
  lir_expect_int(t, "order nblocks", fn->nblocks, 4);
  lir_expect_int(t, "order true->b2", fn->blocks[1].term.edge.target, 2);
  lir_expect_int(t, "order false->b3", fn->blocks[1].term.other.target, 3);
  lir_expect_int(t, "order b2 jumps back to b1", fn->blocks[2].term.edge.target, 1);
  lir_expect_int(t, "order b3 returns", (int)fn->blocks[3].term.kind, (int)LIR_RETURN_VOID);
  lir_func_free(fn);
}

static LirFunc *lir_pair_method(void) {
  LirFunc *fn = lir_new_method();
  int n = lir_local(fn, LIR_INT, "lv_n", 1), k = lir_local(fn, LIR_INT, "lv_k", 0);
  int make = lir_callee(fn, "sp_make", POINTER, (int[]){ LIR_INT }, 1, 0);
  int pick = lir_callee(fn, "sp_pick", POINTER, (int[]){ POINTER, POINTER }, 2, 0);
  int mark = lir_callee(fn, "sp_mark", LIR_VOID, (int[]){ LIR_BOOL, LIR_INT }, 2, 1);
  for (int b = 0; b < 3; b++) lir_block(fn, NULL, 0);
  int first = lir_load(fn, 0, n, -1), a = lir_call(fn, 0, make, &first, 1, -1);
  int x = lir_load(fn, 0, k, -1), again = lir_load(fn, 0, n, -1);
  int m = lir_binop(fn, 0, LIR_ADD, "sp_int_add", again, lir_const_int(fn, 0, 1, -1), -1);
  lir_store(fn, 0, k, m, -1);
  int b = lir_call(fn, 0, make, &m, 1, -1), r = lir_call(fn, 0, pick, (int[]){ a, b }, 2, -1);
  int less = lir_binop(fn, 0, LIR_LT, NULL, x, m, -1);
  lir_branch(fn, 0, less, 1, 2, -1);
  lir_return(fn, 1, r, -1);
  lir_call(fn, 2, mark, (int[]){ less, m }, 2, -1);
  lir_return(fn, 2, a, -1);
  return fn;
}

enum { P_FIRST, P_A, P_X, P_AGAIN, P_ONE, P_M, P_B, P_R, P_LESS };

static const char *lir_break_loop_plan(LirPlan *plan, int which) {
  switch (which) {
    case 0: plan->place[V_NODE] = LIR_INLINE; return "an edge's argument is computed while parameters are written";
    case 1: plan->frame[0] = 99; return "the frame names a C local that does not exist";
    case 2: plan->frame[0] = 0; return "the frame names a C local that holds no pointer";
    case 3: plan->nframe = 0; return "a pointer is read after a collection it was not in the frame for";
    case 4: plan->place[V_MADE] = LIR_INLINE; return "a step with an effect is moved into its reader";
    case 5: plan->place[V_KEPT] = LIR_INLINE; return "a block's parameter has no place of its own";
    case 6: plan->home[V_KEPT] = plan->home[V_NODE]; return "a block's parameter shares its C local";
    case 7: plan->home[V_MADE] = -1; return "a kept value has no C local";
    case 8: plan->home[V_MADE] = plan->home[V_NEXT]; return "a C local has another type than a value it holds";
    case 9: plan->place[V_NEXT] = LIR_UNREAD; return "a value is read that is kept nowhere";
    case 10: plan->frame_block = 9; return "the frame is set up in a block that does not exist";
    case 11: plan->frame_block = 1; return "the frame is set up in a loop";
    case 12: plan->place[V_ZERO] = 99; return "a value has an unknown place";
    default: return NULL;
  }
}

static const char *lir_break_pair_plan(LirFunc *fn, LirPlan *plan, int which) {
  switch (which) {
    case 0: plan->frame[1] = plan->frame[0]; return "the frame names a C local twice";
    case 1: plan->nframe = 1; return "a pointer handed to a call that may collect is not in the frame";
    case 2: plan->frame[0] = plan->frame[1]; plan->nframe = 1; return "a pointer is read after a collection it was not in the frame for";
    case 3: plan->home[P_B] = plan->home[P_A]; return "a C local is written again before its value is read";
    case 4: plan->home[P_R] = plan->home[P_A]; return "a value read in another block shares its C local";
    case 5: plan->place[P_X] = LIR_INLINE; return "a local is read after a store its step came before";
    case 6: plan->place[P_LESS] = LIR_INLINE; return "a value is computed in another block than its step's";
    case 7: lir_change_operand(fn, 0, 5, 1, P_AGAIN); return "a value is computed twice";
    default: return NULL;
  }
}

/* Planner & independent GC root checker tests: pair, whole loop, loop param root,
   cold/late frame_block placement, nesting limit, ivar-read ordering across a call,
   and every broken-plan negative check. */
static void lir_test_plan_and_roots(LirTally *t) {
  /* 1. Pair method: a & b rooted; x kept before store; r not rooted. */
  LirFunc *fn = lir_pair_method();
  lir_expect(t, "pair verify", lir_verify(fn), NULL);
  LirPlan *plan = lir_plan(fn);
  lir_expect(t, "pair check_plan", lir_check_plan(fn, plan), NULL);
  lir_expect_int(t, "pair nframe", plan->nframe, 2);
  lir_expect_int(t, "pair frame_block", plan->frame_block, 0);
  lir_expect_int(t, "pair x held", (int)plan->place[P_X], (int)LIR_HELD);
  lir_plan_free(plan);
  lir_func_free(fn);

  /* 2. Whole loop method: only kept block param rooted. */
  fn = lir_whole_method();
  lir_expect(t, "whole verify", lir_verify(fn), NULL);
  plan = lir_plan(fn);
  lir_expect(t, "whole check_plan", lir_check_plan(fn, plan), NULL);
  lir_expect_int(t, "whole nframe", plan->nframe, 1);
  lir_plan_free(plan);
  lir_func_free(fn);

  /* 3. Parameter read after loop: rooted iff loop collects. */
  for (int polls = 0; polls < 2; polls++) {
    fn = lir_new_method();
    int node = lir_local(fn, POINTER, "lv_node", 1), flag = lir_local(fn, LIR_BOOL, "lv_flag", 1);
    int spin = lir_callee(fn, "sp_spin", LIR_VOID, NULL, 0, 1);
    for (int b = 0; b < 4; b++) lir_block(fn, NULL, 0);
    lir_jump(fn, 0, 1, NULL, 0);
    lir_branch(fn, 1, lir_load(fn, 1, flag, -1), 2, 3, -1);
    if (polls) lir_poll(fn, 2, "sp_poll()", -1);
    else lir_call(fn, 2, spin, NULL, 0, -1);
    lir_jump(fn, 2, 1, NULL, 0);
    lir_return(fn, 3, lir_load(fn, 3, node, -1), -1);
    lir_expect(t, "loop root verify", lir_verify(fn), NULL);
    plan = lir_plan(fn);
    lir_expect(t, "loop root check_plan", lir_check_plan(fn, plan), NULL);
    lir_expect_int(t, "loop root nframe", plan->nframe, polls ? 1 : 0);
    plan->nframe = 0;
    lir_expect(t, "loop root dropped", lir_check_plan(fn, plan),
               polls ? "a pointer is read after a collection it was not in the frame for" : NULL);
    lir_plan_free(plan);
    lir_func_free(fn);
  }

  /* 4. Cold frame placed in cold branch ahead of its loop, not at entry.
        Also tests writing a framed local before the frame is set up, and
        framing a parameter after an entry collection. */
  for (int early = 0; early < 2; early++) {
    fn = lir_new_method();
    int node = lir_local(fn, POINTER, "lv_node", 1), flag = lir_local(fn, LIR_BOOL, "lv_flag", 1);
    int make = lir_callee(fn, "sp_make", POINTER, (int[]){ LIR_INT }, 1, 0);
    int pick = lir_callee(fn, "sp_pick", POINTER, (int[]){ POINTER, POINTER }, 2, 0);
    for (int b = 0; b < 5; b++) lir_block(fn, NULL, 0);
    if (early) lir_poll(fn, 0, "sp_poll()", -1);
    lir_branch(fn, 0, lir_load(fn, 0, flag, -1), 1, 4, -1);
    lir_jump(fn, 1, 2, NULL, 0);
    lir_branch(fn, 2, lir_load(fn, 2, flag, -1), 3, 4, -1);
    int one = lir_const_int(fn, 3, 1, -1);
    int a = lir_call(fn, 3, make, &one, 1, -1), b = lir_call(fn, 3, make, &one, 1, -1);
    lir_call(fn, 3, pick, (int[]){ a, b }, 2, -1);
    lir_jump(fn, 3, 2, NULL, 0);
    if (early) lir_return(fn, 4, lir_load(fn, 4, node, -1), -1);
    else lir_return(fn, 4, lir_const_nil(fn, 4, POINTER, -1), -1);
    lir_expect(t, "cold frame verify", lir_verify(fn), NULL);
    plan = lir_plan(fn);
    lir_expect(t, "cold frame check_plan", lir_check_plan(fn, plan), NULL);
    lir_expect_int(t, "cold frame_block", plan->frame_block, early ? 0 : 1);
    plan->frame_block = 3;
    lir_expect(t, "cold frame in loop rejected", lir_check_plan(fn, plan), "the frame is set up in a loop");
    plan->frame_block = 4;
    lir_expect(t, "frame set up after write rejected", lir_check_plan(fn, plan),
               "a C local the frame names is written before it is set up");
    plan->frame_block = 5;
    lir_expect(t, "frame set up nowhere rejected", lir_check_plan(fn, plan),
               "the frame is set up in a block that does not exist");
    if (early) {
      plan->frame_block = 1;
      lir_expect(t, "param framed after collection rejected", lir_check_plan(fn, plan),
                 "the frame names a parameter after a collection");
    }
    lir_plan_free(plan);
    lir_func_free(fn);
  }

  /* 5. Late frame after entry collection: step value, block parameter (also
        tests rejecting a frame that clears its own block's parameter), and a
        local cleared by the frame. */
  for (int form = 0; form < 3; form++) {
    fn = lir_new_method();
    int flag = lir_local(fn, LIR_BOOL, "lv_flag", 1), loc = lir_local(fn, POINTER, "lv_loc", 0);
    int make = lir_callee(fn, "sp_make", POINTER, (int[]){ LIR_INT }, 1, 0);
    for (int b = 0; b < 4; b++) lir_block(fn, NULL, 0);
    int one = lir_const_int(fn, 0, 1, -1);
    lir_call(fn, 0, make, &one, 1, -1);
    lir_branch(fn, 0, lir_load(fn, 0, flag, -1), 1, 3, -1);
    int at = 1, kept = -1;
    one = lir_const_int(fn, 1, 1, -1);
    if (form == 2) kept = lir_load(fn, 1, loc, -1);
    else kept = lir_call(fn, 1, make, &one, 1, -1);
    if (form == 1) {
      int type = POINTER;
      at = lir_block(fn, &type, 1);
      lir_jump(fn, 1, at, &kept, 1);
      kept = lir_block_param(fn, at, 0);
      one = lir_const_int(fn, at, 1, -1);
    }
    int again = lir_call(fn, at, make, &one, 1, -1);
    if (form == 2) lir_store(fn, at, loc, again, -1);
    lir_branch(fn, at, lir_load(fn, at, flag, -1), 2, 3, -1);
    lir_return(fn, 2, kept, -1);
    lir_return(fn, 3, lir_const_nil(fn, 3, POINTER, -1), -1);
    lir_expect(t, "late frame verify", lir_verify(fn), NULL);
    plan = lir_plan(fn);
    lir_expect(t, "late frame check_plan", lir_check_plan(fn, plan), NULL);
    lir_expect_int(t, "late frame_block == 1", plan->nframe && plan->frame_block == 1, 1);
    if (form == 1) {
      plan->frame_block = at;
      lir_expect(t, "frame clears own block param rejected", lir_check_plan(fn, plan),
                 "the frame clears a parameter of its block");
    }
    lir_plan_free(plan);
    lir_func_free(fn);
  }

  /* 5b. A local cleared by the frame cannot be read ahead of frame_block. */
  fn = lir_new_method();
  int loc = lir_local(fn, POINTER, "lv_loc", 0);
  int make_r = lir_callee(fn, "sp_make", POINTER, (int[]){ LIR_INT }, 1, 0);
  for (int b = 0; b < 3; b++) lir_block(fn, NULL, 0);
  lir_branch(fn, 0, lir_is_nil(fn, 0, lir_load(fn, 0, loc, -1), -1), 1, 2, -1);
  int one_r = lir_const_int(fn, 1, 1, -1);
  lir_store(fn, 1, loc, lir_call(fn, 1, make_r, &one_r, 1, -1), -1);
  lir_call(fn, 1, make_r, &one_r, 1, -1);
  lir_return(fn, 1, lir_load(fn, 1, loc, -1), -1);
  lir_return(fn, 2, lir_const_nil(fn, 2, POINTER, -1), -1);
  lir_expect(t, "read before frame verify", lir_verify(fn), NULL);
  plan = lir_plan(fn);
  lir_expect(t, "read before frame check_plan", lir_check_plan(fn, plan), NULL);
  plan->frame_block = 1;
  lir_expect(t, "frame set up after read rejected", lir_check_plan(fn, plan),
             "a C local the frame clears is read before it is set up");
  lir_plan_free(plan);
  lir_func_free(fn);

  /* 6. Ivar read ordering across a collecting call:
        old = @x; replace(self); return old
        Proves old stays before replace(self), is held in a C local, is rooted
        across replace(self), and self is rooted as passed to replace(self).
        Also checks that inlining old or dropping either root fails check_plan! */
  fn = lir_new_method();
  int self_loc = lir_local(fn, POINTER, "self", 1);
  int iv_x = lir_ivar(fn, POINTER, POINTER, "iv_x");
  int replace = lir_callee(fn, "sp_replace", LIR_VOID, (int[]){ POINTER }, 1, 0);
  lir_block(fn, NULL, 0);
  int s0 = lir_load(fn, 0, self_loc, -1);
  int old = lir_load_ivar(fn, 0, iv_x, s0, -1);
  int s1 = lir_load(fn, 0, self_loc, -1);
  lir_call(fn, 0, replace, &s1, 1, -1);
  lir_return(fn, 0, old, -1);
  lir_expect(t, "ivar across call verify", lir_verify(fn), NULL);
  plan = lir_plan(fn);
  lir_expect(t, "ivar across call check_plan", lir_check_plan(fn, plan), NULL);
  lir_expect_int(t, "ivar old held (not inlined)", (int)plan->place[old], (int)LIR_HELD);
  lir_expect_int(t, "ivar across call nframe (self + old)", plan->nframe, 2);
  /* Corrupt: try moving old (LIR_LOAD_IVAR) into its reader (after replace). */
  plan->place[old] = LIR_INLINE;
  lir_expect(t, "inlining ivar read refused", lir_check_plan(fn, plan),
             "a step with an effect is moved into its reader");
  plan->place[old] = LIR_HELD;
  /* Corrupt: drop old's root (keep only self). */
  plan->nframe = 1;
  lir_expect(t, "dropping old ivar root refused", lir_check_plan(fn, plan),
             "a pointer is read after a collection it was not in the frame for");
  /* Corrupt: drop self's root (keep only old). */
  plan->frame[0] = plan->frame[1];
  lir_expect(t, "dropping self root passed to collecting call refused", lir_check_plan(fn, plan),
             "a pointer handed to a call that may collect is not in the frame");
  lir_plan_free(plan);
  lir_func_free(fn);

  /* 7. Gvar read ordering across a collecting call: old = $g; poll; return old. */
  fn = lir_new_method();
  int gv_g = lir_gvar(fn, POINTER, "gv_g", NULL);
  lir_block(fn, NULL, 0);
  int gold = lir_load_gvar(fn, 0, gv_g, -1);
  lir_poll(fn, 0, "sp_poll()", -1);
  lir_return(fn, 0, gold, -1);
  lir_expect(t, "gvar across poll verify", lir_verify(fn), NULL);
  plan = lir_plan(fn);
  lir_expect(t, "gvar across poll check_plan", lir_check_plan(fn, plan), NULL);
  lir_expect_int(t, "gvar old held", (int)plan->place[gold], (int)LIR_HELD);
  lir_expect_int(t, "gvar old rooted", plan->nframe, 1);
  plan->place[gold] = LIR_INLINE;
  lir_expect(t, "inlining gvar read refused", lir_check_plan(fn, plan),
             "a step with an effect is moved into its reader");
  plan->place[gold] = LIR_HELD;
  plan->nframe = 0;
  lir_expect(t, "dropping gvar root refused", lir_check_plan(fn, plan),
             "a pointer is read after a collection it was not in the frame for");
  lir_plan_free(plan);
  lir_func_free(fn);

  /* 8. Deep expression nesting capped at LIR_MAX_NESTING; un-cutting rejected. */
  fn = lir_func_new("nest");
  lir_set_ret_type(fn, LIR_FLOAT);
  int x = lir_local(fn, LIR_FLOAT, "lv_x", 1);
  lir_block(fn, NULL, 0);
  int cur = lir_load(fn, 0, x, -1);
  for (int i = 0; i < LIR_MAX_NESTING + 4; i++)
    cur = lir_binop(fn, 0, LIR_ADD, NULL, cur, lir_const_float(fn, 0, 1.0, -1), -1);
  lir_return(fn, 0, cur, -1);
  lir_expect(t, "nesting verify", lir_verify(fn), NULL);
  plan = lir_plan(fn);
  lir_expect(t, "nesting check_plan", lir_check_plan(fn, plan), NULL);
  int held = -1, nheld = 0;
  for (int v = 0; v < fn->nvalues; v++) if (plan->place[v] == LIR_HELD) { held = v; nheld++; }
  lir_expect_int(t, "nesting cut once", nheld, 1);
  if (held >= 0) plan->place[held] = LIR_INLINE;
  lir_expect(t, "deep expression left whole rejected", lir_check_plan(fn, plan),
             "an expression is nested past the limit");
  lir_plan_free(plan);
  lir_func_free(fn);

  /* 9. All broken-plan negative tests (loop + pair). */
  for (int pair = 0; pair < 2; pair++) {
    const char *want = "";
    for (int which = 0; want; which++) {
      fn = pair ? lir_pair_method() : lir_whole_method();
      plan = lir_plan(fn);
      want = pair ? lir_break_pair_plan(fn, plan, which) : lir_break_loop_plan(plan, which);
      if (want) lir_expect(t, "broken plan", lir_check_plan(fn, plan), want);
      lir_plan_free(plan);
      lir_func_free(fn);
    }
  }

  /* 10. Rooted temporary home reused >256 times (must not wrap seen flag or overflow frame). */
  fn = lir_new_method();
  int mk = lir_callee(fn, "sp_mk", POINTER, NULL, 0, 0);
  int use2 = lir_callee(fn, "sp_use2", LIR_VOID, (int[]){ POINTER, POINTER }, 2, 0);
  lir_block(fn, NULL, 0);
  for (int i = 0; i < 300; i++) {
    int a = lir_call(fn, 0, mk, NULL, 0, -1);
    int b = lir_call(fn, 0, mk, NULL, 0, -1);
    lir_call(fn, 0, use2, (int[]){ a, b }, 2, -1);
  }
  lir_return(fn, 0, lir_const_nil(fn, 0, POINTER, -1), -1);
  lir_expect(t, "300 reused rooted temps verify", lir_verify(fn), NULL);
  plan = lir_plan(fn);
  lir_expect(t, "300 reused rooted temps check_plan", lir_check_plan(fn, plan), NULL);
  lir_expect_int(t, "300 reused rooted temps nhomes", plan->nhomes, 2);
  lir_expect_int(t, "300 reused rooted temps nframe", plan->nframe, 2);
  lir_plan_free(plan);
  lir_func_free(fn);

  /* 11. Join block reached by >256 edges from frame_block (lir_comes_back seen flag must not wrap). */
  fn = lir_new_method();
  int flag = lir_local(fn, LIR_BOOL, "lv_flag", 1);
  int mk2 = lir_callee(fn, "sp_mk", POINTER, NULL, 0, 0);
  int use1 = lir_callee(fn, "sp_use1", LIR_VOID, (int[]){ POINTER }, 1, 0);
  int join = 261;
  for (int i = 0; i <= join; i++) lir_block(fn, NULL, 0);
  int p = lir_call(fn, 0, mk2, NULL, 0, -1);
  for (int i = 0; i < join; i++) {
    int cond = lir_load(fn, i, flag, -1);
    if (i + 1 < join) lir_branch(fn, i, cond, i + 1, join, -1);
    else lir_jump(fn, i, join, NULL, 0);
  }
  lir_call(fn, join, use1, &p, 1, -1);
  lir_return(fn, join, p, -1);
  lir_expect(t, "261-predecessor join verify", lir_verify(fn), NULL);
  plan = lir_plan(fn);
  lir_expect(t, "261-predecessor join check_plan", lir_check_plan(fn, plan), NULL);
  lir_expect_int(t, "261-predecessor join frame_block", plan->frame_block, 0);
  lir_plan_free(plan);
  lir_func_free(fn);
}

static void lir_expect_dump(LirTally *t, const char *what, const LirFunc *fn, const LirPlan *plan, const char *want) {
  Buf got = { NULL, 0, 0 };
  lir_dump(fn, plan, &got);
  lir_expect(t, what, got.p, want);
  free(got.p);
}

static void lir_set_texts(LirFunc *fn) {
  for (int b = 0; b < fn->nblocks; b++)
    for (int i = 0; i < fn->blocks[b].nsteps; i++)
      if (fn->blocks[b].steps[i].op == LIR_CONST_STR) lir_set_text(fn, &fn->blocks[b].steps[i], "(&_lit)");
}

static void lir_note_line(void *context, int node, Buf *out) {
  buf_printf(out, "%s%d\n", (const char *)context, node);
}

static void lir_expect_c(LirTally *t, const char *what, LirFunc *fn, LirLineFn *line, const char *want) {
  lir_expect(t, what, lir_verify(fn), NULL);
  LirPlan *plan = lir_plan(fn);
  lir_expect(t, what, lir_check_plan(fn, plan), NULL);
  Buf got = { NULL, 0, 0 };
  lir_expect(t, what, lir_print(fn, plan, line, "#", &got), NULL);
  lir_expect(t, what, got.p, want);
  free(got.p);
  lir_plan_free(plan);
}

static void lir_test_print_and_dump(LirTally *t) {
  /* 1. Missing literal text error, spurious text error, and full loop C output with #line callback. */
  LirFunc *fn = lir_whole_method();
  LirPlan *plan = lir_plan(fn);
  Buf got = { NULL, 0, 0 };
  lir_expect(t, "literal without text", lir_print(fn, plan, NULL, NULL, &got), "a String literal has no text");
  free(got.p);
  lir_set_text(fn, &fn->blocks[0].steps[0], "bad");
  got = (Buf){ NULL, 0, 0 };
  lir_expect(t, "step taking no text has one", lir_print(fn, plan, NULL, NULL, &got), "a step that takes no text has one");
  free(got.p);
  fn->blocks[0].steps[0].text = NULL;
  lir_set_text(fn, &fn->blocks[3].steps[0], "");
  got = (Buf){ NULL, 0, 0 };
  lir_expect(t, "step with empty text", lir_print(fn, plan, NULL, NULL, &got), "a step has empty text");
  free(got.p);
  fn->blocks[3].steps[0].text = NULL;
  lir_expect_dump(t, "whole loop plan dump", fn, plan,
    "walk: sp_Node *\n"
    "  param lv_n: sp_int\n"
    "  param lv_node: sp_Node *\n"
    "  local lv_half: sp_float\n"
    "  frame: _lt2\n"
    "  b0:\n"
    "    v2: sp_int = int 0 inline\n"
    "    v3: sp_Node * = load lv_node in _lt0\n"
    "    jump b1 with v2, v3\n"
    "  b1:\n"
    "    v0: sp_int = param in _lt1\n"
    "    v1: sp_Node * = param in _lt2\n"
    "    v4: sp_int = load lv_n inline\n"
    "    v5: sp_bool = binop lt v0, v4 inline\n"
    "    branch v5 b2 else b4\n"
    "  b2:\n"
    "    poll collects\n"
    "    v6: sp_int = int 1 inline\n"
    "    v7: sp_int = binop add v0, v6 in _lt3\n"
    "    v8: sp_bool = is_nil v1 inline\n"
    "    v9: sp_bool = unop not v8 inline\n"
    "    branch v9 b3 else b5\n"
    "  b3:\n"
    "    v10: sp_String * = str \"a\\x0a\\x22\" inline\n"
    "    v11: sp_Node * = call sp_make v1, v10 in _lt0 collects\n"
    "    call sp_note v11\n"
    "    jump b1 with v7, v11\n"
    "  b4:\n"
    "    v12: sp_float = int_to_float v0 inline\n"
    "    v13: sp_float = float 0.5 inline\n"
    "    v14: sp_float = binop mul v12, v13 inline\n"
    "    store lv_half v14\n"
    "    return v1\n"
    "  b5:\n"
    "    v15: sp_Node * = nil inline\n"
    "    return v15\n");
  lir_plan_free(plan);
  lir_set_texts(fn);
  lir_expect_c(t, "whole loop C", fn, lir_note_line,
    " {\n"
    "    SP_GC_SAVE();\n"
    "    struct { sp_gc_frame_hdr h; void **p[1]; } _gcf;\n"
    "    sp_float lv_half = SP_FLT(0.0);\n"
    "    sp_Node * _lt0 = NULL;\n"
    "    sp_int _lt1 = 0;\n"
    "    sp_Node * _lt2;\n"
    "    sp_int _lt3 = 0;\n"
    "    _gcf.h = (sp_gc_frame_hdr){0, 1};\n"
    "    _lt2 = NULL;\n"
    "    _gcf.p[0] = SP_GC_ENTRY_PTR(_lt2);\n"
    "    SP_GC_ROOT_FRAME(_gcf);\n"
    "#1\n"
    "    _lt0 = lv_node;\n"
    "    _lt2 = _lt0;\n"
    "    _lt1 = 0LL;\n"
    "  _lb1:;\n"
    "#2\n"
    "    if (!((_lt1 < lv_n))) goto _lb4;\n"
    "#2\n"
    "    sp_poll();\n"
    "#3\n"
    "    _lt3 = sp_int_add(_lt1, 1LL);\n"
    "#4\n"
    "    if (!((!(_lt2 == NULL)))) goto _lb5;\n"
    "#5\n"
    "    _lt0 = sp_make(_lt2, (&_lit));\n"
    "#6\n"
    "    sp_note(_lt0);\n"
    "    _lt2 = _lt0;\n"
    "    _lt1 = _lt3;\n"
    "    goto _lb1;\n"
    "  _lb4:;\n"
    "#7\n"
    "    lv_half = (((sp_float)_lt1) * SP_FLT(0.5));\n"
    "#8\n"
    "    return _lt2;\n"
    "  _lb5:;\n"
    "#9\n"
    "    return NULL;\n"
    "}\n");
  lir_func_free(fn);

  /* 2. Parallel-copy swap ring with outside reader. */
  fn = lir_func_new("swap");
  lir_set_ret_type(fn, LIR_INT);
  int again = lir_callee(fn, "sp_again", LIR_BOOL, (int[]){ LIR_INT }, 1, 1);
  lir_block(fn, NULL, 0);
  lir_block(fn, (int[]){ LIR_INT, LIR_INT, LIR_INT, LIR_INT }, 4);
  lir_block(fn, NULL, 0);
  lir_block(fn, NULL, 0);
  int one = lir_const_int(fn, 0, 1, -1), two = lir_const_int(fn, 0, 2, -1);
  int a = lir_block_param(fn, 1, 0), b = lir_block_param(fn, 1, 1);
  int c = lir_block_param(fn, 1, 2), d = lir_block_param(fn, 1, 3);
  lir_jump(fn, 0, 1, (int[]){ one, two, one, two }, 4);
  lir_branch(fn, 1, lir_call(fn, 1, again, &c, 1, -1), 2, 3, -1);
  lir_jump(fn, 2, 1, (int[]){ b, a, a, d }, 4);
  lir_return(fn, 3, lir_binop(fn, 3, LIR_SUB, "sp_int_sub", a, d, -1), -1);
  lir_simplify(fn);
  lir_expect_c(t, "parallel edge copy swap", fn, NULL,
    " {\n"
    "    sp_int _lt0 = 0;\n"
    "    sp_int _lt1 = 0;\n"
    "    sp_int _lt2 = 0;\n"
    "    sp_int _lt3 = 0;\n"
    "    sp_bool _lt4 = false;\n"
    "    sp_int _lt5 = 0;\n"
    "    _lt0 = 1LL;\n"
    "    _lt1 = 2LL;\n"
    "    _lt2 = 1LL;\n"
    "    _lt3 = 2LL;\n"
    "  _lb1:;\n"
    "    _lt4 = sp_again(_lt2);\n"
    "    if (_lt4) {\n"
    "    _lt2 = _lt0;\n"
    "    { sp_int _lc = _lt0;\n"
    "    _lt0 = _lt1;\n"
    "    _lt1 = _lc; }\n"
    "    goto _lb1;\n"
    "    }\n"
    "    _lt5 = sp_int_sub(_lt0, _lt3);\n"
    "    return _lt5;\n"
    "}\n");
  lir_func_free(fn);

  /* 3. Operator & constant spelling (LLONG_MIN/MAX, -0.0, Inf, NaN, div_at, sp_fmod). */
  fn = lir_func_new("spelling");
  int i = lir_local(fn, LIR_INT, "lv_i", 1), f = lir_local(fn, LIR_FLOAT, "lv_f", 1), bl = lir_local(fn, LIR_BOOL, "lv_b", 1);
  static const long long ints[] = { -5, LLONG_MAX, LLONG_MIN };
  static const double floats[] = { 0.0, -0.0, 0.1, 1e100, -3.0, INFINITY, -INFINITY, NAN };
  static const char *const int_fns[] = { "sp_int_add", "sp_int_sub", "sp_int_mul", "sp_idiv", "sp_imod" };
  lir_block(fn, NULL, 0);
  for (int k = 0; k < 3; k++) lir_store(fn, 0, i, lir_const_int(fn, 0, ints[k], -1), -1);
  for (int k = 0; k < 8; k++) lir_store(fn, 0, f, lir_const_float(fn, 0, floats[k], -1), -1);
  for (int op = LIR_ADD; op <= LIR_MOD; op++) {
    lir_store(fn, 0, i, lir_binop(fn, 0, (LirBinop)op, int_fns[op], lir_load(fn, 0, i, -1), lir_const_int(fn, 0, 3, -1), -1), -1);
    lir_store(fn, 0, f, lir_binop(fn, 0, (LirBinop)op, op == LIR_MOD ? "sp_fmod" : NULL,
                                  lir_load(fn, 0, f, -1), lir_const_float(fn, 0, 3, -1), -1), -1);
  }
  int x = lir_load(fn, 0, i, -1);
  int divided = lir_binop(fn, 0, LIR_DIV, "sp_idiv", x, lir_load(fn, 0, i, -1), -1);
  lir_set_text(fn, &fn->blocks[0].steps[fn->blocks[0].nsteps - 1], "&_site");
  lir_store(fn, 0, i, lir_unop(fn, 0, LIR_NEG, "sp_int_neg", divided, -1), -1);
  lir_store(fn, 0, f, lir_unop(fn, 0, LIR_NEG, NULL, lir_load(fn, 0, f, -1), -1), -1);
  for (int op = LIR_EQ; op <= LIR_GE; op++)
    lir_store(fn, 0, bl, lir_binop(fn, 0, (LirBinop)op, NULL, lir_load(fn, 0, i, -1), lir_const_int(fn, 0, 0, -1), -1), -1);
  lir_store(fn, 0, bl, lir_binop(fn, 0, LIR_NE, NULL, lir_load(fn, 0, bl, -1), lir_const_bool(fn, 0, 0, -1), -1), -1);
  lir_return_void(fn, 0, -1);
  lir_expect_c(t, "operator and constant spelling", fn, NULL,
    " {\n"
    "    sp_int _lt0 = 0;\n"
    "    sp_float _lt1 = SP_FLT(0.0);\n"
    "    lv_i = (-5LL);\n"
    "    lv_i = 9223372036854775807LL;\n"
    "    lv_i = (-9223372036854775807LL - 1);\n"
    "    lv_f = SP_FLT(0.0);\n"
    "    lv_f = (-SP_FLT(0.0));\n"
    "    lv_f = SP_FLT(0.1);\n"
    "    lv_f = SP_FLT(1e+100);\n"
    "    lv_f = (-SP_FLT(3.0));\n"
    "    lv_f = SP_FLT_INFINITY;\n"
    "    lv_f = (-SP_FLT_INFINITY);\n"
    "    lv_f = ((sp_float)NAN);\n"
    "    _lt0 = sp_int_add(lv_i, 3LL);\n"
    "    lv_i = _lt0;\n"
    "    lv_f = (lv_f + SP_FLT(3.0));\n"
    "    _lt0 = sp_int_sub(lv_i, 3LL);\n"
    "    lv_i = _lt0;\n"
    "    lv_f = (lv_f - SP_FLT(3.0));\n"
    "    _lt0 = sp_int_mul(lv_i, 3LL);\n"
    "    lv_i = _lt0;\n"
    "    lv_f = (lv_f * SP_FLT(3.0));\n"
    "    _lt0 = sp_idiv(lv_i, 3LL);\n"
    "    lv_i = _lt0;\n"
    "    lv_f = (lv_f / SP_FLT(3.0));\n"
    "    _lt0 = sp_imod(lv_i, 3LL);\n"
    "    lv_i = _lt0;\n"
    "    _lt1 = sp_fmod(lv_f, SP_FLT(3.0));\n"
    "    lv_f = _lt1;\n"
    "    _lt0 = sp_idiv_at(&_site, lv_i, lv_i);\n"
    "    _lt0 = sp_int_neg(_lt0);\n"
    "    lv_i = _lt0;\n"
    "    lv_f = (-lv_f);\n"
    "    lv_b = (lv_i == 0LL);\n"
    "    lv_b = (lv_i != 0LL);\n"
    "    lv_b = (lv_i < 0LL);\n"
    "    lv_b = (lv_i <= 0LL);\n"
    "    lv_b = (lv_i > 0LL);\n"
    "    lv_b = (lv_i >= 0LL);\n"
    "    lv_b = (lv_b != false);\n"
    "    return;\n"
    "}\n");
  lir_func_free(fn);

  /* 4. Ivar & gvar C emission + dump: old = @x; replace(self); @x = $g; $g = old; return old. */
  fn = lir_new_method();
  int self_loc = lir_local(fn, POINTER, "self", 1);
  int iv_x = lir_ivar(fn, POINTER, POINTER, "iv_x");
  int gv_g = lir_gvar(fn, POINTER, "gv_g", "gvdef_g");
  int replace = lir_callee(fn, "sp_replace", LIR_VOID, (int[]){ POINTER }, 1, 0);
  lir_block(fn, NULL, 0);
  int old = lir_load_ivar(fn, 0, iv_x, lir_load(fn, 0, self_loc, -1), -1);
  int s1 = lir_load(fn, 0, self_loc, -1);
  lir_call(fn, 0, replace, &s1, 1, -1);
  int g = lir_load_gvar(fn, 0, gv_g, -1);
  lir_store_ivar(fn, 0, iv_x, lir_load(fn, 0, self_loc, -1), g, -1);
  lir_store_gvar(fn, 0, gv_g, old, -1);
  lir_return(fn, 0, old, -1);
  lir_expect_c(t, "ivar and gvar C emission", fn, NULL,
    " {\n"
    "    SP_GC_SAVE();\n"
    "    struct { sp_gc_frame_hdr h; void **p[2]; } _gcf;\n"
    "    sp_Node * _lt0;\n"
    "    sp_Node * _lt1 = NULL;\n"
    "    _gcf.h = (sp_gc_frame_hdr){0, 2};\n"
    "    _gcf.p[0] = SP_GC_ENTRY_PTR(self);\n"
    "    _lt0 = NULL;\n"
    "    _gcf.p[1] = SP_GC_ENTRY_PTR(_lt0);\n"
    "    SP_GC_ROOT_FRAME(_gcf);\n"
    "    _lt0 = self->iv_x;\n"
    "    sp_replace(self);\n"
    "    _lt1 = gv_g;\n"
    "    self->iv_x = _lt1;\n"
    "    gv_g = _lt0; gvdef_g = 1;\n"
    "    return _lt0;\n"
    "}\n");
  lir_func_free(fn);

  /* 5. Spurious text on LIR_STORE rejected in lir_print, plus nil/str ivar receivers. */
  fn = lir_new_method();
  int loc_x = lir_local(fn, LIR_INT, "lv_x", 0);
  int iv_nil = lir_ivar(fn, POINTER, LIR_INT, "iv_k");
  int iv_str = lir_ivar(fn, STRING, LIR_INT, "iv_s");
  lir_block(fn, NULL, 0);
  int nilv = lir_const_nil(fn, 0, POINTER, -1);
  int strv = lir_const_str(fn, 0, STRING, "x", 1, -1);
  lir_set_text(fn, &fn->blocks[0].steps[1], "&lit_s");
  int r1 = lir_load_ivar(fn, 0, iv_nil, nilv, -1);
  lir_store_ivar(fn, 0, iv_str, strv, r1, -1);
  lir_store(fn, 0, loc_x, r1, -1);
  lir_return(fn, 0, nilv, -1);
  lir_expect_c(t, "nil and str ivar receivers", fn, NULL,
    " {\n"
    "    sp_int lv_x = 0;\n"
    "    sp_int _lt0 = 0;\n"
    "    _lt0 = ((sp_Node *)NULL)->iv_k;\n"
    "    (&lit_s)->iv_s = _lt0;\n"
    "    lv_x = _lt0;\n"
    "    return NULL;\n"
    "}\n");
  plan = lir_plan(fn);
  lir_set_text(fn, &fn->blocks[0].steps[4], "bad");
  got = (Buf){ NULL, 0, 0 };
  lir_expect(t, "spurious text on store in lir_print", lir_print(fn, plan, NULL, NULL, &got),
             "a step that takes no text has one");
  free(got.p);
  lir_plan_free(plan);
  lir_func_free(fn);
}

int main(void) {
  LirTally t = { 0, 0 };
  lir_test_structure(&t);
  lir_test_types_and_placing(&t);
  lir_test_verify(&t);
  lir_test_two_entries(&t);
  lir_test_simplify(&t);
  lir_test_plan_and_roots(&t);
  lir_test_print_and_dump(&t);
  printf("lir-unit-test: %d checks, %d failed\n", t.nchecks, t.nfailed);
  return t.nfailed ? 1 : 0;
}
