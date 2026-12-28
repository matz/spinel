/* implicit_calls.c -- the methods CRuby calls that the program does not name
   (see implicit_calls.h). */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "implicit_calls.h"
#include "analyze_internal.h"
#include "cext_bridge.h"
#include "call_plan.h"
#include "holder.h"

int g_dump_implicit = 0;

/* ---- the calls of a node ---- */

/* only: count just the calls of this name; roles: the roles of a builtin's callbacks that count */
typedef struct { IcCall *out; int max, n; const char *only; unsigned roles; } IcSink;

static void ic_push(IcSink *s, const char *name, int operand, unsigned role, int recv, const char *target) {
  if (s->only && (!name || strcmp(name, s->only))) return;
  if (s->n < s->max) {
    s->out[s->n].name = name;
    s->out[s->n].operand = operand;
    s->out[s->n].role = (unsigned short)role;
    s->out[s->n].recv = (unsigned char)recv;
    s->out[s->n].target = target;
  }
  s->n++;
}

/* The callbacks of the builtin `name` of core class `recv_class` (of every
   receiver, for NULL), as calls on node `operand`: one per (callback, role).
   -1 when the table has no row for the name: of that class, it was not probed
   (it may call anything); of every receiver, it is a core name nothing was
   probed for. */
static int ic_builtin_callbacks(IcSink *s, const char *name, const char *recv_class, int operand, unsigned roles_wanted, int recv) {
  const BopCallback *cbs = NULL;
  int n = recv_class ? bop_class_callbacks(recv_class, name, &cbs) : bop_name_callbacks(name, &cbs);
  for (int i = 0; i < n; i++)
    for (unsigned bit = 1; bit <= BCR_MADE; bit <<= 1)
      if (bit != BCR_GVAR /* the assignment's row, not a call's */ && bit != BCR_KEY /* qualifies the BLOCK call; it is none of its own */ &&
          (cbs[i].roles & bit) && (roles_wanted & s->roles & bit)) ic_push(s, cbs[i].name, operand, bit, recv, NULL);
  return n;
}

/* The callbacks of `name` on the classes a receiver can only be, named in a
   space-separated list (an ancestors string of the core class table): how many
   of the classes have a row for it (none: the caller falls back to every
   receiver's) */
static int ic_class_rows(IcSink *s, const char *name, const char *classes, int operand) {
  int rows = 0;
  for (const char *p = classes; p && *p;) {
    const char *e = strchr(p, ' ');
    size_t l = e ? (size_t)(e - p) : strlen(p);
    char cls[64];
    if (l < sizeof cls) {
      memcpy(cls, p, l);
      cls[l] = '\0';
      rows += ic_builtin_callbacks(s, name, cls, operand, BCR_ALL, 0) >= 0;
    }
    p += l + (e != NULL);
  }
  return rows;
}

/* Is class k a plain one (comp_plain_class)? Asked once per class. */
static int ic_plain_class(Compiler *c, int k) {
  if (k < 0 || k >= c->nclasses || !c->ic->plain) return 0;
  /* (a reopened builtin answers its builtin's methods, so it is not one) */
  if (!c->ic->plain[k]) c->ic->plain[k] = comp_plain_class(c, k) && !is_builtin_reopen(c->classes[k].name) ? 2 : 1;
  return c->ic->plain[k] == 2;
}

/* Is the receiver of call `id` (self, without one) an instance of a plain
   class of the program, or main? */
static int ic_plain_receiver(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (!c->ic || !c->ic->typed) return 0;
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) {
    TyKind rt = comp_ntype(c, recv);
    return ty_is_object(rt) && ic_plain_class(c, ty_object_class(rt));
  }
  const Scope *sc = comp_scope_of(c, id);
  if (!sc || sc->is_cmethod) return 0;
  return sc->class_id >= 0 ? ic_plain_class(c, sc->class_id) : sc == c->scopes;
}

/* The core class of the value of `node` when its type has settled on a
   builtin value (a String, an Array with no program subclass, ...), else NULL */
static const char *ic_core_value(Compiler *c, int node) {
  if (!c->ic || !c->ic->typed || node < 0 || nt_kind(c->nt, node) == NK_SelfNode) return NULL;
  TyKind t = comp_ntype(c, node);
  return cr_ty_builtin_value(c, t) ? builtin_class_of_type(t) : NULL;
}
/* ...of the receiver of call `id` */
static const char *ic_core_receiver(Compiler *c, int id) {
  return ic_core_value(c, nt_ref(c->nt, id, "receiver"));
}

/* A super: the builtin of its def's name that the next ancestor is, when no
   ancestor of the program has the method (the plan's answer: its target is
   that ancestor's method, kept through the target). Called with the super's
   arguments and block on self. */
static int ic_super_calls(Compiler *c, int id, IcSink *s) {
  const Scope *sc = comp_scope_of(c, id);
  /* (none where an ancestor's method of the program's runs: ic_node_runs_builtin) */
  if (!c->ic || !c->ic->typed || !sc || sc->class_id < 0 || !sc->name || !ic_node_runs_builtin(c, id)) return 0;
  const char *name = comp_scope_def_name(c, sc);
  if (!name) return 0;
  /* one that raises CRuby's NoMethodError asks the receiving class for its name and its inspect */
  if (cplan_super_names_class(c, id)) { ic_push(s, "name", id, BCR_SELF, 0, NULL); ic_push(s, "inspect", id, BCR_SELF, 0, NULL); }
  if (!sc->is_cmethod && ic_plain_class(c, sc->class_id) && ic_class_rows(s, name, core_class_ancestors("Object"), id)) return s->n;
  if (bop_name_callbacks(name, NULL) < 0) return IC_ANY;
  ic_builtin_callbacks(s, name, NULL, id, BCR_ALL, 0);
  return s->n;
}

/* What ic_calls answers: the calls a pass could reach (the callbacks of a
   call's builtin only where a scope of the program defines them), all of the
   node's, or only its syntax rows. */
typedef enum { IC_REACHABLE, IC_ALL, IC_ROWS } IcMode;

/* The calls of node id into the sink. */
/* A Regexp a `when` or a pattern tests its subject against. The literal is no
   operand nt_implied_calls keeps, as it holds no object of the program's, but
   Regexp#=== hands the subject over as its argument and converts it through
   #to_str. */
static int ic_is_regexp(Compiler *c, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(c->nt, n);
  if (k == NK_RegularExpressionNode || k == NK_InterpolatedRegularExpressionNode) return 1;
  return c->ic && c->ic->typed && comp_ntype(c, n) == TY_REGEX;
}
static int ic_tests_regexp(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  static const char *const arrs[] = { "conditions", "requireds", "posts" };
  static const char *const refs[] = { "left", "right", "value" };
  switch (nt_kind(nt, id)) {
  case NK_InNode: case NK_MatchPredicateNode: case NK_MatchRequiredNode:
    return ic_is_regexp(c, nt_unguarded_pattern(nt, nt_ref(nt, id, "pattern")));
  case NK_WhenNode: case NK_ArrayPatternNode: case NK_FindPatternNode:
    for (size_t a = 0; a < sizeof arrs / sizeof arrs[0]; a++) {
      int n = 0;
      const int *el = nt_arr(nt, id, arrs[a], &n);
      for (int i = 0; i < n; i++) if (ic_is_regexp(c, el[i])) return 1;
    }
    return 0;
  case NK_AlternationPatternNode: case NK_CapturePatternNode:
    for (size_t r = 0; r < sizeof refs / sizeof refs[0]; r++)
      if (ic_is_regexp(c, nt_ref(nt, id, refs[r]))) return 1;
    return 0;
  default:
    return 0;
  }
}

