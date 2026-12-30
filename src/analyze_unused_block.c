/* analyze_unused_block.c -- a literal block on a call that never runs it.

     xs.take(2) { |*| break 9 }     ->  xs.take(2)
     include(T) { } if true         ->  include(T) if true
     Queue.new { }                  ->  Queue.new

   CRuby makes the call and drops the block, whichever method answers. A
   block left on the call hid its shape from the passes that read one
   (a declaration, a dispatch, a blockless row), and a `break` in it gave
   the call a second type. So the block is taken off before any of them
   runs, where each method the call may reach is known to leave it unused:

     - the builtin methods of the name, by the generated BlockUse rows;
     - the program's own, by their bodies: no yield, no block parameter
       read or handed on, no super past them, no block_given?.

   The rest keep their block: a name some method of uses it, one the
   program may define where the tree does not show it, and any call beside
   a method_missing that takes one. */
#include "analyze_internal.h"
#include "sp_strtab.h"

/* Does a builtin class or module answer the name in any way? */
static int ub_builtin_answers(const char *nm) {
  return builtin_name_answered_any(nm) || core_method_name_any(nm) || sp_streq(nm, "define");
}
/* The names the BlockUse rows do not settle and that leave a block unused: the probe's pool holds no module, no
   instance variable's name and no private method, and a String it scrubs is valid. */
