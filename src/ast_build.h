/* ast_build.h -- typed constructors for synthetic AST nodes built during desugaring.
 *
 * Wraps the raw `nt_new_kind` + `nt_node_set_*` property-bag calls behind a
 * small typed builder API so lowering/desugaring passes don't repeat node-type
 * and field-name strings at every site.
 */
#ifndef SPINEL_AST_BUILD_H
#define SPINEL_AST_BUILD_H

#ifdef SP_CODEGEN_TU
#error "ast_build.h is Layer 1 only (cg_node_create == 0)"
#endif

#include "node_table.h"

static inline int ast_lvar_read(NodeTable *nt, const char *name) {
  int id = nt_new_kind(nt, NK_LocalVariableReadNode);
  if (id >= 0 && name) nt_node_set_str(nt, id, "name", name);
  return id;
}

static inline int ast_lvar_write(NodeTable *nt, const char *name, int value) {
  int id = nt_new_kind(nt, NK_LocalVariableWriteNode);
  if (id < 0) return -1;
  if (name) nt_node_set_str(nt, id, "name", name);
  if (value >= 0) nt_node_set_ref(nt, id, "value", value);
  return id;
}

static inline int ast_const_read(NodeTable *nt, const char *name) {
  int id = nt_new_kind(nt, NK_ConstantReadNode);
  if (id >= 0 && name) nt_node_set_str(nt, id, "name", name);
  return id;
}

static inline int ast_ivar_read(NodeTable *nt, const char *name) {
  int id = nt_new_kind(nt, NK_InstanceVariableReadNode);
  if (id >= 0 && name) nt_node_set_str(nt, id, "name", name);
  return id;
}

static inline int ast_ivar_write(NodeTable *nt, const char *name, int value) {
  int id = nt_new_kind(nt, NK_InstanceVariableWriteNode);
  if (id < 0) return -1;
  if (name) nt_node_set_str(nt, id, "name", name);
  if (value >= 0) nt_node_set_ref(nt, id, "value", value);
  return id;
}

static inline int ast_gvar_read(NodeTable *nt, const char *name) {
  int id = nt_new_kind(nt, NK_GlobalVariableReadNode);
  if (id >= 0 && name) nt_node_set_str(nt, id, "name", name);
  return id;
}

static inline int ast_gvar_write(NodeTable *nt, const char *name, int value) {
  int id = nt_new_kind(nt, NK_GlobalVariableWriteNode);
  if (id < 0) return -1;
  if (name) nt_node_set_str(nt, id, "name", name);
  if (value >= 0) nt_node_set_ref(nt, id, "value", value);
  return id;
}

static inline int ast_sym(NodeTable *nt, const char *value) {
  int id = nt_new_kind(nt, NK_SymbolNode);
  if (id >= 0 && value) nt_node_set_str(nt, id, "value", value);
  return id;
}

static inline int ast_str(NodeTable *nt, const char *content) {
  int id = nt_new_kind(nt, NK_StringNode);
  if (id >= 0 && content) nt_node_set_str(nt, id, "content", content);
  return id;
}

static inline int ast_int(NodeTable *nt, long long value) {
  int id = nt_new_kind(nt, NK_IntegerNode);
  if (id >= 0) nt_node_set_int(nt, id, "value", value);   /* the value is an int, as the parser sets it */
  return id;
}

static inline int ast_args(NodeTable *nt, const int *args, int argc) {
  int id = nt_new_kind(nt, NK_ArgumentsNode);
  if (id >= 0 && args && argc >= 0) nt_node_set_arr(nt, id, "arguments", args, argc);
  return id;
}

static inline int ast_stmts(NodeTable *nt, const int *body, int n) {
  int id = nt_new_kind(nt, NK_StatementsNode);
  if (id >= 0 && body && n >= 0) nt_node_set_arr(nt, id, "body", body, n);
  return id;
}

static inline int ast_paren(NodeTable *nt, int body) {
  int id = nt_new_kind(nt, NK_ParenthesesNode);
  if (id >= 0 && body >= 0) nt_node_set_ref(nt, id, "body", body);
  return id;
}

static inline int ast_array(NodeTable *nt, const int *elems, int n) {
  int id = nt_new_kind(nt, NK_ArrayNode);
  if (id >= 0 && elems && n >= 0) nt_node_set_arr(nt, id, "elements", elems, n);
  return id;
}

static inline int ast_call(NodeTable *nt, int recv, const char *name, int args_id) {
  int id = nt_new_kind(nt, NK_CallNode);
  if (id < 0) return -1;
  if (name) nt_node_set_str(nt, id, "name", name);
  if (recv >= 0) nt_node_set_ref(nt, id, "receiver", recv);
  if (args_id >= 0) nt_node_set_ref(nt, id, "arguments", args_id);
  return id;
}

/* A compiler-created closure must not dispatch to a user-defined
   lambda method. Calls written by the program retain normal lookup. */
static inline int ast_builtin_lambda(NodeTable *nt, int block) {
  int id = ast_call(nt, -1, "lambda", -1);
  if (id < 0) return -1;
  nt_mark_builtin_call(nt, id);
  nt_node_set_ref(nt, id, "block", block);
  return id;
}