static int ic_calls(Compiler *c, int id, IcSink *s, IcMode mode) {
  const NodeTable *nt = c->nt;
  if (nt_implied_super(nt, id)) return mode == IC_ROWS ? 0 : ic_super_calls(c, id, s);
  NtImplied rows[16];
  int nr = nt_implied_calls(nt, id, rows, 16), cnt = nr;
  NtImplied *big = NULL;
  const NtImplied *row = rows;
  if (nr > 16) {   /* a `when` with many conditions */
    big = sp_xmalloc(sizeof *big * (size_t)nr);
    nt_implied_calls(nt, id, big, nr);
    row = big;
  }
  for (int i = 0; i < cnt; i++) {
    ic_push(s, row[i].name, row[i].operand, 0, 0, row[i].target);
    /* the implied call of a core name is a call of the builtin on its
       operand: the elements of that operand and the operand itself, when it
       is a program subclass of the core class, are handed to its callbacks:
       those of the operand's class where its type tells it (an Array's to_a,
       which a splat calls, has none), else of every receiver */
    if (row[i].operand >= 0) {
      const char *core = row[i].operand != id ? ic_core_value(c, row[i].operand) : NULL;
      if (!core || ic_builtin_callbacks(s, row[i].name, core, row[i].operand, BCR_ELEM | BCR_SELF, 1) < 0)
        ic_builtin_callbacks(s, row[i].name, NULL, row[i].operand, BCR_ELEM | BCR_SELF, 1);
    }
    /* String's += also hands its argument to the builtin, just as a
       call of String#+ does. Other classes' + callbacks do not apply. */
    if (row[i].operand == id && nt_is_op_write_kind(nt_kind(nt, id)) && sp_streq(row[i].name, "+"))
      ic_builtin_callbacks(s, "+", "String", id, BCR_ARG, 1);
  }
  free(big);
  if (mode != IC_ROWS && ic_tests_regexp(c, id)) ic_builtin_callbacks(s, "===", "Regexp", id, BCR_ARG, 0);
  /* a case/in of several arms that none takes hands its subject to the error as the message, which is its to_str */
  if (mode != IC_ROWS && nt_kind(nt, id) == NK_CaseMatchNode && nt_ref(nt, id, "else_clause") < 0) {
    int arms = 0;
    nt_arr(nt, id, "conditions", &arms);
    if (arms > 1) ic_push(s, "to_str", nt_ref(nt, id, "predicate"), 0, 0, NULL);
  }
  /* an index-and/or-write is a call of `[]=` on its receiver with its index as the argument: the index's
     to_int is as much its callback as a call's */
  NodeKind nk = nt_kind(nt, id);
  if (mode != IC_ROWS && (nk == NK_CallNode || nk == NK_IndexAndWriteNode || nk == NK_IndexOrWriteNode || nk == NK_IndexOperatorWriteNode)) {
    const char *name = nk == NK_CallNode ? nt_str(nt, id, "name") : "[]=";
    if (!name) return s->n;
    if (nk == NK_CallNode && sp_streq(name, "__rtm_method_name") && cplan_builtin_call(c, id)) {
      if (s->roles & BCR_ARG) ic_push(s, "to_str", id, BCR_ARG, 0, NULL);
      return s->n;
    }
    /* A streaming helper still consumes the original operands. Survey
       their callbacks at the user's call, where their classes are known. */
    const char *from = nt_str(nt, id, "enum_stream_from");
    if (from && sp_streq(from, "first")) name = from;
    /* the count a copy of builtins/enumerable.rb converts (__enum_count_int,
       as min_by(n) and max_by(n) do): CRuby's rb_num2long asks it for to_int,
       as it asks a native count */
    if (nk == NK_CallNode && sp_streq(name, "__enum_count_int") && nt_ref(nt, id, "receiver") < 0) {
      if (s->roles & BCR_ARG) ic_push(s, "to_int", id, BCR_ARG, 0, NULL);
      return s->n;
    }
    /* an object a splat has the runtime spread (desugar_splat_to_a, split_kwsplat_calls) */
    if (nk == NK_CallNode && (sp_streq(name, "__splat_items") || sp_streq(name, "__splat_list")) && nt_ref(nt, id, "receiver") < 0) {
      if (s->roles & BCR_ARG) ic_push(s, "to_a", id, BCR_ARG, 0, NULL);
      return s->n;
    }
    /* an Array operation's operand the runtime converts (desugar_array_op_to_ary) */
    if (nk == NK_CallNode && (sp_streq(name, "__ary_operand") || sp_streq(name, "__ary_operand_boxed")) &&
        nt_ref(nt, id, "receiver") < 0) {
      if (s->roles & BCR_ARG) ic_push(s, "to_ary", id, BCR_ARG, 0, NULL);
      return s->n;
    }
    /* Hash[]'s one argument, or an element of the list it is (sp_hash_brackets_splat) */
    if (nk == NK_CallNode && nt_is_hash_brackets(nt, id) && (s->roles & BCR_ELEM)) ic_push(s, "to_ary", id, BCR_ELEM, 0, NULL);
    /* ENV converts both store operands and every values_at name through
       to_str. This singleton has no core class callback row. */
    if (nk == NK_CallNode && (sp_streq(name, "values_at") ||
                              (is_store_alias(name) && call_plain_argc(c, id) == 2))) {
      int recv = nt_ref(nt, id, "receiver");
      int env = c->ic && c->ic->typed ? env_value_recv(c, recv, comp_ntype(c, recv))
                : nt_kind(nt, recv) == NK_ConstantReadNode && nt_name_is(nt, recv, SYM_ENV);
      /* A boxed receiver can still be ENV. Keep callbacks of the other
         possible receivers too, including Array's index conversions. */
      int mixed = c->env_value_flows && c->ic && c->ic->typed && recv >= 0 &&
                  comp_ntype(c, recv) == TY_POLY && sp_streq(name, "values_at");
      if ((env || mixed) && (s->roles & BCR_ARG)) ic_push(s, "to_str", id, BCR_ARG, 0, NULL);
      if (env) return s->n;
    }
    /* a method a C extension defines receives values the extension's C code
       calls CRuby's protocol methods on (rb_num2long asks for to_int, and so
       on) and sends names it computes: any callback name, as for a core name
       the table does not cover */
    if (c->ic && c->ic->has_cext && anh_has(&c->ic->cext, name)) return IC_ANY;
    /* Queue.new(items) converts items through to_a (rb_convert_type). */
    if (nk == NK_CallNode && sp_streq(name, "new") && (s->roles & BCR_ARG)) {
      int an; const int *av = nt_call_args(nt, id, &an);
      if (call_plain_argc(c, id) == 1 || (an == 1 && nt_argv_has_splat(nt, av, an))) {
        int rv = nt_ref(nt, id, "receiver");
        if (rv >= 0 && nt_is_const_ref_kind(nt_kind(nt, rv))) {
          const char *rn = key_name(c, rv);
          if (rn && (sp_streq(rn, "Queue") || sp_streq(rn, "Thread::Queue")))
            ic_push(s, "to_a", id, BCR_ARG, 0, NULL);
        } else if (!ic_plain_receiver(c, id)) {
          ic_push(s, "to_a", id, BCR_ARG, 0, NULL);
        }
      }
    }
    /* SizedQueue#max= converts its argument with to_int (rb_num2long). The
       rows probe Queue, whose class has no max=, so the table has no row */
    if (nk == NK_CallNode && sp_streq(name, "max=") && (s->roles & BCR_ARG)) {
      int an; const int *av = nt_call_args(nt, id, &an);
      /* (one argument, or a sole splat whose element is the argument) */
      if (call_plain_argc(c, id) == 1 || (an == 1 && nt_argv_has_splat(nt, av, an))) {
        const char *qc = ic_core_receiver(c, id);
        if (qc ? sp_streq(qc, "Queue") : !ic_plain_receiver(c, id)) ic_push(s, "to_int", id, BCR_ARG, 0, NULL);
      }
    }
    /* The socket extension converts direction, level and option names. */
    if ((s->roles & BCR_ARG) && (sp_streq(name, "shutdown") || sp_streq(name, "getsockopt") ||
                                 sp_streq(name, "setsockopt")) && !ic_plain_receiver(c, id)) {
      ic_push(s, "to_str", id, BCR_ARG, 0, NULL);
      ic_push(s, "to_int", id, BCR_ARG, 0, NULL);
    }
    const BopCallback *any = NULL;
    int nany = bop_name_callbacks(name, &any);   /* the union over every receiver: no callback in it, none in a class's */
    if (nany == 0) return s->n;
    /* a call none of whose callbacks any scope defines keeps nothing */
    int defined = mode == IC_ALL || nany < 0;
    for (int i = 0; i < nany && !defined; i++) defined = (any[i].roles & s->roles) && ic_defined(c, any[i].name);
    if (!defined) return s->n;
    /* a builtin value answers its class's methods and Kernel's; an instance
       of a plain class, Object's, Kernel's and BasicObject's: those classes'
       callbacks of the name, not those of every receiver */
    const char *core = ic_core_receiver(c, id);
    char own[64];   /* the probe table's convention: a class's own row and Kernel's functions */
    if (core) snprintf(own, sizeof own, "%s Kernel", core);
    if (core ? ic_class_rows(s, name, own, id) : ic_plain_receiver(c, id) && ic_class_rows(s, name, core_class_ancestors("Object"), id)) return s->n;
    if (nany < 0) return IC_ANY;
    ic_builtin_callbacks(s, name, NULL, id, BCR_ALL, 0);
  }
  return s->n;
}