static int ub_unproved_ignores(const char *nm) {
  static const char *const names[] = {
    "include", "extend", "private", "public", "protected", "module_function", "initialize_copy",
    "instance_variable_get", "instance_variable_set", "instance_variable_defined?", "remove_instance_variable",
    "class_variable_get", "class_variable_set", "class_variable_defined?", "remove_class_variable",
    "const_get", "const_set", "const_defined?", "remove_const", "const_source_location",
    "is_a?", "kind_of?", "instance_of?", "instance_method", "public_instance_method", "alias_method",
    "method", "public_method", "singleton_method",
    "transpose", "bytesplice", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* Does every builtin instance method of the name leave a block unused? */
static int ub_builtin_ignores(const char *nm) {
  /* (a Proc's [] and === hand it to the Proc; scrub runs it on an invalid String; an exception class's exception
     is its new) */
  static const char *const uses[] = { "[]", "===", "scrub", "scrub!", "exception", NULL };
  for (int i = 0; uses[i]; i++) if (sp_streq(nm, uses[i])) return 0;
  return ub_unproved_ignores(nm) || builtin_name_ignores_block(nm);
}

typedef struct {
  const NodeTable *nt;
  const int *par;
  SpStrSet defs;     /* the names the program defines */
  SpStrSet uses;     /* ... and those of them a definition of which may use its block */
  SpStrSet classes;  /* the names its class and module headers and its constant writes give */
  SpStrSet written;  /* the names its constant writes and const_set give, by any path */
  int *hdr, *hdr_next; int nhdr;   /* the class headers, each with the next one of its name */
  SpStrIntMap hdr_by;              /* ... by name, the first */
  SpStrSet made_in;  /* the classes an `initialize`, `new` or `allocate` that may use its block is written in */
  int made_any;      /* one is written where the tree does not tell the class (ub_owner_name), or in Object */
  int data_define;   /* a `def Data.define` of the file's own statements, its node + 1: Data's own runs no block after it */
  int any;           /* a definition whose name or body the tree does not show */
  SpStrIntMap *new_memo;   /* ub_new_ignores' answers by class name */
} UbProgram;

/* Does code under root read the block of the method it is in? A plain super hands it to a method of the same name,
   which is read on its own; one in a define_method's block hands it to another's. */
static int ub_reads_block(const NodeTable *nt, int root, const char *bp) {
  int n = 0, uses = 0, sup = 0, dm = 0;
  int *ids = nt_subtree_ids((NodeTable *)nt, &root, 1, &n);
  for (int i = 0; i < n && !uses; i++) {
    const char *nm = nt_str(nt, ids[i], "name");
    const char *lit;
    switch (nt_kind(nt, ids[i])) {
      case NK_YieldNode: case NK_ForwardingArgumentsNode: uses = 1; break;
      case NK_BlockArgumentNode: uses = nt_ref(nt, ids[i], "expression") < 0; break;
      case NK_LocalVariableReadNode: uses = bp && nm && sp_streq(nm, bp); break;
      case NK_SuperNode: case NK_ForwardingSuperNode: sup |= nt_ref(nt, ids[i], "block") < 0; break;
      case NK_CallNode:
        dm |= nm && (sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method"));
        uses = nm && (is_local_reflection(nm) || sp_streq(nm, "block_given?") || sp_streq(nm, "iterator?"));
        break;
      case NK_SymbolNode: case NK_StringNode:
        lit = vis_arg_name(nt, ids[i]);
        uses = lit && (sp_streq(lit, "block_given?") || sp_streq(lit, "iterator?"));
        break;
      default: break;
    }
  }
  free(ids);
  return uses || (sup && dm);
}
static const char *ub_block_param(const NodeTable *nt, int params) {
  if (nt_kind(nt, params) == NK_BlockParametersNode) params = nt_ref(nt, params, "parameters");
  int bp = params >= 0 ? nt_ref(nt, params, "block") : -1;
  return bp >= 0 ? nt_str(nt, bp, "name") : NULL;
}
/* The name of the class whose methods or singleton methods the definition at node adds to: the constant it is
   written on (`def K.new`, `class << K`, `K.define_singleton_method`), else the class body it is a statement of.
   NULL where the tree does not tell: under a block or another def, on any other receiver, in a module. */
static const char *ub_owner_name(const UbProgram *u, int node) {
  const NodeTable *nt = u->nt;
  int on = nt_kind(nt, node) == NK_AliasMethodNode ? -1 : nt_ref(nt, node, "receiver");
  for (int p = node;;) {
    if (on >= 0 && nt_kind(nt, on) != NK_SelfNode)
      return nt_is_const_ref_kind(nt_kind(nt, on)) ? nt_str(nt, on, "name") : NULL;
    on = -1;
    p = u->par ? u->par[p] : -1;
    if (p < 0) return NULL;
    switch (nt_kind(nt, p)) {
      case NK_ClassNode: return nt_str(nt, nt_ref(nt, p, "constant_path"), "name");
      case NK_SingletonClassNode: on = nt_ref(nt, p, "expression"); break;
      case NK_ModuleNode: case NK_ProgramNode: case NK_BlockNode: case NK_LambdaNode: case NK_DefNode: return NULL;
      default: break;
    }
  }
}
static void ub_define(UbProgram *u, const char *nm, int uses, int node) {
  const NodeTable *nt = u->nt;
  sp_strset_add_copy(&u->defs, nm, 256);
  if (!uses) return;
  if (sp_streq(nm, "initialize") || sp_streq(nm, "new") || sp_streq(nm, "allocate")) {
    const char *hn = ub_owner_name(u, node);
    /* (Object's are every object's, Class's and Module's every class's) */
    if (!hn || sp_streq(hn, "Object") || sp_streq(hn, "BasicObject") || sp_streq(hn, "Class") || sp_streq(hn, "Module")) u->made_any = 1;
    else sp_strset_add_copy(&u->made_in, hn, 64);
  }
  sp_strset_add_copy(&u->uses, nm, 256);
  if (sp_streq(nm, "method_missing")) u->any = 1;
}
/* A constant written by any form: the last name of its path, or NULL where the tree does not spell it */
static void ub_const_written(UbProgram *u, const char *nm) {
  if (!nm) { u->made_any = 1; return; }
  sp_strset_add_copy(&u->classes, nm, 256);
  sp_strset_add_copy(&u->written, nm, 256);
}
/* A call that defines methods: what it defines may use a block, or the name is not one the tree spells */
static void ub_defining_call(UbProgram *u, int id, const char *nm) {
  const NodeTable *nt = u->nt;
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  if (sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method")) {
    int blk = nt_ref(nt, id, "block");
    const char *lit = an > 0 ? vis_arg_name(nt, av[0]) : NULL;
    int uses = !(an == 1 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode &&
                 !ub_reads_block(nt, blk, ub_block_param(nt, nt_ref(nt, blk, "parameters"))));
    if (lit) ub_define(u, lit, uses, id);
    else if (uses) u->any = 1;
    return;
  }
  if (sp_streq(nm, "const_set") && an == 2) ub_const_written(u, vis_arg_name(nt, av[0]));
  /* The recorder lists the owner first, then the method name and, for an alias, the original name. */
  int cext_alias = sp_streq(nm, "__cext_alias");
  if (cext_alias || sp_streq(nm, "__cext_method")) {
    for (int k = 1; k < an && k <= 1 + cext_alias; k++) {
      const char *lit = vis_arg_name(nt, av[k]);
      if (lit) ub_define(u, lit, 1, id);
    }
    return;
  }
  /* (the text of one, or a function of C's that may take a callback) */
  static const char *const evals[] = { "eval", "class_eval", "module_eval", "instance_eval", NULL };
  for (int i = 0; evals[i]; i++) if (sp_streq(nm, evals[i]) && an > 0 && nt_ref(nt, id, "block") < 0) u->any = 1;
  static const char *const maker[] = { "def_delegator", "def_delegators", "def_instance_delegator", "def_instance_delegators",
    "instance_delegate", "delegate", "def_single_delegator", "def_single_delegators", "single_delegate",
    "attach_function", "native_func", "native_method", "refine_method", NULL };
  for (int i = 0; maker[i]; i++) {
    if (!sp_streq(nm, maker[i])) continue;
    for (int k = 0; k < an; k++) {
      const char *lit = vis_arg_name(nt, av[k]);
      if (lit) ub_define(u, lit, 1, id);
      else u->any = 1;
    }
  }
}
/* `alias new old`: new uses its block where old may. A round over the pairs, until one changes nothing. */
static void ub_aliases(UbProgram *u, const int *pairs, int npairs) {
  const NodeTable *nt = u->nt;
  for (int changed = 1; changed;) {
    changed = 0;
    for (int i = 0; i < npairs; i++) {
      const char *nn, *on;
      if (nt_kind(nt, pairs[i]) == NK_CallNode) {
        int an = 0; const int *av = nt_call_args(nt, pairs[i], &an);
        nn = an == 2 ? vis_arg_name(nt, av[0]) : NULL;
        on = an == 2 ? vis_arg_name(nt, av[1]) : NULL;
      }
      else {
        nn = vis_arg_name(nt, nt_ref(nt, pairs[i], "new_name"));
        on = vis_arg_name(nt, nt_ref(nt, pairs[i], "old_name"));
      }
      if (!nn || !on) { u->any = 1; continue; }
      int known = sp_strset_has(&u->uses, nn);   /* (its class may be another's: recorded below still) */
      int def = sp_strset_has(&u->defs, on);
      int uses = sp_strset_has(&u->uses, on) || (def ? ub_builtin_answers(on) && !ub_builtin_ignores(on) : !ub_builtin_ignores(on));
      if (!known && (uses || !sp_strset_has(&u->defs, nn))) changed = 1;
      ub_define(u, nn, uses, pairs[i]);
    }
  }
}
static int ub_is_const(const NodeTable *nt, int n, const char *k) {
  const char *nm = n >= 0 && nt_kind(nt, n) == NK_ConstantReadNode ? nt_str(nt, n, "name") : NULL;
  return nm && sp_streq(nm, k);
}
static int ub_top_statement(const UbProgram *u, int id) {
  int p = u->par[id];
  return p >= 0 && nt_kind(u->nt, p) == NK_StatementsNode && u->par[p] >= 0 && nt_kind(u->nt, u->par[p]) == NK_ProgramNode;
}
static void ub_read_program(UbProgram *u) {
  const NodeTable *nt = u->nt;
  int *pairs = NULL, npairs = 0, pcap = 0, cap = 0, ncap = 0;
  u->new_memo = sp_xcalloc(1, sizeof *u->new_memo);
  for (int id = 0; id < nt->count && !u->any; id++) {
    const char *nm;
    switch (nt_kind(nt, id)) {
      case NK_DefNode:
        nm = nt_str(nt, id, "name");
        if (nm) ub_define(u, nm, ub_reads_block(nt, id, ub_block_param(nt, nt_ref(nt, id, "parameters"))), id);
        if (nm && sp_streq(nm, "define") && ub_is_const(nt, nt_ref(nt, id, "receiver"), "Data") && ub_top_statement(u, id)) u->data_define = id + 1;
        break;
      case NK_ClassNode:
        nm = nt_str(nt, nt_ref(nt, id, "constant_path"), "name");
        if (nm) {
          SP_VEC_ENSURE(u->hdr, cap, u->nhdr + 1, 64);
          SP_VEC_ENSURE(u->hdr_next, ncap, u->nhdr + 1, 64);
          u->hdr[u->nhdr] = id;
          u->hdr_next[u->nhdr] = sp_strint_get(&u->hdr_by, nm, -1);
          sp_strint_put_copy(&u->hdr_by, nm, u->nhdr++, 128);
        }
        /* fall through */
      case NK_ModuleNode:
        sp_strset_add_copy(&u->classes, nt_str(nt, nt_ref(nt, id, "constant_path"), "name"), 256);
        break;
      case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode: case NK_ConstantOperatorWriteNode:
      case NK_ConstantTargetNode: case NK_ConstantPathTargetNode:
        ub_const_written(u, nt_str(nt, id, "name"));
        break;
      case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
      case NK_ConstantPathOperatorWriteNode:
        ub_const_written(u, nt_str(nt, nt_ref(nt, id, "target"), "name"));
        break;
      case NK_SymbolNode: case NK_StringNode:
        /* (`send(:define_method, n)`, `method(:alias_method)`) */
        nm = vis_arg_name(nt, id);
        if (nm && (sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method") || sp_streq(nm, "alias_method") ||
                   sp_streq(nm, "class_eval") || sp_streq(nm, "module_eval") || sp_streq(nm, "instance_eval"))) u->any = 1;
        if (nm && sp_streq(nm, "const_set")) u->made_any = 1;
        break;
      case NK_AliasMethodNode: case NK_CallNode:
        nm = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : "alias_method";
        if (!nm) break;
        if (sp_streq(nm, "alias_method")) {
          SP_VEC_ENSURE(pairs, pcap, npairs + 1, 32);
          pairs[npairs++] = id;
        }
        else ub_defining_call(u, id, nm);
        break;
      default: break;
    }
  }
  if (!u->any) ub_aliases(u, pairs, npairs);
  free(pairs);
}

/* Does `K.new { }` leave the block unused: is each class the program gives the name built on one that does, up to
   Object, a record or a builtin whose row says so, with no initialize or new on the way that uses one? */
static int ub_new_ignores_ask(const UbProgram *u, const char *k, int depth);
static int ub_new_ignores(const UbProgram *u, const char *k, int depth) {
  int v = sp_strint_get(u->new_memo, k, -1);
  if (v >= 0) return v;
  sp_strint_put_copy(u->new_memo, k, 0, 64);   /* (classes of one name in two modules may be each other's parents) */
  v = ub_new_ignores_ask(u, k, depth);
  sp_strint_put_copy(u->new_memo, k, v, 64);
  return v;
}
static int ub_new_ignores_ask(const UbProgram *u, const char *k, int depth) {
  const NodeTable *nt = u->nt;
  const char *seen = NULL;
  int own = 0, builtin = is_builtin_class_name(k) || builtin_cmethod_row(k, "new") != NULL;
  if (depth > 64) return 0;
  if (u->made_any || sp_strset_has(&u->made_in, k) || sp_strset_has(&u->written, k)) return 0;
  if (sp_streq(k, "Object")) return 1;
  /* (no row: Time's and Range's own new, whose fields the probe's pool does not fit) */
  int bare = sp_streq(k, "Time") || sp_streq(k, "Range");
  if (builtin && !bare && builtin_cmethod_block_use(k, "new", NULL, NULL) != BU_IGNORES) return 0;
  for (int i = sp_strint_get(&u->hdr_by, k, -1); i >= 0; i = u->hdr_next[i]) {
    own = 1;
    int sup = nt_ref(nt, u->hdr[i], "superclass");
    if (sup < 0) continue;
    const char *sn = nt_is_const_ref_kind(nt_kind(nt, sup)) ? nt_str(nt, sup, "name") : NULL;
    /* (a reopening writes the superclass again) */
    if (sn && seen && sp_streq(sn, seen)) continue;
    seen = sn;
    if (!sn || (!sp_streq(sn, k) && !sp_streq(sn, "Object") && !sp_streq(sn, "BasicObject") && !ub_new_ignores(u, sn, depth + 1))) return 0;
  }
  return own || builtin;
}

/* Does a call of nm on recv (-1: self) reach only methods that leave a block unused? */
static int ub_call_ignores(const UbProgram *u, int recv, const char *nm) {
  const NodeTable *nt = u->nt;
  const char *k = recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)) ? nt_str(nt, recv, "name") : NULL;
  if (sp_streq(nm, "new")) return k && ub_new_ignores(u, k, 0);
  if (sp_strset_has(&u->uses, nm)) return 0;
  int ign = ub_builtin_ignores(nm);
  if (!ign && (!sp_strset_has(&u->defs, nm) || ub_builtin_answers(nm))) return 0;
  /* (a builtin class or constant: its class-side row, or a method every class has) */
  if (k && (!sp_strset_has(&u->classes, k) || is_builtin_class_name(k) || is_builtin_module_name(k))) {
    BlockUse b = builtin_cmethod_block_use(k, nm, NULL, NULL);
    if (b == BU_IGNORES) return 1;
    return b == BU_UNPROVED && !builtin_cmethod_row(k, nm) &&
      (ub_unproved_ignores(nm) || builtin_method_block_use("Object", nm, NULL, NULL) == BU_IGNORES ||
       builtin_method_block_use("Module", nm, NULL, NULL) == BU_IGNORES);
  }
  return 1;
}

/* Is call id a `Data.define` below the program's own `def Data.define`, in one file, which leaves its block unused? */
static int ub_own_data_define(const UbProgram *u, int id, const char *nm) {
  const NodeTable *nt = u->nt;
  int def = u->data_define - 1;
  /* (a BEGIN runs ahead of the def, wherever it is written) */
  for (int p = def >= 0 ? u->par[id] : -1; p >= 0; p = u->par[p]) if (nt_kind(nt, p) == NK_PreExecutionNode) return 0;
  return def >= 0 && sp_streq(nm, "define") && ub_is_const(nt, nt_ref(nt, id, "receiver"), "Data") && !sp_strset_has(&u->uses, nm) &&
    id > def && nt_int(nt, id, "node_file", 0) == nt_int(nt, def, "node_file", 0) &&
    nt_int(nt, id, "node_line", 0) > nt_int(nt, def, "node_line", 0);
}

/* The call as the program's method or a builtin's reads it: through `send(:name, ...)` */
static const char *ub_called_name(const NodeTable *nt, int id) {
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !is_send_family(nm)) return nm;
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  return an > 0 ? vis_arg_name(nt, av[0]) : NULL;
}

