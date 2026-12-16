/* refine.c -- refinements: the refinements a place of the program has active.

   A refinement is lexical: `using M` at a file's top level activates M's
   refinements from that statement to the end of the file, in a class or
   module body to the end of that body, and a `refine` block has its own
   refinement active inside. So what a call may reach is known where it is
   written, and no run-time scope is consulted.

   rf_stamp reads the program as written, before any pass rewrites it, and
   gives every node the environment it stands in: a list of activators (the
   `using` statements and `refine` blocks in force there, the latest first),
   interned as a small integer. A program with no `using` and no `refine`
   is not stamped (Compiler.rf_on stays 0) and every question here answers
   "none" at once. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compiler.h"
#include "analyze.h"
#include "builtin_names.h"

/* a call of `name` on self with no explicit receiver other than self */
static int rf_self_call(const NodeTable *nt, int id, const char *name) {
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, name)) return 0;
  int r = nt_ref(nt, id, "receiver");
  return r < 0 || nt_kind(nt, r) == NK_SelfNode;
}
/* `using X`: one argument, no block */
static int rf_is_using(const NodeTable *nt, int id) {
  if (!rf_self_call(nt, id, "using") || nt_ref(nt, id, "block") >= 0) return 0;
  int a = nt_ref(nt, id, "arguments"), n = 0;
  if (a >= 0) nt_arr(nt, a, "arguments", &n);
  return n == 1;
}
/* `refine X do ... end` */
static int rf_is_refine(const NodeTable *nt, int id) {
  if (!rf_self_call(nt, id, "refine")) return 0;
  int b = nt_ref(nt, id, "block");
  return b >= 0 && nt_kind(nt, b) == NK_BlockNode;
}

/* The environment `env` with activator `node` in front, interned. */
static int rf_env_push(Compiler *c, int env, int node) {
  const RfEnv *e = &c->rf_envs[env];
  for (int i = 0; i < c->nrf_envs; i++) {
    const RfEnv *x = &c->rf_envs[i];
    if (x->n != e->n + 1 || x->act[0] != node) continue;
    if (!e->n || memcmp(x->act + 1, e->act, sizeof(int) * (size_t)e->n) == 0) return i;
  }
  if (c->nrf_envs == c->crf_envs) {
    c->crf_envs = c->crf_envs ? c->crf_envs * 2 : 8;
    c->rf_envs = sp_xrealloc(c->rf_envs, sizeof(RfEnv) * (size_t)c->crf_envs);
    e = &c->rf_envs[env];
  }
  RfEnv *x = &c->rf_envs[c->nrf_envs];
  x->n = e->n + 1;
  x->act = sp_xmalloc(sizeof(int) * (size_t)x->n);
  x->act[0] = node;
  if (e->n) memcpy(x->act + 1, e->act, sizeof(int) * (size_t)e->n);
  return c->nrf_envs++;
}

/* Stamp id's subtree with env. `list`: id is the statement list of a file's
   top level or of a class or module body, where a `using` statement takes
   effect for the statements after it. */
static void rf_walk(Compiler *c, int id, int env, int list) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (id < 0 || nt_int(nt, id, "rf_env", 0)) return;
  nt_node_set_int(nt, id, "rf_env", env + 1);
  NodeKind k = nt_kind(nt, id);
  if (k == NK_StatementsNode && list) {
    int n = 0; const int *st = nt_arr(nt, id, "body", &n);
    /* (the array is read again each turn: a stamp may move the node's fields) */
    for (int i = 0; i < n; i++) {
      int s = st[i];
      rf_walk(c, s, env, 0);
      if (rf_is_using(nt, s)) {
        nt_node_set_int(nt, s, "rf_using", 1);
        env = rf_env_push(c, env, s);
      }
      st = nt_arr(nt, id, "body", &n);
    }
    return;
  }
  int body = -1;
  if (k == NK_ProgramNode) body = nt_ref(nt, id, "statements");
  else if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) body = nt_ref(nt, id, "body");
  int blk = rf_is_refine(nt, id) ? nt_ref(nt, id, "block") : -1;
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) {
    if (ch == blk && blk >= 0) rf_walk(c, ch, rf_env_push(c, env, id), 0);
    else rf_walk(c, ch, env, ch == body && nt_kind(nt, ch) == NK_StatementsNode);
  }
}

static void rf_dump(Compiler *c) {
  const NodeTable *nt = c->nt;
  fprintf(stderr, "spinel-rf: envs=%d\n", c->nrf_envs);
  for (int i = 1; i < c->nrf_envs; i++) {
    fprintf(stderr, "spinel-rf: env %d:", i);
    for (int j = 0; j < c->rf_envs[i].n; j++) {
      int a = c->rf_envs[i].act[j];
      const char *f = nt_file_path(nt, (int)nt_int(nt, a, "node_file", 0));
      const char *sl = f ? strrchr(f, '/') : NULL;
      fprintf(stderr, " %s@%s:%d", nt_str(nt, a, "name"), sl ? sl + 1 : f ? f : "?", (int)nt_int(nt, a, "node_line", 0));
    }
    fputc('\n', stderr);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int e = rf_env_of(c, id);
    const char *nm = nt_str(nt, id, "name");
    if (e > 0 && nm) fprintf(stderr, "spinel-rf: call %s line %d env %d\n", nm, (int)nt_int(nt, id, "node_line", 0), e);
  }
}

void rf_stamp(Compiler *c) {
  const NodeTable *nt = c->nt;
  int any = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && (is_using_name(nm) || is_refine_name(nm))) { any = 1; break; }
  }
  if (!any) return;
  c->rf_on = 1;
  c->crf_envs = 8;
  c->rf_envs = sp_xcalloc((size_t)c->crf_envs, sizeof(RfEnv));
  c->nrf_envs = 1;   /* env 0: nothing active */
  for (int r = 0; r < nt_nroots(nt); r++) rf_walk(c, nt_root(nt, r), 0, 0);
  const char *d = getenv("SPINEL_RF_DUMP");
  if (d && *d && *d != '0') rf_dump(c);
}

int rf_env_of(Compiler *c, int id) {
  if (!c->rf_on || id < 0) return 0;
  const NodeTable *nt = c->nt;
  /* a node a later pass made stands where the node it copies stood, or where
     its parent stands */
  for (int hops = 0; id >= 0 && id < nt->count && hops < 4096; hops++) {
    int v = (int)nt_int(nt, id, "rf_env", 0);
    if (v) return v - 1;
    int src = nt_clone_source(nt, id);
    if (src >= 0 && src != id) { id = src; continue; }
    int np; const int *par = elab_node_parents(c, &np);
    id = par && id < np ? par[id] : -1;
  }
  return 0;
}