int ic_node_calls(Compiler *c, int id, IcCall *out, int max) {
  IcSink s = { out, max, 0, NULL, BCR_HANDED };
  int n = ic_calls(c, id, &s, IC_REACHABLE);
  /* (asked only of a node that lists some: ic_node_runs_builtin) */
  return n && !ic_node_runs_builtin(c, id) ? 0 : n;
}

int ic_node_calls_name(Compiler *c, int id, const char *name, int class_side) {
  IcSink s = { NULL, 0, 0, name, BCR_ALL };
  int n = ic_calls(c, id, &s, IC_ALL);
  return n == IC_ANY ? ic_core_callback(name, class_side) : n > 0;
}

/* A node whose === rows test a pattern it holds: an `in` clause, a pattern of patterns, a `=>` or `in` test */
static int ic_pattern_host_kind(NodeKind k) {
  switch (k) {
  case NK_InNode: case NK_ArrayPatternNode: case NK_FindPatternNode: case NK_HashPatternNode: case NK_AlternationPatternNode:
  case NK_CapturePatternNode: case NK_MatchPredicateNode: case NK_MatchRequiredNode:
  case NK_PinnedVariableNode: case NK_PinnedExpressionNode:
    return 1;
  default:
    return 0;
  }
}
int ic_operand_host(Compiler *c, int op) {
  const NodeTable *nt = c->nt;
  const int *par = op >= 0 ? comp_parent_map(c) : NULL;
  for (int up = par ? par[op] : -1; up >= 0; up = par[up]) {
    NodeKind k = nt_kind(nt, up);
    if (k == NK_CallNode || k == NK_SuperNode || k == NK_ForwardingSuperNode || k == NK_YieldNode || k == NK_WhenNode ||
        k == NK_EmbeddedStatementsNode || k == NK_EmbeddedVariableNode || ic_pattern_host_kind(k)) return up;
    /* (`in K if g`: the guard's wrapper of the clause's pattern K) */
    if (nt_is_cond_kind(k) && par[up] >= 0 && nt_kind(nt, par[up]) == NK_InNode && nt_unguarded_pattern(nt, up) == op) continue;
    if (k != NK_ArgumentsNode && k != NK_ParenthesesNode && k != NK_StatementsNode && k != NK_KeywordHashNode && k != NK_AssocNode) break;
  }
  return op;
}

int ic_held_rows_name(Compiler *c, int id, const char *name) {
  const NodeTable *nt = c->nt;
  IcSink s = { NULL, 0, 0, name, BCR_ALL };
  for (int i = 0, n = nt_num_refs(nt, id); i < n; i++) {
    int ch = nt_ref_at(nt, id, i);
    if (ch >= 0 && ic_calls(c, ch, &s, IC_ROWS) > 0) return 1;
  }
  for (int i = 0, n = nt_num_arrs(nt, id); i < n; i++) {
    int ne = 0;
    const int *el = nt_arr_at(nt, id, i, &ne);
    for (int j = 0; j < ne; j++)
      if (el[j] >= 0 && ic_calls(c, el[j], &s, IC_ROWS) > 0) return 1;
  }
  return 0;
}

/* A class object is handed over in the CLASS role, or is the receiver whose
   own hook the builtin calls (HOOK), or a node's syntax calls it on a class
   (a class header's inherited, a constant read's const_missing, a backtick
   in a class method); an object of the class in any other role (a program
   subclass as the receiver, an argument, an element, a block's answer, a
   port, a loaded object, a name asked through rb_check_funcall), or by a
   node's syntax. */
int ic_core_callback(const char *name, int class_side) {
  /* (an object it makes is no value it is handed; json's generator calls to_json only where the program has json) */
  unsigned roles = builtin_name_unloaded(name) ? 0 : bop_callback_roles(name) & BCR_HANDED;
  if (class_side) return (roles & (BCR_CLASS | BCR_HOOK)) != 0 || (nt_implied_name_sides(name) & NTS_CLASS) != 0;
  return (roles & ~(unsigned)(BCR_CLASS | BCR_HOOK)) != 0 || (nt_implied_name_sides(name) & NTS_INST) != 0;
}