/* The program as the pass below read it, kept for the sends of a run-time name (unused_block_name): 0 until read */
static UbProgram ub_kept;
static int ub_kept_read = 0;

int unused_block_name(const char *nm) {
  return ub_kept_read && !ub_kept.any && ub_call_ignores(&ub_kept, -1, nm);
}

int desugar_unused_literal_blocks(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  UbProgram u;
  int changed = 0, read = 0, sends = 0, n = nt->count;
  memset(&u, 0, sizeof u);
  u.nt = nt;
  for (int id = 0; id < n; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int blk = nt_ref(nt, id, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    const char *nm = ub_called_name(nt, id);
    if (!nm && nt_str(nt, id, "name") && is_send_family(nt_str(nt, id, "name"))) sends = 1;
    if (!nm || (!sp_streq(nm, "new") && !ub_is_const(nt, nt_ref(nt, id, "receiver"), "Data") && !ub_builtin_ignores(nm) && ub_builtin_answers(nm))) continue;
    if (!read) {
      u.par = nt_parents_pin(nt);
      ub_read_program(&u);
      nt_parents_unpin(nt);
      u.par = NULL;
      read = 1;
    }
    if (u.any) break;
    if (!sp_streq(nm, nt_str(nt, id, "name")) && sp_strset_has(&u.defs, nt_str(nt, id, "name"))) continue;
    u.par = nt_parents_pin(nt);
    int skip = !ub_own_data_define(&u, id, nm) && !ub_call_ignores(&u, nt_ref(nt, id, "receiver"), nm);
    if (!skip) {
      /* (`defined?(x.m { })` is "expression", as `defined?(x.m)` is not) */
      int p = u.par[id];
      while (p >= 0 && (nt_kind(nt, p) == NK_ParenthesesNode || nt_kind(nt, p) == NK_StatementsNode)) p = u.par[p];
      if (p >= 0 && nt_kind(nt, p) == NK_DefinedNode) skip = 1;
    }
    nt_parents_unpin(nt);
    u.par = NULL;
    if (skip) continue;
    /* (the nodes under the block hold nothing, so no walk by id finds a write, a def or a call in them) */
    int bn = 0, *ids = nt_subtree_ids(nt, &blk, 1, &bn);
    nt_node_set_ref(nt, id, "block", -1);
    for (int i = 0; i < bn; i++) nt_node_reset(nt, ids[i], "NilNode");
    free(ids);
    changed = 1;
  }
  if (sends && !read) {
    u.par = nt_parents_pin(nt);
    ub_read_program(&u);
    nt_parents_unpin(nt);
    u.par = NULL;
    read = 1;
  }
  ub_kept = u;
  ub_kept_read = read;
  return changed;
}