static inline int ast_call_args(NodeTable *nt, int recv, const char *name,
                                const int *argv, int argc) {
  int id = ast_call(nt, recv, name, -1);
  if (id < 0) return -1;
  if (argv && argc > 0) {
    int an = ast_args(nt, argv, argc);
    if (an < 0) return -1;
    nt_node_set_ref(nt, id, "arguments", an);
  }
  return id;
}

/* `if pred; then; else; els; end`, each branch one statement. els: -1 for none. */
static inline int ast_if(NodeTable *nt, int pred, int then, int els) {
  int id = nt_new_kind(nt, NK_IfNode);
  if (id < 0) return -1;
  nt_node_set_ref(nt, id, "predicate", pred);
  nt_node_set_ref(nt, id, "statements", ast_stmts(nt, &then, 1));
  if (els >= 0) {
    int el = nt_new_kind(nt, NK_ElseNode);
    nt_node_set_ref(nt, el, "statements", ast_stmts(nt, &els, 1));
    nt_node_set_ref(nt, id, "subsequent", el);
  }
  return id;
}

/* The String `defined?(x)` answers for a local variable x, frozen as CRuby's is. */
static inline int ast_local_variable_str(NodeTable *nt) {
  return nt_str_freeze(nt, ast_str(nt, "local-variable"));
}

/* ---- the same at a place in the program ----
 *
 * `_like` gives every node it makes the file, line and column of node `like`:
 * for code that stands for what the program wrote there, which a message or a
 * backtrace may name. */
static inline int ast_node_like(NodeTable *nt, int like, NodeKind kind) {
  int id = nt_new_kind(nt, kind);
  if (id >= 0) nt_copy_loc(nt, id, like);
  return id;
}

/* depth: how many blocks out the local lives, -1 to leave it unsaid (readers
   tell the two apart: nt_int(nt, id, "depth", -1)). */
static inline int ast_lvar_read_like(NodeTable *nt, int like, const char *name, int depth) {
  int id = ast_node_like(nt, like, NK_LocalVariableReadNode);
  if (id < 0) return -1;
  nt_node_set_str(nt, id, "name", name);
  if (depth >= 0) nt_node_set_int(nt, id, "depth", depth);
  return id;
}

static inline int ast_lvar_write_like(NodeTable *nt, int like, const char *name, int value, int depth) {
  int id = ast_node_like(nt, like, NK_LocalVariableWriteNode);
  if (id < 0) return -1;
  nt_node_set_str(nt, id, "name", name);
  if (depth >= 0) nt_node_set_int(nt, id, "depth", depth);
  nt_node_set_ref(nt, id, "value", value);
  return id;
}

static inline int ast_const_read_like(NodeTable *nt, int like, const char *name) {
  int id = ast_node_like(nt, like, NK_ConstantReadNode);
  if (id >= 0) nt_node_set_str(nt, id, "name", name);
  return id;
}

static inline int ast_sym_like(NodeTable *nt, int like, const char *value) {
  int id = ast_node_like(nt, like, NK_SymbolNode);
  if (id >= 0) nt_node_set_str(nt, id, "value", value);
  return id;
}

static inline int ast_stmts_like(NodeTable *nt, int like, const int *body, int n) {
  int id = ast_node_like(nt, like, NK_StatementsNode);
  if (id >= 0) nt_node_set_arr(nt, id, "body", body, n);
  return id;
}

static inline int ast_stmt_like(NodeTable *nt, int like, int stmt) {
  return ast_stmts_like(nt, like, &stmt, 1);
}

/* kind: NK_AndNode or NK_OrNode */
static inline int ast_binary_like(NodeTable *nt, int like, NodeKind kind, int left, int right) {
  int id = ast_node_like(nt, like, kind);
  if (id < 0) return -1;
  nt_node_set_ref(nt, id, "left", left);
  nt_node_set_ref(nt, id, "right", right);
  return id;
}

static inline int ast_call_like(NodeTable *nt, int like, int recv, const char *name,
                                const int *argv, int argc) {
  int id = ast_node_like(nt, like, NK_CallNode);
  if (id < 0) return -1;
  nt_node_set_str(nt, id, "name", name);
  if (recv >= 0) nt_node_set_ref(nt, id, "receiver", recv);
  if (argc > 0) {
    int an = ast_node_like(nt, like, NK_ArgumentsNode);
    nt_node_set_arr(nt, an, "arguments", argv, argc);
    nt_node_set_ref(nt, id, "arguments", an);
  }
  return id;
}

static inline int ast_call1_like(NodeTable *nt, int like, int recv, const char *name, int arg) {
  return ast_call_like(nt, like, recv, name, &arg, 1);
}

static inline int ast_if_like(NodeTable *nt, int like, int pred, int then, int els) {
  int id = ast_node_like(nt, like, NK_IfNode);
  if (id < 0) return -1;
  nt_node_set_ref(nt, id, "predicate", pred);
  nt_node_set_ref(nt, id, "statements", ast_stmt_like(nt, like, then));
  int el = ast_node_like(nt, like, NK_ElseNode);
  nt_node_set_ref(nt, el, "statements", ast_stmt_like(nt, like, els));
  nt_node_set_ref(nt, id, "subsequent", el);
  return id;
}

#endif