int ic_extra_callbacks(const char *name, const char **out, int cap) {
  static const struct { const char *name; const char *cbs[3]; } tbl[] = {
    { "new",                 { "<=>", "to_path", "to_a" } },
    { "find",                { "call", NULL, NULL } },
    { "detect",              { "call", NULL, NULL } },
    { "printf",              { "to_int", "to_i", "to_f" } },
    { "__kw_hash",           { "to_hash", NULL, NULL } },
    { "__blk_conv",          { "to_proc", NULL, NULL } },
    { "remove_const",        { "to_str", NULL, NULL } },
    { "__rtm_method_name",   { "to_str", NULL, NULL } },
    { "values_at",           { "to_str", NULL, NULL } },
    { "__enum_count_int",    { "to_int", NULL, NULL } },
    { "max=",                { "to_int", NULL, NULL } },
    { "__splat_items",       { "to_a", NULL, NULL } },
    { "__ary_operand",       { "to_ary", NULL, NULL } },
    { "__ary_operand_boxed", { "to_ary", NULL, NULL } },
    { "__hash_brackets_splat", { "to_ary", NULL, NULL } },
    { "shutdown",            { "to_str", "to_int", NULL } },
    { "getsockopt",          { "to_str", "to_int", NULL } },
    { "setsockopt",          { "to_str", "to_int", NULL } },
  };
  if (!name || cap <= 0) return 0;
  int n = 0;
  if (is_store_alias(name)) { out[n++] = "to_str"; return n; }
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++) {
    if (!sp_streq(name, tbl[i].name)) continue;
    for (int j = 0; j < 3 && tbl[i].cbs[j] && n < cap; j++) out[n++] = tbl[i].cbs[j];
    return n;
  }
  return 0;
}

/* ---- may the operand hold an object of the program's ---- */

/* The program class a receiver node names as a class value: a constant of a
   program class, `self.class` (or `obj.class` of a typed object), or self in a
   class method. -1 when it is none of these. */
static int ic_class_receiver(Compiler *c, int id, int recv) {
  const NodeTable *nt = c->nt;
  const Scope *sc = comp_scope_of(c, id);
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode)
    return sc && sc->class_id >= 0 && sc->is_cmethod ? sc->class_id : -1;
  if (nt_kind(nt, recv) == NK_ConstantReadNode) return const_node_class_index(c, recv);
  if (nt_kind(nt, recv) == NK_CallNode && nt_name_is(nt, recv, SYM_CLASS) &&
      nt_ref(nt, recv, "arguments") < 0) {
    int r = nt_ref(nt, recv, "receiver");
    if (r < 0 || nt_kind(nt, r) == NK_SelfNode) return sc && sc->class_id >= 0 && !sc->is_cmethod ? sc->class_id : -1;
    return ty_is_object(comp_ntype(c, r)) ? ty_object_class(comp_ntype(c, r)) : -1;
  }
  return -1;
}

/* A receiverless call in a method of module `mod` runs one of the program's
   when it does with self an instance of every class that includes the module,
   and of Object where the module is included at the top level: the plan's
   answer for each. */
static int ic_module_runs(Compiler *c, int id, int mod) {
  int includers = 0;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    int has = 0;
    for (int j = 0; j < ci->nincluded_mods && !has; j++) has = ci->included_mods[j] == mod;
    if (!has) continue;
    if (comp_class_is_module(c, &c->classes[k]) || cplan_user_in(c, id, k, CPX_TARGET | CPX_OWN).mi < 0) return 0;
    includers++;
  }
  for (int j = 0; j < c->ntoplevel_includes; j++) {
    if (c->toplevel_includes[j] != mod) continue;
    int obj = comp_core_class(c, CORE_OBJECT);
    if (obj < 0 || cplan_user_in(c, id, obj, CPX_TARGET | CPX_OWN).mi < 0) return 0;
    includers++;
  }
  return includers > 0;
}

/* See implicit_calls.h. A call runs a method of the program's, and so no builtin of its name, by the call plan's
   answer, asked of the classes the receiver (or self, without one) can be: a typed object's class has the method, a
   class value's class has it as a class method, a module's includers all have it, or a receiverless call names a def
   at the top level; or the class is a plain one and the name is neither Object's nor Kernel's, so the call finds
   nothing. A super runs one where the plan binds it to an ancestor's method of the program. */
int ic_node_runs_builtin(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (!c->ic || !c->ic->typed) return 1;
  if (nt_implied_super(nt, id)) return cplan_user(c, id).mi < 0;
  const char *name = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  if (!name || (c->ic->has_cext && anh_has(&c->ic->cext, name))) return 1;
  int recv = nt_ref(nt, id, "receiver"), cls = -1;
  int ccls = ic_class_receiver(c, id, recv);
  if (ccls >= 0 && call_target(c, id, ccls, name, CT_CMETHOD, NULL) >= 0) return 0;
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) {
    TyKind rt = comp_ntype(c, recv);
    if (!ty_is_object(rt)) return 1;
    cls = ty_object_class(rt);
  }
  else {
    const Scope *sc = comp_scope_of(c, id);
    if (sc && sc->class_id >= 0 && !sc->is_cmethod) cls = sc->class_id;
  }
  if (recv < 0 && call_target(c, id, -1, name, CT_TOP, NULL) >= 0) return 0;
  if (cls < 0) return 1;
  if (recv < 0 && comp_class_is_module(c, &c->classes[cls])) return !ic_module_runs(c, id, cls);
  /* (the call as written: not a target an emission view renames it to, a `!=` lowered through the program's `==`,
     which the builtin runs as its callback. On an object of a class below, a == may still run Comparable's, which asks
     that class's <=> and compares the answer with 0) */
  if (cplan_user_in(c, id, cls, CPX_TARGET | CPX_OWN).mi >= 0)
    return is_eqeq_name(name) && cplan_eq_by_comparable_below(c, id, cls);
  return !(ic_plain_class(c, cls) && !object_instance_method_name(name));
}

/* Does program-method call `id` hand an object to a String parameter? The call converts the object through #to_str
   (emit_obj_conv): the callback is the call's own, and the method the call runs never names it. */
int ic_call_converts_to_str(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!c->ic || !c->ic->typed || !name) return 0;
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  int has_obj = 0;
  for (int a = 0; a < an && !has_obj; a++) {
    if (nt_kind(nt, av[a]) != NK_KeywordHashNode) {
      TyKind at = comp_ntype(c, av[a]);
      has_obj = ty_is_object(at) || at == TY_POLY;
      continue;
    }
    int en = 0; const int *el = nt_arr(nt, av[a], "elements", &en);
    for (int e = 0; el && e < en && !has_obj; e++) {
      int val = nt_ref(nt, el[e], "value");
      TyKind vt = val >= 0 ? comp_ntype(c, val) : TY_UNKNOWN;
      has_obj = ty_is_object(vt) || vt == TY_POLY;
    }
  }
  if (!has_obj) return 0;
  /* a package's native_func, which the module's constant calls in C: its :string arguments convert the same way */
  int recv = nt_ref(nt, id, "receiver");
  int nvi = c->n_native_funcs > 0 && recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv))
              ? comp_native_find(c, const_key_at(c, recv), name) : -1;
  if (nvi >= 0) {
    const NativeFunc *nf = &c->native_funcs[nvi];
    for (int a = 0; a < an && a < nf->nargs; a++) {
      TyKind at = comp_ntype(c, av[a]);
      if (sp_streq(nf->args[a], "string") && (ty_is_object(at) || at == TY_POLY)) return 1;
    }
  }
  /* (the method the call plan binds, and the parameters the call's layout gives each argument) */
  int mi = cplan_user_fresh(c, id).mi;
  if (mi < 0) return 0;
  Scope *m = &c->scopes[mi];
  ArgLayout L;
  call_layout(c, m, av, an, &L);
  int hit = 0;
  for (int i = 0; i < m->nparams && !hit; i++) {
    LocalVar *lv = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
    if (!lv || !(lv->type == TY_STRING || (lv->type == TY_POLY && lv->rbs_box == 3))) continue;
    if (L.from[i] == ARG_BY_NAME && L.kwh >= 0) {
      /* (a keyword the hash names by a literal symbol binds the parameter of that name) */
      int en = 0; const int *el = nt_arr(nt, L.kwh, "elements", &en);
      for (int e = 0; el && e < en && !hit; e++) {
        int key = nt_ref(nt, el[e], "key"), val = nt_ref(nt, el[e], "value");
        TyKind vt = val >= 0 ? comp_ntype(c, val) : TY_UNKNOWN;
        hit = key >= 0 && val >= 0 && nt_kind(nt, key) == NK_SymbolNode && nt_str(nt, key, "value") &&
              sp_streq(nt_str(nt, key, "value"), m->pnames[i]) && (ty_is_object(vt) || vt == TY_POLY);
      }
      continue;
    }
    int a = layout_plain_arg(c, m, av, &L, i);
    TyKind at = a >= 0 ? comp_ntype(c, a) : TY_UNKNOWN;
    hit = a >= 0 && (ty_is_object(at) || at == TY_POLY);
  }
  arg_layout_free(&L);
  return hit;
}

/* A value of a builtin type (cr_ty_builtin_value) calls a method of its
   builtin class, never one of a program's class: unless the program reopened a
   builtin class with a method of that name (the name is not one only plain
   classes hold). A value typed String may be an instance of a String
   subclass that answers the name with a method of its own
   (comp_strsub_own_classes), which the call plan's String arms reach
   (cplan_to_ary_takes). */
static int ic_builtin_only(Compiler *c, TyKind t, const char *name) {
  if (!c->ic || !anh_has(&c->ic->class_only, name)) return 0;
  if (t == TY_POLY) return 0;
  int nown = 0;
  if ((ty_is_string(t)) && c->has_arysub && (comp_strsub_own_classes(c, name, STROWN_ANY, &nown), nown > 0)) return 0;
  return cr_ty_builtin_value(c, t);
}

/* A boxed value (an Integer that may outgrow a machine word under promote)
   that the class facts show holds no class of the program's is a builtin value
   too (cr_recv_builtin_value). */
static int ic_boxed_builtin(Compiler *c, int node, const char *name) {
  if (comp_ntype(c, node) != TY_POLY || !c->ic || !anh_has(&c->ic->class_only, name)) return 0;
  const ClsSet *cs = cls_fact_node(c, node);
  return cs && cs->n == 0;
}

static int ic_may_be_object(Compiler *c, int node, const char *name) {
  if (node < 0) return 1;
  /* A yield shared by multiple splat sites may be builtin at the
     first site and need a program object's to_a at another. */
  if (nt_kind(c->nt, node) == NK_YieldNode && nt_int(c->nt, node, "splat_value", 0)) return 1;
  return !ic_builtin_only(c, comp_ntype(c, node), name) && !ic_boxed_builtin(c, node, name);
}

/* Can the elements of the value of `node` be objects of the program's? A
   collection of builtin values cannot; anything not known to be one can. */
static int ic_type_holds(Compiler *c, TyKind t, const char *name, int depth) {
  if (depth > 4) return 1;
  if (ty_is_array(t)) {
    TyKind et = ty_array_elem(t);
    return ic_type_holds(c, et, name, depth + 1) || (!cr_ty_builtin_value(c, et) && !ty_is_array(et) && !ty_is_hash(et));
  }
  if (ty_is_hash(t))
    return ic_type_holds(c, ty_hash_key(t), name, depth + 1) || ic_type_holds(c, ty_hash_val(t), name, depth + 1) ||
           (!cr_ty_builtin_value(c, ty_hash_key(t)) && !ty_is_array(ty_hash_key(t)) && !ty_is_hash(ty_hash_key(t))) ||
           (!cr_ty_builtin_value(c, ty_hash_val(t)) && !ty_is_array(ty_hash_val(t)) && !ty_is_hash(ty_hash_val(t)));
  if (t == TY_RANGE || t == TY_STR_RANGE || t == TY_FLOAT_RANGE) return 0;
  return !ic_builtin_only(c, t, name);
}

static int ic_may_hold_elems(Compiler *c, int node, const char *name) {
  if (node < 0) return 1;
  /* a boxed Range of objects, Array or Hash is a builtin to the class facts,
     but its members, which the walk hands succ, <=> and ==, are the program's */
  return ic_type_holds(c, comp_ntype(c, node), name, 0) &&
         (!ic_boxed_builtin(c, node, name) || c->ic->obj_range || c->ic->obj_coll);
}

/* the last statement's node of a block's body, -1 when it has none */
int ic_block_value(const NodeTable *nt, int blk) {
  int body = nt_ref(nt, blk, "body"), n = 0;
  const int *stmts;
  if (body < 0) return -1;
  if (nt_kind(nt, body) != NK_StatementsNode) return body;
  stmts = nt_arr(nt, body, "body", &n);
  return n > 0 ? stmts[n - 1] : -1;
}

int ic_operand_may_hold(Compiler *c, const IcCall *k) {
  const NodeTable *nt = c->nt;
  if (!c->ic || !c->ic->typed) return 1;
  if (!k->role) return k->operand < 0 ? 1 : ic_may_be_object(c, k->operand, k->name);
  int call = k->operand;
  /* the argument of a `when` or a pattern's Regexp#=== is the subject it tests
     (ic_tests_regexp); a nested pattern's is a part of it, which may be anything */
  if (k->role == BCR_ARG && call >= 0 && ic_tests_regexp(c, call)) {
    const int *par = comp_parent_map(c);
    int subj = -1, up = par[call];
    NodeKind ck = nt_kind(nt, call);
    if (ck == NK_MatchPredicateNode || ck == NK_MatchRequiredNode) subj = nt_ref(nt, call, "value");
    else if ((ck == NK_WhenNode || ck == NK_InNode) && up >= 0) subj = nt_ref(nt, up, "predicate");
    if ((ck == NK_WhenNode || ck == NK_InNode) && subj < 0) return 0;   /* a case with no subject tests each condition alone */
    return subj < 0 || ic_may_be_object(c, subj, k->name);
  }
  /* The argument of a slot's String#+ is its RHS. A user-defined
     operator does not ask that argument for a String. */
  if (k->recv && k->role == BCR_ARG) {
    int arg = nt_ref(nt, call, "value");
    if (!ic_may_be_object(c, arg, k->name)) return 0;
    HolderRef h;
    if (holder_of_node(c, call, &h) && h.r.kind != RK_BOXED && h.r.as_ty != TY_STRING && h.r.as_ty != TY_UNKNOWN) return 0;
    /* A method already taken away on every possible argument need
       not be compiled. Uncertain versions use the bridge's guard. */
    const ClsSet *cs = cls_fact_node(c, arg);
    if (!cs || cs->all || !cs->n) return 1;
    for (int i = cls_set_next(cs, -1); i >= 0; i = cls_set_next(cs, i))
      if (!cplan_conversion_removed(c, call, i, k->name)) return 1;
    return 0;
  }
  /* Other implied receivers have no arguments or block. */
  int recv = k->recv ? call : nt_ref(nt, call, "receiver"), args = k->recv ? -1 : nt_ref(nt, call, "arguments"), an = 0;
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  int blk = k->recv ? -1 : nt_ref(nt, call, "block");
  /* a forwarding super hands on its def's own arguments and block */
  if (!k->recv && nt_kind(nt, call) == NK_ForwardingSuperNode && k->role != BCR_SELF) return 1;
  switch (k->role) {
  case BCR_ARG:
  case BCR_CLASS:
    for (int i = 0; i < an; i++) {
      int arg = av[i];
      if (nt_kind(nt, arg) == NK_SplatNode) {
        if (ic_may_hold_elems(c, nt_ref(nt, arg, "expression"), k->name)) return 1;
      } else if (ic_may_be_object(c, arg, k->name)) return 1;
    }
    return 0;
  case BCR_ELEM:
    if (recv < 0 || ic_may_hold_elems(c, recv, k->name)) return 1;
    for (int i = 0; i < an; i++) if (ic_may_hold_elems(c, av[i], k->name)) return 1;
    return 0;
  case BCR_BLOCK:
    if (blk < 0) return 0;
    if (nt_kind(nt, blk) != NK_BlockNode) return 1;
    return ic_may_be_object(c, ic_block_value(nt, blk), k->name);
  case BCR_SELF:
    return recv < 0 || ic_may_be_object(c, recv, k->name);
  case BCR_PORT:
    /* an object is the port when it is handed over: `$stdout = obj` is a write
       of a port global, whose row keeps that object's write at the assignment,
       so the $stdout a puts writes to adds nothing */
    for (int i = 0; i < an; i++) if (ic_may_be_object(c, av[i], k->name)) return 1;
    return 0;
  default:
    return 1;   /* an object the data builds, a name asked, a class's own hook: they do not depend on a type */
  }
}

/* See implicit_calls.h. */
int ic_node_may_call_program(Compiler *c, int id) {
  IcCall buf[64], *calls = buf;
  int k = ic_node_calls(c, id, buf, 64);
  if (k == 0) return 0;
  if (k == IC_ANY) return 1;
  if (k > 64) {
    calls = sp_xmalloc(sizeof *calls * (size_t)k);
    ic_node_calls(c, id, calls, k);
  }
  int r = 0;
  for (int i = 0; i < k && !r; i++) r = ic_defined(c, calls[i].name) && ic_operand_may_hold(c, &calls[i]);
  if (calls != buf) free(calls);
  return r;
}

/* ---- may a method ask == of an object of the program's ---- */

/* A value is open when == on it may run the program's code: an object, a
   collection that may hold one, or a value the types and the class facts do not
   settle. A number, a String, a Symbol, nil, a class and a collection of those
   are closed, unless the program gives a core class an == or a <=> (eq_core). */
static int ieq_open_type(Compiler *c, TyKind t) {
  if (ty_is_array(t)) return ieq_open_type(c, ty_array_elem(t));
  if (ty_is_hash(t)) return ieq_open_type(c, ty_hash_key(t)) || ieq_open_type(c, ty_hash_val(t));
  return t != TY_CLASS && !cr_ty_builtin_value(c, t);
}
static int ieq_open_core(int core) {
  static const int closed[] = { CORE_INTEGER, CORE_FLOAT, CORE_RATIONAL, CORE_COMPLEX, CORE_STRING, CORE_SYMBOL, CORE_NILCLASS,
                                CORE_TRUECLASS, CORE_FALSECLASS, CORE_CLASS, CORE_MODULE, CORE_TIME, CORE_REGEXP, CORE_MATCHDATA };
  for (size_t i = 0; i < sizeof closed / sizeof closed[0]; i++) if (core == closed[i]) return 0;
  return 1;
}
static int ieq_open(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || c->ic->eq_core) return 1;
  if (nt_kind(nt, node) == NK_ArrayNode) {   /* (a literal holds what it is written with) */
    int n = 0;
    const int *el = nt_arr(nt, node, "elements", &n);
    for (int i = 0; i < n; i++) if (ieq_open(c, el[i])) return 1;
    return 0;
  }
  if (comp_ntype(c, node) != TY_POLY) return ieq_open_type(c, comp_ntype(c, node));
  const ClsSet *cs = cls_fact_node(c, node);
  int k = cs ? cls_set_next(cs, -1) : -1;
  if (!cs || cs->all || cs->os || (k >= 0 && k < c->cls_fact_ncls) || (k < 0 && !cls_bk_any(cs))) return 1;
  for (k = 0; k <= CLS_BK_OTHER; k++) if (cls_bk_has(cs, k) && ieq_open_core(k)) return 1;
  return 0;
}

/* May call `name` on the value of recv run code that value carries, which the
   text of the call does not show: a Proc's, a Method's, or the default block of
   a Hash (which a dig may reach through an Array or a Struct)? */
static int ieq_runs_carried(Compiler *c, int recv, const char *name) {
  TyKind t = recv < 0 ? TY_VOID : comp_ntype(c, recv);
  if (t == TY_PROC || t == TY_METHOD || t == TY_CURRY) return 1;
  if (prog_has_hash_default_block(c) &&
      (sp_streq(name, "dig") || ((ty_is_hash(t) || t == TY_POLY) && (is_aref_name(name) || sp_streq(name, "values_at") || sp_streq(name, "default"))))) return 1;
  return t == TY_POLY && is_proc_invoke(name) && cls_fact_may_hold_builtin(c, recv, CORE_PROC);
}

/* A value whose === hands what it is given to no ==: a class, nil, true, false, a Symbol */
static int ieq_eqq_quiet(Compiler *c, int node) {
  TyKind t = comp_ntype(c, node);
  return !c->ic->eq_core && (t == TY_CLASS || t == TY_NIL || t == TY_BOOL || t == TY_SYMBOL);
}
/* Is a value that call id hands over in one of `roles` open? */
static int ieq_role_open(Compiler *c, int id, unsigned roles) {
  const NodeTable *nt = c->nt;
  int n = 0, recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), v = blk >= 0 ? ic_block_value(nt, blk) : -1;
  const int *av = nt_call_args(nt, id, &n);
  if ((roles & (BCR_SELF | BCR_ELEM)) && ieq_open(c, recv)) return 1;
  for (int i = 0; (roles & (BCR_ARG | BCR_ELEM)) && i < n; i++) if (ieq_open(c, av[i])) return 1;
  return (roles & BCR_BLOCK) && v >= 0 && ieq_open(c, v);
}
/* May call k, one of those node id makes unnamed, run the program's code? */
static int ieq_call_open(Compiler *c, int id, const IcCall *k) {
  const NodeTable *nt = c->nt;
  if (is_eqeq_name(k->name) || sp_streq(k->name, "<=>"))   /* (Comparable's == and Kernel's <=> are no methods of the program's) */
    return !k->role || k->recv ? ieq_open(c, k->operand) : ieq_role_open(c, id, k->role);
  if (!k->role && is_case_eq(k->name) && k->operand >= 0) {   /* a number's or a String's === asks what it tests */
    int up = nt_kind(nt, id) == NK_WhenNode ? comp_parent_map(c)[id] : -1;
    return !ieq_eqq_quiet(c, k->operand) && (ieq_open(c, k->operand) || up < 0 || ieq_open(c, nt_ref(nt, up, "predicate")));
  }
  if (!ic_defined(c, k->name)) return 0;
  if (k->role != BCR_ASKED || nt_kind(nt, id) != NK_CallNode) return ic_operand_may_hold(c, k);
  /* (a respond_to? or a method_missing, asked of what the call is handed: ic_operand_may_hold takes any object) */
  return ieq_role_open(c, id, BCR_ARG | BCR_BLOCK | (nt_ref(nt, id, "receiver") < 0 ? 0u : BCR_SELF));
}

/* Does node id of method m's text ask == of an open value, or run code the walk
   does not see? Beside the methods of the program's it names, which the walk
   enters. */
static int ieq_node(Compiler *c, const Scope *m, int id) {
  const NodeTable *nt = c->nt;
  NodeKind nk = nt_kind(nt, id);
  int call = nk == NK_CallNode, recv = nt_ref(nt, id, "receiver"), n = 0;
  if ((nk == NK_IndexAndWriteNode || nk == NK_IndexOrWriteNode || nk == NK_IndexOperatorWriteNode) && ieq_runs_carried(c, recv, "[]")) return 1;
  if (call || nt_implied_super(nt, id)) {
    const char *name = call ? nt_str(nt, id, "name") : comp_scope_def_name(c, m);
    int blk = nt_ref(nt, id, "block"), x = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
    if (!name || x >= 0 || (call && ieq_runs_carried(c, recv, name))) return 1;
    if (is_eqeq_name(name) && ieq_open(c, recv)) return 1;   /* (a superclass's == it finds may be Comparable's below) */
    if (!ic_node_runs_builtin(c, id)) return 0;
  }
  IcCall buf[64], *calls = buf;
  IcSink s = { buf, 64, 0, NULL, BCR_HANDED };
  if (ic_calls(c, id, &s, IC_ALL) == IC_ANY) return 1;
  n = s.n;
  if (n > 64) {   /* a `when` with many conditions */
    calls = sp_xmalloc(sizeof *calls * (size_t)n);
    s = (IcSink){ calls, n, 0, NULL, BCR_HANDED };
    ic_calls(c, id, &s, IC_ALL);
  }
  int r = 0;
  for (int i = 0; i < n && !r; i++) r = ieq_call_open(c, id, &calls[i]);
  if (calls != buf) free(calls);
  return r;
}

/* The methods call or super id enters: cplan_entries' and, for a call of a builtin that builds an object, the initialize
   of the program's it runs -- of the class a `raise` is given, a Data's `with` or a boxed `[]` */
static int ieq_entries(Compiler *c, int id, int *out) {
  const NodeTable *nt = c->nt;
  int n = cplan_entries(c, id, out, CPT_MAX), recv = nt_ref(nt, id, "receiver"), mi = -1;
  if (n == CPT_UNKNOWN || nt_kind(nt, id) != NK_CallNode || !ic_node_runs_builtin(c, id)) return n;
  const char *name = nt_str(nt, id, "name");
  if (n < CPT_MAX && (mi = cplan_raise_initialize(c, id)) >= 0) out[n++] = mi;
  int exc = cplan_raise_class_value(c, id), with = is_with_name(name), aref = is_aref_name(name) && recv >= 0 && comp_ntype(c, recv) == TY_POLY;
  for (int k = 0; (exc || with || aref) && k < c->nclasses; k++) {
    if (exc ? !class_is_exc_subclass(c, k) : with ? !c->classes[k].is_data : !cplan_aref_builds(c, id, k)) continue;
    if ((mi = cplan_new_arm_initialize(c, id, k)) < 0) continue;
    if (n == CPT_MAX) return CPT_UNKNOWN;
    out[n++] = mi;
  }
  return n;
}

enum { IEQ_READ = 1, IEQ_ASKS = 2 };   /* (IcState.eq) its text is read or waits to be; it asks */
static void ieq_ask(struct IcState *st, int mi) {
  if (st->eq[mi] & IEQ_ASKS) return;
  st->eq[mi] |= IEQ_ASKS;
  st->eq_ask[st->neq_ask++] = mi;
}
static void ieq_enter(struct IcState *st, int mi) {
  if (st->eq[mi] & IEQ_READ) return;
  st->eq[mi] |= IEQ_READ;
  st->eq_read[st->neq_read++] = mi;
}
/* The text of method mi from node id: what it asks, and the methods it calls */
static void ieq_text(Compiler *c, int mi, int id) {
  struct IcState *st = c->ic;
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) == NK_DefNode || (st->eq[mi] & IEQ_ASKS)) return;
  int tg[CPT_MAX], n = nt_kind(nt, id) == NK_CallNode || nt_implied_super(nt, id) ? ieq_entries(c, id, tg) : 0;
  if (n == CPT_UNKNOWN || ieq_node(c, &c->scopes[mi], id)) { ieq_ask(st, mi); return; }
  for (int i = 0; i < n; i++) {
    if (st->eq[tg[i]] & IEQ_ASKS) { ieq_ask(st, mi); return; }
    ieq_enter(st, tg[i]);
    SP_VEC_ENSURE(st->eq_calls, st->capeq_calls, st->neq_calls + 1, 64);
    st->eq_calls[st->neq_calls] = (IcCaller){ mi, st->eq_callers[tg[i]] };
    st->eq_callers[tg[i]] = ++st->neq_calls;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) ieq_text(c, mi, ch);
}

/* See implicit_calls.h. */
int ic_method_asks_eq(Compiler *c, int mi) {
  struct IcState *st = c->ic;
  if (mi < 0 || mi >= c->nscopes) return 0;
  if (!st || !st->typed) return 1;
  if (!st->eq) {
    size_t ns = (size_t)c->nscopes;
    st->eq = sp_xcalloc(ns, 1);
    st->eq_callers = sp_xcalloc(ns, sizeof(int));
    st->eq_read = sp_xmalloc(ns * sizeof(int));
    st->eq_ask = sp_xmalloc(ns * sizeof(int));
    for (int s = 0; s < c->nscopes; s++) {
      const char *nm = c->scopes[s].name;
      if (nm && (c->scopes[s].class_id < 0 || c->scopes[s].is_cmethod) && (sp_streq(nm, "==") || sp_streq(nm, "===") || sp_streq(nm, "<=>"))) st->eq_core = 1;
    }
    for (int k = 0; k < c->nclasses; k++)
      if (is_builtin_reopen(c->classes[k].name) &&
          (cplan_op_hook(c, k, "==", 1).mi >= 0 || cplan_op_hook(c, k, "<=>", 1).mi >= 0)) st->eq_core = 1;
  }
  ieq_enter(st, mi);
  for (; st->eq_read_at < st->neq_read; st->eq_read_at++) {
    int r = st->eq_read[st->eq_read_at], def = c->scopes[r].def_node;
    ieq_text(c, r, c->scopes[r].body);
    if (def >= 0) ieq_text(c, r, nt_ref(c->nt, def, "parameters"));
  }
  for (; st->eq_ask_at < st->neq_ask; st->eq_ask_at++)
    for (int e = st->eq_callers[st->eq_ask[st->eq_ask_at]]; e; e = st->eq_calls[e - 1].next) ieq_ask(st, st->eq_calls[e - 1].from);
  return (st->eq[mi] & IEQ_ASKS) != 0;
}

/* the text for --dump-implicit: the node and what it calls */
void ic_cause(Compiler *c, int node, const IcCall *k, char *buf, size_t n) {
  const NodeTable *nt = c->nt;
  const char *file = nt_file_path(nt, (int)nt_int(nt, node, "node_file", 0));
  int line = (int)nt_int(nt, node, "node_line", 0);
  if (!k->role) {
    snprintf(buf, n, "%s line %d@%s: %s", nt_type(nt, node), line, file, k->name);
    return;
  }
  const char *role = k->role == BCR_ARG ? "ARG" : k->role == BCR_ELEM ? "ELEM" : k->role == BCR_BLOCK ? "BLOCK" :
                     k->role == BCR_SELF ? "SELF" : k->role == BCR_CLASS ? "CLASS" : k->role == BCR_PORT ? "PORT" :
                     k->role == BCR_ASKED ? "ASKED" : k->role == BCR_HOOK ? "HOOK" : k->role == BCR_MADE ? "MADE" : "LOADED";
  snprintf(buf, n, "%s line %d@%s: %s of %s", k->recv ? nt_type(nt, node) : "call", line, file, k->name, role);
}

/* ---- what the reachability walk collects (for --dump-implicit alone) ---- */

static void ic_clear(struct IcState *st) {
  for (int i = 0; i < st->nmarks; i++) { free(st->marks[i].name); free(st->marks[i].cause); }
  free(st->marks);
  for (int i = 0; i < st->nlive; i++) { free(st->live[i].name); free(st->live[i].cause); }
  free(st->live);
  anh_free(&st->class_only);
  anh_free(&st->defined);
  anh_free(&st->cext);
  anh_free(&st->live_set);
  free(st->plain);
  free(st->eq); free(st->eq_callers); free(st->eq_calls); free(st->eq_read); free(st->eq_ask);
  memset(st, 0, sizeof *st);
}

void ic_free(Compiler *c) {
  if (!c->ic) return;
  ic_clear(c->ic);
  free(c->ic);
  c->ic = NULL;
}

void ic_begin(Compiler *c, int typed) {
  if (!c->ic) {
    c->ic = sp_xcalloc(1, sizeof *c->ic);
  }
  ic_clear(c->ic);
  c->ic->typed = typed;
  c->ic->plain = sp_xcalloc((size_t)c->nclasses + 1, 1);
  for (int s = 0; s < c->nscopes; s++) {
    const char *nm = c->scopes[s].name;
    if (!nm) continue;
    if (!anh_has(&c->ic->defined, nm)) anh_add(&c->ic->defined, nm);
    /* (a conversion a method_missing answers is defined by the helper that calls it: desugar_conv_method_missing) */
    const char *conv = NULL;
    if (conv_hook_is_mm(c, s) && synth_stands_for(nm, 0, &conv) && !anh_has(&c->ic->defined, conv)) anh_add(&c->ic->defined, conv);
    if (cext_scope(c, s) && !anh_has(&c->ic->cext, nm)) { anh_add(&c->ic->cext, nm); c->ic->has_cext = 1; }
  }
  for (int k = 0; k < c->nclasses; k++)
    for (int i = 0; i < c->classes[k].naliases; i++) {
      const char *an = c->classes[k].alias_new[i];
      if (an && !anh_has(&c->ic->defined, an)) anh_add(&c->ic->defined, an);
    }
  cr_class_only_names(c, &c->ic->class_only);   /* also the untyped passes' (g_cr_untyped) */
  for (int id = 0; typed && !c->ic->obj_range && id < c->nt->count; id++)
    c->ic->obj_range = comp_ntype(c, id) == TY_OBJ_RANGE;
  for (int id = 0; typed && !c->ic->obj_coll && id < c->nt->count; id++) {
    TyKind t = comp_ntype(c, id);
    if (ty_is_array(t)) c->ic->obj_coll = !cr_ty_builtin_value(c, ty_array_elem(t));
    else if (ty_is_hash(t)) c->ic->obj_coll = !cr_ty_builtin_value(c, ty_hash_key(t)) || !cr_ty_builtin_value(c, ty_hash_val(t));
  }
}

void ic_scope(Compiler *c, int scope) {
  if (c->ic) c->ic->scope = scope;
}

int ic_defined(const Compiler *c, const char *name) {
  return c->ic && anh_has(&c->ic->defined, name);
}

void ic_record(Compiler *c, const char *name, const char *cause) {
  struct IcState *st = c->ic;
  if (!st || !g_dump_implicit) return;
  SP_VEC_ENSURE(st->marks, st->capmarks, st->nmarks + 1, 64);
  IcMark *m = &st->marks[st->nmarks++];
  m->name = sp_xstrdup(name);
  m->cause = sp_xstrdup(cause);
  m->scope = st->scope;
}

void ic_end(Compiler *c) {
  struct IcState *st = c->ic;
  if (!st) return;
  for (int i = 0; i < st->nmarks; i++) {
    const IcMark *m = &st->marks[i];
    if (m->scope < 0 || m->scope >= c->nscopes || !c->scopes[m->scope].reachable) continue;
    if (m->name[0] != '*' && anh_has(&st->live_set, m->name)) continue;
    SP_VEC_ENSURE(st->live, st->caplive, st->nlive + 1, 64);
    IcLive *l = &st->live[st->nlive++];
    l->name = sp_xstrdup(m->name);
    l->cause = sp_xstrdup(m->cause);
    if (m->name[0] != '*') anh_add(&st->live_set, l->name);
  }
}

/* ---- --dump-implicit ---- */

static int ic_live_cmp(const void *a, const void *b) {
  return strcmp(((const IcLive *)a)->name, ((const IcLive *)b)->name);
}

void ic_dump(Compiler *c, FILE *out) {
  struct IcState *st = c->ic;
  if (!st) return;
  qsort(st->live, (size_t)st->nlive, sizeof *st->live, ic_live_cmp);
  for (int i = 0; i < st->nlive; i++) fprintf(out, "%s %s\n", st->live[i].name[0] == '*' ? "any" : "live", st->live[i].cause);
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (!sc->name || !sc->reachable || sc->def_node < 0 || nt_int(c->nt, sc->def_node, "node_file", 0) != 0) continue;
    fprintf(out, "def %s%s%s line %d\n", sc->class_id >= 0 ? c->classes[sc->class_id].name : "", sc->class_id >= 0 ? (sc->is_cmethod ? "." : "#") : "",
            sc->name, (int)nt_int(c->nt, sc->def_node, "node_line", 0));
  }
}
