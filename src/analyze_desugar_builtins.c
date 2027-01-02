/* analyze_desugar_builtins.c -- Ruby-written builtins/ (Enumerable, Integer,
 * Float, Comparable, Monitor) and builtin-splat/iter desugaring, split out of
 * analyze_desugar.c. */
#include <ctype.h>
#include "analyze_desugar_builtins.h"
#include "call_plan.h"
#include "method_table_check.h"
#include "value_origin.h"
/* ---- builtins/: Enumerable written in Ruby (builtins/enumerable.rb) ----
   The file is a root the parse loads for a program that mentions one of
   its names (spinel_parse.c, sp_graph_boot). Its `module Enumerable` reopen would
   register a class of that name, which no builtin receiver dispatches
   through, and would bring the class machinery along for a program that
   never asks for it. So, before the scopes are built, each definition
   becomes a top-level function that takes its receiver as the first
   parameter:

     module Enumerable                  def __enum_each_with_object(__self, memo)
       def each_with_object(memo)   ->    __self.each { |x| yield x, memo }
         each { |x| yield x, memo }       memo
         memo                           end
       end
     end

   `self` reads as `__self`, a receiverless call that is not a Kernel
   function goes to `__self`, and the module node is dropped. The inliner
   then specializes the function for every call site's receiver type, as it
   does for any yielding method the program wrote. The calls are rewritten
   onto these functions inside the fixpoint (desugar_builtin_enum_calls),
   once the receiver's type is known. */

int builtin_enum_name_index(const char *name) {
  if (!name) return -1;
  for (int i = 0; i < sp_builtin_enum_names_n; i++)
    if (sp_streq(sp_builtin_enum_names[i], name)) return i;
  return -1;
}

/* The visibility the method m takes in a class or module body, as a walk
   of the body in program order meets its statements (ahead of `before` and
   outside it): a def of m (no receiver) takes its section's, set by the
   last bare `public` / `private` / `protected` / `module_function` above it
   (a body starts public), a def a visibility call wraps takes that call's,
   and a later `private :m` (any of the four, the name a literal) changes
   it. module_function leaves the instance method private. Nested classes,
   defs and singleton classes are not entered. */
typedef struct {
  int sect;   /* the section's visibility, BVIS_* */
  int vis;    /* m's, once seen */
  int seen;
} BodyVis;
/* the visibility a receiverless visibility call gives an instance method:
   BVIS_*, 0 for another call */
int body_vis_word(const NodeTable *nt, int n) {
  if (nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "receiver") >= 0 || nt_ref(nt, n, "block") >= 0) return 0;
  const char *cn = nt_str(nt, n, "name");
  int v = cn ? visibility_of_name(cn) : 0;
  return v == BVIS_MODULE_FUNCTION ? BVIS_PRIVATE : v;
}
static void body_vis_walk(const NodeTable *nt, int n, const char *m, int before, BodyVis *st) {
  if (n < 0 || n == before) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode) {
    const char *dn = nt_str(nt, n, "name");
    int ord = (int)nt_int(nt, n, "fw_from", n);
    if (ord < before && nt_ref(nt, n, "receiver") < 0 && dn && sp_streq(dn, m)) { st->seen = 1; st->vis = st->sect; }
    return;
  }
  if (nt_is_module_body_kind(k)) return;
  if (k == NK_CallNode && n < before && sce_pending_stmt_defines(nt, n, m)) { st->seen = 1; st->vis = st->sect; return; }
  int vis = body_vis_word(nt, n);
  if (vis) {
    int an = 0; const int *av = nt_call_args(nt, n, &an);
    if (an == 0) { if (n < before) st->sect = vis; return; }
    for (int q = 0; q < an; q++) {
      if (nt_kind(nt, av[q]) == NK_DefNode) {
        const char *dn = nt_str(nt, av[q], "name");
        if (av[q] < before && nt_ref(nt, av[q], "receiver") < 0 && dn && sp_streq(dn, m)) { st->seen = 1; st->vis = vis; }
        continue;
      }
      const char *ln = vis_arg_name(nt, av[q]);
      if (ln && sp_streq(ln, m) && n < before && st->seen) st->vis = vis;
    }
    return;
  }
  for (int j = 0, _nr = nt_num_refs(nt, n); j < _nr; j++) body_vis_walk(nt, nt_ref_at(nt, n, j), m, before, st);
  for (int j = 0, _na = nt_num_arrs(nt, n); j < _na; j++) {
    int _an = 0; const int *_ids = nt_arr_at(nt, n, j, &_an);
    for (int q = 0; q < _an; q++) body_vis_walk(nt, _ids[q], m, before, st);
  }
}

/* does a builtin value that an Enumerable method is copied for (an Array, a
   Hash, a Range, an Enumerator) answer a method of this name itself? A
   private Kernel function it also answers (`select`) is reached through the
   receiver, which is a method of its class ahead of Kernel's. */
static const char *bi_receiver_class(int i) {
  static const char *const recvs[] = { "Array", "Hash", "Range", "Enumerator", NULL };
  return recvs[i];
}
static int bi_enum_receivers_answer(const char *nm) {
  for (int i = 0; bi_receiver_class(i); i++) if (builtin_instance_method_known(bi_receiver_class(i), nm)) return 1;
  return 0;
}
/* the scalar containers (desugar_builtin_scalar_defs, below): the one a
   class or module of this name is, or -1, and the receiver kinds its
   calls are rewritten for */
static int bx_of_name(const char *mn);
static int bx_recv_concrete(int bx, TyKind rt);
/* the builtin classes a copy of a method of the class or module cls is
   made for, the i-th of them, NULL past the last: Enumerable's receivers
   above, else the classes of the kinds the container's calls are
   rewritten for (bx_recv_concrete: an Integer or a Float for a Comparable
   copy), each once, cls itself for a kind with no builtin class name */
static const char *bi_copy_receiver(const char *cls, int i) {
  if (is_enumerable_module_name(cls)) return bi_receiver_class(i);
  int bx = bx_of_name(cls);
  if (bx < 0) return i == 0 ? cls : NULL;
  for (int k = TY_UNKNOWN; k < TY_TRAITS_N; k++) {
    const char *nm = builtin_class_of_type((TyKind)k);
    if (!bx_recv_concrete(bx, (TyKind)k)) continue;
    if (!nm) nm = cls;
    /* only the first kind of a class counts (TY_INT and TY_BIGINT) */
    int first = 1;
    for (int j = TY_UNKNOWN; j < k && first; j++) {
      const char *pj = builtin_class_of_type((TyKind)j);
      first = !bx_recv_concrete(bx, (TyKind)j) || !sp_streq(pj ? pj : cls, nm);
    }
    if (first && i-- == 0) return nm;
  }
  return NULL;
}
/* does one of those receivers answer a method of this name itself? */
static int bi_receiver_answers(const char *cls, const char *nm) {
  for (int i = 0; bi_copy_receiver(cls, i); i++) if (builtin_instance_method_known(bi_copy_receiver(cls, i), nm)) return 1;
  return 0;
}

/* the classes and modules a walk over includes has reached, by full key */
typedef struct { char **keys; int n; } BiSeen;

/* has the walk reached the class or module `leaf` in namespace ns (as
   fwd_ns_key spells it, "" for the top level)? If not, it now has. */
static int bi_seen(BiSeen *seen, const char *ns, const char *leaf) {
  char full[512];
  snprintf(full, sizeof full, "%s%s::", ns, leaf);
  for (int i = 0; i < seen->n; i++) if (sp_streq(seen->keys[i], full)) return 1;
  char **g = (char **)realloc(seen->keys, sizeof(char *) * (size_t)(seen->n + 1));
  if (!g) return 1;
  seen->keys = g; seen->keys[seen->n++] = sp_xstrdup(full);
  return 0;
}
static void bi_seen_free(BiSeen *seen) {
  for (int i = 0; i < seen->n; i++) free(seen->keys[i]);
  free(seen->keys);
}

/* The namespace the class or module node id is a constant of, its owner:
   fwd_ns_key's, but "" for a rooted path (`module M; class ::Integer`
   opens the top-level Integer). The namespace its body reads constants
   in is another matter (fwd_lex_ctx). */
static void bi_owner_ns(const NodeTable *nt, int id, char *key, size_t cap) {
  key[0] = '\0';
  int cp = nt_ref(nt, id, "constant_path");
  if (!(nt_kind(nt, cp) == NK_ConstantPathNode && nt_ref(nt, cp, "parent") < 0)) fwd_ns_key(nt, id, key, cap);
}

/* is node id a class or module body that opens `leaf` in namespace ns?
   key gets the namespace its body reads constants in */
static int bi_opens(const NodeTable *nt, int id, const char *ns, const char *leaf, char *key, size_t cap) {
  NodeKind k = nt_kind(nt, id);
  const char *cn = nt_is_class_or_mod_kind(k) ? class_def_name(nt, id) : NULL;
  if (!cn || !sp_streq(cn, leaf)) return 0;
  bi_owner_ns(nt, id, key, cap);
  if (!sp_streq(key, ns)) return 0;
  fwd_key_add(key, cap, cn);
  return 1;
}

/* the module such an argument names, read in a body's namespace key: its
   name, *at its namespace; NULL when it names no module of the program */
static const char *bi_mixin_module(const NodeTable *nt, int arg, const char *key, char *at, size_t cap) {
  int is_mod = 0;
  at[0] = '\0';
  return fwd_resolve_const(nt, key, arg, NULL, FWD_MODULES | FWD_EXACT, at, cap, &is_mod) && is_mod
         ? nt_str(nt, arg, "name") : NULL;
}

/* does a class or module the program opens as `leaf` in namespace ns
   define a method nm, wrapped in a visibility call or not, or does a module
   one of its bodies includes or prepends? A class or module the walk has
   reached already answers no (a cycle of includes). */
static int bi_body_defines(const NodeTable *nt, const char *ns, const char *leaf, const char *nm, BiSeen *seen) {
  if (bi_seen(seen, ns, leaf)) return 0;
  for (int id = 0; id < nt->count; id++) {
    char key[512], at[512];
    if (!bi_opens(nt, id, ns, leaf, key, sizeof key)) continue;
    int bn = 0; const int *bb = nt_arr(nt, nt_ref(nt, id, "body"), "body", &bn);
    for (int j = 0; j < bn; j++) {
      int d = fwd_body_def(nt, bb[j]);
      if (d >= 0 && nt_ref(nt, d, "receiver") < 0 && sp_streq(nt_str(nt, d, "name"), nm)) return 1;
      int prep; const int *av; int an = mixin_stmt_args(nt, bb[j], &prep, &av);
      for (int a = 0; a < an; a++) {
        const char *ml = bi_mixin_module(nt, av[a], key, at, sizeof at);
        if (ml && bi_body_defines(nt, at, ml, nm, seen)) return 1;
      }
    }
  }
  return 0;
}

/* is nm defined on the chain of the receivers a copy of a method of the
   top-level class or module cls serves: by cls (and the modules it takes
   in) and by the builtin receivers its copies are made for
   (bi_copy_receiver; bi_body_defines) */
static int own_chain_defines(const NodeTable *nt, const char *cls, const char *nm) {
  BiSeen seen = { NULL, 0 };
  int o = bi_body_defines(nt, "", cls, nm, &seen);
  for (int i = 0; !o && bi_copy_receiver(cls, i); i++)
    o = bi_body_defines(nt, "", bi_copy_receiver(cls, i), nm, &seen);
  bi_seen_free(&seen);
  return o;
}

/* the visibility (BVIS_*) the program's bodies of the class or module
   `leaf` in ns (bi_opens) leave its method nm with (body_vis_walk) */
static int bi_body_visibility(const NodeTable *nt, const char *ns, const char *leaf, const char *nm) {
  BodyVis st = { BVIS_PUBLIC, BVIS_PUBLIC, 0 };
  for (int id = 0; id < nt->count; id++) {
    char key[512];
    if (!bi_opens(nt, id, ns, leaf, key, sizeof key)) continue;
    st.sect = BVIS_PUBLIC;
    body_vis_walk(nt, nt_ref(nt, id, "body"), nm, nt->count, &st);
  }
  return st.vis;
}
/* the same of the method a body statement st declares (fwd_body_def), in
   the class or module whose body holds it */
static int bi_def_visibility(const NodeTable *nt, int st) {
  int ct = fwd_lex_parent(nt, st);
  if (ct < 0) return BVIS_PUBLIC;
  char ns[512];
  bi_owner_ns(nt, ct, ns, sizeof ns);
  return bi_body_visibility(nt, ns, class_def_name(nt, ct),
                            nt_str(nt, fwd_body_def(nt, st), "name"));
}

/* does the walk of a class or module body from node n (no nested body or
   def entered) meet a visibility call that may name method nm, a literal
   of it or a name it cannot read (*named), or a def of nm (*defs, a count)? */
static void bi_body_names(const NodeTable *nt, int n, const char *nm, int top, int *named, int *defs) {
  if (n < 0) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode) {
    const char *dn = nt_str(nt, n, "name");
    if (nt_ref(nt, n, "receiver") < 0 && dn && sp_streq(dn, nm)) (*defs)++;
    return;
  }
  if (n != top && nt_is_module_body_kind(k)) return;
  if (body_vis_word(nt, n)) {
    int an = 0; const int *av = nt_call_args(nt, n, &an);
    for (int q = 0; q < an; q++) {
      if (nt_kind(nt, av[q]) == NK_DefNode) { bi_body_names(nt, av[q], nm, top, named, defs); continue; }
      const char *ln = vis_arg_name(nt, av[q]);
      if (!ln || sp_streq(ln, nm)) *named = 1;
    }
    return;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); ) bi_body_names(nt, ch, nm, top, named, defs);
}
/* The visibility (BVIS_*) the method def d declares has where d runs, as
   one version of its name: what d's own body leaves it with, where that
   body defines the name once and no other body of the class may change
   its visibility by name (`private :m`); else what the program's bodies
   leave it with (bi_def_visibility). `class Integer; def stamp`, then
   `class ::Integer; private; def stamp` in a module: the first is public
   until the second runs, and the second is private. *byname is set where
   another body may change it by name: then the visibility a version has
   at a point ahead of the last def is not told. */
static int bi_version_visibility(const NodeTable *nt, int d, int *byname) {
  *byname = 0;
  int ct = fwd_lex_parent(nt, d);
  const char *nm = nt_str(nt, d, "name");
  if (ct < 0 || !nm) return BVIS_PUBLIC;
  char ns[512];
  bi_owner_ns(nt, ct, ns, sizeof ns);
  const char *leaf = class_def_name(nt, ct);
  for (int id = 0; id < nt->count; id++) {
    char key[512];
    if (!bi_opens(nt, id, ns, leaf, key, sizeof key)) continue;
    int named = 0, defs = 0;
    bi_body_names(nt, nt_ref(nt, id, "body"), nm, nt_ref(nt, id, "body"), &named, &defs);
    if (id != ct && named) *byname = 1;
    if (id == ct ? defs != 1 : named) return bi_def_visibility(nt, d);
  }
  BodyVis st = { BVIS_PUBLIC, BVIS_PUBLIC, 0 };
  body_vis_walk(nt, nt_ref(nt, ct, "body"), nm, nt->count, &st);
  return st.vis;
}

/* the receiverless calls a body copied for a method of the class or
   module cls may make that are NOT methods of the receiver: Kernel's
   functions that the receiver does not answer itself (bi_receiver_answers),
   and, in a builtins/ body, the public methods of Object. In a copy of the
   program's own method (own), a public method of Object is the receiver's
   (`to_s + "!"` in `module Comparable` answers "3!" for 3, not main's
   to_s), and a private Kernel name the program defines on the receiver's
   chain is its method, which CRuby's lookup finds through self ahead of
   Kernel's function. */
/* does every builtin class a copy of cls serves answer nm itself? A
   Comparable copy of the program's own method serves a String and a
   Symbol too (bx_cmp_own_class) */
static int bi_receivers_all_answer(const char *cls, const char *nm) {
  int any = 0;
  for (int i = 0; bi_copy_receiver(cls, i); i++, any = 1)
    if (!builtin_instance_method_known(bi_copy_receiver(cls, i), nm)) return 0;
  if (sp_streq(cls, "Comparable") &&
      (!builtin_instance_method_known("String", nm) || !builtin_instance_method_known("Symbol", nm))) return 0;
  return any;
}
/* What bi_root_defs answered for the names a pass asked: one answer per
   name while the pass's node table stands (the program's defs are all there
   before the copies are made). Held by the pass that asks. */
typedef struct { char *name[64]; unsigned char ans[64]; int n; } BiRoots;
static void bi_roots_free(BiRoots *br) { for (int i = 0; i < br->n; i++) free(br->name[i]); }
enum { BI_ROOT_DEF = 1, BI_ROOT_OPEN = 2 };   /* a def of the name; one of them in a body of Object or Kernel */

/* does the program define nm at the top level, or in a body of Object or
   Kernel? CRuby's lookup reaches such a def after the receiver's class and
   the mixed-in module, ahead of Object's and Kernel's builtin method */
static int bi_root_defs(const NodeTable *nt, BiRoots *br, const char *nm) {
  for (int i = 0; i < br->n; i++) if (sp_streq(br->name[i], nm)) return br->ans[i];
  BiSeen seen = { NULL, 0 };
  int o = bi_body_defines(nt, "", "Object", nm, &seen) || bi_body_defines(nt, "", "Kernel", nm, &seen)
        ? BI_ROOT_DEF | BI_ROOT_OPEN : 0;
  bi_seen_free(&seen);
  for (int id = 0; id < nt->count && !o; id++)
    if (nt_kind(nt, id) == NK_DefNode && nt_ref(nt, id, "receiver") < 0 && nt_str(nt, id, "name") &&
        sp_streq(nt_str(nt, id, "name"), nm) && def_at_top_level(nt, nt->count, id)) o = BI_ROOT_DEF;
  /* a copy: the node a name came from may be renamed later in the pass */
  if (br->n < 64 && (br->name[br->n] = sp_xstrdup(nm))) br->ans[br->n++] = o;
  return o;
}
/* Is there a receiverless def of nm at the top level of the program (a
   private method of Object)? */
static int bi_top_def_named(const NodeTable *nt, const char *nm) {
  for (int id = 0; id < nt->count; id++)
    if (nt_kind(nt, id) == NK_DefNode && nt_ref(nt, id, "receiver") < 0 && nt_str(nt, id, "name") &&
        sp_streq(nt_str(nt, id, "name"), nm) && def_at_top_level(nt, nt->count, id)) return 1;
  return 0;
}

int an_builtin_enum_item_call(const NodeTable *nt, int id) {
  return nt_int(nt, id, "node_bi", 0) && nt_ref(nt, id, "receiver") < 0 &&
         is_enum_item_helper(nt_str(nt, id, "name"));
}

static int bi_keeps_receiverless(const NodeTable *nt, BiRoots *br, const char *cls, int own, const char *nm) {
  if (is_enum_helper_name(nm)) return 1;
  /* A def in a body of Kernel or Object is a method of the receiver, whose self it reads */
  if (own && (bi_root_defs(nt, br, nm) & BI_ROOT_OPEN)) return 0;
  /* In a copy of the program's own method, a top-level def answers a
     receiverless call the receiver's class has no method for -- it is a
     private method of Object, which an Integer inherits -- so the call
     stays as it was and reaches it, as it does from the class's ordinary
     compilation. `def helper(v) = v + 1; class Integer; def bumped =
     helper(self); end; 3.bumped` is 4; given `__self` as its receiver it
     raised NoMethodError. (bigdecimal/util's `Integer#to_d`, which calls
     `BigDecimal(self)`, is the shape.) */
  if (!object_instance_method_name(nm))
    return own && !bi_receiver_answers(cls, nm) && !own_chain_defines(nt, cls, nm) && bi_top_def_named(nt, nm);
  /* in a copy of the program's own method, a public method of Object is
     the receiver's, unless a top-level def of the name may answer first
     (a receiver class with no builtin method of the name): such a call
     stays as it was */
  if (object_public_method_name(nm))
    return !own || (!bi_receivers_all_answer(cls, nm) && bi_root_defs(nt, br, nm) && !own_chain_defines(nt, cls, nm));
  if (own && own_chain_defines(nt, cls, nm)) return 0;
  return !bi_receiver_answers(cls, nm);
}

/* does any DefNode among the program's own nodes carry this name? (the
   scopes are not built when desugar_builtins runs) */
int program_defines_name(const NodeTable *nt, int n0, const char *name) {
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    if (id >= n0) break;
    const char *dn = nt_str(nt, id, "name");
    if (dn && sp_streq(dn, name)) return 1;
  }
  return 0;
}
/* Has the program a def of nm, one of the six block forms of eval? Read once
   for a name and kept in own, which a pass clears where it starts. */
static int eval_form_index(const char *nm) {
  static const char *const names[6] = { "class_eval", "class_exec", "module_eval", "module_exec", "instance_eval", "instance_exec" };
  int k = 0;
  while (k < 6 && !sp_streq(nm, names[k])) k++;
  return k;
}
int program_defines_eval(const NodeTable *nt, int n0, const char *nm, EvalDefs *own) {
  int k = eval_form_index(nm);
  if (k == 6) return program_defines_name(nt, n0, nm);
  if (!own->known[k]) own->known[k] = program_defines_name(nt, n0, nm) ? 1 : -1;
  return own->known[k] > 0;
}
/* May a class or a module answer the name of def id with it? With any def but an instance method of a class of the
   program's (`class E; def instance_eval = 1; end`). */
static int def_answers_class(const NodeTable *nt, const int *par, int id) {
  int p = par[id];
  while (p >= 0 && !class_def_opens_frame(nt, p) && nt_kind(nt, p) != NK_DefNode && !nt_is_block_kind(nt_kind(nt, p))) p = par[p];
  const char *cn = p >= 0 && nt_kind(nt, p) == NK_ClassNode ? class_def_bare_name(nt, p) : NULL;
  return nt_ref(nt, id, "receiver") >= 0 || !cn || sp_streq(cn, "Module") || sp_streq(cn, "Class") ||
         sp_streq(cn, "Object") || sp_streq(cn, "BasicObject");
}
/* Does a def of nm, one of those six, answer a call on a class or a module? Kept in own as well. */
int program_evals_class(const NodeTable *nt, int n0, const char *nm, EvalDefs *own) {
  if (!program_defines_eval(nt, n0, nm, own)) return 0;
  int f = eval_form_index(nm), on = 0;
  const int *par = nt_parents((NodeTable *)nt);
  if (f == 6 || !par) return 1;
  if (own->on_class[f]) return own->on_class[f] > 0;
  /* (an instance of a subclass of Module is a module) */
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    int sup = class_def_super(nt, k);
    on |= sup >= 0 && nt_str(nt, sup, "name") && sp_streq(nt_str(nt, sup, "name"), "Module");
  }
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    if (id >= n0 || on) break;
    const char *dn = nt_str(nt, id, "name");
    on = dn && sp_streq(dn, nm) && def_answers_class(nt, par, id);
  }
  own->on_class[f] = on ? 1 : -1;
  return on;
}

/* is def a statement of a file's top level (or one a visibility call
   wraps, `private def m`)? */
int def_at_top_level(const NodeTable *nt, int n0, int def) {
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_ProgramNode) continue;
    int st = nt_ref(nt, id, "statements"), bn = 0;
    const int *bb = st >= 0 ? nt_arr(nt, st, "body", &bn) : NULL;
    for (int k = 0; k < bn; k++) if (bb[k] == def || fwd_body_def(nt, bb[k]) == def) return 1;
  }
  return 0;
}

/* does the program define name other than as an instance method in a
   class body, where a call with receiver recv (-1 for none) can reach it?
   A call that reaches such a method -- a class's or module's own
   (`C.detect`), a top-level one (a receiverless `detect`) -- is resolved
   by the name it carries, never by orig_name, so renaming it to the
   builtin's left it no method. A top-level method is private: a call on a
   receiver other than self never reaches it, and kept as written
   `[[1], [2]].collect_concat { }` found no method of that name. */
/* Does the module whose header is mod make its instance methods its own,
   by `extend self` or a module_function statement in that body? */
int module_answers_own_defs(const NodeTable *nt, int mod) {
  if (xs_body_extends_self(nt, mod)) return 1;
  int body = class_def_body(nt, mod);
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
  int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
  for (int i = 0; i < bn; i++)
    if (nt_kind(nt, bb[i]) == NK_CallNode && nt_ref(nt, bb[i], "receiver") < 0 &&
        nt_name_is(nt, bb[i], SYM_MODULE_FUNCTION)) return 1;
  return 0;
}
int program_defines_name_off_class(const NodeTable *nt, int n0, const char *name, int recv) {
  int other_recv = recv >= 0 && nt_kind(nt, recv) != NK_SelfNode;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_DefNode || !nt_str(nt, id, "name") || !sp_streq(nt_str(nt, id, "name"), name)) continue;
    int ct = nt_ref(nt, id, "receiver") < 0 ? fwd_lex_parent(nt, id) : -1;
    if (ct < 0 && other_recv && nt_ref(nt, id, "receiver") < 0 && def_at_top_level(nt, n0, id)) continue;
    /* a module's instance method is its includers', as a class's is its
       instances' (a view lookup's `find_all(name, prefixes)` in a mixin);
       one the module answers itself (`extend self`, module_function) is
       callable on the module object, off any class */
    if (ct >= 0 && nt_kind(nt, ct) == NK_ModuleNode && !module_answers_own_defs(nt, ct)) continue;
    if (ct < 0 || !class_def_is_class(nt, ct)) return 1;
  }
  return 0;
}

/* `self` in the subtree rooted at `root` reads the `__self` parameter, and the
   receiverless calls there (Kernel's aside) take it as their receiver; cls
   and own as bi_keeps_receiverless takes them. */
int bi_is_rebind_call(const char *cn) {
  static const char *const rebinds[] = { "instance_eval", "instance_exec", "class_eval", "class_exec",
                                         "module_eval", "module_exec", "define_method", NULL };
  if (!cn) return 0;
  for (int k = 0; rebinds[k]; k++) if (sp_streq(cn, rebinds[k])) return 1;
  return 0;
}

static int bi_has_dynamic_rebind(const NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return 0;
  if (nt_kind(nt, id) == NK_CallNode && nt_ref(nt, id, "block") >= 0 && bi_is_rebind_call(nt_str(nt, id, "name"))) {
    if (nt_kind(nt, nt_ref(nt, id, "block")) != NK_BlockNode) return 1;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); )
    if (bi_has_dynamic_rebind(nt, ch)) return 1;
  return 0;
}

static void bi_self_to_local_walk(NodeTable *nt, BiRoots *br, int id, const char *cls, int own, int in_rebound) {
  if (id < 0 || id >= nt->count) return;
  NodeKind kind = nt_kind(nt, id);
  int rb_blk = -1;
  if (own && kind == NK_CallNode && nt_ref(nt, id, "block") >= 0 && bi_is_rebind_call(nt_str(nt, id, "name"))) {
    int blk = nt_ref(nt, id, "block");
    if (nt_kind(nt, blk) == NK_BlockNode) rb_blk = blk;
  }
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++) {
    int ch = nt_ref_at(nt, id, i);
    if (ch >= 0) bi_self_to_local_walk(nt, br, ch, cls, own, in_rebound || ch == rb_blk);
  }
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) {
    int n = 0;
    nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) {
      int n2 = 0;
      const int *a = nt_arr_at(nt, id, i, &n2);
      if (j < n2 && a[j] >= 0) bi_self_to_local_walk(nt, br, a[j], cls, own, in_rebound);
    }
  }
  if (kind == NK_SelfNode) {
    nt_node_set_type(nt, id, "LocalVariableReadNode");
    nt_node_set_str(nt, id, "name", "__self");
    nt_node_set_int(nt, id, "depth", 0);
  }
  else if (kind == NK_CallNode && nt_ref(nt, id, "receiver") < 0) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || nt_int(nt, id, "kernel_recv", 0) || an_builtin_enum_item_call(nt, id) ||
        bi_keeps_receiverless(nt, br, cls, own, nm)) return;
    if (in_rebound && object_public_method_name(nm)) return;
    int rd = nt_new_node(nt, "LocalVariableReadNode");
    if (rd < 0) return;
    nt_node_set_str(nt, rd, "name", "__self");
    nt_node_set_int(nt, rd, "depth", 0);
    nt_set_self_receiver(nt, id, rd);
  }
}

static void bi_self_to_local(NodeTable *nt, BiRoots *br, int root, const char *cls, int own) {
  /* the block of a call that runs it with another self (`7.instance_exec
     { inspect }`): a public Object method there stays as it was; a block
     passed as a value (`instance_exec(&pr)`) may be any proc of the body,
     so then every such call stays. */
  int keep_all = own ? bi_has_dynamic_rebind(nt, root) : 0;
  bi_self_to_local_walk(nt, br, root, cls, own, keep_all);
}

/* A method a program's own `module Enumerable` reopening adds is CRuby's
   for an Array, a Hash, a Range or an Enumerator too, through the module
   each includes, unless the receiver's class has a method of that name
   ahead of it or it is one of the builtins above (#7879 settles those).
   activesupport's index_by / many? / sole are such methods. The reopening
   registers a class no builtin receiver dispatches through, so a name it
   adds that none of them answers otherwise is given a generic definition
   beside the builtins', and each call takes its copy the same way. */
/* The names of the methods a `module Enumerable` reopening of the program
   defines in its own body and desugar_builtins routes to builtin
   receivers (an included module's are not among them: they sit behind
   Enumerable's native methods), and whether a call may run ahead of a
   reopening of Enumerable (where CRuby still has the builtin's method),
   live on `Compiler.an_desugar->enum_reopen`. */
/* Does the program define a method CRuby calls on its own at a definition or a require? */
static int enum_prog_has_hooks(const NodeTable *nt, int requires_only) {
  static const char *const hooks[] = { "require", "require_relative", "inherited", "included", "extended", "prepended",
                                       "method_added", "const_added", "singleton_method_added", "const_missing" };
  int from = 0, to = requires_only ? 2 : (int)(sizeof hooks / sizeof *hooks);
  NT_FOREACH_KIND(nt, NK_DefNode, d)
    for (int i = from; i < to; i++)
      if (sp_streq(nt_str(nt, d, "name"), hooks[i])) return 1;
  static const char *const definers[] = { "define_method", "define_singleton_method" };
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !(sp_streq(cn, definers[0]) || sp_streq(cn, definers[1]))) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    for (int i = from; an && i < to; i++)
      if (nt_kind(nt, av[0]) == NK_SymbolNode && sp_streq(nt_str(nt, av[0], "value"), hooks[i])) return 1;
  }
  return 0;
}
static int enum_own_reopening(const NodeTable *nt, int n) {
  if (nt_kind(nt, n) != NK_ModuleNode || nt_int(nt, n, "node_bi", 0)) return 0;
  int cp = nt_ref(nt, n, "constant_path");
  return cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode && sp_streq(nt_str(nt, cp, "name"), "Enumerable");
}
static const int *enum_body(const NodeTable *nt, int stmts, int *n) {
  *n = 0;
  return stmts >= 0 && nt_kind(nt, stmts) == NK_StatementsNode ? nt_arr(nt, stmts, "body", n) : NULL;
}
/* does statement n only define: a def, or a class or module of definitions under a constant superclass? */
static int enum_defines_only(const NodeTable *nt, int n) {
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode) return 1;
  if (k != NK_ClassNode && k != NK_ModuleNode) return 0;
  int sup = k == NK_ClassNode ? nt_ref(nt, n, "superclass") : -1, m = 0;
  if (sup >= 0 && !nt_is_const_ref_kind(nt_kind(nt, sup))) return 0;
  int body = nt_ref(nt, n, "body");
  const int *st = enum_body(nt, body, &m);
  if (body >= 0 && !st) return 0;
  for (int i = 0; i < m; i++)
    if (!enum_defines_only(nt, st[i])) return 0;
  return 1;
}
/* The statements of file f in the order they run: counts the reopenings of Enumerable that only definitions and
   requires stand ahead of. 0 once another statement runs. */
static int enum_leading(const NodeTable *nt, int f, char *seen, int defs_ok, int *ahead) {
  int n = 0;
  const int *st = enum_body(nt, nt_ref(nt, nt_root(nt, f), "statements"), &n);
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, st[i]) == NK_LoadNode) {
      const char *m = nt_str(nt, st[i], "method");
      int t = (int)nt_int(nt, st[i], "target_file", -1);
      if (!m || !(sp_streq(m, "require") || sp_streq(m, "require_relative")) || t < 0 || t >= nt_nroots(nt)) return 0;
      if (seen[t] || nt_file_tier(nt, t) == SP_LIB_BUILTIN || nt_file_tier(nt, t) == SP_LIB_PACKAGE) continue;
      seen[t] = 1;
      if (!enum_leading(nt, t, seen, defs_ok, ahead)) return 0;
    }
    else if (enum_own_reopening(nt, st[i])) {
      if (!defs_ok || !enum_defines_only(nt, st[i])) return 0;
      ++*ahead;
    }
    else if (!defs_ok || !enum_defines_only(nt, st[i])) return 0;
  }
  return 1;
}
/* May a call run ahead of a reopening of Enumerable? */
static int enum_reopen_is_late(const NodeTable *nt) {
  int all = 0, ahead = 0;
  NT_FOREACH_KIND(nt, NK_ModuleNode, md) all += enum_own_reopening(nt, md);
  if (!all || enum_prog_has_hooks(nt, 1) || nt_nroots(nt) < 1) return 1;
  NT_FOREACH_KIND(nt, NK_PreExecutionNode, pre) { (void)pre; return 1; }
  char *seen = sp_xcalloc((size_t)nt_nroots(nt), 1);
  seen[0] = 1;
  (void)enum_leading(nt, 0, seen, !enum_prog_has_hooks(nt, 0), &ahead);
  free(seen);
  return ahead < all;
}

/* Does a `module Enumerable` reopening of the program define nm itself, a
   method a builtin receiver whose class has no nm of its own runs? */
int an_enum_prog_method(Compiler *c, const char *nm) {
  return c && c->an_desugar && ad_namelist_has(&c->an_desugar->enum_reopen.names, nm);
}
/* ...and may call id, of that name, run it: not where the call is known to run ahead of the reopening */
int an_enum_prog_call(Compiler *c, int id, const char *nm) {
  return an_enum_prog_method(c, nm) && !nt_int(c->nt, id, "enum_ahead", 0);
}

/* The names a program's `module Enumerable` body aliases to a method the
   body does not define above the alias (`alias select2 select`) live on
   `Compiler.an_desugar->enum_alias_bare`: the alias has no def to copy for
   a builtin receiver. */

static int own_enum_name_routable(const char *nm) {
  if (!nm || builtin_enum_name_index(nm) >= 0 || is_enum_helper_name(nm) || object_public_method_name(nm)) return 0;
  return !bi_enum_receivers_answer(nm);
}

/* does def d call super anywhere in its subtree? A copy has no method above
   it for super to reach. */
static int bi_def_calls_super(const NodeTable *nt, int d) {
  return subtree_has_super(nt, d);
}

/* Push onto own[] the body statements of the class or module `leaf` in
   ns (bi_opens) whose methods a builtin receiver takes through Enumerable,
   lowest precedence first, as a later entry of a name replaces an earlier
   one: part 0 the chains of the modules its bodies include (the first
   included lowest, and of one `include A, B` the last argument), part 1
   its own defs (bare or wrapped in a visibility call), part 2 the chains
   of the modules they prepend (the last prepended highest, and of one
   `prepend A, B` the first argument). A module the walk has reached
   already is left out, and so is a module's method that calls super
   (bi_def_calls_super). */
static void own_enum_mixin_defs(const NodeTable *nt, const char *ns, const char *leaf, int part, BiSeen *seen,
                                int **own, int *nown) {
  for (int id = 0; id < nt->count; id++) {
    char key[512], at[512];
    if (!bi_opens(nt, id, ns, leaf, key, sizeof key)) continue;
    int bn = 0; const int *bb = nt_arr(nt, nt_ref(nt, id, "body"), "body", &bn);
    for (int j = 0; j < bn; j++) {
      int d = fwd_body_def(nt, bb[j]);
      if (part == 1 && d < 0) {   /* (the arms of its conditional defs, which the dispatcher, a bare def, calls) */
        int *arms = NULL, narms = 0;
        cdef_stmt_arms(nt, bb[j], &arms, &narms);
        for (int a = 0; a < narms; a++) {
          if (!own_enum_name_routable(nt_str(nt, arms[a], "name")) || bi_def_calls_super(nt, arms[a])) continue;
          *own = sp_xrealloc(*own, sizeof(int) * (size_t)(*nown + 1));
          (*own)[(*nown)++] = arms[a];
        }
        free(arms);
        continue;
      }
      if (part == 1 && (d < 0 || nt_ref(nt, d, "receiver") >= 0 || !own_enum_name_routable(nt_str(nt, d, "name")) ||
                        bi_def_calls_super(nt, d))) continue;
      if (part == 1) {
        int *g = (int *)realloc(*own, sizeof(int) * (size_t)(*nown + 1));
        if (g) { *own = g; (*own)[(*nown)++] = bb[j]; }
        continue;
      }
      int prep; const int *av; int an = mixin_stmt_args(nt, bb[j], &prep, &av);
      if (an > 0 && prep != (part == 2)) an = 0;
      for (int a = an - 1; a >= 0; a--) {
        const char *ml = bi_mixin_module(nt, av[a], key, at, sizeof at);
        if (!ml || bi_seen(seen, at, ml)) continue;
        for (int p = 0; p < 3; p++) own_enum_mixin_defs(nt, at, ml, p, seen, own, nown);
      }
    }
  }
}

/* The generic definition of an own Enumerable method: a copy of its def,
   taking the receiver as the first parameter as a builtin's does, the
   reopening's def left to answer for the module's includers; cls the
   module's name */
/* `to_enum(:m)` / `enum_for(:m)` on self in the generic of method m, a
   program's own Enumerable (Array, Hash, Range) method -- activesupport's
   Enumerable#index_by and #index_with return one without a block. Its
   copies serve a builtin receiver, which has no generator helper of its
   own (synth_to_enum_generators makes those for a program class), and
   the call was left as written, which raised NoMethodError. It becomes

       Enumerator.new { |__ey| __self.m(*args) { |*__ev| __ey.yield(*__ev) } }

   whose inner call is a call back to m, which takes the copy it sits in;
   a size block that takes no parameter goes on as Enumerator.new's
   `lambda { size }`. Rewritten in place, before any scope is built. */
/* A return or a break among the nodes under id: in a size block it leaves
   the method (or the call) it is written in, which a lambda would not */
int own_enum_block_exits(const NodeTable *nt, int id) {
  if (id < 0) return 0;
  if (nt_kind(nt, id) == NK_ReturnNode || nt_kind(nt, id) == NK_BreakNode) return 1;
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); )
    if (own_enum_block_exits(nt, ch)) return 1;
  return 0;
}
/* ...the rewrite of call id itself, whose walk calls walked.mname (the block's own read of the receiver). size is the
   lambda a pass before made of the size block, the call's last argument, or -1. Answers the Enumerator.new, or -1 when
   the call stays as written. */
int own_enum_rewrite(NodeTable *nt, int id, const char *mname, int walked, int size) {
  int ac = 0; const int *av0 = nt_call_args(nt, id, &ac);
  if (size >= 0) ac--;
  for (int j = 1; j < ac; j++) if (nt_is_nonpos_arg_kind(nt_kind(nt, av0[j]))) return -1;
  int blk = nt_ref(nt, id, "block");
  if (blk >= 0) {
    if (nt_kind(nt, blk) != NK_BlockNode) return -1;
    int bp = nt_ref(nt, blk, "parameters"), ln = 0;
    if (bp >= 0 && (nt_kind(nt, bp) != NK_BlockParametersNode || nt_ref(nt, bp, "parameters") >= 0 ||
                    (nt_arr(nt, bp, "locals", &ln), ln > 0))) return -1;
    /* (a return or break in it leaves the call as written, as before) */
    if (own_enum_block_exits(nt, nt_ref(nt, blk, "body"))) return -1;
    size = ast_builtin_lambda(nt, blk);
  }
  int *ma = (int *)malloc(sizeof(int) * (size_t)(ac > 1 ? ac - 1 : 1));
  int *pre = (int *)malloc(sizeof(int) * (size_t)(ac > 1 ? ac : 1));
  if (!ma || !pre) { free(ma); free(pre); return -1; }
  /* to_enum takes its argument values when it is called: an argument that
     is not a literal is passed, in order, to a lambda called there, whose
     parameter the generator reads. A parameter is new for each call, so
     enumerators made from one site in a loop keep their own values. */
  int npre = 0, *preargs = pre, *lamreq = (int *)malloc(sizeof(int) * (size_t)(ac > 1 ? ac : 1));
  if (!lamreq) { free(ma); free(pre); return -1; }
  for (int j = 1; j < ac; j++) {
    NodeKind ak = nt_kind(nt, av0[j]);
    if (ak == NK_SymbolNode || ak == NK_IntegerNode || ak == NK_FloatNode || ak == NK_NilNode ||
        ak == NK_TrueNode || ak == NK_FalseNode) { ma[j - 1] = av0[j]; continue; }
    char tn[64]; snprintf(tn, sizeof tn, "__tea_%d_%d", id, j);
    int rq = nt_new_node(nt, "RequiredParameterNode"); nt_node_set_str(nt, rq, "name", tn);
    lamreq[npre] = rq;
    preargs[npre++] = av0[j];
    ma[j - 1] = ast_lvar_read(nt, tn);
  }
  /* inner block: |*__ev| __ey.yield(*__ev) */
  int evs = nt_new_node(nt, "SplatNode");
  nt_node_set_ref(nt, evs, "expression", ast_lvar_read(nt, "__ev"));
  int step = ast_call(nt, ast_lvar_read(nt, "__ey"), "yield", ast_args(nt, &evs, 1));
  int evr = nt_new_node(nt, "RestParameterNode"); nt_node_set_str(nt, evr, "name", "__ev");
  int ip = nt_new_node(nt, "ParametersNode"); nt_node_set_ref(nt, ip, "rest", evr);
  int ibp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, ibp, "parameters", ip);
  int iblk = nt_new_node(nt, "BlockNode");
  nt_node_set_ref(nt, iblk, "parameters", ibp);
  nt_node_set_ref(nt, iblk, "body", ast_stmts(nt, &step, 1));
  nt_node_set_str(nt, iblk, "enum_tramp", "1");   /* (the method reads the arity and parameters of the block each is given) */
  int mcall = ast_call(nt, walked, mname, ac > 1 ? ast_args(nt, ma, ac - 1) : -1);
  /* to_enum reaches a private method of the module */
  nt_node_set_int(nt, mcall, "ignore_visibility", 1);
  free(ma);
  nt_node_set_ref(nt, mcall, "block", iblk);
  /* outer block: |__ey| <mcall> */
  int eyq = nt_new_node(nt, "RequiredParameterNode"); nt_node_set_str(nt, eyq, "name", "__ey");
  int op = nt_new_node(nt, "ParametersNode"); nt_node_set_arr(nt, op, "requireds", &eyq, 1);
  int obp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, obp, "parameters", op);
  int oblk = nt_new_node(nt, "BlockNode");
  nt_node_set_ref(nt, oblk, "parameters", obp);
  nt_node_set_ref(nt, oblk, "body", ast_stmts(nt, &mcall, 1));
  int en = ast_call(nt, ast_const_read(nt, "Enumerator"), "new", size >= 0 ? ast_args(nt, &size, 1) : -1);
  nt_node_set_ref(nt, en, "block", oblk);
  if (npre == 0) {
    nt_node_set_str(nt, id, "name", "new");
    nt_node_set_ref(nt, id, "receiver", nt_ref(nt, en, "receiver"));
    nt_node_set_ref(nt, id, "arguments", nt_ref(nt, en, "arguments"));
    nt_node_set_ref(nt, id, "block", oblk);
  }
  else {
    /* `lambda { |__tea_N_J, ...| Enumerator.new { ... } }.call(arg, ...)`
       in the call's place; the call's fields are all replaced, so the old
       argument subtrees have no second path */
    int lp = nt_new_node(nt, "ParametersNode"); nt_node_set_arr(nt, lp, "requireds", lamreq, npre);
    int lbp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, lbp, "parameters", lp);
    int lblk = nt_new_node(nt, "BlockNode");
    nt_node_set_ref(nt, lblk, "parameters", lbp);
    nt_node_set_ref(nt, lblk, "body", ast_stmts(nt, &en, 1));
    int lam = ast_builtin_lambda(nt, lblk);
    nt_node_set_str(nt, id, "name", "call");
    nt_node_set_ref(nt, id, "receiver", lam);
    nt_node_set_ref(nt, id, "arguments", ast_args(nt, preargs, npre));
    nt_node_set_ref(nt, id, "block", -1);
  }
  int made = npre == 0 ? id : en;
  free(lamreq);
  free(pre);
  return made;
}
static void own_enum_to_enum(NodeTable *nt, int id, const char *mname) {
  if (id < 0) return;
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) own_enum_to_enum(nt, _ch, mname); }
  if (nt_kind(nt, id) != NK_CallNode) return;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || (!sp_streq(nm, "to_enum") && !sp_streq(nm, "enum_for"))) return;
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode || !nt_name_is(nt, recv, SYM_U_SELF)) return;
  int ac = 0; const int *av0 = nt_call_args(nt, id, &ac);
  if (ac < 1 || nt_kind(nt, av0[0]) != NK_SymbolNode || !sp_streq(nt_str(nt, av0[0], "value"), mname)) return;
  own_enum_rewrite(nt, id, mname, ast_lvar_read(nt, "__self"), -1);
}
static int own_enum_generic(NodeTable *nt, BiRoots *br, int def, const char *cls) {
  int copy = nt_clone_subtree(nt, def);
  if (copy < 0) return -1;
  bi_self_to_local(nt, br, copy, cls, 1);
  { const char *dn = nt_str(nt, def, "name");
    if (dn) { char mn[256]; snprintf(mn, sizeof mn, "%s", dn); own_enum_to_enum(nt, nt_ref(nt, copy, "body"), mn); } }
  int pn = nt_ref(nt, copy, "parameters");
  if (pn < 0) { pn = nt_new_node(nt, "ParametersNode"); if (pn < 0) return -1; nt_node_set_ref(nt, copy, "parameters", pn); }
  int sp = nt_new_node(nt, "RequiredParameterNode"); if (sp < 0) return -1;
  nt_node_set_str(nt, sp, "name", "__self");
  nt_arr_prepend(nt, pn, "requireds", sp);
  char gn[256]; snprintf(gn, sizeof gn, "__enum_%s", nt_str(nt, def, "name"));
  nt_node_set_str(nt, copy, "name", gn);
  return copy;
}

/* mark[] the nodes of the subtree at id (ids below n) */
static void bi_mark_subtree(const NodeTable *nt, int id, unsigned char *mark, int n) {
  if (id < 0 || id >= n || mark[id]) return;
  mark[id] = 1;
  for (int j = 0, _nr = nt_num_refs(nt, id); j < _nr; j++) bi_mark_subtree(nt, nt_ref_at(nt, id, j), mark, n);
  for (int j = 0, _na = nt_num_arrs(nt, id); j < _na; j++) {
    int _an = 0; const int *_ids = nt_arr_at(nt, id, j, &_an);
    for (int k = 0; k < _an; k++) bi_mark_subtree(nt, _ids[k], mark, n);
  }
}

static void bi_flag_calls(NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return;
  if (nt_kind(nt, id) == NK_CallNode) nt_node_set_int(nt, id, "enum_dead_arm", 1);
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) bi_flag_calls(nt, _ch); }
}

/* The calls in the `else` of the copy `copy`'s closing `if block_given?`,
   flagged enum_dead_arm: the copy serves a call with a literal block and
   no definition in enumerable.rb calls itself, so that arm never runs. */
static void bi_flag_dead_else(NodeTable *nt, int copy) {
  int body = nt_ref(nt, copy, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  int last = bn > 0 ? bb[bn - 1] : -1;
  int pred = last >= 0 && nt_kind(nt, last) == NK_IfNode ? nt_ref(nt, last, "predicate") : -1;
  const char *pn = pred >= 0 && nt_kind(nt, pred) == NK_CallNode && nt_ref(nt, pred, "receiver") < 0
                   ? nt_str(nt, pred, "name") : NULL;
  int els = pn && sp_streq(pn, "block_given?") ? nt_ref(nt, last, "subsequent") : -1;
  if (els >= 0 && nt_kind(nt, els) == NK_ElseNode) bi_flag_calls(nt, els);
}

/* A copy of bdef, the builtins/ definition of the bi-th name a program's
   reopening replaced, for the call id (enum_copy_own): a receiver whose
   class has its own method of the name runs it. Appended to nb. 0 when out
   of memory. */
static int enum_own_copy(NodeTable *nt, int bdef, int bi, int id, int in_copy, int k,
                         int **nb, int *nbn, int *cap) {
  int obase = nt->count;
  int oc = nt_clone_subtree(nt, bdef);
  if (oc < 0) return 0;
  char on[256]; snprintf(on, sizeof on, "__enum_%s__%do", sp_builtin_enum_names[bi], k);
  nt_node_set_str(nt, oc, "name", on);
  nt_pass_flag_set(nt, oc, NT_PF_PRIVATE_HELPER);
  nt_node_set_int(nt, oc, "enum_site", id);
  nt_node_set_int(nt, oc, "enum_bi", bi);
  nt_node_set_int(nt, oc, "enum_in_copy", in_copy);
  nt_node_set_int(nt, id, "enum_copy_own", oc);
  nt_node_set_int(nt, oc, "enum_copy_end", nt->count);
  const char *elab = nt_str(nt, id, "orig_name");   /* (as the reopening's copy is labeled) */
  if (!elab || !lower_row_named(LR_ENUM_NAME, elab)) elab = sp_builtin_enum_names[bi];
  for (int j = obase; j < nt->count; j++) {
    if (j == oc || nt_kind(nt, j) != NK_CallNode) continue;
    nt_node_set_int(nt, j, "enum_in_copy", oc);
    if (nt_name_is(nt, j, SYM_U_ENUM_NAMED) || nt_name_is(nt, j, SYM_U_ENUM_SIZELESS)) nt_node_set_str(nt, j, "enum_label", elab);
  }
  { int sb = nt_ref(nt, id, "block");
    if (sb >= 0 && nt_kind(nt, sb) == NK_BlockNode) bi_flag_dead_else(nt, oc); }
  if (*nbn >= *cap) {
    int nc = *cap * 2;
    int *g = (int *)realloc(*nb, sizeof(int) * (size_t)nc);
    if (!g) return 0;
    *nb = g; *cap = nc;
  }
  (*nb)[(*nbn)++] = oc;
  return 1;
}

/* Is `v` a name the program builds rather than spells: an interpolation
   (`"#{q}_by"`, `:"on_#{t}"`), a `to_sym` / `intern` / `+` of anything? */
static int bi_value_builds_name(const NodeTable *nt, int v) {
  if (vp_one(nt, v, VPS_NONE | VP_PARENS_ONLY, &v) != VP1_NODE) return 0;
  NodeKind k = nt_kind(nt, v);
  if (k == NK_InterpolatedStringNode || k == NK_InterpolatedSymbolNode) return 1;
  if (k != NK_CallNode) return 0;
  const char *nm = nt_str(nt, v, "name");
  return nm && (is_symbol_conversion(nm) || sp_streq(nm, "+"));
}

/* The per-site half of desugar_builtins, for one call node: the copy of the
   generic definition the site takes (and the copies the copy's own sites
   take, which the caller's loop reaches as the table grows). In the step,
   from the generic definitions in the table (gdef, bdef); under the walk
   (from_keep), for a call a class_eval text grafted there, from the copies
   the step kept of them (enum_keep). 0 when out of memory. */
typedef struct {
  AnDesugarCaches *ad;
  NodeTable *nt; int n0; const unsigned char *in_generic;
  int *gdef, *bdef; int nbdef, nbuiltin;
  int from_keep;
} EnumSiteCtx;
static int enum_site_has_gdef(const EnumSiteCtx *x, int bi) {
  return x->from_keep ? bi < x->ad->enum_keep.n && x->ad->enum_keep.g[bi] >= 0 : x->gdef[bi] >= 0;
}
static int enum_site_has_bdef(const EnumSiteCtx *x, int bi) {
  return x->from_keep ? bi < x->ad->enum_keep.nbdef && x->ad->enum_keep.b[bi] >= 0 : x->bdef[bi] >= 0;
}
static long long enum_site_gdef_int(const EnumSiteCtx *x, int bi, const char *key) {
  return x->from_keep ? nt_int(x->ad->enum_keep.nt, x->ad->enum_keep.g[bi], key, 0) : nt_int(x->nt, x->gdef[bi], key, 0);
}
static int enum_site_gdef_flag(const EnumSiteCtx *x, int bi, uint64_t flag) {
  return x->from_keep ? nt_pass_flag(x->ad->enum_keep.nt, x->ad->enum_keep.g[bi], flag) : nt_pass_flag(x->nt, x->gdef[bi], flag);
}
/* a fresh copy, in the program's table, of the kept generic (own: the builtins/ one a reopening replaced) */
static int enum_keep_fresh(Compiler *c, int bi, int own) {
  AnDesugarCaches *ad = ad_caches(c);
  int root = own ? ad->enum_keep.b[bi] : ad->enum_keep.g[bi];
  return root >= 0 ? comp_import_subtree(c, ad->enum_keep.nt, root) : -1;
}
static int enum_site_bdef(Compiler *c, const EnumSiteCtx *x, int bi) {
  return x->from_keep ? enum_keep_fresh(c, bi, 1) : x->bdef[bi];
}
static int enum_site_one(Compiler *c, const EnumSiteCtx *x, int id, int **nbp, int *nbnp, int *capp) {
  NodeTable *nt = x->nt;
  int *nb = *nbp, nbn = *nbnp, cap = *capp;
#define RET(v) do { *nbp = nb; *nbnp = nbn; *capp = cap; return (v); } while (0)
    int super_site = nt_is_super_kind(nt_kind(nt, id));
    const char *cn0 = nt_str(nt, id, super_site ? "enum_super_name" : "name");
    int send_site = 0;   /* cn0 is a literal send's name */
    int each_site = 0;   /* cn0 is the inner call's name, on the outer each */
    int cr0 = nt_ref(nt, id, "receiver");   /* the receiver of the call cn0 names */
    int cn0_call = id;   /* the call cn0 names: the inner one on an outer each */
    const char *walk_as = NULL;   /* the name the copy's walk raises with, when the call was written so */
    /* `enum.with_object(memo)` is renamed to each_with_object by the
       Enumerator desugar inside the fixpoint, after this pass: give it its
       copy under the name it will have. `recv.m(args).each { blk }` becomes
       `recv.m(args) { blk }` there too, on the OUTER node (#4332), so that
       node takes a copy of the inner's name. */
    if (cn0 && sp_streq(cn0, "each") && nt_ref(nt, id, "block") >= 0) {
      int er = nt_ref(nt, id, "receiver");
      if (er >= 0 && nt_kind(nt, er) == NK_CallNode && nt_ref(nt, er, "block") < 0) { cn0 = nt_str(nt, er, "name"); cr0 = nt_ref(nt, er, "receiver"); cn0_call = er; each_site = 1; }
    }
    if (cn0 && sp_streq(cn0, "with_object")) cn0 = "each_with_object";
    /* `arr.rfind.each { blk }`: only a typed Array chains (a poly receiver's
       blockless rfind is not an Enumerator), and the typed lowering has
       already turned the blockless inner call into `arr.reverse.find`, which
       the chain rule then hands to this outer node. The site's copy is the
       find the call ends up named, not the rfind it was written as, or the
       copy reverses an array that arrives reversed */
    if (each_site && cn0 && sp_streq(cn0, "rfind")) cn0 = "find";
    /* Array#index with a block and no argument is find_index, renamed so in
       the fixpoint once the receiver is an Array (desugar_builtin_enum_calls);
       so is the block-only arm a delegator's `index(*args, &block)` splits
       into (desugar_builtin_splat_forward), which keeps this site's copy */
    if (cn0 && sp_streq(cn0, "index") && enum_block_alone(nt, id)) { cn0 = "find_index"; walk_as = "index"; }
    /* `recv.send(:tally)` / public_send / __send__ with a literal name is
       retargeted onto `recv.tally` inside the fixpoint
       (desugar_public_send_recv), after this pass: give it its copy under
       the name it will have, or the retargeted call found no definition and
       raised NoMethodError for an Array's own tally */
    /* (and one with no receiver, `__send__(:partition) { }` in a class with an #each: it gets its self there) */
    /* (`send(:send, :tally)`: by the last name) */
    /* (`recv.to_enum(:group_by).each { }` too, which desugar_to_enum makes `recv.group_by.each { }`) */
    int te = cn0 && each_site && (sp_streq(cn0, "to_enum") || sp_streq(cn0, "enum_for")) && nt_ref(nt, cn0_call, "receiver") >= 0;
    if (cn0 && (is_send_family(cn0) || te)) {
      int sac; const int *sav = nt_call_args(nt, cn0_call, &sac);
      for (int k = 0; k < sac && (is_send_family(cn0) || (te && k == 0)); k++) {
        NodeKind sk = nt_kind(nt, sav[k]);
        const char *sent = sk == NK_SymbolNode || (sk == NK_StringNode && !te) ? sym_or_str_literal(nt, sav[k]) : NULL;
        if (!sent) break;
        cn0 = sent;
        send_site = 1;
      }
    }
    /* collect_concat is flat_map under another name, and detect find: the
       call takes the name the definition has (LR_ENUM_NAME's rows). A class
       of the program with its own method of the alias keeps it: the rewrite
       answers a receiver of that class by the name the call was written
       with (orig_name), where a program-wide test left an Array's
       collect_concat no method at all. A class method or a top-level
       method of the alias keeps every call of it as written
       (program_defines_name_off_class), and a top-level one each call
       that can reach it. */
    const LowerRow *alias = super_site ? NULL : lower_row_named(LR_ENUM_NAME, cn0);
    if (alias && builtin_enum_name_index(alias->target) >= 0 &&
        !program_defines_name_off_class(nt, x->n0, alias->name, cr0)) {
      /* (a send keeps its own name until desugar_public_send_recv
         retargets it, which renames it so: renamed here, `a.send(:detect)`
         was a call of find with :detect for its argument; an outer each
         keeps its own too, the inner call is renamed where it is visited,
         and renamed here `c.collect_concat.each { }` called flat_map on c) */
      if (!send_site && !each_site) {
        nt_node_set_str(nt, id, "orig_name", cn0);
        nt_node_set_str(nt, id, "name", alias->target);
      }
      cn0 = alias->target;
    }
    /* (a super's name is the alias's own: the lowered call is renamed with the others) */
    if (super_site) {
      const LowerRow *sal = lower_row_named(LR_ENUM_NAME, cn0);
      if (sal && builtin_enum_name_index(sal->target) >= 0) cn0 = sal->target;
    }
    int bi = builtin_enum_name_index(cn0);
    if (bi < 0 || !enum_site_has_gdef(x, bi)) RET(1);
    if (enum_site_gdef_int(x, bi, "enum_self_only") && !nt_ignore_visibility(nt, id)) RET(1);
    int in_copy = (int)nt_int(nt, id, "enum_in_copy", -1), rec = -1;
    for (int a = in_copy; a >= 0 && rec < 0; a = (int)nt_int(nt, a, "enum_in_copy", -1))
      if ((int)nt_int(nt, a, "enum_bi", -1) == bi) rec = a;
    if (rec >= 0) {
      nt_node_set_int(nt, id, "enum_copy", rec);
      /* a reopening's method calling its name on an Array (`[1].take_while`
         in its own take_while) takes the builtins/ copy all the same */
      if (bi < x->nbdef && enum_site_has_bdef(x, bi) && nt_pass_flag(nt, rec, NT_PF_ENUM_PROG_DEF) &&
          !enum_own_copy(nt, enum_site_bdef(c, x, bi), bi, id, in_copy, x->ad->site_seq[bi]++, &nb, &nbn, &cap)) RET(0);
      RET(1);
    }
    int cbase = nt->count;
    int copy = x->from_keep ? enum_keep_fresh(c, bi, 0) : nt_clone_subtree(nt, x->gdef[bi]);
    if (copy < 0) RET(0);
    char cn[256]; snprintf(cn, sizeof cn, "__enum_%s__%d", sp_builtin_enum_names[bi], x->ad->site_seq[bi]++);
    nt_node_set_str(nt, copy, "name", cn);
    nt_pass_flag_set(nt, copy, NT_PF_PRIVATE_HELPER);   /* no Ruby method (comp_scope_is_private_helper) */
    nt_node_set_int(nt, copy, "enum_site", id);   /* the call it serves (enum_copy_site) */
    if (walk_as) nt_node_set_str(nt, copy, "enum_walk_as", walk_as);   /* (enum_walk_name) */
    if (bi >= x->nbuiltin) nt_pass_flag_set(nt, copy, NT_PF_ENUM_OWN_DEF);   /* a reopening's method (desugar_builtin_enum_calls) */
    if (enum_site_gdef_flag(x, bi, NT_PF_ENUM_PROG_DEF)) nt_pass_flag_set(nt, copy, NT_PF_ENUM_PROG_DEF);
    nt_node_set_int(nt, id, "enum_copy", copy);
    nt_node_set_int(nt, copy, "enum_copy_end", nt->count);   /* (the clone's nodes end here: enum_copy_walks_elements) */
    /* the calls in the copy are its sites, the walk reaches them below */
    nt_node_set_int(nt, copy, "enum_bi", bi);
    nt_node_set_int(nt, copy, "enum_in_copy", in_copy);
    /* a blockless arm's Enumerator is labeled with the method the call
       names: the alias it was written with (detect, collect_concat), or
       the definition's name (codegen_call.c, __enum_named) */
    const char *elab = nt_str(nt, id, "orig_name");
    if (!elab || !lower_row_named(LR_ENUM_NAME, elab)) elab = sp_builtin_enum_names[bi];
    for (int j = cbase; j < nt->count; j++) {
      if (j != copy && nt_kind(nt, j) == NK_CallNode) nt_node_set_int(nt, j, "enum_in_copy", copy);
      if (nt_kind(nt, j) == NK_CallNode && (nt_name_is(nt, j, SYM_U_ENUM_NAMED) || nt_name_is(nt, j, SYM_U_ENUM_SIZELESS)))
        nt_node_set_str(nt, j, "enum_label", elab);
    }
    { int sb = nt_ref(nt, id, "block");
      if (bi < x->nbuiltin && sb >= 0 && nt_kind(nt, sb) == NK_BlockNode) bi_flag_dead_else(nt, copy); }
    if (nbn >= cap) { cap *= 2; int *g = (int *)realloc(nb, sizeof(int) * (size_t)cap); if (!g) RET(0); nb = g; }
    nb[nbn++] = copy;
    /* the builtins/ definition the reopening replaced, for a receiver whose
       class has its own method of the name (enum_copy_own) */
    if (bi < x->nbdef && enum_site_has_bdef(x, bi) &&
        !enum_own_copy(nt, enum_site_bdef(c, x, bi), bi, id, in_copy, x->ad->site_seq[bi] - 1, &nb, &nbn, &cap)) RET(0);
    RET(1);
#undef RET
}

/* Does the program call a method whose call a later pass writes: a send of
   a name it holds rather than spells (`send(m)`, `public_send("#{q}_by")`,
   `map(&m)`), whose arms desugar_dynamic_send makes inside the fixpoint, or
   a Symbol's to_proc (`:tally.to_proc.call(a)`, `m.to_proc`), which becomes
   `a.tally` or a lambda calling it after this pass? No site walk below
   reaches those calls. 2 when such a name may be built (an interpolation at
   the send, or a local some write of which builds one), so any method can
   be meant; 1 when only names the program spells can; 0 for neither. */
static int bi_program_calls_late(const NodeTable *nt, int n0) {
  int late = 0;
  /* the locals some write of which builds a name, collected once: a scan of
     the writes per held site was a walk of the table per `&blk` forward */
  ANameHash builds; memset(&builds, 0, sizeof builds);
  for (int w = 0; w < n0; w++) {
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
    const char *wn = nt_str(nt, w, "name");
    if (wn && !anh_has(&builds, wn) && bi_value_builds_name(nt, nt_ref(nt, w, "value"))) anh_add(&builds, wn);
  }
  /* and does the program build a Symbol anywhere (`("max" + by).to_sym`, `:"#{q}_by"`), which a forwarder's
     parameter may hand its send (`def fwd(o, m, &b) = o.send(m, &b)`)? */
  int any_built_sym = 0;
  for (int v = 0; v < n0 && !any_built_sym; v++) {
    NodeKind vk = nt_kind(nt, v);
    if (vk == NK_InterpolatedSymbolNode) any_built_sym = 1;
    else if (vk == NK_CallNode) {
      const char *vn = nt_str(nt, v, "name");
      int vr = nt_ref(nt, v, "receiver");
      any_built_sym = vn && is_symbol_conversion(vn) && vr >= 0 && bi_value_builds_name(nt, vr);
    }
  }
  for (int id = 0; id < n0 && late < 2; id++) {
    NodeKind k = nt_kind(nt, id);
    int held = -1;   /* the expression the name is */
    if (k == NK_BlockArgumentNode) {
      int ex = nt_ref(nt, id, "expression");
      if (ex >= 0 && nt_kind(nt, ex) != NK_SymbolNode) held = ex;
    }
    else if (k == NK_CallNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm) continue;
      if (sp_streq(nm, "to_proc")) held = nt_ref(nt, id, "receiver");
      /* (a Method a receiver's `method(:sym)` captures calls sym from the
         wrapper desugar_builtin_method_obj writes: a name it spells) */
      else if (str_in(nm, (const char *const[]){ "method", "instance_method", "public_method", NULL }) &&
               nt_ref(nt, id, "receiver") >= 0) {
        int mac; const int *mav = nt_call_args(nt, id, &mac);
        if (mac < 1) continue;
        if (nt_kind(nt, mav[0]) != NK_SymbolNode && nt_kind(nt, mav[0]) != NK_StringNode) held = mav[0];
        else { if (late < 1) late = 1; continue; }
      }
      else if (is_send_family(nm)) {
        int sac; const int *sav = nt_call_args(nt, id, &sac);
        if (sac >= 1 && nt_kind(nt, sav[0]) != NK_SymbolNode && nt_kind(nt, sav[0]) != NK_StringNode) held = sav[0];
      }
    }
    if (held < 0) continue;
    if (late < 1) late = 1;
    const char *vn = nt_kind(nt, held) == NK_LocalVariableReadNode ? nt_str(nt, held, "name") : NULL;
    if (bi_value_builds_name(nt, held) || (vn && (anh_has(&builds, vn) || any_built_sym))) late = 2;
  }
  anh_free(&builds);
  return late;
}

/* Where the program's reopenings of Enumerable stand in the load order:
   each top-level statement's place in it, and each node's parent, as they
   were ahead of the pass; quiet, how many statements from the first run
   none of the program's code; hooks, may a method of the program run while a
   body defines (method_added)? Empty (par NULL) in a program without one. */
typedef struct { int n0, *par, *rank, quiet, hooks; } EnumOrder;
static void enum_order_init(Compiler *c, EnumOrder *o, const int *tb, int tn) {
  NodeTable *nt = (NodeTable *)c->nt;
  memset(o, 0, sizeof *o);
  int any = 0;
  for (int i = 0; i < tn && !any; i++) {
    int cp = nt_kind(nt, tb[i]) == NK_ModuleNode && !nt_int(nt, tb[i], "node_bi", 0) ? nt_ref(nt, tb[i], "constant_path") : -1;
    any = cp >= 0 && is_enumerable_module_name(key_name(c, cp));
  }
  if (!any) return;
  o->n0 = nt->count;
  o->par = an_build_parent_index(nt, o->n0);
  if (!o->par) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  o->rank = sp_xcalloc((size_t)o->n0 + 1, sizeof(int));
  for (int i = 0; i < tn; i++) if (tb[i] >= 0 && tb[i] < o->n0) o->rank[tb[i]] = i + 1;
  o->hooks = enum_prog_has_hooks(nt, 0);
  int hooks = o->hooks || mo_program_hooks(nt);
  while (o->quiet < tn && enum_order_inert(nt, tb[o->quiet], hooks)) o->quiet++;
}
static void enum_order_free(EnumOrder *o) { free(o->par); free(o->rank); o->par = o->rank = NULL; }
/* The place (from 1) of the top-level statement that holds node id, 0 for
   none; *later: is id in a def, a block or a lambda, which may run later? */
static int enum_order_rank(const NodeTable *nt, const EnumOrder *o, int id, int *later) {
  *later = 0;
  if (!o->par || id >= o->n0) return 0;
  for (int a = id; a >= 0; a = o->par[a]) {
    if (o->rank[a]) return o->rank[a];
    NodeKind k = a == id ? NK_NONE : nt_kind(nt, a);
    if (k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode) *later = 1;
  }
  return 0;
}
/* Has the reopening whose generic definition is gd run by the time call id
   does? It has for a call in a later statement, for one in a method of the
   same or a later reopening (from: the generic the call's copy is of), and
   for one in a def, a block or a lambda ahead of it where no statement up
   to the reopening runs the program's code. A hook runs that code between
   two defs of the reopening's body. */
static int enum_order_ran(const NodeTable *nt, const EnumOrder *o, int id, int from, int gd) {
  int at = gd >= 0 ? (int)nt_int(nt, gd, "enum_def_rank", 0) : 0, later = 1;
  if (!at) return 0;
  int r = from >= 0 ? (int)nt_int(nt, from, "enum_def_rank", 0) : enum_order_rank(nt, o, id, &later);
  if (!r || r > at || (r == at && later && !o->hooks)) return r > 0;
  return later && !o->hooks && o->quiet >= at - 1;
}

/* Does call id surely run ahead of the reopening whose generic definition is gd: is it in an earlier statement of the
   load, in no def, block or lambda? */
static int enum_order_ahead(const NodeTable *nt, const EnumOrder *o, int id, int gd) {
  int at = gd >= 0 ? (int)nt_int(nt, gd, "enum_first_rank", nt_int(nt, gd, "enum_def_rank", 0)) : 0, later = 1;
  int r = at ? enum_order_rank(nt, o, id, &later) : 0;
  if (!r || r >= at || later) return 0;
  int st = id;
  while (!o->rank[st]) st = o->par[st];
  return nt_kind(nt, st) != NK_DefNode;   /* (the statement itself a def: the loop above does not tell) */
}

/* Does node n hold a super, in a method of it or its own? */
int enum_def_supers(const NodeTable *nt, int n) {
  int ch;
  if (nt_kind(nt, n) == NK_SuperNode || nt_kind(nt, n) == NK_ForwardingSuperNode) return 1;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (enum_def_supers(nt, ch)) return 1;
  return 0;
}
/* Adds to *out the builtin Enumerable names a class body of the program defines where the class is opened more than
   once, if some class of the program names Array or Hash its superclass; answers whether there is one */
static int bi_reopened_defs(Compiler *c, int n0, const unsigned char *skip, ANameHash *out) {
  const NodeTable *nt = c->nt;
  int on_core = 0, any = 0;
  ANameHash once = {0}, twice = {0};
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    if (k >= n0 || skip[k]) continue;
    int cp = nt_ref(nt, k, "constant_path"), sc = nt_ref(nt, k, "superclass");
    const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL, *sn = sc >= 0 && nt_is_const_ref_kind(nt_kind(nt, sc)) ? nt_str(nt, sc, "name") : NULL;
    on_core |= sn && (sp_streq(sn, "Array") || sp_streq(sn, "Hash"));
    if (!cn || is_builtin_reopen(cn)) continue;
    if (!anh_has(&once, cn)) anh_add(&once, cn);
    else if (!anh_has(&twice, cn)) anh_add(&twice, cn);
  }
  if (on_core) {
    const int *par = comp_parent_map(c);
    NT_FOREACH_KIND(nt, NK_DefNode, d) {
      if (d >= n0 || skip[d] || nt_ref(nt, d, "receiver") >= 0) continue;
      int k = par[d];
      while (k >= 0 && nt_kind(nt, k) != NK_ClassNode && nt_kind(nt, k) != NK_ModuleNode && nt_kind(nt, k) != NK_DefNode) k = par[k];
      int cp = k >= 0 && nt_kind(nt, k) == NK_ClassNode ? nt_ref(nt, k, "constant_path") : -1;
      const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL, *v = nt_str(nt, d, "name");
      const LowerRow *al = v && builtin_enum_name_index(v) < 0 ? lower_row_named(LR_ENUM_NAME, v) : NULL;
      if (al) v = al->target;
      if (!cn || !v || !anh_has(&twice, cn) || builtin_enum_name_index(v) < 0) continue;
      any = 1;
      if (!anh_has(out, v)) anh_add(out, v);
    }
  }
  anh_free(&once); anh_free(&twice);
  return any;
}
/* The modules, by name, that an include or prepend may bring after a call of the class's has run (late_includes_of). */
typedef struct { const char **v; int n, cap; } LateIncludes;
static int late_includes_has(const LateIncludes *l, const char *name) {
  for (int i = 0; name && i < l->n; i++) if (sp_streq(l->v[i], name)) return 1;
  return 0;
}
/* Does statement s of a class body call nothing of the class's: a def, a nested module, or a word such as include? */
static int late_include_quiet(const NodeTable *nt, int s) {
  static const char *const words[] = { "include", "extend", "prepend", "attr_reader", "attr_writer", "attr_accessor", "private", "public",
                                       "protected", "module_function", "alias_method", "private_constant", NULL };
  NodeKind k = nt_kind(nt, s);
  return k == NK_DefNode || k == NK_ModuleNode ||
         (k == NK_CallNode && nt_ref(nt, s, "receiver") < 0 && str_in(nt_str(nt, s, "name"), words));
}
/* Is the include at id one of the quiet statements that begin the only body the class has? */
static int late_include_early(const NodeTable *nt, const int *par, const unsigned char *skip, int id, int hi) {
  int l = par[id], k = l >= 0 ? par[l] : -1, n = 0;
  if (nt_ref(nt, id, "receiver") >= 0 || k < 0 || nt_kind(nt, l) != NK_StatementsNode || nt_kind(nt, k) != NK_ClassNode) return 0;
  const int *b = nt_arr(nt, l, "body", &n);
  for (int i = 0; i < n && b[i] != id; i++) if (!late_include_quiet(nt, b[i])) return 0;
  const char *kn = od_const_leaf(nt, nt_ref(nt, k, "constant_path"));
  for (int o = 0; o < hi; o++)
    if (o != k && !skip[o] && nt_kind(nt, o) == NK_ClassNode && sp_streq(od_const_leaf(nt, nt_ref(nt, o, "constant_path")), kn)) return 0;
  return 1;
}
/* The modules of the includes and prepends that may be late, and those such a module includes in turn. */
static void late_includes_of(const NodeTable *nt, const int *par, const unsigned char *skip, int hi, LateIncludes *l) {
  static const char *const words[] = { "include", "prepend", "send", "__send__", "public_send", NULL };
  for (int more = 1; more; ) {
    more = 0;
    for (int id = 0; id < hi; id++) {
      int an = 0, k = -1;
      if (skip[id] || nt_kind(nt, id) != NK_CallNode || !str_in(nt_str(nt, id, "name"), words)) continue;
      const int *av = nt_call_args(nt, id, &an);
      if (par[id] >= 0 && nt_kind(nt, par[id]) == NK_StatementsNode) k = par[par[id]];
      int in_mod = nt_ref(nt, id, "receiver") < 0 && k >= 0 && nt_kind(nt, k) == NK_ModuleNode;
      for (int a = 0; a < an; a++) {
        const char *mn = od_const_leaf(nt, av[a]);
        if (!mn || late_includes_has(l, mn)) continue;
        if (in_mod ? !late_includes_has(l, od_const_leaf(nt, nt_ref(nt, k, "constant_path"))) : late_include_early(nt, par, skip, id, hi)) continue;
        SP_VEC_ENSURE(l->v, l->cap, l->n + 1, 8);
        l->v[l->n++] = mn;
        more = 1;
      }
    }
  }
}

int desugar_builtins(Compiler *c) {
  AnDesugarCaches *ad = ad_caches(c);
  ad->enum_reopen.late = enum_reopen_is_late(c->nt);
  if (ad->enum_keep.nt) { nt_free(ad->enum_keep.nt); ad->enum_keep.nt = NULL; }
  if (sp_builtin_enum_names_n == 0) return 0;
  BiRoots br = { .n = 0 };
  NodeTable *nt = (NodeTable *)c->nt;
  int root = nt->root_id;
  int top = root >= 0 ? nt_ref(nt, root, "statements") : -1;
  if (top < 0) return 0;
  int changed = 0;
  /* the top-level statements in load order (prog_top_seq): a builtins/
     file's module comes ahead of the program's own reopenings, as CRuby has
     it loaded first. Only the entry's own list is rebuilt (nb); another
     file's statements stay in its list. */
  int tn = 0, *tfile = NULL, *tb = prog_top_seq(c, &tn, &tfile);
  if (tn == 0) { free(tb); free(tfile); return 0; }
  int *nb = (int *)malloc(sizeof(int) * (size_t)(tn + 64));
  if (!nb) { free(tb); free(tfile); return 0; }
  int nbn = 0, cap = tn + 64;
  EnumOrder ord;
  enum_order_init(c, &ord, tb, tn);
  /* the generic definitions, one per builtin name, taken out of the module */
  int *gdef = (int *)malloc(sizeof(int) * (size_t)sp_builtin_enum_names_n);
  if (!gdef) { free(nb); free(tb); free(tfile); return 0; }
  for (int i = 0; i < sp_builtin_enum_names_n; i++) gdef[i] = -1;
  /* the builtins/ definition a program's reopening replaces (bdef): a
     receiver whose class has its own method of the name (an Array's
     take_while) still runs it, through a copy of its own per site */
  int nbdef = sp_builtin_enum_names_n;
  int *bdef = (int *)malloc(sizeof(int) * (size_t)(nbdef ? nbdef : 1));
  if (!bdef) { free(gdef); free(bdef); free(nb); free(tb); free(tfile); return 0; }
  for (int i = 0; i < nbdef; i++) bdef[i] = -1;
  int *own = NULL, nown = 0;   /* the own Enumerable methods a builtin receiver takes */
  const char *own_mn = NULL;   /* the module's name, as the program's reopenings spell it */
  for (int i = 0; i < tn; i++) {
    int st = tb[i];
    int cp = nt_kind(nt, st) == NK_ModuleNode ? nt_ref(nt, st, "constant_path") : -1;
    const char *mn = cp >= 0 ? key_name(c, cp) : NULL;
    if (!is_enumerable_module_name(mn)) { if (!tfile[i]) nb[nbn++] = st; continue; }
    int body = nt_ref(nt, st, "body");
    int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    int all_builtin = bn > 0;
    for (int k = 0; k < bn; k++)
      if (nt_kind(nt, bb[k]) != NK_DefNode || builtin_enum_name_index(nt_str(nt, bb[k], "name")) < 0) all_builtin = 0;
    /* (one some call may run ahead of stays, as the versions of its methods tell those calls apart) */
    int supers = 0;
    for (int k = 0; all_builtin && k < bn; k++) supers |= nt_int(nt, bb[k], "node_bi", 0) || bi_def_calls_super(nt, bb[k]);
    if (all_builtin && !supers && !tfile[i] && prog_code_runs_before(nt, st)) all_builtin = 0;
    if (!all_builtin) {   /* a program's own reopen: left as it was, for its includers */
      /* an `alias :new :old` (or alias_method) of a def of this body is a
         second def of the name for a builtin receiver, the def `old` named
         where the alias stands (a later redefinition of `old` is not what
         it copied). The copy stays out of the module body: the alias is what
         the module's includers have. */
      int *aliased = NULL, *apos = NULL, naliased = 0;
      for (int k = 0; k < bn; k++) {
        int nn = -1, on = -1;
        if (nt_kind(nt, bb[k]) == NK_AliasMethodNode) { nn = nt_ref(nt, bb[k], "new_name"); on = nt_ref(nt, bb[k], "old_name"); }
        else if (nt_kind(nt, bb[k]) == NK_CallNode && nt_ref(nt, bb[k], "receiver") < 0 &&
                 nt_name_is(nt, bb[k], SYM_ALIAS_METHOD)) {
          int ac = 0; const int *av = nt_call_args(nt, bb[k], &ac);
          if (ac == 2) { nn = av[0]; on = av[1]; }
        }
        if (nn < 0 || on < 0 || nt_kind(nt, nn) != NK_SymbolNode || nt_kind(nt, on) != NK_SymbolNode) continue;
        const char *nv = nt_str(nt, nn, "value"), *ov = nt_str(nt, on, "value");
        if (!nv || !ov) continue;
        int od = -1;
        for (int j = 0; j < k; j++)
          if (nt_kind(nt, bb[j]) == NK_DefNode && nt_ref(nt, bb[j], "receiver") < 0 && sp_streq(nt_str(nt, bb[j], "name"), ov)) od = bb[j];
        /* (an alias of an earlier alias copies that alias's copy) */
        for (int j = naliased - 1; od < 0 && j >= 0; j--)
          if (sp_streq(nt_str(nt, aliased[j], "name"), ov)) od = aliased[j];
        if (od < 0) { ad_namelist_add(&ad->enum_alias_bare, nv); continue; }
        int cl = nt_clone_subtree(nt, od);
        if (cl < 0) continue;
        nt_node_set_str(nt, cl, "name", nv);
        aliased = sp_xrealloc(aliased, sizeof(int) * (size_t)(naliased + 1));
        apos = sp_xrealloc(apos, sizeof(int) * (size_t)(naliased + 1));
        apos[naliased] = k;
        aliased[naliased++] = cl;
      }
      if (!tfile[i]) nb[nbn++] = st;
      own_mn = mn;
      /* (the body's defs, with the arms of its conditional defs, which the dispatcher, a bare def, calls, and
         each alias's copy where the alias stands, so a later def of the name still wins) */
      int *ents = NULL, nents = 0;
      for (int k = 0, a = 0; k < bn; k++) {
        if (fwd_body_def(nt, bb[k]) < 0) cdef_stmt_arms(nt, bb[k], &ents, &nents);
        else {
          ents = sp_xrealloc(ents, sizeof(int) * (size_t)(nents + 1));
          ents[nents++] = bb[k];
        }
        for (; a < naliased && apos[a] == k; a++) {
          ents = sp_xrealloc(ents, sizeof(int) * (size_t)(nents + 1));
          ents[nents++] = aliased[a];
        }
      }
      for (int k = 0; k < nents; k++) {
        int d = fwd_body_def(nt, ents[k]);
        /* a builtin's name beside the reopening's own methods: its def
           answers an Array, a Hash, a Range or an Enumerator as the
           all-builtin reopening's does (a generic copy), the module's def
           staying for its includers. A private one, a singleton one or one
           that calls super keeps the builtin's. */
        int dbi = d >= 0 ? builtin_enum_name_index(nt_str(nt, d, "name")) : -1;
        if (dbi >= 0 && dbi < nbdef && nt_ref(nt, d, "receiver") < 0 && !nt_int(nt, d, "node_bi", 0) &&
            !bi_def_calls_super(nt, d) && bi_def_visibility(nt, ents[k]) == BVIS_PUBLIC) {
          int g = own_enum_generic(nt, &br, d, mn);
          if (g < 0) break;
          nt_pass_flag_set(nt, g, NT_PF_ENUM_PROG_DEF);
          nt_node_set_int(nt, g, "enum_def_rank", i + 1);
          if (gdef[dbi] >= 0 && nt_int(nt, gdef[dbi], "enum_def_rank", 0))
            nt_node_set_int(nt, g, "enum_first_rank", nt_int(nt, gdef[dbi], "enum_first_rank", nt_int(nt, gdef[dbi], "enum_def_rank", 0)));
          if (gdef[dbi] >= 0 && !nt_pass_flag(nt, gdef[dbi], NT_PF_ENUM_PROG_DEF)) bdef[dbi] = gdef[dbi];
          gdef[dbi] = g;
          changed = 1;
          continue;
        }
        /* a name an Array or another receiver has a method of (map, uniq)
           is routed too, written in the reopening itself (an included
           module's sits behind Enumerable's native one): the receivers
           with a method of their own keep it (enum_recv_class_owns). One
           that calls super keeps the builtin's. */
        const char *dn = d >= 0 ? nt_str(nt, d, "name") : NULL;
        int wide = dn && !own_enum_name_routable(dn) && builtin_enum_name_index(dn) < 0 &&
                   !is_enum_helper_name(dn) && !object_public_method_name(dn) && bi_enum_receivers_answer(dn);
        if (wide && bi_def_calls_super(nt, d)) continue;
        if (d < 0 || nt_ref(nt, d, "receiver") >= 0 || (!wide && !own_enum_name_routable(dn))) continue;
        ad_namelist_add(&ad->enum_reopen.names, dn);
        int *g = (int *)realloc(own, sizeof(int) * (size_t)(nown + 1));
        if (!g) break;
        own = g; own[nown++] = ents[k];
      }
      free(ents);
      free(aliased);
      free(apos);
      continue;
    }
    for (int k = 0; k < bn; k++) {
      int def = bb[k];
      const char *name = nt_str(nt, def, "name");
      int bi = builtin_enum_name_index(name);
      /* the receiver becomes the first required parameter */
      int pn = nt_ref(nt, def, "parameters");
      if (pn < 0) { pn = nt_new_node(nt, "ParametersNode"); if (pn < 0) break; nt_node_set_ref(nt, def, "parameters", pn); }
      int sp = nt_new_node(nt, "RequiredParameterNode"); if (sp < 0) break;
      nt_node_set_str(nt, sp, "name", "__self");
      nt_arr_prepend(nt, pn, "requireds", sp);
      /* `self` and the receiverless calls in the body */
      int dbody = nt_ref(nt, def, "body");
      bi_self_to_local(nt, &br, dbody >= 0 ? dbody : def, mn, !nt_int(nt, def, "node_bi", 0));
      /* the generic definition itself stays out of the program: the copies
         below are what the call sites use. It keeps a name of its own so
         that, orphaned in the node table, it cannot be mistaken for a
         method of the builtin's name. */
      { char gn[256]; snprintf(gn, sizeof gn, "__enum_%s", name); nt_node_set_str(nt, def, "name", gn); }
      /* a program's own reopening (not builtins/enumerable.rb): a receiver
         whose class has its own method of the name keeps that method
         (desugar_builtin_enum_calls, enum_recv_class_owns) */
      if (!nt_int(nt, def, "node_bi", 0)) {
        nt_pass_flag_set(nt, def, NT_PF_ENUM_PROG_DEF);
        nt_node_set_int(nt, def, "enum_def_rank", i + 1);
        if (bi >= 0 && bi < nbdef && gdef[bi] >= 0 && nt_int(nt, gdef[bi], "enum_def_rank", 0))
          nt_node_set_int(nt, def, "enum_first_rank", nt_int(nt, gdef[bi], "enum_first_rank", nt_int(nt, gdef[bi], "enum_def_rank", 0)));
        if (bi >= 0 && bi < nbdef && gdef[bi] >= 0 && !nt_pass_flag(nt, gdef[bi], NT_PF_ENUM_PROG_DEF)) bdef[bi] = gdef[bi];
      }
      if (bi >= 0) gdef[bi] = def;
    }
    /* the module node and its `Enumerable` constant leave the program too:
       orphaned but still a ConstantReadNode, the constant made every
       program that mentioned a builtin carry the class machinery (the
       prologue scan walks the table by id) */
    nt_subtree_blank(nt, cp);
    nt_node_set_type(nt, st, "NilNode");
    changed = 1;
  }
  free(tb); free(tfile);
  /* the methods of the modules the reopenings include go behind their own
     defs, those of the modules they prepend ahead of them */
  if (own_mn) {
    BiSeen seen = { NULL, 0 };
    int *all = NULL, nall = 0;
    bi_seen(&seen, "", own_mn);
    own_enum_mixin_defs(nt, "", own_mn, 0, &seen, &all, &nall);
    int *g = (int *)realloc(all, sizeof(int) * (size_t)(nall + nown + 1));
    if (g) { all = g; memcpy(all + nall, own, sizeof(int) * (size_t)nown); nall += nown; }
    own_enum_mixin_defs(nt, "", own_mn, 2, &seen, &all, &nall);
    bi_seen_free(&seen);
    if (g) { free(own); own = all; nown = nall; }
    else free(all);
  }
  /* the own methods join the builtins' names; a later reopening's
     definition of a name replaces an earlier one's, as in Ruby */
  int nbuiltin = sp_builtin_enum_names_n, own_lo = nt->count;
  for (int k = 0; k < nbuiltin; k++)
    if (gdef[k] >= 0 && nt_pass_flag(nt, gdef[k], NT_PF_ENUM_PROG_DEF)) ad_namelist_add(&ad->enum_reopen.builtin, sp_builtin_enum_names[k]);
  for (int k = 0; k < nown; k++) {
    int d = fwd_body_def(nt, own[k]);
    const char *name = nt_str(nt, d, "name");
    int bi = builtin_enum_name_index(name);
    if (bi < 0) {
      char **nn = (char **)sp_xrealloc(sp_builtin_enum_names, sizeof(char *) * (size_t)(sp_builtin_enum_names_n + 1));
      int *ng = (int *)realloc(gdef, sizeof(int) * (size_t)(sp_builtin_enum_names_n + 1));
      if (ng) gdef = ng;
      if (!nn || !ng) break;
      sp_builtin_enum_names = nn;
      bi = sp_builtin_enum_names_n++;
      sp_builtin_enum_names[bi] = sp_xstrdup(name);
      gdef[bi] = -1;
    }
    if (bi < nbuiltin) continue;
    int g = own_enum_generic(nt, &br, d, own_mn);
    if (g < 0) break;
    /* a method its module's bodies leave private or protected (`private
       def m`, a bare `private` above the def, `private :m` after it,
       module_function): only a call on self takes the copy; another call
       raises as the method is not public */
    if (bi_def_visibility(nt, own[k]) != BVIS_PUBLIC) nt_node_set_int(nt, g, "enum_self_only", 1);
    if (bi_enum_receivers_answer(name)) nt_pass_flag_set(nt, g, NT_PF_ENUM_PROG_DEF);
    { int later, r = enum_order_rank(nt, &ord, d, &later);
      if (r) nt_node_set_int(nt, g, "enum_def_rank", r); }
    if (gdef[bi] >= 0) nt_subtree_blank(nt, gdef[bi]);
    gdef[bi] = g;
    changed = 1;
  }
  bi_roots_free(&br);
  free(own);
  if (!changed) { free(gdef); free(bdef); free(nb); enum_order_free(&ord); return 0; }
  int n0 = nt->count;   /* the program's own nodes (the generics among them): the call sites to clone for */
  /* the numbers carry on across calls: a second pass's copies must not
     take names the first pass's already have */
  if (ad->site_seq_n < sp_builtin_enum_names_n + 1) {
    int *g = (int *)realloc(ad->site_seq, sizeof(int) * (size_t)(sp_builtin_enum_names_n + 1));
    if (!g) { free(gdef); free(bdef); free(nb); enum_order_free(&ord); return 0; }
    memset(g + ad->site_seq_n, 0, sizeof(int) * (size_t)(sp_builtin_enum_names_n + 1 - ad->site_seq_n));
    ad->site_seq = g; ad->site_seq_n = sp_builtin_enum_names_n + 1;
  }
  /* One copy per call site. A method's parameters are typed by the union of
     its call sites, so one shared definition called on an IntArray here and
     a Hash there would carry a poly receiver and a poly memo everywhere;
     with its own copy each site's parameters take that site's types, and
     the inliner specializes the copy for the receiver it sees, as it does
     for a yielding method the program wrote for one purpose. The copy is
     named `__enum_<m>__<k>`, k counting the sites of `m` in source order
     (a node id would move whenever a builtin grew or shrank), recorded on
     the call, and the call is
     rewritten onto it in the fixpoint once the receiver's type says the
     builtin serves it (desugar_builtin_enum_calls). A copy no site ends up
     calling is unreachable and never reaches the generated C. An own
     method may call another (`without` -> `excluding`) or a builtin
     (group_by): such a call in a copy is a site of its own, taking a copy
     of its own once the clone is made, as the walk reaches the table's end.
     One shared among the copies would carry every site's types at once. A
     call back to a method its copy sits in (a recursion) calls that copy.
     The generics' own calls are left alone: only the copies run, and a copy
     made for a call in a generic was a method nothing calls. So are the
     calls in the blockless arm of a builtin's copy made for a call with a
     literal block, an arm that never runs (bi_flag_dead_else). */
  unsigned char *in_generic = (unsigned char *)calloc((size_t)n0 + 1, 1);
  if (!in_generic) { free(gdef); free(bdef); free(nb); enum_order_free(&ord); return 0; }
  for (int i = 0; i < sp_builtin_enum_names_n; i++)
    if (gdef[i] >= 0 && gdef[i] < own_lo) bi_mark_subtree(nt, gdef[i], in_generic, n0);
  for (int i = 0; i < nbdef; i++)
    if (bdef[i] >= 0 && bdef[i] < own_lo) bi_mark_subtree(nt, bdef[i], in_generic, n0);
  /* A send of a name the program holds rather than spells gets its arms in
     the fixpoint, long after this pass, and a Symbol's to_proc becomes its
     call after it too: `m = :tally; a.public_send(m)` had a `tally` arm with
     no copy to be rewritten onto, and raised NoMethodError for an Array's
     own tally, as did `:tally.to_proc.call(a)` and a method a `module
     Enumerable` reopening adds. Each name gets one copy more here, shared
     by every such call of its name (enum_send_copy_take); like a site's, it
     is unreachable unless one ends up calling it, and its own calls are
     sites the walk below reaches. */
  if (g_enum_send_copy_n < sp_builtin_enum_names_n) {
    int *g = (int *)realloc(g_enum_send_copy, sizeof(int) * (size_t)sp_builtin_enum_names_n);
    if (!g) { free(in_generic); free(gdef); free(bdef); free(nb); enum_order_free(&ord); return 0; }
    for (int i = g_enum_send_copy_n; i < sp_builtin_enum_names_n; i++) g[i] = -1;
    g_enum_send_copy = g; g_enum_send_copy_n = sp_builtin_enum_names_n;
  }
  /* Only for a name such a call can have: one the program spells as a
     Symbol or a String, a reopening's own method, or any name where a send
     builds one. An unreachable copy reaches no C, but its block parameters
     still put their names in the symbol table (the Proc#parameters names interned after the passes). */
  int late = bi_program_calls_late(nt, n0);
  ANameHash spelled; memset(&spelled, 0, sizeof spelled);
  /* (a method_missing of the program's that sends the name it is given
     takes the name of any call the program writes: `w.partition`) */
  int mm_named = 0;
  if (late == 1)
    for (int id = 0; id < own_lo && !mm_named; id++)
      mm_named = !in_generic[id] && nt_kind(nt, id) == NK_DefNode && nt_name_is(nt, id, SYM_METHOD_MISSING);
  if (late == 1)
    for (int id = 0; id < own_lo; id++) {
      if (in_generic[id]) continue;
      NodeKind k = nt_kind(nt, id);
      const char *v = k == NK_SymbolNode ? nt_str(nt, id, "value") : k == NK_StringNode ? nt_str(nt, id, "content") :
                      mm_named && k == NK_CallNode ? nt_str(nt, id, "name") : NULL;
      const LowerRow *al = v && builtin_enum_name_index(v) < 0 ? lower_row_named(LR_ENUM_NAME, v) : NULL;
      if (al) v = al->target;   /* `:collect_concat` is flat_map's (enum_send_copy_take) */
      /* (and `:with_object` an Enumerator's blockless each_with_object, a Method's wrapper's: bam_block_lanes) */
      else if (v && sp_streq(v, "with_object")) v = "each_with_object";
      if (v && (builtin_enum_name_index(v) >= 0 || sp_streq(v, "index")) && !anh_has(&spelled, v)) anh_add(&spelled, v);
    }
  /* (and a name a class of the program defines as it is reopened, where one stands on Array or Hash: until that def
     has run, its version entry's else arm is the builtin's, a call the plan makes, ver_named_else) */
  int reopened = bi_reopened_defs(c, own_lo, in_generic, &spelled);
  int find_ix = builtin_enum_name_index("find_index");
  if (late || reopened)
    for (int k = 0; k <= sp_builtin_enum_names_n; k++) {
      /* (the last one is find_index's for a sent `index`) */
      int as_index = k == sp_builtin_enum_names_n, bi = as_index ? find_ix : k;
      int *slot = as_index ? &g_enum_send_index : &g_enum_send_copy[bi];
      if (bi < 0 || gdef[bi] < 0 || *slot >= 0) continue;
      if (late <= 1 && (as_index || bi < nbuiltin || !late) && !anh_has(&spelled, as_index ? "index" : sp_builtin_enum_names[bi])) continue;
      int cbase = nt->count;
      int copy = nt_clone_subtree(nt, gdef[bi]);
      if (copy < 0) break;
      char cn[256]; snprintf(cn, sizeof cn, "__enum_%s%s__send", sp_builtin_enum_names[bi], as_index ? "_as_index" : "");
      nt_node_set_str(nt, copy, "name", cn);
      if (as_index) nt_node_set_str(nt, copy, "enum_walk_as", "index");   /* (enum_walk_name) */
      nt_pass_flag_set(nt, copy, NT_PF_PRIVATE_HELPER);
      nt_node_set_int(nt, copy, "enum_bi", bi);
      nt_node_set_int(nt, copy, "enum_in_copy", -1);
      if (bi >= nbuiltin) nt_pass_flag_set(nt, copy, NT_PF_ENUM_OWN_DEF);   /* a reopening's method (desugar_builtin_enum_calls) */
      for (int j = cbase; j < nt->count; j++) {
        if (j != copy && nt_kind(nt, j) == NK_CallNode) nt_node_set_int(nt, j, "enum_in_copy", copy);
        if (nt_kind(nt, j) == NK_CallNode && (nt_name_is(nt, j, SYM_U_ENUM_NAMED) || nt_name_is(nt, j, SYM_U_ENUM_SIZELESS)))
          nt_node_set_str(nt, j, "enum_label", sp_builtin_enum_names[bi]);
      }
      if (nbn >= cap) { cap *= 2; int *g = (int *)realloc(nb, sizeof(int) * (size_t)cap); if (!g) break; nb = g; }
      nb[nbn++] = copy;
      *slot = copy;
    }
  anh_free(&spelled);
  /* A super in an instance method named as a builtin is a site too: where no method of the program answers it and
     Enumerable is in the class's chain, lower_builtin_supers makes it the builtin's call on self, which takes this
     copy. The scopes that tell so are built after this pass. */
  { const int *par = comp_parent_map(c);
    for (int id = 0; id < own_lo; id++) {
      if (in_generic[id] || !nt_is_super_kind(nt_kind(nt, id))) continue;
      int d = par[id];
      while (d >= 0 && nt_kind(nt, d) != NK_DefNode && nt_kind(nt, d) != NK_ClassNode && nt_kind(nt, d) != NK_ModuleNode &&
             nt_kind(nt, d) != NK_SingletonClassNode)
        d = par[d];
      const char *dn = d >= 0 && nt_kind(nt, d) == NK_DefNode && nt_ref(nt, d, "receiver") < 0 ? nt_str(nt, d, "name") : NULL;
      if (dn && (nt_int(nt, d, "mixin_behind", 0) || nt_int(nt, d, "enum_alias", 0))) dn = nt_str(nt, d, "super_target");
      const LowerRow *dal = dn ? lower_row_named(LR_ENUM_NAME, dn) : NULL;
      if (!dn || (builtin_enum_name_index(dn) < 0 && !(dal && builtin_enum_name_index(dal->target) >= 0))) continue;
      nt_node_set_str(nt, id, "enum_super_name", dn);
      EnumSiteCtx x = { ad, nt, n0, in_generic, gdef, bdef, nbdef, nbuiltin, 0 };
      if (!enum_site_one(c, &x, id, &nb, &nbn, &cap)) break;
    }
    /* So is what stands behind a module's method of such a name until the include that brings it has run
       (mixin_method_behind): its super is made with the scopes, and takes the copy kept on the def. */
    int names_enum = 0;
    for (int id = 0; id < own_lo && !names_enum; id++)
      names_enum = nt_kind(nt, id) == NK_ConstantReadNode && !in_generic[id] && nt_str_is(nt, id, "name", "Enumerable");
    LateIncludes late = { NULL, 0, 0 };
    if (names_enum) late_includes_of(nt, par, in_generic, own_lo, &late);
    for (int id = 0; late.n && id < own_lo; id++) {
      if (in_generic[id] || nt_kind(nt, id) != NK_DefNode || nt_ref(nt, id, "receiver") >= 0) continue;
      int d = par[id];
      while (d >= 0 && (nt_kind(nt, d) == NK_StatementsNode || nt_kind(nt, d) == NK_CallNode || nt_kind(nt, d) == NK_ArgumentsNode)) d = par[d];
      const char *dn = d >= 0 && nt_kind(nt, d) == NK_ModuleNode &&
                       late_includes_has(&late, od_const_leaf(nt, nt_ref(nt, d, "constant_path"))) ? nt_str(nt, id, "name") : NULL;
      const LowerRow *dal = dn ? lower_row_named(LR_ENUM_NAME, dn) : NULL;
      if (!dn || (builtin_enum_name_index(dn) < 0 && !(dal && builtin_enum_name_index(dal->target) >= 0))) continue;
      int sup = nt_new_node(nt, "ForwardingSuperNode");
      nt_node_set_str(nt, sup, "enum_super_name", dn);
      EnumSiteCtx x = { ad, nt, n0, in_generic, gdef, bdef, nbdef, nbuiltin, 0 };
      int ok = enum_site_one(c, &x, sup, &nb, &nbn, &cap), ec = (int)nt_int(nt, sup, "enum_copy", -1);
      if (ec >= 0) nt_node_set_int(nt, id, "behind_enum_copy", ec);
      nt_node_reset_keep_loc(nt, sup, "NilNode");
      if (!ok) break;
    }
    free(late.v);
  }
  for (int id = 0; id < nt->count; id++) {
    if (id == own_lo) id = n0;
    if (id >= nt->count) break;
    if (nt_kind(nt, id) != NK_CallNode || (id < n0 && in_generic[id]) || nt_int(nt, id, "enum_dead_arm", 0)) continue;
    EnumSiteCtx x = { ad, nt, n0, in_generic, gdef, bdef, nbdef, nbuiltin, 0 };
    if (!enum_site_one(c, &x, id, &nb, &nbn, &cap)) break;
    /* (the calls of a builtins/ definition's copy are the builtin's own) */
    int ec = ord.par ? (int)nt_int(nt, id, "enum_copy", -1) : -1;
    if (ec < 0 || !nt_pass_flag(nt, ec, NT_PF_ENUM_PROG_DEF)) continue;
    int bi = (int)nt_int(nt, ec, "enum_bi", -1), in = (int)nt_int(nt, id, "enum_in_copy", -1);
    int from = in >= 0 ? (int)nt_int(nt, in, "enum_bi", -1) : -1;
    if (bi >= 0 && (in < 0 || from >= 0) && enum_order_ran(nt, &ord, id, from >= 0 ? gdef[from] : -1, gdef[bi]))
      nt_node_set_int(nt, id, "enum_reopen_ran", enum_def_supers(nt, ec) ? 2 : 1);
    /* (a call ahead of the reopening runs the builtin's own, its builtins/ copy) */
    else if (bi >= 0 && in < 0 && nt_int(nt, id, "enum_copy_own", -1) >= 0 && enum_order_ahead(nt, &ord, id, gdef[bi])) {
      nt_node_set_int(nt, id, "enum_copy", nt_int(nt, id, "enum_copy_own", -1));
      nt_node_set_int(nt, id, "enum_copy_own", -1);
      nt_node_set_int(nt, id, "enum_ahead", 1);
    }
  }
  enum_order_free(&ord);
  free(in_generic);
  nt_node_set_arr(nt, top, "body", nb, nbn);
  /* the generic definitions, kept apart from the table for a site the walk
     adds (a class_eval text's def calling partition: enum_sites_after_graft) */
  if (ad->enum_keep.nt) nt_free(ad->enum_keep.nt);
  free(ad->enum_keep.g); free(ad->enum_keep.b);
  ad->enum_keep.nt = nt_new_table();
  ad->enum_keep.n = sp_builtin_enum_names_n; ad->enum_keep.nbdef = nbdef; ad->enum_keep.nbuiltin = nbuiltin;
  ad->enum_keep.g = sp_xmalloc(sizeof(int) * (size_t)(ad->enum_keep.n + 1));
  ad->enum_keep.b = sp_xmalloc(sizeof(int) * (size_t)(nbdef + 1));
  if (!ad->enum_keep.nt || !ad->enum_keep.g || !ad->enum_keep.b) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int i = 0; i < ad->enum_keep.n; i++) ad->enum_keep.g[i] = gdef[i] >= 0 ? nt_import_subtree(ad->enum_keep.nt, nt, gdef[i]) : -1;
  for (int i = 0; i < nbdef; i++) ad->enum_keep.b[i] = bdef[i] >= 0 ? nt_import_subtree(ad->enum_keep.nt, nt, bdef[i]) : -1;
  for (int i = 0; i < sp_builtin_enum_names_n; i++) if (gdef[i] >= 0) nt_subtree_blank(nt, gdef[i]);
  for (int i = 0; i < nbdef; i++) if (bdef[i] >= 0) nt_subtree_blank(nt, bdef[i]);
  comp_grow_node_arrays(c);
  free(gdef); free(bdef); free(nb);
  return 1;
}

/* The calls under the statements body[at..at + n), which a splice under the
   walk brought in (a class_eval text's, a hook's body): each site of a
   builtin's Ruby implementation not yet served takes its copy of the generic
   definition, as the step gave the program's own sites (enum_site_one), the
   copies joining the entry file's top level, lowered with the steps run so
   far, where the walk reaches them. */
int enum_sites_after_graft(Compiler *c, HostStep *h, int body, int at, int n) {
  AnDesugarCaches *ad = c->an_desugar;
  NodeTable *nt = (NodeTable *)c->nt;
  if (!ad || !ad->enum_keep.nt || !h || n <= 0) return 0;
  int root = nt->root_id, top = root >= 0 ? nt_ref(nt, root, "statements") : -1;
  if (top < 0) return 0;
  int bn0 = 0; const int *st = nt_arr(nt, body, "body", &bn0);
  if (at + n > bn0) return 0;
  int lo = nt->count, nids = 0;
  int *ids = nt_subtree_ids(nt, st + at, n, &nids);
  if (!ids) return 0;
  int nbn = 0, cap = 16;   /* (the copies' list grows by doubling: never from 0) */
  int *nb = sp_xmalloc(sizeof(int) * (size_t)cap);
  EnumSiteCtx x = { ad, nt, 0, NULL, NULL, NULL, ad->enum_keep.nbdef, ad->enum_keep.nbuiltin, 1 };
  int ok = 1;
  for (int k = 0; k < nids && ok; k++) {
    int id = ids[k];
    if (nt_kind(nt, id) != NK_CallNode || nt_int(nt, id, "enum_dead_arm", 0) || nt_int(nt, id, "enum_copy", -1) >= 0) continue;
    ok = enum_site_one(c, &x, id, &nb, &nbn, &cap);
  }
  free(ids);
  for (int id = lo; id < nt->count && ok; id++) {   /* the copies' own sites */
    if (nt_kind(nt, id) != NK_CallNode || nt_int(nt, id, "enum_dead_arm", 0)) continue;
    ok = enum_site_one(c, &x, id, &nb, &nbn, &cap);
  }
  if (nbn) {
    int bn = 0; (void)nt_arr(nt, top, "body", &bn);
    nt_arr_splice(nt, top, "body", -1, 0, nb, nbn);
    comp_grow_node_arrays(c);
    host_lower_now(c, h, root, top, bn, nbn, -1);
  }
  free(nb);
  return nbn > 0;
}

/* Is vn the name of a parameter among the first n0
   nodes? The names are kept as a set for the table's version and n0: a
   walk over the nodes for each stored-enum each grew with the program
   squared. */
static int sew_param_named(Compiler *c, const NodeTable *nt, int n0, const char *vn) {
  AnDesugarCaches *ad = ad_caches(c);
  if (ad->sew.nt != nt || ad->sew.ver != nt->version || ad->sew.n0 != n0) {
    anh_free(&ad->sew.params); memset(&ad->sew.params, 0, sizeof ad->sew.params);
    for (int p = 0; p < n0; p++) {
      if (!nt_is_param_kind(nt_kind(nt, p))) continue;
      const char *pn = nt_str(nt, p, "name");
      if (pn && !anh_has(&ad->sew.params, pn))
        anh_add(&ad->sew.params, pn);
    }
    ad->sew.nt = nt; ad->sew.ver = nt->version; ad->sew.n0 = n0;
  }
  return anh_has(&ad->sew.params, vn);
}
/* `recv.to_enum(:m)` / `recv.enum_for(:m)` naming a blockless map or
   selecting call: m, which desugar_to_enum makes the blockless `recv.m`;
   else NULL */
static const char *stored_to_enum_name(const NodeTable *nt, int v) {
  const char *nm = nt_str(nt, v, "name");
  if (nt_kind(nt, v) != NK_CallNode || !nm || (!sp_streq(nm, "to_enum") && !sp_streq(nm, "enum_for"))) return NULL;
  int an = 0; const int *av = nt_call_args(nt, v, &an);
  if (an != 1 || nt_kind(nt, av[0]) != NK_SymbolNode) return NULL;
  const char *m = nt_str(nt, av[0], "value");
  return m && poly_blockless_enum_name(m) ? m : NULL;
}
/* whether the program makes a method `name`: a def, an alias, or an
   alias_method, define_method or define_singleton_method of that name
   (desugar_to_enum reads it for a boxed receiver's enum_for and to_enum) */
int program_makes_method(const NodeTable *nt, int n0, const char *name) {
  if (program_defines_name(nt, n0, name)) return 1;
  for (int id = 0; id < n0; id++) {
    int nn = -1;
    if (nt_kind(nt, id) == NK_AliasMethodNode) nn = nt_ref(nt, id, "new_name");
    else if (nt_kind(nt, id) == NK_CallNode &&
             (nt_name_is(nt, id, SYM_ALIAS_METHOD) || nt_name_is(nt, id, SYM_DEFINE_METHOD) ||
              nt_name_is(nt, id, SYM_DEFINE_SINGLETON_METHOD))) {
      int an = 0; const int *av = nt_call_args(nt, id, &an);
      if (an > 0) nn = av[0];
    }
    if (nn < 0) continue;
    NodeKind k = nt_kind(nt, nn);
    const char *v = k == NK_SymbolNode ? nt_str(nt, nn, "value") : k == NK_StringNode ? nt_str(nt, nn, "content") : NULL;
    if (v && sp_streq(v, name)) return 1;
  }
  return 0;
}
static int stored_enum_write(Compiler *c, int id, int n0) {
  static const char *const meths[] = {
    "map", "collect", "select", "filter", "find_all", "reject", "sort_by", "group_by",
    "min_by", "max_by", "find", "detect", "flat_map", "collect_concat", "filter_map",
    "partition", "take_while", "drop_while", "find_index", "index", "rindex", "rfind", "minmax_by", "reverse_each", "each_entry", "gsub", "gsub!", NULL };
  NodeTable *nt = (NodeTable *)c->nt;
  int x = nt_ref(nt, id, "receiver");
  const char *nm = key_name(c, id), *vn = key_name(c, x);
  if (!nm || !sp_streq(nm, "each") || nt_ref(nt, id, "block") < 0 || nt_ref(nt, id, "arguments") >= 0 ||
      nt_kind(nt, x) != NK_LocalVariableReadNode || !vn) return -1;
  int w = -1, nw = 0;
  /* (a second write answers: the name's writes across every method of the
     program were each counted, for each such each) */
  for (int k = comp_lvw_first(c, vn); k >= 0 && nw < 2; k = comp_lvw_next(c, k))
    if (nt_str(nt, k, "name") && sp_streq(nt_str(nt, k, "name"), vn)) { w = k; nw++; }
  if (nw != 1 || nt_kind(nt, w) != NK_LocalVariableWriteNode) return -1;
  int v = (int)nt_int(nt, w, "enum_src", nt_ref(nt, w, "value"));
  const char *m = nt_str(nt, v, "name");
  int an = 0, k = 0; const int *av = nt_call_args(nt, v, &an);
  const char *tm = stored_to_enum_name(nt, v);
  /* a program's own to_enum or enum_for (a def or an alias) is a call
     like another, on a receiver other than an Array, Hash or Range
     literal */
  if (tm && program_makes_method(nt, n0, m)) {
    NodeKind rk = nt_kind(nt, nt_ref(nt, v, "receiver"));
    if (rk != NK_ArrayNode && rk != NK_HashNode && rk != NK_RangeNode) return -1;
  }
  if (tm) { m = tm; an = 0; }
  /* ...and its with_index or each_with_index (`x = a.map.with_index(1)`):
     the each is that call's block form, which answers the inner method's
     values (a stored with_index pairs the items and keeps no block values) */
  int wi = 0;
  if (!tm && m && nt_kind(nt, v) == NK_CallNode && (sp_streq(m, "with_index") || sp_streq(m, "each_with_index"))) {
    int ir = nt_ref(nt, v, "receiver");
    const char *im = ir >= 0 && nt_kind(nt, ir) == NK_CallNode && nt_ref(nt, ir, "block") < 0 &&
                     nt_ref(nt, ir, "arguments") < 0 && nt_ref(nt, ir, "receiver") >= 0 && !nt_safe_nav(nt, ir)
                     ? nt_str(nt, ir, "name") : NULL;
    for (int j = 0; im && meths[j] && !wi; j++) wi = sp_streq(im, meths[j]) && !program_defines_name(nt, n0, im);
    if (!wi || an > (m[0] == 'w')) return -1;
  }
  if (nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "block") >= 0 || !m ||
      an > (wi || sp_streq(m, "find") || sp_streq(m, "rfind") || sp_streq(m, "gsub") || sp_streq(m, "gsub!")) ||
      (an && (nt_kind(nt, av[0]) == NK_SplatNode || nt_kind(nt, av[0]) == NK_KeywordHashNode)) ||
      nt_ref(nt, v, "receiver") < 0 ||
      nt_safe_nav(nt, v)) return -1;
  while (!wi && meths[k] && !sp_streq(m, meths[k])) k++;
  if ((!wi && !meths[k]) || program_defines_name(nt, n0, m)) return -1;
  /* (an alias renamed to the name its definition has, `collect_concat` to flat_map, is the program's own method
     when the program defines the name it was written with) */
  { const char *on = nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "orig_name") : NULL;
    if (on && program_defines_name(nt, n0, on)) return -1; }
  if (sew_param_named(c, nt, n0, vn)) return -1;
  return w;
}

int desugar_stored_enum_each_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int w = stored_enum_write(c, id, lc->n0);
  if (w < 0) return 0;
  char hs[128], hp[128]; snprintf(hs, sizeof hs, "__enum_src_%s", comp_node_tag(c, w)); snprintf(hp, sizeof hp, "__enum_ifn_%s", comp_node_tag(c, w));
  int v = (int)nt_int(nt, w, "enum_src", nt_ref(nt, w, "value"));
  /* a stored `recv.to_enum(:map)` is the stored blockless `recv.map` */
  const char *tm = stored_to_enum_name(nt, v);
  if (tm) { nt_node_set_str(nt, v, "name", tm); nt_node_set_ref(nt, v, "arguments", -1); }
  int an = 0; const int *av = nt_call_args(nt, v, &an);
  if (nt_int(nt, w, "enum_src", -1) < 0) {
    int p0 = an ? av[0] : -1;
    int hw = nt_new_node(nt, "LocalVariableWriteNode"), hr = nt_new_node(nt, "LocalVariableReadNode");
    int st = nt_new_node(nt, "StatementsNode"), par = nt_new_node(nt, "ParenthesesNode");
    int pw = an ? nt_new_node(nt, "LocalVariableWriteNode") : -1, pr = an ? nt_new_node(nt, "LocalVariableReadNode") : -1;
    if (hw < 0 || hr < 0 || st < 0 || par < 0 || (an && (pw < 0 || pr < 0))) return 0;
    nt_node_set_str(nt, hw, "name", hs);
    nt_node_set_ref(nt, hw, "value", nt_ref(nt, v, "receiver"));
    nt_node_set_str(nt, hr, "name", hs);
    nt_node_set_ref(nt, v, "receiver", hr);
    if (an) {
      nt_node_set_str(nt, pw, "name", hp);
      nt_node_set_ref(nt, pw, "value", p0);
      nt_node_set_str(nt, pr, "name", hp);
      nt_node_set_arr(nt, nt_ref(nt, v, "arguments"), "arguments", &pr, 1);
    }
    int sb[3] = { hw, an ? pw : v, v };
    nt_node_set_arr(nt, st, "body", sb, 2 + an);
    nt_node_set_ref(nt, par, "body", st);
    nt_node_set_ref(nt, w, "value", par);
    nt_node_set_int(nt, w, "enum_src", v);
    /* (the call the held local's Enumerator came from: a row that walks only some sources asks it) */
    nt_node_set_int(nt, v, "enum_held_src", nt_ref(nt, hw, "value"));
  }
  int sr = nt_new_node(nt, "LocalVariableReadNode");
  if (sr < 0) return 0;
  nt_node_set_str(nt, sr, "name", hs);
  nt_node_set_int(nt, sr, "depth", nt_int(nt, nt_ref(nt, id, "receiver"), "depth", 0));
  nt_node_set_ref(nt, id, "receiver", sr);
  /* (a stored each_with_index is with_index(0) of the Enumerator it is called on) */
  { const char *vm = nt_str(nt, v, "name");
    nt_node_set_str(nt, id, "name", vm && sp_streq(vm, "each_with_index") ? "with_index" : vm); }
  nt_node_set_int(nt, id, "enum_copy", nt_int(nt, v, "enum_copy", -1));
  nt_node_set_int(nt, id, "enum_held_src", nt_int(nt, v, "enum_held_src", -1));
  if (an) {
    int ar = nt_new_node(nt, "ArgumentsNode"), pr = nt_new_node(nt, "LocalVariableReadNode");
    if (ar < 0 || pr < 0) return 0;
    nt_node_set_str(nt, pr, "name", hp);
    nt_node_set_int(nt, pr, "depth", nt_int(nt, sr, "depth", 0));
    nt_node_set_arr(nt, ar, "arguments", &pr, 1);
    nt_node_set_ref(nt, id, "arguments", ar);
  }
  return 1;
}

/* Whether any assignment in scope `s` writes the local `vn`. */
static int scope_writes_local(Compiler *c, Scope *s, const char *vn) {
  const NodeTable *nt = c->nt;
  static const NodeKind kinds[] = {
    NK_LocalVariableWriteNode, NK_LocalVariableOperatorWriteNode,
    NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode, NK_LocalVariableTargetNode,
  };
  for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
    NT_FOREACH_KIND(nt, kinds[k], id) {
      const char *wn = nt_str(nt, id, "name");
      if (wn && sp_streq(wn, vn) && comp_scope_of(c, id) == s) return 1;
    }
  }
  return 0;
}

static void forget_local_types(Scope *s) {
  for (int i = 0; i < s->nlocals; i++) {
    LocalVar *l = &s->locals[i];
    if (l->is_param || l->is_block_param || l->rbs_seeded) continue;
    lv_set_type(l, TY_UNKNOWN); l->gc_root = (int)TY_UNKNOWN;
  }
}

/* Keep the arm `ans` of the IfNode/UnlessNode `id` whose predicate is
   `pred`, blank the other, and forget the scope's local types (see below).
   Answers 0 when a node could not be made. */
static int fold_if_arm(Compiler *c, int id, int pred, int ans, Scope *s, unsigned char *is_elsif, int n0) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeKind k = nt_kind(nt, id);
  int then_s = nt_ref(nt, id, "statements");
  int els = nt_ref(nt, id, k == NK_IfNode ? "subsequent" : "else_clause");
  int keep = ans ? then_s : els;
  int drop = ans ? els : then_s;
  if (keep >= 0 && nt_kind(nt, keep) == NK_ElseNode) keep = nt_ref(nt, keep, "statements");
  if (keep >= 0 && nt_kind(nt, keep) != NK_StatementsNode) {
    /* an `elsif` chain: the surviving arm is the next IfNode itself, a
       statement now, not its parent's `subsequent` any more: when its own
       test folds too it stays an IfNode's arm to blank, not an ElseNode */
    int st = nt_new_node(nt, "StatementsNode");
    if (st < 0) return 0;
    nt_node_set_arr(nt, st, "body", &keep, 1);
    if (is_elsif && keep < n0) is_elsif[keep] = 0;
    keep = st;
  }
  nt_subtree_blank(nt, pred);
  if (drop >= 0) nt_subtree_blank(nt, drop);
  nt_node_set_ref(nt, id, "predicate", -1);
  nt_node_set_ref(nt, id, "statements", -1);
  nt_node_set_ref(nt, id, k == NK_IfNode ? "subsequent" : "else_clause", -1);
  if (is_elsif && is_elsif[id]) {
    if (keep < 0) { keep = nt_new_node(nt, "StatementsNode"); if (keep < 0) return 0; }
    nt_node_set_type(nt, id, "ElseNode");
    nt_node_set_ref(nt, id, "statements", keep);
  }
  else if (keep >= 0) {
    nt_node_set_type(nt, id, "BeginNode");
    nt_node_set_ref(nt, id, "statements", keep);
  }
  else nt_node_set_type(nt, id, "NilNode");
  /* The locals of this scope were typed with the dropped arm's evidence
     in, and an empty-literal write carries a local's previous type from
     round to round (infer_write_types), so the type would never move:
     `out = []` beside `out << v` stayed a boxed array after `out.concat(v)`
     became its only fill. Forget them; the next round re-derives each from
     the evidence that is left. */
  forget_local_types(s);
  return 1;
}

/* Whether `read` (a local read) is an optional parameter of the builtin
   clone whose one call site (copy_site, by def node) leaves it to its `= nil`
   default, in a body that never writes it: then it is nil there. Only once
   the site is the copy's own (its enum_site) and calls it (rewritten onto
   the copy, the receiver its first argument): before that, the call's
   arguments are one short of the copy's parameters, and a shared copy (a
   held name's sends, enum_send_copy_take) may take more calls later. */
static Scope *copy_omitted_nil_param(Compiler *c, int read, const int *copy_site, int n0) {
  const NodeTable *nt = c->nt;
  if (!copy_site || read < 0 || nt_kind(nt, read) != NK_LocalVariableReadNode) return NULL;
  const char *vn = nt_str(nt, read, "name");
  Scope *ps = vn ? comp_scope_of(c, read) : NULL;
  if (!ps || ps->def_node < 0 || ps->def_node >= n0 || copy_site[ps->def_node] < 0 || !ps->pdefault) return NULL;
  int call = copy_site[ps->def_node];
  const char *cnm = nt_str(nt, call, "name");
  if (nt_int(nt, ps->def_node, "enum_site", -1) != call || nt_ref(nt, call, "receiver") >= 0 ||
      !cnm || !ps->name || !sp_streq(cnm, ps->name)) return NULL;
  int cn; const int *cv = nt_call_args(nt, call, &cn);
  if (nt_argv_has(nt, cv, cn, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return NULL;
  for (int pi = 0; pi < ps->nparams; pi++) {
    if (!ps->pnames || !ps->pnames[pi] || !sp_streq(ps->pnames[pi], vn)) continue;
    int dv = ps->pdefault[pi];
    return pi >= cn && dv >= 0 && nt_kind(nt, dv) == NK_NilNode && !scope_writes_local(c, ps, vn) ? ps : NULL;
  }
  return NULL;
}

/* The answer of the test `pred` on such a parameter (copy_omitted_nil_param),
   or -1: `p` is false, `nil.equal?(p)` true (unless the program defines an
   `equal?` of its own). *ps is the parameter's scope. */
static int copy_omitted_nil_test(Compiler *c, int pred, const int *copy_site, int n0, Scope **ps) {
  const NodeTable *nt = c->nt;
  if (pred < 0) return -1;
  if (nt_kind(nt, pred) == NK_LocalVariableReadNode)
    return (*ps = copy_omitted_nil_param(c, pred, copy_site, n0)) ? 0 : -1;
  if (nt_kind(nt, pred) != NK_CallNode || nt_ref(nt, pred, "block") >= 0) return -1;
  const char *mn = nt_str(nt, pred, "name");
  int recv = nt_ref(nt, pred, "receiver");
  int an; const int *av = nt_call_args(nt, pred, &an);
  if (!mn || !sp_streq(mn, "equal?") || recv < 0 || nt_kind(nt, recv) != NK_NilNode || an != 1) return -1;
  if (!(*ps = copy_omitted_nil_param(c, av[0], copy_site, n0))) return -1;
  /* (the builtin's own test, which no `equal?` the program defines answers:
     mark_builtin_nil_tests) */
  return cplan_builtin_call(c, pred) ? 1 : -1;
}

/* Does the program define an instance method `===` on Class or Module (a
   `class Class` reopening, recorded as the Class reopening's own methods, or
   a Module one), which every `K === v` with K a class calls? */
int class_case_eq_defined(Compiler *c, int pred) {
  int mod = comp_core_class(c, CORE_MODULE);
  return class_reopen_cmethod(c, pred, -1, "===") >= 0 ||
         (mod >= 0 && call_target(c, pred, mod, "===", 0, NULL) >= 0);
}

/* The class test an if/unless predicate asks of a local: `v.is_a?(K)`,
   `v.kind_of?(K)`, `v.instance_of?(K)` or `K === v`, K a bare constant.
   Sets *local to the local read, *kn to K's name, *exact to the instance_of?
   form and *case_eq to the `===` form; 0 when the predicate is no such test. */
static int local_class_test(const Compiler *c, const NodeTable *nt, int pred, int *local, const char **kn, int *knode, int *exact, int *case_eq) {
  if (pred < 0 || nt_kind(nt, pred) != NK_CallNode || nt_ref(nt, pred, "block") >= 0) return 0;
  const char *nm = nt_str(nt, pred, "name");
  int recv = nt_ref(nt, pred, "receiver");
  int an; const int *av = nt_call_args(nt, pred, &an);
  if (!nm || recv < 0 || an != 1 || !av) return 0;
  *case_eq = is_case_eq(nm);
  if (!*case_eq && !is_kind_query(nm)) return 0;
  int lv = *case_eq ? av[0] : recv, kc = *case_eq ? recv : av[0];
  if (nt_kind(nt, lv) != NK_LocalVariableReadNode || nt_kind(nt, kc) != NK_ConstantReadNode) return 0;
  *local = lv; *kn = key_name(c, kc); *knode = kc; *exact = is_instance_of_query(nm);
  return *kn != NULL;
}

/* Is a local of the settled type t an instance of the class kn: 1 or 0, -1
   when only the run-time test knows. An Array is one of Array, Object,
   Enumerable and the modules the program mixed into them (ty_matches_class,
   which codegen's folded `is_a?` asks as well), and of no other class; but
   a typed Array local can hold nil (a missing element, a `&.` chain, a
   branch that did not run), so it is decided only for a class nil answers
   as an Array does (Object, a user class, Hash), and `is_a?(Array)` and
   `kind_of?(Array)` keep the answer they always had. A local of any other
   settled type is decided for those two alone, as no Array: the other forms
   and classes are left to the run-time test for it, because an object's
   class may be an Array's subclass. */
/* Does subtree n write local nm? */
static int ts_subtree_writes(const NodeTable *nt, int n, const char *nm, int depth) {
  if (n < 0 || depth > 512) return depth > 512;
  if (nt_is_lvar_write_kind(nt_kind(nt, n)) && sp_streq(nt_str(nt, n, "name"), nm)) return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (ts_subtree_writes(nt, ch, nm, depth + 1)) return 1;
  return 0;
}
/* Is lv, of settled scalar type t, a value of exactly that class that
   cannot be nil? Decided only for a type clone's (make_type_clones) own
   parameter that its body never writes: every call passes it one settled
   type, keyed only where the argument holds no nil (ts_site_type), so it
   is not still moving as another method's may be (a builtin's Integer
   under --int-overflow=promote, a slot the re-narrow widens). A String can
   be NULL, so it is never decided. */
static int settled_scalar_never_nil(Compiler *c, const Scope *s, const LocalVar *lv, TyKind t) {
  /* (a local's nil flags are set only after these folds: a `y = nil`
     beside `y = 1 if cond` would read as an Integer that is never nil) */
  if (!s || !lv || !s->ts_source || !lv->is_param || !lv->name || ts_subtree_writes(c->nt, s->body, lv->name, 0)) return 0;
  switch (t) {
  case TY_INT: case TY_FLOAT:
    return !(lv->nullable_int || lv->box_nullable || lv->nil_passed || lv->or_written || lv->maybe_unset);
  case TY_SYMBOL: case TY_RANGE: case TY_FLOAT_RANGE: case TY_STR_RANGE:
    return 1;
  default:
    return 0;
  }
}

static int settled_local_is_a(Compiler *c, const Scope *s, const LocalVar *lv, TyKind t, const char *kn, int mod, int exact, int case_eq) {
  /* a scalar that cannot be nil is an instance of exactly its own class's
     chain (the modules the program mixes into it included) */
  if (settled_scalar_never_nil(c, s, lv, t)) return ty_matches_class(c, t, kn, mod, exact);
  /* any other scalar of a type clone (a true or false one too) may still
     be nil, so it is decided only as no instance, of a class neither its
     type nor nil is (`first = range.begin; first.is_a?(Integer)` for a
     Float Range; `v.is_a?(Float)` in the copy for a true argument, whose
     arm would type `v - v` on two booleans) */
  /* (not a boolean's own two classes: ty_matches_class names its class Boolean and answers no for TrueClass and FalseClass) */
  if (s && s->ts_source && (t == TY_INT || t == TY_FLOAT || t == TY_BOOL || t == TY_SYMBOL || t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE) &&
      !(t == TY_BOOL && (sp_streq(kn, "TrueClass") || sp_streq(kn, "FalseClass"))) &&
      ty_matches_class(c, t, kn, mod, exact) == 0 && ty_matches_class(c, TY_NIL, kn, mod, exact) == 0)
    return 0;
  /* a String parameter holds a String or nil: the arm of `msg.call if Proc === msg` on a class neither is an
     instance of is decided, so `msg.call` is not typed against a String */
  if (t == TY_STRING && s && s->ts_source && lv->is_param && ty_matches_class(c, t, kn, mod, exact) == 0 &&
      ty_matches_class(c, TY_NIL, kn, mod, exact) == 0)
    return 0;
  /* a Class or Module value is no instance of a builtin value class (an
     Integer, a Float, a String, a Symbol, an Array, a Hash, nil's class):
     the arm of `other.is_a?(Integer)` a Class argument cannot take is
     decided, so builtins/integer.rb's gcd does not type `other < 0` and
     `-other` against a Class */
  if (t == TY_CLASS) {
    static const char *const value_classes[] = {"Integer", "Float", "String", "Symbol", "Array", "Hash",
                                                "TrueClass", "FalseClass", "Range", "Rational", "Complex", NULL};
    for (int i = 0; value_classes[i]; i++) if (sp_streq(kn, value_classes[i])) return 0;
    return -1;
  }
  /* an object of a class rooted in a builtin's storage (`class SubA <
     Array`, or a Hash, String or Time subclass) is an instance of that
     builtin and its modules: only the run-time test knows those */
  if (comp_ty_ary_root(c, t) >= 0) return -1;
  int is_array_class = ty_matches_class(c, TY_POLY_ARRAY, kn, mod, 1) == 1;
  /* (a program's local may hold nil, which the nil facts tell once inference
     is done: static_isa_cond decides it then. A builtin's own, a type
     clone's and a block's are decided here, for their arms' types.) */
  if (!case_eq && !exact && is_array_class)
    return !(ty_is_array(t) || ty_is_obj_array(t)) ? 0 :
           s && (s->ts_source || lv->is_block_param || comp_scope_is_prelude(c, (int)(s - c->scopes))) ? 1 : -1;
  if (!ty_is_array(t) && !ty_is_obj_array(t)) return -1;
  int ans = ty_matches_class(c, TY_POLY_ARRAY, kn, mod, exact);
  return ans == ty_matches_class(c, TY_NIL, kn, mod, exact) ? ans : -1;
}

/* Has argument a of a call no type yet (an empty `[]`, or a local that
   holds one)? */
static int fold_arg_open(Compiler *c, int a) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, a);
  if (k == NK_SplatNode || k == NK_BlockArgumentNode) return 0;
  if (k != NK_KeywordHashNode) return infer_type(c, a) == TY_UNKNOWN;
  int n = 0; const int *ev = nt_arr(nt, a, "elements", &n);
  for (int i = 0; i < n; i++)
    if (nt_kind(nt, ev[i]) == NK_AssocNode && infer_type(c, nt_ref(nt, ev[i], "value")) == TY_UNKNOWN) return 1;
  return 0;
}
/* ...any argument of call id, one outside the ndrop nodes a class test
   would drop (`t.sum { |e| f(e) }` in f)? */
static int fold_call_open(Compiler *c, int id, const int *drop, int ndrop) {
  int n, open = 0; const int *av = nt_call_args(c->nt, id, &n);
  for (int i = 0; i < n && !open; i++) open = fold_arg_open(c, av[i]);
  for (int i = 0; i < ndrop && open; i++) open = drop[i] < 0 || !nt_subtree_contains(c->nt, drop[i], id);
  return open;
}
/* The names a method called nm answers to: its own, and each alias of one in the list. */
static void fold_method_names(Compiler *c, const char *nm, ANameHash *names) {
  const NodeTable *nt = c->nt;
  anh_add(names, nm);
  for (int i = 0; i < names->n; i++) {
    NT_FOREACH_KIND(nt, NK_AliasMethodNode, id) {
      const char *old = an_literal_name(nt, nt_ref(nt, id, "old_name")), *nw = an_literal_name(nt, nt_ref(nt, id, "new_name"));
      if (old && nw && sp_streq(old, names->key[i]) && anh_find(names, nw) < 0) anh_add(names, nw);
    }
    for (int id = an_calls_named_first(c, "alias_method"); id >= 0; id = an_calls_named_next(id)) {
      int n; const int *av = nt_call_args(nt, id, &n);
      const char *nw = n == 2 ? an_literal_name(nt, av[0]) : NULL, *old = n == 2 ? an_literal_name(nt, av[1]) : NULL;
      if (old && nw && sp_streq(old, names->key[i]) && anh_find(names, nw) < 0) anh_add(names, nw);
    }
  }
}
/* Does the program take one of the names as a Method, or a Method by a name only the run knows? */
static int fold_method_captured(Compiler *c, const ANameHash *names) {
  const NodeTable *nt = c->nt;
  for (int k = 0; method_object_maker_names[k]; k++)
    for (int id = an_calls_named_first(c, method_object_maker_names[k]); id >= 0; id = an_calls_named_next(id)) {
      int n; const int *av = nt_call_args(nt, id, &n);
      const char *nm = n ? an_literal_name(nt, av[0]) : NULL;
      if (n && (!nm || anh_find(names, nm) >= 0)) return 1;
    }
  return 0;
}
/* Does call id, which may run a captured method with parameter lv, pass an empty container that has its general kind by
   now, which lv is not bound to yet? */
static int fold_call_unbound(Compiler *c, int id, const LocalVar *lv) {
  int n; const int *av = nt_call_args(c->nt, id, &n);
  for (int i = 0; i < n && lv->type != TY_POLY; i++) {
    TyKind t = infer_type(c, av[i]);
    if ((t == TY_POLY_ARRAY || t == TY_POLY_POLY_HASH) && t != lv->type) return 1;
  }
  return 0;
}
/* Does a yield, or a call on a Method, a Proc or a boxed value, each of which may run a captured method, pass such
   an argument? */
static int fold_invoke_open(Compiler *c, const LocalVar *lv, const int *drop, int ndrop) {
  static const char *const runs[] = { "call", "()", "[]", "===", "yield", "bind_call", NULL };
  const NodeTable *nt = c->nt;
  for (int k = 0; runs[k]; k++)
    for (int id = an_calls_named_first(c, runs[k]); id >= 0; id = an_calls_named_next(id)) {
      int recv = nt_ref(nt, id, "receiver");
      TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_NIL;
      if ((rt == TY_METHOD || rt == TY_PROC || rt == TY_POLY || rt == TY_UNKNOWN) &&
          (fold_call_open(c, id, drop, ndrop) || fold_call_unbound(c, id, lv))) return 1;
    }
  NT_FOREACH_KIND(nt, NK_YieldNode, id)
    if (fold_call_open(c, id, drop, ndrop) || fold_call_unbound(c, id, lv)) return 1;
  return 0;
}
/* Does a call of lv's method pass an argument of no type yet? Parameter
   lv then has the type of its other calls alone (infer_param_types binds
   such an argument last), which decides no class test: `x = []; f(x); f(5)`
   read f's parameter as an Integer, and its is_a?(Array) arm was dropped. */
static int fold_param_open(Compiler *c, const Scope *s, const LocalVar *lv, const int *drop, int ndrop) {
  if (!lv->is_param || !s->name) return 0;
  const NodeTable *nt = c->nt;
  ANameHash names = {0};
  fold_method_names(c, sp_streq(s->name, "initialize") ? "new" : s->name, &names);
  int open = 0;
  for (int i = 0; i < names.n && !open; i++)
    for (int id = an_calls_named_first(c, names.key[i]); id >= 0 && !open; id = an_calls_named_next(id))
      open = nt_kind(nt, id) == NK_CallNode && fold_call_open(c, id, drop, ndrop);
  if (!open && fold_method_captured(c, &names)) open = fold_invoke_open(c, lv, drop, ndrop);
  anh_free(&names);
  if (open) return 1;
  NT_FOREACH_KIND(nt, NK_SuperNode, id) {
    Scope *cs = comp_scope_of(c, id);
    if (cs && cs->name && sp_streq(cs->name, s->name) && fold_call_open(c, id, drop, ndrop)) return 1;
  }
  return 0;
}

/* `case v` on a local of settled type t: a `when` whose every test is a
   bare class constant v can never be an instance of (settled_local_is_a,
   the `K === v` form) leaves the case, as an if's arm not taken does, so
   its body is not typed against a v it never holds (`when Date then
   jd == other.jd` with v an Array). With no `when` left, the case is its
   else. Answers 1 when the case changed. */
static int fold_case_when_classes(Compiler *c, int id, int *blocks) {
  NodeTable *nt = (NodeTable *)c->nt;
  int subj = nt_ref(nt, id, "predicate");
  if (subj < 0) return 0;
  /* (any other subject is decided only as a Class or Module value, the
     answer settled_local_is_a gives without the local) */
  int local = nt_kind(nt, subj) == NK_LocalVariableReadNode;
  const char *vn = local ? nt_str(nt, subj, "name") : NULL;
  Scope *s = comp_scope_of(c, subj);
  LocalVar *lv = s && vn ? scope_local(s, vn) : NULL;
  if (!s || (local && !lv) || (!local && infer_type(c, subj) != TY_CLASS)) return 0;
  TyKind t = local ? lv->type : TY_CLASS;
  /* (a boxed array, which may be nil (#4567), is decided too: the `===` form asks nil's answer as well) */
  if (t == TY_UNKNOWN || t == TY_POLY || t == TY_VOID) return 0;
  /* (a nil local is decided only where it cannot be a placeholder: a type
     clone's parameter, whose every call leaves it to its nil default) */
  int nil_param = t == TY_NIL && s->ts_source && lv->is_param;
  if (t == TY_NIL && !nil_param) return 0;
  int nw = 0; const int *wv = nt_arr(nt, id, "conditions", &nw);
  if (!wv || nw <= 0) return 0;
  int *keep = sp_xmalloc(sizeof(int) * (size_t)nw), nk = 0, ndrop = 0;
  int *drop = sp_xmalloc(sizeof(int) * (size_t)nw);
  for (int w = 0; w < nw; w++) {
    int wn = wv[w], dead = nt_kind(nt, wn) == NK_WhenNode;
    int nc = 0; const int *cv = dead ? nt_arr(nt, wn, "conditions", &nc) : NULL;
    if (!cv || nc <= 0) dead = 0;
    for (int j = 0; dead && j < nc; j++) {
      /* (`when nil` on a local that cannot hold nil: NilClass === v never holds) */
      if (nt_kind(nt, cv[j]) == NK_NilNode && settled_scalar_never_nil(c, s, lv, t)) continue;
      if (nil_param) {
        /* (nil is NilClass, Object, Kernel and BasicObject alone) */
        const char *nk = nt_kind(nt, cv[j]) == NK_ConstantReadNode ? key_name(c, cv[j]) : NULL;
        int nkci = nk ? const_node_class_index(c, cv[j]) : -1;
        if (nk && nkci < 0 && is_builtin_class_name(nk) && an_const_effect_runs_nothing(an_const_read_effect(c, cv[j])) &&
            ty_matches_class(c, TY_NIL, nk, -1, 0) == 0) continue;
        dead = 0;
        break;
      }
      const char *kn = nt_kind(nt, cv[j]) == NK_ConstantReadNode ? key_name(c, cv[j]) : NULL;
      int kci = kn ? const_node_class_index(c, cv[j]) : -1;
      /* (a read that runs something of its own -- a NameError where the constant or class is not there yet, an
         autoload -- keeps its arm, as the read is CRuby's there) */
      if (!kn || !an_const_effect_runs_nothing(an_const_read_effect(c, cv[j])) || (kci < 0 && !is_builtin_class_name(kn) && !is_builtin_module_name(kn)) ||
          (kci >= 0 && call_target(c, wn, kci, "===", CT_CMETHOD, NULL) >= 0) ||
          settled_local_is_a(c, s, lv, t, kn, kci, 0, 1) != 0) dead = 0;
    }
    if (dead) drop[ndrop++] = wn;
    else keep[nk++] = wn;
  }
  if (ndrop && lv && fold_param_open(c, s, lv, drop, ndrop)) ndrop = 0;
  free(drop);
  if (ndrop && *blocks < 0) *blocks = merge_block_recorded(c);
  if (!ndrop || *blocks || class_case_eq_defined(c, id)) { free(keep); return 0; }
  for (int w = 0; w < nw; w++) {
    int live = 0;
    for (int q = 0; q < nk; q++) live |= keep[q] == wv[w];
    if (!live) nt_subtree_blank(nt, wv[w]);
  }
  if (nk > 0) nt_node_set_arr(nt, id, "conditions", keep, nk);
  else {
    int els = nt_ref(nt, id, "else_clause");
    int st = els >= 0 && nt_kind(nt, els) == NK_ElseNode ? nt_ref(nt, els, "statements") : -1;
    if (!local) {
      /* (the subject still runs, before the else) */
      int bn = 0; const int *bv = st >= 0 ? nt_arr(nt, st, "body", &bn) : NULL;
      int *body = sp_xmalloc(sizeof(int) * (size_t)(bn + 2));
      int n = 0;
      body[n++] = subj;
      for (int q = 0; q < bn; q++) body[n++] = bv[q];
      if (bn == 0) body[n++] = nt_new_node(nt, "NilNode");
      int nst = nt_new_node(nt, "StatementsNode");
      if (nst < 0 || body[n - 1] < 0) { free(body); free(keep); return 0; }
      nt_node_set_arr(nt, nst, "body", body, n);
      free(body);
      st = nst;
    }
    else nt_subtree_blank(nt, subj);
    nt_node_set_ref(nt, id, "predicate", -1);
    nt_node_set_ref(nt, id, "else_clause", -1);
    nt_node_set_arr(nt, id, "conditions", NULL, 0);
    if (st >= 0) { nt_node_set_type(nt, id, "BeginNode"); nt_node_set_ref(nt, id, "statements", st); }
    else nt_node_set_type(nt, id, "NilNode");
  }
  free(keep);
  forget_local_types(s);
  return 1;
}

/* `if v.is_a?(Array)` / `kind_of?` on a local whose type has settled is
   decided here: a typed array is one, a scalar, a hash, an object or a
   range is not, and the arm not taken leaves the program (blanked, so the
   passes that walk the table by id stop typing what it wrote). A boxed
   value, a boxed array (which may be nil, #4567) and an unresolved local
   keep the run-time test. The fixpoint's optimistic rounds are left alone:
   a type that is still moving must not decide an arm away.
   builtins/enumerable.rb's flat_map is the case this exists for: with both
   arms typed, `out << v` beside `out.concat(v)` made every result a boxed
   array where the emitter it replaced answered the element's own kind. */
int fold_static_is_a(Compiler *c) {
  /* The class tests read types, which must have settled: not in the
     optimistic rounds, nor while a store held until the re-narrow
     (pivs_hold_box_store) may still widen an Array a local reads its
     element from: `x = buf[1]` reads an Integer until then, and
     `x.is_a?(Array)` would lose its arm for good. The fixpoint runs again
     after the re-narrow, and the folds with it. An omitted `= nil`
     argument's test reads only the program's shape, so it is decided in
     every round: the answer a copy gives then types its callers in the
     same fixpoint, as the passes that read their types expect. */
  int typed = !g_infer_optimistic && !pivs_arr_stores_pending(c);
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  int changed = 0;
  /* an `elsif` is the IfNode its parent's `subsequent` names: its
     replacement has to stay an ElseNode there, which is what the parent's
     emitter reads after its own arm */
  unsigned char *is_elsif = (unsigned char *)sp_xcalloc((size_t)(n0 ? n0 : 1), 1);
  for (int id = 0; is_elsif && id < n0; id++) {
    if (nt_kind(nt, id) != NK_IfNode) continue;
    int sub = nt_ref(nt, id, "subsequent");
    if (sub >= 0 && sub < n0 && nt_kind(nt, sub) == NK_IfNode) is_elsif[sub] = 1;
  }
  /* the call site of each builtin clone (`enum_copy`), for the omitted-
     parameter test below; -2 for a clone more than one call takes (the
     copy a held name's sends share, enum_send_copy_take), whose arms one
     call cannot decide for the others */
  int *copy_site = (int *)sp_xmalloc(sizeof(int) * (size_t)(n0 ? n0 : 1));
  for (int id = 0; copy_site && id < n0; id++) copy_site[id] = -1;
  NT_FOREACH_KIND(nt, NK_CallNode, cid) {
    int cp = (int)nt_int(nt, cid, "enum_copy", -1);
    if (copy_site && cp >= 0 && cp < n0) copy_site[cp] = copy_site[cp] == -1 ? cid : -2;
  }
  int blocks = -1;   /* merge_block_recorded, asked once a test would be decided */
  /* The locals a fold of this pass decided as no Array, with the type that
     said so. The fold forgets the type, and a method asking `v.is_a?(Array)`
     seven times took seven rounds, one for each. The answer outlives the
     type: the evidence a dropped arm takes with it leaves v the same, a
     narrower type or nil, none of them an Array. (That v is one does not:
     its only Array may have been written in the dropped arm.) A typed Array
     decided as no instance of a class is kept too: settled_local_is_a
     answers no for one only where nil does, so the next test of a ladder of
     classes (enum_split_build has an arm for each Enumerable class) is
     decided here, not a round later. Of a type kept, only a no is taken. */
  struct { LocalVar *lv; TyKind t; } *kept = NULL;
  int nkept = 0, capkept = 0;
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_CaseNode) {
      if (typed && fold_case_when_classes(c, id, &blocks)) changed = 1;
      continue;
    }
    /* `v.is_a?(K) && rhs` whose test is decided no, and `|| rhs` decided
       yes: rhs never runs, and is read as the literal the whole answers (a
       guard `in x if x.is_a?(Integer) && x > 0` on an Array subject) */
    int andor = k == NK_AndNode || k == NK_OrNode;
    if (!nt_is_cond_kind(k) && !andor) continue;
    int pred = nt_ref(nt, id, andor ? "left" : "predicate");
    /* `if n` or `if nil.equal?(n)` on an optional parameter of a builtin
       clone whose one call site leaves it out: the parameter is its nil
       default, so the arm is decided. `min_by(n = nil)` and `tally(hash =
       nil)` otherwise kept both arms, and the answer came back boxed; so
       did `find(ifnone = nil)`, whose `ifnone.call` arm boxed the element
       it found. */
    Scope *ps = NULL;
    int nil_ans = andor ? -1 : copy_omitted_nil_test(c, pred, copy_site, n0, &ps);
    if (nil_ans >= 0) {
      if (k == NK_UnlessNode) nil_ans = !nil_ans;
      changed |= fold_if_arm(c, id, pred, nil_ans, ps, is_elsif, n0);
      continue;
    }
    if (!typed) continue;
    int recv, exact, case_eq, knode;
    const char *kn;
    if (!local_class_test(c, nt, pred, &recv, &kn, &knode, &exact, &case_eq)) continue;
    /* a constant that names no class is no test (`R === v` on a Range
       constant, an undefined name's NameError), and a class method `===`
       answers as the program says */
    int kci = const_node_class_index(c, knode);
    if (kci < 0 && !is_builtin_class_name(kn) && !is_builtin_module_name(kn)) continue;
    /* (a read that runs something of its own -- a NameError where the constant or class is not there yet, an
       autoload -- is CRuby's there: the test stays) */
    if (!an_const_effect_runs_nothing(an_const_read_effect(c, knode))) continue;
    if (case_eq && kci >= 0 && call_target(c, pred, kci, "===", CT_CMETHOD, NULL) >= 0) continue;
    if (case_eq && class_case_eq_defined(c, pred)) continue;
    const char *vn = nt_str(nt, recv, "name");
    Scope *s = vn ? comp_scope_of(c, recv) : NULL;
    LocalVar *lv = s ? scope_local(s, vn) : NULL;
    if (!lv) continue;
    TyKind t = lv->type;
    int ary_test = !case_eq && !exact && sp_streq(kn, "Array");
    int from_kept = 0;
    if (t == TY_UNKNOWN)
      for (int q = 0; q < nkept; q++)
        if (kept[q].lv == lv && (ary_test || ty_is_array(kept[q].t) || ty_is_obj_array(kept[q].t))) { t = kept[q].t; from_kept = 1; break; }
    if (t == TY_UNKNOWN || t == TY_POLY || t == TY_POLY_ARRAY || t == TY_NIL || t == TY_VOID) continue;
    if (blocks < 0) blocks = merge_block_recorded(c);
    if (blocks) continue;
    int ans = settled_local_is_a(c, s, lv, t, kn, kci, exact, case_eq);
    if (ans < 0 || (from_kept && ans)) continue;
    int drop = nt_ref(nt, id, andor ? "right" : ans != (k == NK_UnlessNode) ? (k == NK_IfNode ? "subsequent" : "else_clause") : "statements");
    if (fold_param_open(c, s, lv, &drop, 1)) continue;
    if ((ary_test || ty_is_array(t) || ty_is_obj_array(t)) && ans == 0 && !from_kept) {
      if (nkept == capkept) kept = sp_xrealloc(kept, sizeof *kept * (size_t)(capkept = capkept ? capkept * 2 : 16));
      kept[nkept].lv = lv;
      kept[nkept++].t = t;
    }
    if (andor) {
      int rhs = nt_ref(nt, id, "right");
      if (rhs < 0 || ans != (k == NK_OrNode) || nt_kind(nt, rhs) == (ans ? NK_TrueNode : NK_FalseNode)) continue;
      int lit = fwd_new_node_like(nt, rhs, ans ? "TrueNode" : "FalseNode");
      if (lit < 0) break;
      nt_subtree_blank(nt, rhs);
      nt_node_set_ref(nt, id, "right", lit);
      changed = 1;
      continue;
    }
    if (k == NK_UnlessNode) ans = !ans;
    if (!fold_if_arm(c, id, pred, ans, s, is_elsif, n0)) break;
    changed = 1;
  }
  free(kept);
  free(is_elsif);
  free(copy_site);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* `recv.m(args) { }` with `m` a builtins name, on a receiver the builtin
   serves: an Array, a Hash, a Range, an Enumerator, a class that includes
   Enumerable without defining `m` itself, or a value known only at run time
   when no class in the program defines `m`. Rewritten into
   `__enum_m(recv, args) { }`; runs in the fixpoint so the receiver's type has
   settled. A receiver whose class defines `m` keeps its call. */

/* An optional/keyword parameter's default is hoisted to the CALL site (any
   one of them, however many there are) rather than evaluated inside the
   method's own body: the top-of-function local declaration a yielding call's
   spliced block param needs is emitted for the method that lexically OWNS
   the default (where it is dead) rather than for whichever caller actually
   evaluates it, so a caller's `lv_<param>` comes out undeclared there
   (independent of this migration -- a hand-written yielding method used the
   same way hits it too). find/detect's own typed/poly-array emitters below
   are self-contained (they declare the block param inside their own loop,
   the way the deleted C emitters for the other migrated names used to), so a
   find/detect call reachable from a default value keeps its emitter instead
   of taking the rewrite. A Range of objects has no such emitter (its walk
   went through the member Array, so succ ran on every member first): its
   call takes the rewrite (obj_range_stop_walk), and so does a String
   Range's: its walks by succ ride the copy outside a default too. */
static unsigned char *find_calls_in_param_defaults(const NodeTable *nt, int n0) {
  unsigned char *mark = (unsigned char *)sp_xcalloc((size_t)(n0 ? n0 : 1), 1);
  static const NodeKind pk[2] = { NK_OptionalParameterNode, NK_OptionalKeywordParameterNode };
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, pk[q], id) {
      if (id >= n0) break;
      int v = nt_ref(nt, id, "value");
      if (v >= 0) nt_subtree_mark(nt, v, mark);
    }
  return mark;
}

/* What a walk's block does with each row of a table. ROW_WALK_BINDS: each,
   each_with_index, zip, map and reduce whose block receives the row (and,
   for each_with_index, the index), which the pointer-array emitters bind as
   one row pointer. ROW_WALK_SPLITS: each and map whose block takes the row
   apart (`cells.each { |x, y| }`), two or more plain parameters and no
   other kind, which bind the row's elements; only a table of Integer or
   Float rows has that emitter, and the row itself goes nowhere.
   ROW_WALK_NONE for anything else: a destructuring parameter, a splat or a
   block argument stays on the poly path. */
int nested_row_iter_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode) return ROW_WALK_NONE;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return ROW_WALK_NONE;
  int block = nt_ref(nt, id, "block");
  if (block < 0 || nt_kind(nt, block) != NK_BlockNode) return ROW_WALK_NONE;
  if (block_rest_name(c, block) || block_param_is_multi(c, block, 0)) return ROW_WALK_NONE;
  int args = nt_ref(nt, id, "arguments");
  int argc = 0;
  if (args >= 0) nt_arr(nt, args, "arguments", &argc);
  int np = 0;
  while (block_param_name(c, block, np)) np++;
  if (is_each_walk(nm) &&
      argc == 0 && np <= 1) return ROW_WALK_BINDS;
  if (sp_streq(nm, "each_with_index") && argc == 0 && np <= 2) return ROW_WALK_BINDS;
  if ((is_map_alias(nm)) && argc == 0 && np <= 1) return ROW_WALK_BINDS;
  if ((is_reduce_alias(nm)) && argc <= 1 && np == 2) return ROW_WALK_BINDS;
  if (sp_streq(nm, "zip") && argc == 1 && (np == 1 || np == 2)) return ROW_WALK_BINDS;
  if ((!sp_streq(nm, "each") && !is_map_alias(nm)) || args >= 0 || np < 2) return ROW_WALK_NONE;
  if (nt_pass_flag(nt, block, NT_PF_BS_LOWERED) || block_rest_marker(c, block) || block_opt_name(c, block, 0) ||
      block_post_name(c, block, 0) || block_keyword_name(c, block, 0)) return ROW_WALK_NONE;
  for (int j = 1; j < np; j++)
    if (block_param_is_multi(c, block, j)) return ROW_WALK_NONE;
  return ROW_WALK_SPLITS;
}

/* `recv.any?(pat)` (all?, none?, one?) where `pat` is a Proc or a Method, or
   over a Hash one of the program's objects or a boxed value ->
   `__quantc_any(recv, pat)` (builtins/enumerator.rb), which asks
   `pat === element` of each element the receiver's each yields: the call of
   the Proc or the Method, as grep's pattern is. Any other pattern stays
   with the query's own emitters. */
int desugar_quant_callable_pattern(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char **names = NULL;
  int nn = 0, ncap = 0;
  const LowerRow *row;
  for (int i = 0; (row = lower_row_at(i)) != NULL; i++) {
    if (row->family != LR_QUANT_CALLABLE || !row->name || !row->target) continue;
    if (call_target(c, -1, -1, row->target, CT_TOP | CT_SHARED, NULL) < 0) continue;   /* not spliced */
    int dup = 0;
    for (int j = 0; j < nn; j++) if (sp_streq(names[j], row->name)) { dup = 1; break; }
    if (!dup) {
      SP_VEC_ENSURE(names, ncap, nn + 2, 16);
      names[nn++] = row->name;
    }
  }
  if (nn == 0) { free(names); return 0; }
  names[nn] = NULL;
  int n0 = nt->count, changed = 0;
  int *calls, ncalls = an_calls_named_any(c, names, n0, &calls);
  free(names);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const LowerRow *r = lower_row_nt(nt, id, LR_QUANT_CALLABLE);
    if (!r) continue;
    int recv = nt_ref(nt, id, "receiver");
    int args = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an != 1 || nt_safe_nav(nt, id)) continue;
    TyKind pt = infer_type(c, av[0]);
    TyKind rt = infer_type(c, recv);
    /* (over a Hash, a pattern whose === may be the program's own too: it may
       change the Hash, which each reads as it goes and guards) */
    int own = ty_is_object(pt) || pt == TY_POLY;
    if (pt == TY_CLASS && ty_is_hash(rt))
      for (int k = 0; k < c->nclasses && !own; k++) own = class_any_cmethod_eqq(c, -1, -1, k) >= 0;
    if (pt != TY_PROC && pt != TY_METHOD && pt != TY_CURRY && !(own && ty_is_hash(rt))) continue;
    if (rt == TY_UNKNOWN || rt == TY_NIL) continue;
    if (call_target(c, -1, -1, r->target, CT_TOP | CT_SHARED, NULL) < 0) continue;   /* not spliced */
    int na[2] = { recv, av[0] };
    int nargs = nt_new_node(nt, "ArgumentsNode");
    if (nargs < 0) { free(calls); return changed; }
    nt_node_set_arr(nt, nargs, "arguments", na, 2);
    nt_node_set_ref(nt, id, "arguments", nargs);
    nt_node_set_ref(nt, id, "receiver", -1);
    nt_node_set_str(nt, id, "name", r->target);
    comp_grow_node_arrays(c);
    c->nscope[nargs] = c->nscope[id];
    changed = 1;
  }
  free(calls);
  return changed;
}

/* `enum.m(args) { ... break ... }` on an Enumerator -> `__enumw_m(enum, args)
   { ... }` (builtins/enumerator.rb). The typed emitters and enumerable.rb's
   copies of these names take an Enumerator receiver through to_a first,
   which never returns for an endless one, so a block written to `break` out
   of it never ran; each_entry and each_slice/each_cons answered the
   Enumerator itself even when the block broke. The helpers walk the
   receiver with `each`, which drives it one element at a time, and a
   `break` leaves the helper with its value, as it leaves the method in Ruby.
   A non-breaking block also needs the walk when the steps execute code
   or the block can change a collection before the next yield. */
/* The LR_ENUM_WALK row call `id` has the shape of but for its block's
   break: the name, the count of plain arguments and a literal block. (The
   rows that ask the receiver's own call, with_index's, stay the breaking
   block's.) NULL where none. */
static const LowerRow *enum_walk_row_unbroken(const NodeTable *nt, int id) {
  const char *nm = nt_str(nt, id, "name");
  int blk = nt_ref(nt, id, "block");
  if (!nm || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, id, "receiver") < 0) return NULL;
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING)) return NULL;
  const LowerRow *r;
  for (int i = 0; (r = lower_row_at(i)) != NULL; i++) {
    if (r->family != LR_ENUM_WALK || r->recv != LR_RECV_SOME || r->recv_calls || !sp_streq(r->name, nm)) continue;
    if ((r->argc_min >= 0 && an < r->argc_min) || (r->argc_max >= 0 && an > r->argc_max)) continue;
    return r;
  }
  return NULL;
}
/* Is the value at `n` one that may be other than a generator's Enumerator
   (the origin walk's node test; 1 absorbs)? A generator is
   `Enumerator.new { |y| .. }`, and beside it a blockless gsub's or gsub!'s,
   whose steps set `$~` and end in the substitution, and the Enumerators with
   no end to read to: an Array's argless `cycle`, a blockless `loop`, and a
   call on an endless Range (`(1..).each_slice(2)`). A local is what its
   writes hold, a method's parameter what its callers pass, a call of a
   method of the program's what it answers; anything else is not known to
   be one. */
static int enum_gen_param(VoWalk *w, Compiler *c, const Scope *sc, int pi, int depth);
/* Walk context for enum_not_generator_node:
   - poly_walk: asking of a boxed receiver; any non-Enumerator concrete type takes the call as written
   - no_gsub: the call's helper answers a gsub's steps less well than the emitters do (enum_walk_gsub_kept) */
typedef struct {
  Compiler *c;
  int poly_walk;
  int no_gsub;
} EnumWalkCtx;
/* Is n a blockless gsub or gsub!, whose steps run the substitution (sp_gsub_run_pull), or the pairs of one
   (`s.gsub(re).with_index`)? */
static int enum_gsub_walk(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  for (;;) {
    const char *nm = nt_kind(nt, n) == NK_CallNode ? nt_str(nt, n, "name") : NULL;
    int r = nm ? nt_ref(nt, n, "receiver") : -1;
    if (r < 0 || nt_ref(nt, n, "block") >= 0) return 0;
    int gsub = sp_streq(nm, "gsub") || sp_streq(nm, "gsub!");
    if (!gsub && !sp_streq(nm, "with_index") && !sp_streq(nm, "each_with_index")) return 0;
    if (infer_type(c, n) != TY_ENUMERATOR) return 0;
    if (gsub) return !ty_is_object(infer_type(c, r));
    n = nt_paren_single(nt, r);
  }
}
/* Does call `id` on a gsub's Enumerator keep its emitter, where `hn` would answer otherwise? zip's
   indexes an argument that may be no Array, a helper's block has no `redo`, and the emitters of sum and of a size
   that is no literal serve a substitution, which always ends, as well. None of sum's and zip's blocks' values goes back to
   the substitution. */
static int enum_walk_gsub_kept(const NodeTable *nt, int id, const char *hn) {
  if (sp_streq(hn, "__enumw_sum0") || sp_streq(hn, "__enumw_sum1") || sp_streq(hn, "__enumw_sum_splat") ||
      sp_streq(hn, "__enumw_zip1") || sp_streq(hn, "__enumw_zips")) return 1;
  if (nt_subtree_has_kind(nt, nt_ref(nt, id, "block"), NK_RedoNode)) return 1;
  if (!sp_streq(hn, "__enumw_each_slice") && !sp_streq(hn, "__enumw_each_cons")) return 0;
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  return an != 1 || nt_kind(nt, av[0]) != NK_IntegerNode || nt_int(nt, av[0], "value", 0) <= 0;
}
static VoAction enum_not_generator_node(VoWalk *w, int n, int depth, void *ud) {
  const EnumWalkCtx *ew = (const EnumWalkCtx *)ud;
  Compiler *c = ew->c;
  const NodeTable *nt = c->nt;
  if (ew->poly_walk) {
    TyKind t = infer_type(c, n);
    if (t != TY_POLY && t != TY_ENUMERATOR && t != TY_UNKNOWN) return VO_STOP_0;
  }
  switch (nt_kind(nt, n)) {
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_IfNode: case NK_UnlessNode:
  case NK_ElseNode: case NK_BeginNode: case NK_OrNode: case NK_ReturnNode:
    return VO_CONT;
  case NK_LocalVariableReadNode: {
    Scope *sc = comp_scope_of(c, n);
    const char *vn = nt_str(nt, n, "name");
    if (!sc || !vn) return VO_STOP_1;
    int si = (int)(sc - c->scopes);
    LocalVar *lv = scope_local(sc, vn);
    if (lv && lv->is_block_param) return VO_STOP_1;
    if (comp_lvw_first_valued(c, si, vn) >= 0) return VO_CONT;
    if (!lv || !lv->is_param || lv->is_block_param || si == 0 || !sc->name) return VO_STOP_1;
    for (int k = 0; k < sc->nparams; k++)
      if (sc->pnames[k] && sp_streq(sc->pnames[k], vn)) return enum_gen_param(w, c, sc, k, depth) ? VO_STOP_1 : VO_STOP_0;
    return VO_STOP_1;
  }
  case NK_CallNode: {
    const char *nm = nt_str(nt, n, "name");
    int r = nt_ref(nt, n, "receiver"), blk = nt_ref(nt, n, "block");
    if (!nm) return VO_STOP_1;
    if (sp_streq(nm, "new") && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && nt_ref(nt, n, "arguments") < 0 &&
        r >= 0 && const_recv_core_class(c, r) == CORE_ENUMERATOR) return VO_STOP_0;
    if (blk < 0 && r < 0 && nt_ref(nt, n, "arguments") < 0 && sp_streq(nm, "loop") &&
        call_target(c, n, -1, nm, CT_TOP, NULL) < 0) return VO_STOP_0;
    if (blk < 0 && r >= 0 && nt_ref(nt, n, "arguments") < 0 && sp_streq(nm, "cycle") && ty_is_array(infer_type(c, r)))
      return VO_STOP_0;
    /* A block may change an element the walk has yet to yield. A saved
       Enumerator follows the same origin walk as a generator. */
    int indices = sp_streq(nm, "each_index");
    if (blk < 0 && r >= 0 && (indices || is_each_or_pair(nm) || is_hash_key_value_each(nm) || is_with_index_alias(nm) || is_map_alias(nm))) {
      int argc;
      nt_call_args(nt, n, &argc);   /* to_enum may have an empty argument node */
      TyKind t = infer_type(c, r);
      /* with_index adds a counter to the same walk, even with an offset. */
      int with_index = sp_streq(nm, "with_index");
      if (t == TY_ENUMERATOR && is_with_index_alias(nm) && argc <= (with_index ? 1 : 0))
        return vo_walk_node(w, r, depth + 1) ? VO_STOP_1 : VO_STOP_0;
      if (!with_index && !argc && (ty_is_hash(t) || (t == TY_POLY && !is_map_alias(nm)) ||
                                   (ty_is_array(t) && (indices || is_each_name(nm))))) return VO_STOP_0;
    }
    if (!ew->no_gsub && enum_gsub_walk(c, n)) return VO_STOP_0;
    if (blk < 0 && r >= 0 && (is_each_window(nm) || is_each_name(nm))) {
      int rg = nt_paren_single(nt, r);
      TyKind rty = infer_type(c, r);
      Scope *rsc = nt_kind(nt, rg) == NK_SelfNode ? comp_scope_of(c, rg) : NULL;
      if ((rty == TY_RANGE && nt_kind(nt, rg) == NK_RangeNode && nt_ref(nt, rg, "right") < 0) ||
          (rsc && (rty == TY_RANGE || (rty == TY_POLY && rsc->class_id == comp_core_class(c, CORE_RANGE)))))
        return VO_STOP_0;
    }
    /* a method of the program's: what it answers (VO_FOLLOW_CALLS) */
    int tg[CPT_MAX];
    if ((r < 0 || nt_kind(nt, r) == NK_SelfNode || ty_is_object(infer_type(c, r))) && blk < 0 &&
        cplan_targets(c, n, tg, CPT_MAX) > 0) return VO_CONT;
    return VO_STOP_1;
  }
  default:
    return VO_STOP_1;
  }
}
/* enum_not_generator_node's answer for parameter pi of method sc: over the
   argument each call of the method's name passes there */
static int enum_gen_param(VoWalk *w, Compiler *c, const Scope *sc, int pi, int depth) {
  const NodeTable *nt = c->nt;
  if ((sc->rest_idx >= 0 && pi >= sc->rest_idx) || (sc->kwrest_idx >= 0 && pi >= sc->kwrest_idx)) return 1;
  if (sc->pdefault && sc->pdefault[pi] >= 0) return 1;
  VoFrame fr;
  VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_param((int)(sc - c->scopes), pi), depth, &fr);
  if (pr != VOR_EXPLORE) return (int)pr;
  int res = 0, seen = 0;
  for (int id = an_calls_named_first(c, sc->name); id >= 0 && !res; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING)) { res = 1; break; }
    /* (a call short of a parameter raises ArgumentError where no parameter has a default: it hands nothing) */
    if (pi >= an) {
      int opt = 0;
      for (int k = 0; k < sc->nparams && !opt; k++) opt = sc->pdefault && sc->pdefault[k] >= 0;
      if (!opt) continue;
      res = 1; break;
    }
    seen = 1;
    res = vo_walk_node(w, av[pi], depth + 1);
  }
  /* (a method no call names is reached some other way: a send, a Method) */
  if (!seen) res = 1;
  return vo_pred_leave(vo_walk_memo(w), &fr, res);
}
/* Does every origin of recv need a step at a time, even without break?
   A generator may run code, a range may have no end, and each over an
   Array or Hash can observe edits by the block. Keep the typed emitters
   for other origins, including methods whose block form is not a walk
   of their steps (a blockless take_while, for example). */
static int enum_walk_steps_code(Compiler *c, int recv, int poly_walk, int no_gsub) {
  EnumWalkCtx ctx = { c, poly_walk, no_gsub };
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_FOLLOW_RETURN | VO_FOLLOW_LOCALS | VO_LOCAL_PLAIN_ONLY | VO_LOCAL_BAIL_OP | VO_FOLLOW_CALLS,
    .max_depth = 8,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 1,
    .cycle_val = 0,
    .on_node = enum_not_generator_node,
    .on_vp_special = NULL
  };
  return !vo_walk_run(c, &cfg, recv, &ctx);
}

/* The helpers a boxed receiver's call takes by enum_walk_poly_split: the forms whose emitter reads a boxed value
   through to_a first (the walk's others, map and select and their kin, already walk a boxed Enumerator a step
   at a time) */
static int enum_walk_poly_helper(const char *hn) {
  static const char *const hs[] = { "__enumw_inject1", "__enumw_sum0", "__enumw_sum1", "__enumw_sum_splat",
                                    "__enumw_each_slice", "__enumw_each_cons", "__enumw_sort_by", "__enumw_zip1",
                                    "__enumw_uniq", NULL };
  for (int i = 0; hs[i]; i++) if (sp_streq(hn, hs[i])) return 1;
  return 0;
}
/* `recv.m(args) { }` on a boxed receiver that may hold such an Enumerator, or any for a block that leaves it ->
     (__ewrecv = recv; __ewrecv.is_a?(Enumerator) ? __enumw_m(__ewrecv, args) { } : __ewrecv.m(args') { }')
   the Enumerator walked one step at a time, as a typed one is, and any other value taking the call as written
   (marked enum_walk_kept, which this rewrite leaves alone), with a copy of the arguments and of the block. 0 where
   a node cannot be made. zip's boxed argument (ary_arg) is held in a local as well, and the walk taken when it is an
   Array, which the helper reads by index. A Range takes the walk too where ranges is set: one of Strings or Symbols
   that turns out endless has no Array of its members. */
static int enum_walk_poly_split(Compiler *c, int id, const char *hn, int ary_arg, int ranges) {
  NodeTable *nt = (NodeTable *)c->nt;
  int recv = nt_ref(nt, id, "receiver"), args = nt_ref(nt, id, "arguments"), blk = nt_ref(nt, id, "block");
  int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  int base = nt->count;
  char rn[64]; snprintf(rn, sizeof rn, "__ewrecv_%s", comp_node_tag(c, id));
  int w = nt_new_node(nt, "LocalVariableWriteNode"), r1 = nt_new_node(nt, "LocalVariableReadNode");
  int r2 = nt_new_node(nt, "LocalVariableReadNode"), walk = nt_new_node(nt, "CallNode"), kept = nt_new_node(nt, "CallNode");
  int ifn = nt_new_node(nt, "IfNode"), ts = nt_new_node(nt, "StatementsNode"), es = nt_new_node(nt, "StatementsNode");
  int eln = nt_new_node(nt, "ElseNode"), body = nt_new_node(nt, "StatementsNode"), wargs = nt_new_node(nt, "ArgumentsNode");
  int pred = enum_is_a_named(c, rn, "Enumerator");
  /* (a Lazy's own uniq answers a Lazy, with a block too) */
  if (pred >= 0 && sp_streq(hn, "__enumw_uniq")) {
    int lazy = nt_new_node(nt, "ConstantPathNode"), both = nt_new_node(nt, "AndNode");
    if (lazy < 0 || both < 0) return 0;
    nt_node_set_str(nt, lazy, "name", "Lazy");
    nt_node_set_ref(nt, lazy, "parent", ast_const_read(nt, "Enumerator"));
    int is_lazy = ast_call(nt, ast_lvar_read(nt, rn), "is_a?", ast_args(nt, &lazy, 1));
    int not_lazy = ast_call(nt, is_lazy, "!", -1);
    nt_mark_builtin_call(nt, is_lazy); nt_mark_builtin_call(nt, not_lazy);
    nt_node_set_ref(nt, both, "left", pred); nt_node_set_ref(nt, both, "right", not_lazy);
    pred = both;
  }
  if (ranges) {
    int is_rg = enum_is_a_named(c, rn, "Range"), either = nt_new_node(nt, "OrNode");
    if (is_rg < 0 || either < 0 || pred < 0) return 0;
    nt_node_set_str(nt, is_rg, "name", "instance_of?");   /* (a subclass may answer the name itself) */
    nt_node_set_ref(nt, either, "left", pred); nt_node_set_ref(nt, either, "right", is_rg);
    pred = either;
  }
  char gn[64]; snprintf(gn, sizeof gn, "__ewarg_%s", comp_node_tag(c, id));
  int aw = -1, ar = -1;
  if (ary_arg && an == 1) {
    int is_ary = enum_is_a_named(c, gn, "Array"), both = nt_new_node(nt, "AndNode");
    aw = nt_new_node(nt, "LocalVariableWriteNode"); ar = nt_new_node(nt, "LocalVariableReadNode");
    if (is_ary < 0 || both < 0 || aw < 0 || ar < 0 || pred < 0) return 0;
    nt_node_set_str(nt, aw, "name", gn); nt_node_set_int(nt, aw, "depth", 0);
    nt_node_set_ref(nt, aw, "value", nt_arr(nt, args, "arguments", &an)[0]);
    nt_node_set_str(nt, ar, "name", gn); nt_node_set_int(nt, ar, "depth", 0);
    nt_node_set_ref(nt, both, "left", pred); nt_node_set_ref(nt, both, "right", is_ary);
    pred = both;
  }
  /* a lone splat is held as an Array: the helper takes the one value it may have, and any other count is the call's */
  int splat = an == 1 && nt_kind(nt, av[0]) == NK_SplatNode, sar = -1;
  if (splat) {
    int held = nt_new_node(nt, "ArrayNode"), both = nt_new_node(nt, "AndNode"), sp = av[0];
    sar = nt_new_node(nt, "SplatNode"); aw = nt_new_node(nt, "LocalVariableWriteNode");
    if (held < 0 || both < 0 || sar < 0 || aw < 0 || pred < 0) return 0;
    nt_node_set_arr(nt, held, "elements", &sp, 1);
    nt_node_set_str(nt, aw, "name", gn); nt_node_set_int(nt, aw, "depth", 0);
    nt_node_set_ref(nt, aw, "value", held);
    int one = ast_int(nt, 1), zero = ast_int(nt, 0);
    int size = ast_call(nt, ast_lvar_read(nt, gn), "size", -1), is_one = ast_call(nt, size, "==", ast_args(nt, &one, 1));
    ar = ast_call(nt, ast_lvar_read(nt, gn), "[]", ast_args(nt, &zero, 1));
    nt_mark_builtin_call(nt, size); nt_mark_builtin_call(nt, is_one); nt_mark_builtin_call(nt, ar);
    nt_node_set_ref(nt, sar, "expression", ast_lvar_read(nt, gn));
    nt_node_set_ref(nt, both, "left", pred); nt_node_set_ref(nt, both, "right", is_one);
    pred = both;
  }
  if (w < 0 || r1 < 0 || r2 < 0 || walk < 0 || kept < 0 || ifn < 0 || ts < 0 || es < 0 || eln < 0 || body < 0 ||
      wargs < 0 || pred < 0) return 0;
  int *na = sp_xmalloc(sizeof(int) * (size_t)(an + 1)), *ka = sp_xmalloc(sizeof(int) * (size_t)(an ? an : 1));
  na[0] = r1;
  for (int j = 0; j < an; j++) {
    na[j + 1] = ar >= 0 ? ar : av[j];
    ka[j] = splat ? sar : nt_clone_subtree(nt, na[j + 1]);
    if (ka[j] < 0) { free(na); free(ka); return 0; }
  }
  int kargs = -1;
  if (an) {
    kargs = nt_new_node(nt, "ArgumentsNode");
    if (kargs < 0) { free(na); free(ka); return 0; }
    nt_node_set_arr(nt, kargs, "arguments", ka, an);
  }
  nt_node_set_arr(nt, wargs, "arguments", na, an + 1);
  free(na); free(ka);
  int kblk = blk >= 0 ? nt_clone_subtree(nt, blk) : -1;
  if (blk >= 0 && kblk < 0) return 0;
  nt_node_set_str(nt, w, "name", rn); nt_node_set_int(nt, w, "depth", 0);
  nt_node_set_ref(nt, w, "value", recv);
  nt_node_set_str(nt, r1, "name", rn); nt_node_set_int(nt, r1, "depth", 0);
  nt_node_set_str(nt, r2, "name", rn); nt_node_set_int(nt, r2, "depth", 0);
  nt_node_set_str(nt, walk, "name", hn);
  nt_node_set_ref(nt, walk, "arguments", wargs);
  if (blk >= 0) nt_node_set_ref(nt, walk, "block", blk);
  nt_node_set_str(nt, kept, "name", nt_str(nt, id, "name"));
  nt_node_set_ref(nt, kept, "receiver", r2);
  if (kargs >= 0) nt_node_set_ref(nt, kept, "arguments", kargs);
  if (kblk >= 0) nt_node_set_ref(nt, kept, "block", kblk);
  nt_node_set_int(nt, kept, "enum_walk_kept", 1);
  /* (the local has no class facts of its own yet: the receiver's. The call keeps what the original one was marked with) */
  int fl = (int)nt_int(nt, recv, "fact_like", 0);
  nt_node_set_int(nt, r2, "fact_like", fl ? fl : recv + 1);
  if (nt_int(nt, id, "enum_copy", -1) >= 0) nt_node_set_int(nt, kept, "enum_copy", nt_int(nt, id, "enum_copy", -1));
  if (nt_int(nt, id, "enum_in_copy", -1) >= 0) nt_node_set_int(nt, kept, "enum_in_copy", nt_int(nt, id, "enum_in_copy", -1));
  if (nt_str(nt, id, "orig_name")) nt_node_set_str(nt, kept, "orig_name", nt_str(nt, id, "orig_name"));
  /* (nor does the split by the program's classes take it again: enum_stream_split) */
  if (nt_pass_flag(nt, id, NT_PF_ENUM_STREAM_SPLIT)) nt_pass_flag_set(nt, kept, NT_PF_ENUM_STREAM_SPLIT);
  nt_node_set_arr(nt, ts, "body", &walk, 1);
  nt_node_set_arr(nt, es, "body", &kept, 1);
  nt_node_set_ref(nt, eln, "statements", es);
  nt_node_set_ref(nt, ifn, "predicate", pred);
  nt_node_set_ref(nt, ifn, "statements", ts);
  nt_node_set_ref(nt, ifn, "subsequent", eln);
  int stmts[3] = { w, aw >= 0 ? aw : ifn, ifn };
  nt_node_set_arr(nt, body, "body", stmts, aw >= 0 ? 3 : 2);
  nt_node_set_type(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  nt_node_set_ref(nt, id, "block", -1);
  /* (the block moved off id: the held block-parameter index is rebuilt) */
  c->an.pivs_hold_ready = 0;
  comp_grow_node_arrays(c);
  comp_stamp_new_nodes(c, base, c->nscope[id], c->node_cbody[id]);
  Scope *sc = comp_scope_of(c, id);
  if (sc) scope_local_intern(sc, rn);
  if (sc && aw >= 0) scope_local_intern(sc, gn);
  return 1;
}

static int cmp_enum_walk_cand(const void *a, const void *b) {
  return ((const EnumWalkCand *)a)->id - ((const EnumWalkCand *)b)->id;
}

/* The sum helpers' calls of the compiler's own summing steps, marked as calls the compiler made: no other call takes
   such a row (BOPF_INTERNAL), and the helpers are parsed from a file as the program's code is. */
static void enum_walk_mark_sum_steps(Compiler *c) {
  static const char *const steps[] = { "__enum_sum_start", "__enum_sum_step", "__enum_sum_result", "size", "empty?" };
  NodeTable *nt = (NodeTable *)c->nt;
  int s0 = call_target(c, -1, -1, "__enumw_sum0", CT_TOP | CT_SHARED, NULL);
  int s1 = call_target(c, -1, -1, "__enumw_sum1", CT_TOP | CT_SHARED, NULL);
  int s2 = call_target(c, -1, -1, "__enumw_sum_splat", CT_TOP | CT_SHARED, NULL);
  if (s0 < 0 && s1 < 0 && s2 < 0) return;
  for (int k = 0; k < 5; k++)
    for (int id = an_calls_named_first(c, steps[k]); id >= 0; id = an_calls_named_next(id)) {
      /* (the steps are called on self, and the two Array methods on the values of a step or the splat) */
      if (nt_kind(nt, id) != NK_CallNode || (nt_ref(nt, id, "receiver") >= 0) != (k >= 3) || cplan_marked_builtin(c, id)) continue;
      int sc = c->nscope[id];
      if (sc >= 0 && (sc == s0 || sc == s1 || sc == s2)) nt_mark_builtin_call(nt, id);
    }
}
/* `recv.zip { }` with no argument */
static int zip_of_nothing(const NodeTable *nt, int id) {
  return nt_str_is(nt, id, "name", "zip") && nt_ref(nt, id, "arguments") < 0 && nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode;
}
/* Is call `id` the helper's own `recv.zip { }`, on an Array? */
static int in_zip_none_helper(Compiler *c, int id) {
  const Scope *in = comp_scope_of(c, id);
  return in && in->name && strncmp(in->name, "__enumw_zip0", 12) == 0;
}
/* The helper of `recv.zip { }` with no argument, or NULL where the call stays: an Array's, a method of the program's, or a
   receiver of no type yet. A boxed receiver may hold an Array, which the run tells, and so may one the optimistic rounds
   type (which cannot wait: the walks of a Range or an Enumerator become its to_a's there). */
static const char *enum_walk_zip_none_helper(Compiler *c, int id, int recv, TyKind rt) {
  if (in_zip_none_helper(c, id)) return NULL;
  if (rt == TY_UNKNOWN || ty_is_array(rt) || ty_is_obj_array(rt) ||
      an_user_defines_method(c, "each_entry") || recv_may_reach_program_method(c, id, rt, "zip")) return NULL;
  int lit = nt_kind(c->nt, nt_paren_single(c->nt, recv));
  int safe = nt_safe_nav(c->nt, id);   /* (the helper tests the receiver for nil) */
  int any = safe || rt == TY_POLY || (g_infer_optimistic && lit != NK_RangeNode && lit != NK_HashNode);
  if (any && an_user_defines_method(c, "zip")) return NULL;
  if (rt == TY_POLY) return g_infer_optimistic ? NULL : safe ? "__enumw_zip0_safe" : "__enumw_zip0_any";
  if (ty_is_object(rt) && (comp_ary_is_array_proper(c, ty_object_class(rt)) || !comp_enum_behind(c, ty_object_class(rt)))) return NULL;
  return ty_is_object(rt) || ty_is_hash(rt) || rt == TY_ENUMERATOR || rt == TY_RANGE || rt == TY_STR_RANGE || rt == TY_FLOAT_RANGE
             ? safe ? "__enumw_zip0_safe" : any ? "__enumw_zip0_any" : "__enumw_zip0" : NULL;
}
/* Keep the walk's zip and its own Array fallback out of the to_a pass.
   Materializing the receiver first would change what the block receives. */
/* `recv.zip(*a) { }`: with a empty, any value but an Array gives the block each member itself (enum_walk_zip_none_helper),
   and an Enumerator's walk that a break may leave reads one other side (__enumw_zip1). Which it is only the run tells:
     (r = recv; s = [*a]; s.length > 0 ? r.zip(*s) { } : r.zip { })
   with `s.length == 1 ? r.zip(s[0]) { } :` ahead where the block breaks out of, or returns from, an Enumerator's, and
   `__enumw_zips_takes(s) ? __enumw_zips(r, s) { } :` ahead of that where the receiver is known to be one. */
int zip_splat_splits(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (!nt_str_is(nt, id, "name", "zip") || nt_int(nt, id, "zip_kept", 0) || !lower_row_nt(nt, id, LR_ZIP_SPLAT)) return 0;
  int argc = 0;
  const int *av = nt_call_args(nt, id, &argc);
  if (argc > 16) return 0;
  for (int k = 0; k < argc; k++) if (nt_ref(nt, av[k], "expression") < 0) return 0;   /* (`zip(*)`) */
  int recv = nt_ref(nt, id, "receiver");
  return enum_walk_zip_none_helper(c, id, recv, infer_type(c, recv)) != NULL;
}
int enum_walk_reserves_zip(Compiler *c, int id, int recv) {
  return zip_of_nothing(c->nt, id) &&
         call_target(c, -1, -1, "__enumw_zip0", CT_TOP | CT_SHARED, NULL) >= 0 &&
         (in_zip_none_helper(c, id) || enum_walk_zip_none_helper(c, id, recv, infer_type(c, recv)));
}

int desugar_enum_walk_calls(Compiler *c) {
  unsigned long long work = nt_work_now();
  NodeTable *nt = (NodeTable *)c->nt;
  /* (the graph loads each helper by its name: none of the family's is there in a program with no call of the shape) */
  int spliced = 0;
  const LowerRow *fr;
  for (int i = 0; !spliced && (fr = lower_row_at(i)) != NULL; i++)
    spliced = fr->family == LR_ENUM_WALK && call_target(c, -1, -1, fr->target, CT_TOP | CT_SHARED, NULL) >= 0;
  if (!spliced) { nt_work_step("desugar_enum_walk_calls", work); return 0; }
  enum_walk_mark_sum_steps(c);
  AnDesugarCaches *ad = ad_caches(c);
  if (!ad_nt_fresh(&ad->ew.stamp, nt)) {
    ad->ew.n = 0;
    const char **names = NULL;
    int nnames = 0, cnames = 0;
    for (int i = 0; (fr = lower_row_at(i)) != NULL; i++) {
      if (fr->family != LR_ENUM_WALK || !fr->name) continue;
      int dup = 0;
      for (int j = 0; j < nnames && !dup; j++) dup = sp_streq(names[j], fr->name);
      if (!dup) {
        SP_VEC_ENSURE(names, cnames, nnames + 1, 32);
        names[nnames++] = fr->name;
      }
    }
    for (int ni = 0; ni < nnames; ni++) {
      for (int id = an_calls_named_first(c, names[ni]); id >= 0; id = an_calls_named_next(id)) {
        if (nt_kind(nt, id) != NK_CallNode) continue;
        const char *cnm = nt_str(nt, id, "name");
        if (!cnm || !sp_streq(cnm, names[ni]) || (nt_safe_nav(nt, id) && !zip_of_nothing(nt, id))) continue;
        const LowerRow *r = lower_row_nt(nt, id, LR_ENUM_WALK);
        int stepped = 0;
        if (!r) {
          r = enum_walk_row_unbroken(nt, id);
          if (!r) continue;
          stepped = 1;
        }
        SP_VEC_ENSURE(ad->ew.items, ad->ew.cap, ad->ew.n + 1, 16);
        ad->ew.items[ad->ew.n++] = (EnumWalkCand){ id, r, (unsigned char)stepped };
      }
    }
    free(names);
    if (ad->ew.n > 1) qsort(ad->ew.items, (size_t)ad->ew.n, sizeof ad->ew.items[0], cmp_enum_walk_cand);
    ad_nt_set(&ad->ew.stamp, nt);
  }
  int changed = 0;
  for (int ci = 0; ci < ad->ew.n; ci++) {
    int id = ad->ew.items[ci].id;
    if (nt_kind(nt, id) != NK_CallNode || (nt_safe_nav(nt, id) && !zip_of_nothing(nt, id))) continue;
    const LowerRow *r = ad->ew.items[ci].r;
    int stepped = ad->ew.items[ci].stepped;
    if (changed || nt->version != ad->ew.stamp.version || nt->edits != ad->ew.stamp.edits) {
      /* An earlier rewrite or alias rename during infer_type may have altered this call or its receiver. */
      r = lower_row_nt(nt, id, LR_ENUM_WALK);
      stepped = 0;
      if (!r) {
        r = enum_walk_row_unbroken(nt, id);
        if (!r) continue;
        stepped = 1;
      }
    }

    const char *hn = r->target;
    int recv = nt_ref(nt, id, "receiver");
    int args = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    TyKind rt = infer_type(c, recv);
    /* Leave an inherited method the program replaced to Enumerable
       dispatch, before either a boxed split or a direct walk. */
    if ((rt == TY_ENUMERATOR || rt == TY_POLY) &&
        an_enum_reopen_serves(c, id, TY_ENUMERATOR, nt_str(nt, id, "name"))) continue;
    /* The indexed Array map emitter already reads each element at yield
       time. Keep the chain intact so inference can type the result. */
    if (stepped && rt == TY_ENUMERATOR && is_map_alias(r->name) &&
        nt_kind(nt, recv) == NK_CallNode && nt_ref(nt, recv, "block") < 0) {
      int arr = an_indexed_each_source(nt, recv);
      if (arr >= 0 && ty_is_array(infer_type(c, arr))) continue;
    }
    int zip0 = sp_streq(r->name, "zip") && an == 0;
    if (zip0) {
      hn = enum_walk_zip_none_helper(c, id, recv, rt);
      if (!hn) continue;
      stepped = 0;
    }
    int no_gsub = enum_walk_gsub_kept(nt, id, hn);
    /* Test a boxed receiver at run time if the block can leave the walk,
       or if every possible Enumerator needs a step at a time. */
    /* (zip's helper reads the other side by index: an Array, which the run tells of a boxed one) */
    int ary_arg = 0;
    if (rt == TY_POLY && sp_streq(hn, "__enumw_zip1") && nt_kind(nt, av[0]) == NK_SplatNode) continue;
    if (sp_streq(hn, "__enumw_zip1") && !ty_is_array(infer_type(c, av[0]))) {
      if (infer_type(c, av[0]) != TY_POLY || nt_int(nt, id, "enum_walk_kept", 0)) continue;
      ary_arg = 1;
    }
    /* (a Range too for a block that leaves, unless a reopened Range answers the name, or a reopened Enumerable one
       the Range has none of) */
    const char *wn = nt_str(nt, id, "name");
    int ranges = rt == TY_POLY && !stepped && cls_fact_may_hold_builtin(c, recv, CORE_RANGE) &&
                 an_reopen_owner(c, id, CORE_RANGE) < 0 &&
                 (!an_enum_prog_method(c, wn) || builtin_method_known("Range", wn));
    if (!zip0 && rt == TY_POLY && enum_walk_poly_helper(hn) && !nt_int(nt, id, "enum_walk_kept", 0) && (ranges || cls_fact_may_hold_builtin(c, recv, CORE_ENUMERATOR)) &&
        !nt_str(nt, nt_ref(nt, id, "block"), "sym_proc") &&
        comp_builtin_kind_reopen_mi(c, id, TY_ENUMERATOR, nt_str(nt, id, "name")) < 0 &&
        (!stepped || enum_walk_steps_code(c, recv, 1, no_gsub)) &&
        call_target(c, -1, -1, hn, CT_TOP | CT_SHARED, NULL) >= 0) {
      if (enum_walk_poly_split(c, id, hn, ary_arg, ranges)) changed = 1;
      continue;
    }
    if (rt != TY_ENUMERATOR && !zip0 && !range_leaving_walk(c, id)) continue;
    /* (each count of inject(*a) has its own helper: desugar_reduce_splat_args tells them apart first) */
    if (is_reduce_alias(nt_str(nt, id, "name")) && nt_argv_has_splat(nt, av, an)) continue;
    /* (not a name the program gives Enumerator itself) */
    if (rt == TY_ENUMERATOR && comp_builtin_kind_reopen_mi(c, id, rt, nt_str(nt, id, "name")) >= 0) continue;
    /* (nor a Symbol's proc made a block, whose call takes a step's values its own way) */
    if (stepped && (nt_str(nt, nt_ref(nt, id, "block"), "sym_proc") || !enum_walk_steps_code(c, recv, 0, no_gsub))) continue;
    if (call_target(c, -1, -1, hn, CT_TOP | CT_SHARED, NULL) < 0) continue;
    if (ary_arg) {
      if (enum_walk_poly_split(c, id, hn, 1, 0)) changed = 1;
      continue;
    }
    /* (zips's helper reads the other sides by index, and takes them as one Array) */
    int lists = -1;
    if (sp_streq(hn, "__enumw_zips")) {
      int all = 1;
      for (int j = 0; j < an && all; j++) all = ty_is_array(infer_type(c, av[j]));
      if (!all || (lists = nt_new_node(nt, "ArrayNode")) < 0) continue;
      nt_node_set_arr(nt, lists, "elements", av, an);
      comp_grow_node_arrays(c);
      c->nscope[lists] = c->nscope[id];
      av = &lists; an = 1;
    }
    int *na = (int *)malloc(sizeof(int) * (size_t)(an + 1));
    if (!na) { nt_work_step("desugar_enum_walk_calls", work); return changed; }
    na[0] = recv; for (int j = 0; j < an; j++) na[j + 1] = av[j];
    int nargs = nt_new_node(nt, "ArgumentsNode");
    if (nargs < 0) { free(na); nt_work_step("desugar_enum_walk_calls", work); return changed; }
    nt_node_set_arr(nt, nargs, "arguments", na, an + 1);
    free(na);
    nt_node_set_ref(nt, id, "arguments", nargs);
    nt_node_set_ref(nt, id, "receiver", -1);
    nt_set_safe_nav(nt, id, 0);
    nt_node_set_str(nt, id, "name", hn);
    nt_clear_builtin_call(nt, id);
    comp_grow_node_arrays(c);
    c->nscope[nargs] = c->nscope[id];
    changed = 1;
  }
  nt_work_step("desugar_enum_walk_calls", work);
  return changed;
}

/* `rn.is_a?(Cls)` for a builtin class named `cls` */
int enum_is_a_named(Compiler *c, const char *rn, const char *cls) {
  NodeTable *nt = (NodeTable *)c->nt;
  int pr = nt_new_node(nt, "LocalVariableReadNode");
  int cr = nt_new_node(nt, "ConstantReadNode");
  int ia = nt_new_node(nt, "CallNode");
  int iaa = nt_new_node(nt, "ArgumentsNode");
  if (pr < 0 || cr < 0 || ia < 0 || iaa < 0) return -1;
  nt_node_set_str(nt, pr, "name", rn); nt_node_set_int(nt, pr, "depth", 0);
  nt_node_set_str(nt, cr, "name", cls);
  nt_node_set_arr(nt, iaa, "arguments", &cr, 1);
  nt_node_set_str(nt, ia, "name", "is_a?");
  /* (the compiler's class test, as enum_is_a_chain's) */
  nt_mark_builtin_call(nt, ia);
  nt_node_set_ref(nt, ia, "receiver", pr);
  nt_node_set_ref(nt, ia, "arguments", iaa);
  return ia;
}

/* Does builtin class cls have a method nm of its own, one CRuby finds
   ahead of Enumerable's, for a call with a block (blk) or without? The
   builtin facts' Method#arity rows (builtin_method_known) are each class's
   own public instance methods; an Enumerator's own ones are not among
   them. With a block, some of those call super, so Enumerable's answers:
   Array#minmax, and Range's count, min, max and minmax. */
static int enum_class_owns(const char *cls, const char *nm, int blk) {
  if (!cls || !nm) return 0;
  if (sp_streq(cls, "Enumerator"))
    return sp_streq(nm, "each_with_index") || sp_streq(nm, "each_with_object") ||
           sp_streq(nm, "with_index") || sp_streq(nm, "with_object") ||
           sp_streq(nm, "next") || sp_streq(nm, "next_values") || sp_streq(nm, "peek") ||
           sp_streq(nm, "peek_values") || sp_streq(nm, "rewind");
  if (!builtin_method_known(cls, nm)) return 0;
  if (blk && sp_streq(cls, "Array") && sp_streq(nm, "minmax")) return 0;
  if (blk && sp_streq(cls, "Range") &&
      (sp_streq(nm, "count") || sp_streq(nm, "min") || sp_streq(nm, "max") || sp_streq(nm, "minmax"))) return 0;
  /* a bounded Range's to_a, entries and to_set call super */
  if (sp_streq(cls, "Range") &&
      (sp_streq(nm, "to_a") || sp_streq(nm, "entries") || sp_streq(nm, "to_set"))) return 0;
  return 1;
}
static const char *const enum_owner_classes[] = { "Array", "Hash", "Range", "Enumerator", NULL };

/* `__r.is_a?(Array) || __r.is_a?(Hash) ...` over the builtin classes that
   have their own method nm (enum_class_owns), read from the local rn */
static int enum_owner_chain(Compiler *c, const char *rn, const char *nm, int blk) {
  NodeTable *nt = (NodeTable *)c->nt;
  int pred = -1;
  for (int k = 0; enum_owner_classes[k]; k++) {
    if (!enum_class_owns(enum_owner_classes[k], nm, blk)) continue;
    int ia = enum_is_a_named(c, rn, enum_owner_classes[k]);
    if (ia < 0) return -1;
    if (pred < 0) { pred = ia; continue; }
    int orn = nt_new_node(nt, "OrNode");
    if (orn < 0) return -1;
    nt_node_set_ref(nt, orn, "left", pred); nt_node_set_ref(nt, orn, "right", ia);
    pred = orn;
  }
  return pred;
}
/* An instantiated class of the program with an #each or a #to_a but no
   Enumerable behind it (comp_enum_behind) and no method_missing: the walk
   would read the object through them, where it answers none of the
   Enumerable methods. */
static int class_lacks_enumerable_any(Compiler *c, int id, int k, int walkless) {
  if (!(c->classes[k].instantiated || c->classes[k].ctor_reachable) || comp_class_is_module(c, &c->classes[k])) return 0;
  if (call_target(c, id, k, METHOD_MISSING_NAME, CT_METHODS, NULL) >= 0) return 0;
  if (!walkless && call_target(c, id, k, "each", CT_METHODS, NULL) < 0 && call_target(c, id, k, "to_a", CT_METHODS, NULL) < 0) return 0;
  return !comp_enum_behind(c, k);
}
static int class_lacks_enumerable(Compiler *c, int id, int k) { return class_lacks_enumerable_any(c, id, k, 0); }

/* `rn.is_a?(cls)` for a builtin class, and not an instance of a class of the
   program that defines the method itself (defcls[0..nd) with exact unset): an
   Array subclass with its own rfind is an Array, and its own method answers */
static int enum_is_a_chain(Compiler *c, const char *rn, const int *defcls, const int *exact, int ndef);
static int enum_array_not_own(Compiler *c, const char *rn, const char *cls, const int *defcls, const int *exact, int nd) {
  NodeTable *nt = (NodeTable *)c->nt;
  int base = enum_is_a_named(c, rn, cls);
  if (base < 0) return -1;
  int own[64], zero[64], no = 0;
  for (int k = 0; k < nd && no < 64; k++) if (!exact[k]) { own[no] = defcls[k]; zero[no] = 0; no++; }
  if (no == 0) return base;
  int chain = enum_is_a_chain(c, rn, own, zero, no);
  int par = nt_new_node(nt, "ParenthesesNode"), pst = nt_new_node(nt, "StatementsNode");
  int notn = nt_new_node(nt, "CallNode"), andn = nt_new_node(nt, "AndNode");
  if (chain < 0 || par < 0 || pst < 0 || notn < 0 || andn < 0) return -1;
  nt_node_set_arr(nt, pst, "body", &chain, 1);
  nt_node_set_ref(nt, par, "body", pst);
  nt_node_set_str(nt, notn, "name", "!");
  nt_node_set_ref(nt, notn, "receiver", par);
  nt_node_set_ref(nt, andn, "left", base);
  nt_node_set_ref(nt, andn, "right", notn);
  return andn;
}

/* `rn.is_a?(K) || ...` over the classes `defcls`; `instance_of?` for one
   whose `exact` is set (a class with no Enumerable, whose subclass may
   include it) */
static int enum_is_a_chain(Compiler *c, const char *rn, const int *defcls, const int *exact, int ndef) {
  NodeTable *nt = (NodeTable *)c->nt;
  int pred = -1;
  for (int k = 0; k < ndef; k++) {
    int pr = nt_new_node(nt, "LocalVariableReadNode");
    int cr = nt_new_node(nt, "ConstantReadNode");
    int ia = nt_new_node(nt, "CallNode");
    int iaa = nt_new_node(nt, "ArgumentsNode");
    if (pr < 0 || cr < 0 || ia < 0 || iaa < 0) return -1;
    nt_node_set_str(nt, pr, "name", rn); nt_node_set_int(nt, pr, "depth", 0);
    nt_node_set_str(nt, cr, "name", c->classes[defcls[k]].name);
    /* (a class not yet defined has no instance: its test is false, not
       the NameError a read of its unset constant raises) */
    nt_pass_flag_set(nt, cr, NT_PF_CLASS_TEST);
    nt_node_set_arr(nt, iaa, "arguments", &cr, 1);
    nt_node_set_str(nt, ia, "name", exact[k] ? "instance_of?" : "is_a?");
    /* the class test itself, never a program's instance_of? or is_a? of the name (nor a
       BasicObject's NoMethodError for it: the test is the compiler's) */
    nt_mark_builtin_call(nt, ia);
    nt_node_set_ref(nt, ia, "receiver", pr);
    nt_node_set_ref(nt, ia, "arguments", iaa);
    if (pred < 0) pred = ia;
    else {
      int orn = nt_new_node(nt, "OrNode");
      if (orn < 0) return -1;
      nt_node_set_ref(nt, orn, "left", pred);
      nt_node_set_ref(nt, orn, "right", ia);
      pred = orn;
    }
  }
  return pred;
}

/* ---- `@a.m(*args, &block)`: a delegator's splat into a builtin ------------
   Forwardable's delegators (and tty-prompt's Choices, written that way) hand
   a method's own rest parameter and block to a builtin:
     def first(*args, &block) = @a.first(*args, &block)
   The builtin's rows are fixed arities, and a splat matched a one-argument
   row as one argument (the whole array): `first` raised, `fetch(k, d)` and
   `index(v)` answered wrong. The builtin's arities are known, so the call
   picks one at run time, by the rest parameter's size, as Ruby binds it:
     case args.size
     when 0 then block_given? ? @a.first(&block) : @a.first
     when 1 then block_given? ? @a.first(args[0], &block) : @a.first(args[0])
     else raise ArgumentError, "wrong number of arguments (given N, expected 0..1)"
     end
   (the `block_given?` arm only when the block is the method's own). A
   receiver read in each arm must read the same thing: a local, an ivar, self
   or a constant reads as it stands, and any other (a reader,
   `def first(*args) = items.first(*args)`) is held in a temporary first, so
   it runs once. A builtin taking any number of arguments keeps its splat. */
static int spl_pure_recv(const NodeTable *nt, int r) {
  NodeKind k = nt_kind(nt, r);
  /* (the hop an iterator of a Hash or a user Enumerable walks through,
     `h.to_a` marked enum_recv, is read again in each arm: held in a
     temporary, the arm walked the Array and answered it, not the Hash) */
  if (k == NK_CallNode && nt_ref(nt, r, "block") < 0 && nt_ref(nt, r, "arguments") < 0 &&
      (nt_str(nt, r, "enum_recv") ||
       (nt_name_is(nt, r, SYM_U_ENUM_TO_A))))
    return nt_ref(nt, r, "receiver") >= 0 && spl_pure_recv(nt, nt_ref(nt, r, "receiver"));
  return k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode || k == NK_SelfNode ||
         nt_is_const_ref_kind(k);
}
static int spl_has_yield(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_YieldNode) return 1;
  if (k == NK_DefNode || k == NK_LambdaNode) return 0;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (spl_has_yield(nt, _ch)) return 1; }
  return 0;
}
static int spl_call(NodeTable *nt, int recv, const char *name, const int *args, int argc, int blk) {
  int call = ast_call_args(nt, recv, name, args, argc);
  if (call >= 0 && blk >= 0) nt_node_set_ref(nt, call, "block", blk);
  return call;
}
/* A raise the compiler writes (an arity's ArgumentError): Kernel's own, which a program's
   `def raise` does not answer, as the other generated raises are marked */
static int spl_kernel_raise(NodeTable *nt, int rz) {
  if (rz >= 0) { nt_node_set_int(nt, rz, "kernel_recv", 1); nt_mark_builtin_call(nt, rz); }
  return rz;
}
/* An arm: the original call with these arguments and block, cloned so it
   keeps what earlier passes marked on the site (the Ruby-defined builtin
   copy an Enumerable name was given) */
static int spl_arm_on(NodeTable *nt, int id, int recv, const int *args, int argc, int blk) {
  int call = nt_new_kind(nt, NK_CallNode);
  if (call < 0) return -1;
  nt_copy_ints(nt, call, id);
  nt_pass_flags_copy(nt, call, id);
  nt_node_set_str(nt, call, "name", nt_str(nt, id, "name"));
  nt_node_set_ref(nt, call, "receiver", recv);
  int an = -1;
  if (argc > 0) { an = nt_new_node(nt, "ArgumentsNode"); nt_node_set_arr(nt, an, "arguments", args, argc); }
  nt_node_set_ref(nt, call, "arguments", an);
  nt_node_set_ref(nt, call, "block", blk);
  /* (a runtime-name send's arm keeps its dyn_name; visibility flags are already
     copied via NT_CFLAG_KEYS above) */
  if (nt_str(nt, id, "dyn_name")) nt_node_set_str(nt, call, "dyn_name", nt_str(nt, id, "dyn_name"));
  if (nt_int(nt, id, "dyn_fwd", 0)) nt_node_set_int(nt, call, "dyn_fwd", nt_int(nt, id, "dyn_fwd", 0));
  return call;
}
/* (on a copy of the receiver, each arm its own) */
static int spl_arm(NodeTable *nt, int id, int recv, const int *args, int argc, int blk) {
  return spl_arm_on(nt, id, nt_clone_subtree(nt, recv), args, argc, blk);
}
/* Is `kh` a keyword hash of Time.new's own keywords, `in:` and `precision:`,
   each written once as a Symbol key? */
static int spl_time_keywords(NodeTable *nt, int kh) {
  int en = 0, seen = 0;
  if (nt_kind(nt, kh) != NK_KeywordHashNode) return 0;
  const int *el = nt_arr(nt, kh, "elements", &en);
  for (int i = 0; i < en; i++) {
    int key = nt_kind(nt, el[i]) == NK_AssocNode ? nt_ref(nt, el[i], "key") : -1;
    const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    int bit = kn && sp_streq(kn, "in") ? 1 : kn && sp_streq(kn, "precision") ? 2 : 0;
    if (!bit || (seen & bit)) return 0;
    seen |= bit;
  }
  return en > 0;
}
/* Time.new's arm for seven fields beside the keywords `kh`: the seventh
   field is the zone, so a non-nil `in:` is CRuby's ArgumentError, and a nil
   one (or a `precision:` alone, which the civil form ignores) leaves the
   seven fields to make the time. The keyword values run in order, once. */
static int spl_time_zone_both(Compiler *c, int id, int recv, const int *fields, int k, int kh) {
  NodeTable *nt = (NodeTable *)c->nt;
  char zn[64];
  snprintf(zn, sizeof zn, "_spsz%s", comp_node_tag(c, id));
  int en = 0, st[3], ns = 0, has_in = 0;
  const int *el = nt_arr(nt, kh, "elements", &en);
  for (int i = 0; i < en; i++) {
    int v = nt_clone_subtree(nt, nt_ref(nt, el[i], "value"));
    if (sp_streq(nt_str(nt, nt_ref(nt, el[i], "key"), "value"), "in")) {
      scope_local_intern(&c->scopes[c->nscope[id]], zn);
      st[ns++] = hwi_lwrite(nt, zn, v, -1);
      has_in = 1;
    }
    else st[ns++] = v;
  }
  int call = spl_arm(nt, id, recv, fields, k, -1);
  if (has_in) {
    int ae = nt_new_node(nt, "ConstantReadNode"); nt_node_set_str(nt, ae, "name", "ArgumentError");
    int rargs[2] = { ae, nt_new_frozen_str_like(nt, -1, "timezone argument given as positional and keyword arguments") };
    int rz = spl_call(nt, -1, "raise", rargs, 2, -1);
    spl_kernel_raise(nt, rz);
    call = disp_choose(nt, spl_call(nt, hwi_lread(nt, zn), "nil?", NULL, 0, -1), call, rz);
  }
  st[ns++] = call;
  int body = nt_new_node(nt, "StatementsNode");
  nt_node_set_arr(nt, body, "body", st, ns);
  int pn = nt_new_node(nt, "ParenthesesNode");
  nt_node_set_ref(nt, pn, "body", body);
  return pn;
}
/* The count read for spl_arity_raise_of: `rest.size`, or a copy of the
   node size where rest is NULL. */
static int spl_size_read(NodeTable *nt, const char *rest, int size) {
  return rest ? spl_call(nt, hwi_lread(nt, rest), "size", NULL, 0, -1) : nt_clone_subtree(nt, size);
}
/* CRuby's ArgumentError for a count (`rest.size`, or a copy of size) its
   lo..hi does not take, worded by lo_exp (a count below lo, where there is
   one) / hi_exp. */
static int spl_arity_raise_of(NodeTable *nt, const char *rest, int size, int lo, const char *lo_exp, const char *hi_exp) {
  int tail = -1;
  for (int e = 0; e < 2; e++) {
    const char *exp = e ? lo_exp : hi_exp;
    if (!exp) continue;
    char msg[96]; snprintf(msg, sizeof msg, ", expected %s)", exp);
    int sz = spl_size_read(nt, rest, size);
    int tos = spl_call(nt, sz, "to_s", NULL, 0, -1);
    int pre = nt_new_frozen_str_like(nt, -1, "wrong number of arguments (given ");   /* (the operands of the message `+` builds) */
    int cat1 = spl_call(nt, pre, "+", &tos, 1, -1);
    int post = nt_new_frozen_str_like(nt, -1, msg);
    int cat2 = spl_call(nt, cat1, "+", &post, 1, -1);
    int ae = ast_const_read(nt, "ArgumentError");
    int rargs[2] = { ae, cat2 };
    int rz = spl_call(nt, -1, "raise", rargs, 2, -1);
    spl_kernel_raise(nt, rz);
    if (tail < 0) tail = rz;
    else {   /* too few below lo, too many above hi */
      int lon = hwi_new_int(nt, lo);
      int sz3 = spl_size_read(nt, rest, size);
      int lt = spl_call(nt, sz3, "<", &lon, 1, -1);
      tail = disp_choose(nt, lt, rz, tail);
    }
  }
  return tail;
}
/* ...for a `rest.size` no arm of desugar_builtin_splat_forward takes */
int spl_arity_raise(NodeTable *nt, const char *rest, int lo, const char *lo_exp, const char *hi_exp) {
  return spl_arity_raise_of(nt, rest, -1, lo, lo_exp, hi_exp);
}
/* The arms of desugar_builtin_splat_forward for the counts lo..hi, one call
   per `rest.size` (blk on each, or by block_given? where own), and CRuby's
   ArgumentError, worded by lo_exp / hi_exp, for any other size (`other`,
   where the caller gives the node that answers those). The arms run up to
   top, past hi where the call counts only when its Enumerator is walked. */
static int spl_chain(Compiler *c, int id, int recv, const char *rest, int lo, int hi, int top, const char *lo_exp,
                     const char *hi_exp, int tkw, int blk, int own, int other) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *nm = nt_str(nt, id, "name");
  int tkeys = nm && sp_streq(nm, "transform_keys");
  /* the arms, innermost last: CRuby's ArgumentError for any other size */
  int tail = other >= 0 ? other : spl_arity_raise(nt, rest, lo, lo_exp, hi_exp);
  for (int k = top; k >= lo; k--) {
    int ka[SPL_MAX_ARITY + 1];
    for (int i = 0; i < k; i++) { int ix = hwi_new_int(nt, i); ka[i] = spl_call(nt, hwi_lread(nt, rest), "[]", &ix, 1, -1); }
    if (tkw >= 0 && k == hi) {
      int arm = spl_time_zone_both(c, id, recv, ka, k, tkw);
      int kn = hwi_new_int(nt, k);
      int eq = spl_call(nt, spl_call(nt, hwi_lread(nt, rest), "size", NULL, 0, -1), "==", &kn, 1, -1);
      tail = disp_choose(nt, eq, arm, tail);
      continue;
    }
    int kc = k;
    if (tkw >= 0) ka[kc++] = nt_clone_subtree(nt, tkw);
    int with = spl_arm(nt, id, recv, ka, kc, blk >= 0 ? nt_clone_subtree(nt, blk) : -1);
    /* (transform_keys's mapping is a block, as the load lowered a call
       written with one: the arm is made after that) */
    if (tkeys) (void)lower_transform_keys_mapping(c, with, 1);
    int arm = with;
    if (own) {
      int kb[SPL_MAX_ARITY];
      for (int i = 0; i < k; i++) { int ix = hwi_new_int(nt, i); kb[i] = spl_call(nt, hwi_lread(nt, rest), "[]", &ix, 1, -1); }
      int without = spl_arm(nt, id, recv, kb, k, -1);
      if (tkeys) (void)lower_transform_keys_mapping(c, without, 1);
      an_blockless_arm_name(nt, without, id);
      int bg = spl_call(nt, -1, "block_given?", NULL, 0, -1);
      nt_mark_builtin_call(nt, bg);
      arm = disp_choose(nt, bg, with, without);
    }
    int kn = hwi_new_int(nt, k);
    int sz2 = spl_call(nt, hwi_lread(nt, rest), "size", NULL, 0, -1);
    int eq = spl_call(nt, sz2, "==", &kn, 1, -1);
    tail = disp_choose(nt, eq, arm, tail);
  }
  return tail;
}
/* `s.scrub!(repl) { |bytes| .. }`: the replacement the block answers, in
   place, as `(t = s; t.valid_encoding? ? t : t.replace(t.scrub { .. }))`,
   whose emitters run the block (scrub!'s own ran no block); given repl,
   with no test. */
int desugar_scrub_bang_block(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  static const char *const calls_of[] = { "scrub!", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) continue;
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
    if (!nm || !sp_streq(nm, "scrub!") || recv < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    TyKind rt = infer_type(c, recv);
    /* a value of more than one type: the same where it is a String, and
       scrub! as written (without the block, which only a String's runs)
       where it is not, CRuby's NoMethodError for the receiver's class --
       unless the program makes a scrub! of its own, which may take it */
    int poly = rt == TY_POLY && !program_makes_method(nt, n0, "scrub!");
    if (rt != TY_STRING && !poly) continue;
    int argc = 0; const int *av0 = call_args(nt, id, &argc);
    if (argc > 1 || (argc == 1 && nt_is_nonpos_arg_kind(nt_kind(nt, av0[0])))) continue;
    int arg = argc ? av0[0] : -1;
    int encl = c->nscope[id];
    if (encl < 0 || encl >= c->nscopes) continue;
    int base = nt->count;
    char tn[64], an[64];
    snprintf(tn, sizeof tn, "_spsb%s", comp_node_tag(c, id));
    snprintf(an, sizeof an, "_spsa%s", comp_node_tag(c, id));
    scope_local_intern(&c->scopes[encl], tn);
    int stmts[3], ns = 0;
    stmts[ns++] = hwi_lwrite(nt, tn, recv, -1);
    /* (the argument is read by both arms: held once, after the receiver) */
    if (poly && argc) {
      scope_local_intern(&c->scopes[encl], an);
      stmts[ns++] = hwi_lwrite(nt, an, arg, -1);
      arg = hwi_lread(nt, an);
    }
    int scrub = spl_call(nt, hwi_lread(nt, tn), "scrub", &arg, argc, blk);
    int repl = spl_call(nt, hwi_lread(nt, tn), "replace", &scrub, 1, -1);
    /* (a valid String is answered as it is, frozen or not: CRuby writes only where it replaced) */
    if (!argc) {
      int valid = spl_call(nt, hwi_lread(nt, tn), "valid_encoding?", NULL, 0, -1);
      nt_mark_builtin_call(nt, valid);
      repl = disp_choose(nt, valid, hwi_lread(nt, tn), repl);
    }
    if (poly) {
      int arg2 = argc ? hwi_lread(nt, an) : -1;
      int as_written = spl_call(nt, hwi_lread(nt, tn), "scrub!", &arg2, argc, -1);
      int cr = nt_new_node(nt, "ConstantReadNode");
      nt_node_set_str(nt, cr, "name", "String");
      int test = spl_call(nt, hwi_lread(nt, tn), "is_a?", &cr, 1, -1);
      nt_mark_builtin_call(nt, test);
      repl = disp_choose(nt, test, repl, as_written);
    }
    stmts[ns++] = repl;
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    int body = nt_new_node(nt, "StatementsNode");
    nt_node_set_arr(nt, body, "body", stmts, ns);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = encl;
      nt_node_set_int(nt, j, "node_line", line);
      nt_node_set_int(nt, j, "node_file", file);
    }
    changed = 1;
  }
  free(calls);
  return changed;
}
/* `s.match(pat, pos) { |m| .. }` on a String, or on an instance of a class of
   the program that subclasses it: the block runs with the
   MatchData where there is one, and answers in its place, nil where there
   is none, as `(t = s.match(pat, pos); t && t.then { |m| .. })`. The match
   emitter has no block form, and answered the MatchData beside a block of
   another type (a C error). */
int desugar_match_block(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  static const char *const calls_of[] = { "match", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) continue;
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
    if (!nm || !sp_streq(nm, "match") || recv < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    TyKind rt = infer_type(c, recv);
    if (rt != TY_STRING && !ty_is_strsub(c, rt)) continue;
    int argc = 0; const int *av = call_args(nt, id, &argc);
    if (argc < 1 || argc > 2) continue;
    int bad = 0;
    for (int k = 0; k < argc; k++) if (nt_is_nonpos_arg_kind(nt_kind(nt, av[k]))) bad = 1;
    if (bad || recv_may_reach_program_method(c, id, rt, nm)) continue;
    int encl = c->nscope[id];
    if (encl < 0 || encl >= c->nscopes) continue;
    int base = nt->count;
    char tn[64];
    snprintf(tn, sizeof tn, "_spmb%s", comp_node_tag(c, id));
    scope_local_intern(&c->scopes[encl], tn);
    int args[2] = { av[0], argc > 1 ? av[1] : -1 };
    int md = spl_call(nt, recv, "match", args, argc, -1);
    nt_pass_flags_copy(nt, md, id);
    int hold = hwi_lwrite(nt, tn, md, -1);
    int then = spl_call(nt, hwi_lread(nt, tn), "then", NULL, 0, blk);
    nt_mark_builtin_call(nt, then);   /* (never a `then` of the program) */
    int both = nt_new_node(nt, "AndNode");
    nt_node_set_ref(nt, both, "left", hold);
    nt_node_set_ref(nt, both, "right", then);
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    int body = nt_new_node(nt, "StatementsNode");
    nt_node_set_arr(nt, body, "body", &both, 1);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = encl;
      nt_node_set_int(nt, j, "node_line", line);
      nt_node_set_int(nt, j, "node_file", file);
    }
    changed = 1;
  }
  free(calls);
  return changed;
}
/* Call id has lost its block: what it answers past one, its receiver or a nil (`Enumerator.product(a, &nil)`), is not
   its answer now. */
void an_blockless_answer(NodeTable *nt, int id) {
  if (nt_int(nt, id, "enum_self_result", -1) >= 0) nt_node_set_int(nt, id, "enum_self_result", -1);
  if (nt_int(nt, id, "foreach_nil_result", 0)) nt_node_set_int(nt, id, "foreach_nil_result", 0);
}
/* The blockless arm `arm` made of call id, which had a block: a name the
   block form was renamed to (find_all to select, each_entry to each) goes
   back to the one written, whose blockless Enumerator says it. */
void an_blockless_arm_name(NodeTable *nt, int arm, int id) {
  const char *w = nt_str(nt, id, "written_name");
  const EnumNameAlias *a = nt_int(nt, id, "enum_name_alias", 0) ? ena_find(w) : NULL;   /* (written as an alias's) */
  if (a) w = a->od;
  if (w && arm >= 0) nt_node_set_str(nt, arm, "name", w);
  if (arm >= 0) an_blockless_answer(nt, arm);
}
/* Is call id's block `&block`, the enclosing method's own block parameter
   (nil where the method's caller gave none)? */
int an_call_blk_is_own_param(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int blk = nt_ref(nt, id, "block");
  Scope *ms = comp_scope_of(c, id);
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode || !ms || !ms->blk_param || !ms->blk_param[0]) return 0;
  int bx = nt_ref(nt, blk, "expression");
  return bx >= 0 && nt_kind(nt, bx) == NK_LocalVariableReadNode && nt_str(nt, bx, "name") &&
         sp_streq(nt_str(nt, bx, "name"), ms->blk_param);
}
/* The local h of a call's keyword operand `**h`, where that is all of it. */
static const char *spl_kwsplat_local(const NodeTable *nt, int kh) {
  int en = 0;
  if (nt_kind(nt, kh) != NK_KeywordHashNode) return NULL;
  const int *el = nt_arr(nt, kh, "elements", &en);
  if (en != 1 || nt_kind(nt, el[0]) != NK_AssocSplatNode) return NULL;
  int v = nt_ref(nt, el[0], "value");
  return v >= 0 && nt_kind(nt, v) == NK_LocalVariableReadNode ? nt_str(nt, v, "name") : NULL;
}
/* The counts lo..hi a builtin `nm` takes with a block, over every builtin
   class the boxed receiver recv of call id may hold (the class facts) that
   has the method: 1 where each of them takes the same counts with a block
   as without, at most SPL_MAX_ARITY, and the program defines no method of
   the name, which the value might be an object of. Those classes, at most
   SPL_BOXED_CLASSES (a value of more keeps its splat), into cls. held are
   the builtin classes a boxed value of the program is ever an instance of
   (dsend_poly_builtin_classes). */
#define SPL_BOXED_CLASSES 8
static int spl_boxed_counts(Compiler *c, int id, int recv, const char *nm, const char *const *held, int nheld,
                            int *lo, int *hi, const char **cls, int *ncls) {
  const char *own[64];
  if (recv_may_reach_program_method(c, id, TY_POLY, nm)) return 0;
  int no = builtin_recv_owner_classes(nm, own, 64), n = 0;
  for (int k = 0; k < no; k++) {
    int core = builtin_core_class_slot(own[k]), in = 0;
    for (int j = 0; j < nheld && !in; j++) in = sp_streq(held[j], own[k]);
    if (!in || (core >= 0 && !cls_fact_may_hold_builtin(c, recv, core))) continue;
    int l = 0, h = 0, bl = 0, bh = 0; const char *le = NULL, *he = NULL;
    if (n >= SPL_BOXED_CLASSES || !builtin_class_arity_spec(own[k], nm, &l, &h, &le, &he) ||
        !builtin_class_arity_spec_blk(own[k], nm, &bl, &bh, &le, &he) || !he || l != bl || h != bh || h > SPL_MAX_ARITY)
      return 0;
    if (!n || l < *lo) *lo = l;
    if (!n || h > *hi) *hi = h;
    cls[n++] = own[k];
  }
  *ncls = n;
  return n > 0;
}
/* The node marked key in the subtree of n, or -1. */
static int spl_find_marked(const NodeTable *nt, int n, const char *key) {
  if (n < 0) return -1;
  if (nt_int(nt, n, key, 0)) return n;
  int ch, r = -1;
  for (NtChildIter ci = nt_children(nt, n); r < 0 && nt_child_next(nt, &ci, &ch); ) r = spl_find_marked(nt, ch, key);
  return r;
}
/* The call of the first arm of a dispatch on a splat's length
   (splat_dispatch_on_length), whose count is the fewest: under the test of a
   block it may be given, the call with the block. */
static int spl_disp_first_call(const NodeTable *nt, int disp) {
  int n = disp;
  for (int d = 0; d < 4 && n >= 0; d++) {
    if (nt_kind(nt, n) == NK_CallNode) return n;
    if (nt_kind(nt, n) != NK_IfNode) return -1;
    int st = nt_ref(nt, n, "statements"), sn = 0;
    const int *sv = st >= 0 ? nt_arr(nt, st, "body", &sn) : NULL;
    n = sv && sn == 1 ? sv[0] : -1;
  }
  return -1;
}
/* `f[*a]` was split by a's length for an element read, one or two arguments
   and a raise for any other count (splat_dispatch_on_length), before f had a
   type. Where f is a Proc or a Method its [] is its call, of any count: the
   whole split becomes `f.call(*a)`. Where f is boxed, only the raise does, on
   a value that is one of them. */
int desugar_callable_index_splat(Compiler *c) {
  if (g_infer_optimistic) return 0;
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  for (int disp = 0, n0 = nt->count; disp < n0; disp++) {
    int at = (int)nt_int(nt, disp, "sdl_idx", 0) - 1;
    if (at < 0 || nt_kind(nt, disp) != NK_IfNode) continue;
    int first = spl_disp_first_call(nt, disp);
    int recv = first >= 0 ? nt_ref(nt, first, "receiver") : -1;
    int rz = spl_find_marked(nt, disp, "sdl_idx_raise");
    int size = rz >= 0 ? spl_find_marked(nt, rz, "sdl_idx_given") : -1;
    if (recv < 0 || size < 0) continue;
    TyKind rt = infer_type(c, recv);
    int typed = rt == TY_PROC || rt == TY_METHOD || rt == TY_CURRY;
    if (!typed && rt != TY_POLY) continue;
    /* the call's arguments: the first arm's, the elements it reads of the splat put back together */
    int fixed = (int)nt_int(nt, disp, "sdl_idx_fixed", 0), an = 0;
    const int *av = nt_call_args(nt, first, &an);
    int args[32], m = 0;
    if (an < fixed || fixed + 1 > 32) continue;
    int base = nt->count, taken = an - fixed, src[32];
    if (an > 32) continue;
    memcpy(src, av, sizeof(int) * (size_t)an);
    for (int k = 0; k < at; k++) args[m++] = nt_clone_subtree(nt, src[k]);
    int sp = nt_new_node(nt, "SplatNode");
    nt_node_set_ref(nt, sp, "expression", nt_clone_subtree(nt, nt_ref(nt, size, "receiver")));
    args[m++] = sp;
    for (int k = at + taken; k < an; k++) args[m++] = nt_clone_subtree(nt, src[k]);
    int put = spl_call(nt, nt_clone_subtree(nt, recv), "call", args, m, -1), node = typed ? disp : rz;
    if (!typed) {
      static const char *const callable[] = { "Method", "Proc", NULL };
      int other = nt_clone_subtree(nt, rz);
      nt_node_set_int(nt, other, "sdl_idx_raise", 0);
      for (int k = 0; callable[k]; k++) {
        int cr = ast_const_read(nt, callable[k]);
        int test = spl_call(nt, nt_clone_subtree(nt, recv), "is_a?", &cr, 1, -1);
        nt_mark_builtin_call(nt, test);
        other = disp_choose(nt, test, k ? nt_clone_subtree(nt, put) : put, other);
      }
      put = other;
    }
    nt_node_set_int(nt, disp, "sdl_idx", 0);
    if (typed) {
      nt_node_set_int(nt, disp, "sdl_disp", 0);
      const char *const ch[] = { "predicate", "statements", "subsequent", NULL };
      for (int k = 0; ch[k]; k++) { int x = nt_ref(nt, disp, ch[k]); if (x >= 0) nt_subtree_blank(nt, x); }
    }
    else { int ra = nt_ref(nt, rz, "arguments"); if (ra >= 0) nt_subtree_blank(nt, ra); }
    nt_node_reset_keep_loc(nt, node, "ParenthesesNode");
    int body = nt_new_node(nt, "StatementsNode");
    nt_node_set_arr(nt, body, "body", &put, 1);
    nt_node_set_ref(nt, node, "body", body);
    long long line = nt_int(nt, disp, "node_line", 0), file = nt_int(nt, disp, "node_file", 0);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = c->nscope[node];
      nt_node_set_int(nt, j, "node_line", line);
      nt_node_set_int(nt, j, "node_file", file);
      nt_pass_flag_set(nt, j, NT_PF_NODE_IN_PLACE);
    }
    changed = 1;
  }
  return changed;
}

/* The one call of statements st, of k arguments: a value of one of the classes cls that does not take them, with the
   block the call has or without one, raises its ArgumentError ahead of it. */
static void spl_arm_arity_raise(Compiler *c, int st, int recv, const char *nm, const char *const *cls, int ncls, int k) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = 0;
  const int *v = nt_arr(nt, st, "body", &n);
  if (!v || n != 1) return;
  int body = v[0], before = body;
  int blk = nt_kind(nt, body) == NK_CallNode && nt_ref(nt, body, "block") >= 0;
  for (int q = ncls - 1; q >= 0; q--) {
    int l = 0, h = 0; const char *le = NULL, *he = NULL;
    if (!(blk ? builtin_class_arity_spec_blk : builtin_class_arity_spec)(cls[q], nm, &l, &h, &le, &he) || !he ||
        (k >= l && k <= h)) continue;
    char msg[128];
    snprintf(msg, sizeof msg, "wrong number of arguments (given %d, expected %s)", k, k < l && le ? le : he);
    int rargs[2] = { ast_const_read(nt, "ArgumentError"), nt_new_frozen_str_like(nt, -1, msg) };
    int cr = ast_const_read(nt, cls[q]);
    int test = spl_call(nt, nt_clone_subtree(nt, recv), "is_a?", &cr, 1, -1);
    nt_mark_builtin_call(nt, test);
    body = disp_choose(nt, test, spl_kernel_raise(nt, spl_call(nt, -1, "raise", rargs, 2, -1)), body);
  }
  if (body != before) nt_node_set_arr(nt, st, "body", &body, 1);
}
/* The raise splat_dispatch_on_length leaves for a count no arm takes (one
   ArgumentError, worded by the counts of every builtin class of the name),
   on a receiver typed boxed: the raise of the value's own class. A class
   that has the method raises the ArgumentError of its own counts (`first(1,
   2)`: an Array's "expected 0..1", a Range's "expected 1"), one whose counts
   have no bound the raise as it was, and a value of any other class the
   call of the fewest arguments, its NoMethodError, where `"s".first(1, 2)`
   answered an ArgumentError. A name the program defines, a class of the
   program's method_missing, or a value of more than SPL_BOXED_CLASSES such
   classes keeps the raise. */
int desugar_boxed_splat_arity_raise(Compiler *c) {
  if (g_infer_optimistic) return 0;
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  const char *held[16]; int nheld = -1;
  for (int disp = 0, n0 = nt->count; disp < n0; disp++) {
    if (!nt_int(nt, disp, "sdl_disp", 0) || nt_kind(nt, disp) != NK_IfNode) continue;
    int fixed = (int)nt_int(nt, disp, "sdl_disp", 0) - 1;
    int rz = spl_find_marked(nt, disp, "sdl_raise");
    int size = rz >= 0 ? spl_find_marked(nt, rz, "sdl_given") : -1;
    int first = spl_disp_first_call(nt, disp);
    int recv = first >= 0 ? nt_ref(nt, first, "receiver") : -1;
    const char *nm = first >= 0 ? nt_str(nt, first, "name") : NULL;
    if (size < 0 || recv < 0 || !nm || infer_type(c, recv) != TY_POLY) continue;
    if (recv_may_reach_program_method(c, first, TY_POLY, nm)) continue;
    const char *own[64];
    int no = builtin_recv_owner_classes(nm, own, 64);
    if (no <= 0) continue;
    if (nheld < 0) nheld = dsend_poly_builtin_classes(c, held, 16);
    const char *cls[SPL_BOXED_CLASSES]; int ncls = 0, many = 0;
    for (int k = 0; k < no && !many; k++) {
      int core = builtin_core_class_slot(own[k]), in = 0;
      for (int j = 0; j < nheld && !in; j++) in = sp_streq(held[j], own[k]);
      if (!in || (core >= 0 && !cls_fact_may_hold_builtin(c, recv, core))) continue;
      if (ncls >= SPL_BOXED_CLASSES) many = 1;
      else cls[ncls++] = own[k];
    }
    if (many) continue;
    /* (a method_missing of a class the value may be takes the call whole) */
    int frecv = nt_int(nt, recv, "fact_like", 0) ? (int)nt_int(nt, recv, "fact_like", 0) - 1 : recv;
    const ClsSet *set = cls_fact_node(c, frecv);
    int mm = 0;
    for (int k = 0; k < c->nclasses && !mm; k++) {
      if (set && !set->all && !cls_set_has(set, k) && c->classes[k].core_slot < 0) continue;
      mm = cplan_has_method_missing(c, first, k, 0);
    }
    if (mm) continue;
    int base = nt->count;
    /* the count given: the splat's length past the fixed arguments */
    int cnt = nt_clone_subtree(nt, size);
    if (fixed > 0) { int fx = hwi_new_int(nt, fixed); cnt = spl_call(nt, cnt, "+", &fx, 1, -1); }
    int other = nt_clone_subtree(nt, first);
    nt_node_set_ref(nt, other, "block", -1);
    /* (a value of none of those classes may have the name all the same, a Set's take through Enumerable: it
       keeps the raise) */
    {
      int ask[2] = { ast_sym(nt, nm), nt_new_node(nt, "TrueNode") };
      nt_node_set_str(nt, ask[0], "unescaped", nm);
      int has = spl_call(nt, nt_clone_subtree(nt, recv), "respond_to?", ask, 2, -1);
      nt_mark_builtin_call(nt, has);
      other = disp_choose(nt, has, nt_clone_subtree(nt, rz), other);
    }
    for (int k = ncls - 1; k >= 0; k--) {
      int l = 0, h = 0; const char *le = NULL, *he = NULL;
      int bounded = builtin_class_arity_spec(cls[k], nm, &l, &h, &le, &he) && he;
      int cr = ast_const_read(nt, cls[k]);
      int test = spl_call(nt, nt_clone_subtree(nt, recv), "is_a?", &cr, 1, -1);
      nt_mark_builtin_call(nt, test);
      other = disp_choose(nt, test, bounded ? spl_arity_raise_of(nt, NULL, cnt, l, le, he) : nt_clone_subtree(nt, rz), other);
    }
    nt_subtree_blank(nt, cnt);
    /* (an arm of a count some class of them does not take raises its ArgumentError too, where the boxed
       route answered NoMethodError: `t.delete(*a)` of two on an Array, which String's delete takes) */
    for (int arm = disp; arm >= 0 && nt_kind(nt, arm) == NK_IfNode; ) {
      int pred = nt_ref(nt, arm, "predicate"), pn = 0;
      const int *pv = pred >= 0 && nt_kind(nt, pred) == NK_CallNode ? nt_call_args(nt, pred, &pn) : NULL;
      int st = nt_ref(nt, arm, "statements"), sn = 0;
      const int *sv = st >= 0 ? nt_arr(nt, st, "body", &sn) : NULL;
      if (!pv || pn != 1 || nt_kind(nt, pv[0]) != NK_IntegerNode || !sv || sn != 1) break;
      int k = fixed + (int)nt_int(nt, pv[0], "value", 0);
      /* (an arm that chooses on the block has a call with it and one without, each of its own counts) */
      int side[2] = { st, -1 };
      if (nt_kind(nt, sv[0]) == NK_IfNode) {
        int no_block = nt_ref(nt, sv[0], "subsequent");
        side[0] = nt_ref(nt, sv[0], "statements");
        side[1] = no_block >= 0 && nt_kind(nt, no_block) == NK_ElseNode ? nt_ref(nt, no_block, "statements") : -1;
      }
      for (int q = 0; q < 2; q++) if (side[q] >= 0) spl_arm_arity_raise(c, side[q], recv, nm, cls, ncls, k);
      int sub = nt_ref(nt, arm, "subsequent");
      int es = sub >= 0 && nt_kind(nt, sub) == NK_ElseNode ? nt_ref(nt, sub, "statements") : -1;
      const int *ev = es >= 0 ? nt_arr(nt, es, "body", &sn) : NULL;
      arm = ev && sn == 1 ? ev[0] : -1;
    }
    /* the raise becomes the choice: its old operands leave the program */
    int ra = nt_ref(nt, rz, "arguments");
    if (ra >= 0) nt_subtree_blank(nt, ra);
    nt_node_reset_keep_loc(nt, rz, "ParenthesesNode");
    int body = nt_new_node(nt, "StatementsNode");
    nt_node_set_arr(nt, body, "body", &other, 1);
    nt_node_set_ref(nt, rz, "body", body);
    long long line = nt_int(nt, disp, "node_line", 0), file = nt_int(nt, disp, "node_file", 0);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = c->nscope[rz];
      nt_node_set_int(nt, j, "node_line", line);
      nt_node_set_int(nt, j, "node_file", file);
      nt_pass_flag_set(nt, j, NT_PF_NODE_IN_PLACE);
    }
    nt_node_set_int(nt, disp, "sdl_disp", 0);
    changed = 1;
  }
  return changed;
}
/* `Marshal.dump(o, t)`, t not an IO by its type: an Integer is the depth limit (dump_limit, a String), and a
   value with a write (put in binary mode, where it has one) is handed the dump and answered; any other raises CRuby's TypeError, before the dump. A third
   argument is the limit beside a value with a write. */
int desugar_marshal_dump_to(Compiler *c) {
  if (g_infer_optimistic) return 0;
  static const char *const names[] = { "dump", NULL };
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, *calls, ncalls = an_calls_named_any(c, names, nt->count, &calls);
  int mk = comp_core_class(c, CORE_MARSHAL);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q], recv = nt_ref(nt, id, "receiver"), an = 0;
    const int *av = nt_call_args(nt, id, &an);
    if (recv < 0 || (an != 2 && an != 3) || nt_kind(nt, recv) != NK_ConstantReadNode || nt_int(nt, id, "dump_limit", 0) ||
        !sp_streq(nt_str(nt, recv, "name"), "Marshal") ||
        nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING) ||
        (mk >= 0 && call_target(c, id, mk, "dump", CT_CMETHOD, NULL) >= 0)) continue;
    /* Marshal.dump ignores the caller's block. A forwarded &block on
       the arms of dump(*args, &block) still needs the stream/limit split. */
    int blk = nt_ref(nt, id, "block");
    if (blk >= 0) {
      if (nt_kind(nt, blk) != NK_BlockNode &&
          !(an_call_blk_is_own_param(c, id) && unused_block_local_ok(c, nt_ref(nt, blk, "expression")))) continue;
      nt_node_set_ref(nt, id, "block", -1);
      changed = 1;
    }
    int obj = av[0], to = av[1], most = an == 3 ? av[2] : -1, encl = c->nscope[id];
    TyKind tt = infer_type(c, to);
    if (tt == TY_UNKNOWN || (tt == TY_IO && most < 0) || encl < 0 || encl >= c->nscopes) continue;
    if (most < 0 && tt == TY_INT) { nt_node_set_int(nt, id, "dump_limit", 1); changed = 1; continue; }
    int base = nt->count;
    char on[64], tn[64], ln[64];
    snprintf(ln, sizeof ln, "__mdl%s", comp_node_tag(c, id));
    snprintf(on, sizeof on, "__mdo%s", comp_node_tag(c, id));
    snprintf(tn, sizeof tn, "__mdt%s", comp_node_tag(c, id));
    int st[4], ns = 0;
    st[ns++] = hwi_lwrite(nt, on, obj, -1);
    st[ns++] = hwi_lwrite(nt, tn, to, -1);
    if (most >= 0) st[ns++] = hwi_lwrite(nt, ln, most, -1);
    int rargs[2] = { ast_const_read(nt, "TypeError"), nt_new_frozen_str_like(nt, -1, "instance of IO needed") };
    int out = spl_kernel_raise(nt, spl_call(nt, -1, "raise", rargs, 2, -1));
    if (tt == TY_POLY || tt == TY_IO || ty_is_object(tt)) {
      int ov[2] = { hwi_lread(nt, on), most >= 0 ? hwi_lread(nt, ln) : -1 };
      int text = spl_call(nt, ast_const_read(nt, "Marshal"), "dump", ov, most >= 0 ? 2 : 1, -1);
      if (most >= 0) nt_node_set_int(nt, text, "dump_limit", 1);
      int bsym = ast_sym(nt, "binmode");
      int bin = disp_choose(nt, spl_call(nt, hwi_lread(nt, tn), "respond_to?", &bsym, 1, -1),
                            spl_call(nt, hwi_lread(nt, tn), "binmode", NULL, 0, -1), nt_new_node(nt, "NilNode"));
      int ws[3] = { bin, spl_call(nt, hwi_lread(nt, tn), "write", &text, 1, -1), hwi_lread(nt, tn) };
      int wb = nt_new_node(nt, "ParenthesesNode"), wbody = ast_stmts(nt, ws, 3);
      nt_node_set_ref(nt, wb, "body", wbody);
      int sym = ast_sym(nt, "write");
      out = disp_choose(nt, spl_call(nt, hwi_lread(nt, tn), "respond_to?", &sym, 1, -1), wb, out);
    }
    if (tt == TY_POLY && most < 0) {
      int two[2] = { hwi_lread(nt, on), hwi_lread(nt, tn) };
      int lim = spl_call(nt, ast_const_read(nt, "Marshal"), "dump", two, 2, -1);
      nt_node_set_int(nt, lim, "dump_limit", 1);
      int ic = ast_const_read(nt, "Integer");
      int isi = spl_call(nt, hwi_lread(nt, tn), "is_a?", &ic, 1, -1);
      nt_mark_builtin_call(nt, isi);
      out = disp_choose(nt, isi, lim, out);
    }
    st[ns++] = out;
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    scope_local_intern(&c->scopes[encl], on);
    scope_local_intern(&c->scopes[encl], tn);
    if (most >= 0) scope_local_intern(&c->scopes[encl], ln);
    int body = ast_stmts(nt, st, ns);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = encl;
      nt_node_set_int(nt, j, "node_line", line);
      nt_node_set_int(nt, j, "node_file", file);
      nt_pass_flag_set(nt, j, NT_PF_NODE_IN_PLACE);
    }
    changed = 1;
  }
  free(calls);
  return changed;
}
/* `t.lazy(&b)` / `t.chain(&b)` on a boxed receiver, where the block is one
   the call leaves unused (call_ignored_block_drops: a Proc or nil, no class
   of the program answering the name): the call is the blockless one, whose
   lazy pipeline or chain the stages after it are fused with. Left with the
   block, `def lz(t, &b) = t.lazy(&b).to_a` raised NoMethodError, a block's
   lazy being no pipeline's source. */
int desugar_boxed_lazy_ignored_block(Compiler *c) {
  if (g_infer_optimistic) return 0;
  static const char *const names[] = { "lazy", "chain", NULL };
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, *calls, ncalls = an_calls_named_any(c, names, nt->count, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q], recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), an = 0;
    (void)nt_call_args(nt, id, &an);
    if (recv < 0 || blk < 0 || an != 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) continue;
    if (infer_type(c, recv) != TY_POLY || !call_ignored_block_drops(c, id)) continue;
    if (!call_block_shared(nt, id, blk)) nt_subtree_blank(nt, blk);
    nt_node_set_ref(nt, id, "block", -1);
    changed = 1;
  }
  free(calls);
  return changed;
}
/* Forward an empty keyword hash as a call with the keyword operand omitted. */
static void spl_forward_optional_keywords(Compiler *c, int id, TyKind rt, const char *kwn) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (rt == TY_POLY && call_ignored_block_drops(c, id)) nt_node_set_ref(nt, id, "block", -1);
  int base = nt->count, bare = nt_clone_subtree(nt, id);
  int bare_args = nt_ref(nt, bare, "arguments"), count = 0;
  const int *values = nt_arr(nt, bare_args, "arguments", &count);
  nt_node_set_arr(nt, bare_args, "arguments", values, count - 1);
  int full = nt_new_node(nt, "NilNode");
  int empty = spl_call(nt, hwi_lread(nt, kwn), "empty?", NULL, 0, -1);
  nt_mark_builtin_call(nt, empty);
  int branch = mm_if_call(nt, id, empty, bare, full, NULL);
  nt_node_set_int(nt, id, "spl_kw_kept", 1);
  elab_swap_nodes(c, id, full);
  elab_swap_nodes(c, id, branch);
  /* (an arm of a runtime-name send is found by its dyn_name: a branch without it had the send add the arm again each
     round, up to the cap) */
  const char *below = nt_str(nt, full, "dyn_arm_below");
  if (nt_str(nt, full, "dyn_name")) {
    nt_node_set_int(nt, id, "dyn_arm", nt_int(nt, full, "dyn_arm", 0));
    nt_node_set_str(nt, id, "dyn_name", nt_str(nt, full, "dyn_name"));
    if (nt_int(nt, full, "dyn_fwd", 0)) nt_node_set_int(nt, id, "dyn_fwd", nt_int(nt, full, "dyn_fwd", 0));
    if (below) nt_node_set_str(nt, id, "dyn_arm_below", below);
  }
  comp_stamp_nodes_from(c, base, id);
}
/* A dynamic send's arm `t.m(*args, **kw)` of a builtin's name that takes no keywords, kw a local that may be empty:
   parted on it, the arm's marks on the branch (the send finds it by them). 1 when made. */
int spl_part_empty_keywords(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *nm = nt_str(nt, id, "name"), *dyn = nt_str(nt, id, "dyn_name");
  int an = 0;
  const int *av = nt_call_args(nt, id, &an);
  const char *kwn = an >= 2 && dyn && nt_int(nt, id, "dyn_arm", 0) && nt_ref(nt, id, "receiver") >= 0 &&
                    !nt_int(nt, id, "spl_kw_kept", 0) ? spl_kwsplat_local(nt, av[an - 1]) : NULL;
  /* (one holding the list its send made for a method of no keywords takes that: dsend_kwless_fallback) */
  if (!kwn || nt_str(nt, id, "dsend_kwless_args") || !builtin_name_answered_any(nm) || builtin_name_takes_keywords(nm)) return 0;
  /* (the keywords are an instance method's of the program: its arm takes the call whole) */
  for (int si = 0; si < c->nscopes; si++) {
    const Scope *s = &c->scopes[si];
    if (!s->name || s->is_cmethod || !sp_streq(s->name, nm)) continue;
    int pn = s->def_node >= 0 ? nt_ref(nt, s->def_node, "parameters") : -1, kn = 0;
    if (pn >= 0) nt_arr(nt, pn, "keywords", &kn);
    if (s->kwrest_idx >= 0 || kn > 0 || (pn >= 0 && nt_ref(nt, pn, "keyword_rest") >= 0)) return 0;
  }
  char name[256], below[256];
  const char *bl = nt_str(nt, id, "dyn_arm_below");
  snprintf(name, sizeof name, "%s", dyn);
  snprintf(below, sizeof below, "%s", bl ? bl : "");
  int fwd = (int)nt_int(nt, id, "dyn_fwd", 0), arm = (int)nt_int(nt, id, "dyn_arm", 0);
  spl_forward_optional_keywords(c, id, TY_UNKNOWN, kwn);
  nt_node_set_int(nt, id, "dyn_arm", arm);
  nt_node_set_str(nt, id, "dyn_name", name);
  if (fwd) nt_node_set_int(nt, id, "dyn_fwd", fwd);
  if (bl) nt_node_set_str(nt, id, "dyn_arm_below", below);
  return 1;
}
/* The builtin class whose method `nm` is on an instance of class k, a
   subclass of Array, Hash or String; NULL for any other class */
static const char *spl_alias_fwd_class(Compiler *c, int k, const char *nm) {
  if (k < 0 || k >= c->nclasses || comp_ary_root(c, k) < 0 || !nm) return NULL;
  const char *cls = comp_ary_is_hash(c, k) ? "Hash" : comp_ary_is_str(c, k) ? "String" : NULL;
  if (!cls && !comp_ary_is_time(c, k) && !comp_ary_is_range(c, k)) cls = "Array";
  return cls;
}
/* Is call id of nm on an instance of class k, a subclass of Array, Hash or String, the builtin's own, in k and in each
   class below it? */
int spl_sub_leaves_builtin(Compiler *c, int id, int k, const char *nm) {
  return k >= 0 && comp_ary_root(c, k) >= 0 && comp_arysub_name_is_array(c, id, k, nm) && !comp_subclass_answers(c, k, nm);
}
/* `Time.new(*six, "+09:00")`, `Time.new(2001, *rest)`: a splat beside other arguments is the one splat of the list
   they make, `Time.new(*[*six, "+09:00"])`, which the count then lays out. The keywords stay after it. 1 when made. */
static int spl_time_new_one_list(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int recv = nt_ref(nt, id, "receiver"), args = nt_ref(nt, id, "arguments"), an = 0;
  const char *kn = nt_kind(nt, recv) == NK_ConstantReadNode ? key_name(c, recv) : NULL;
  if (!kn || !sp_streq(kn, "Time") || nt_ref(nt, id, "block") >= 0) return 0;
  int core = comp_core_class(c, CORE_TIME);
  if (core >= 0 && cplan_user_new(c, id, core) >= 0) return 0;
  const int *av = nt_arr(nt, args, "arguments", &an);
  if (an < 2 || !nt_argv_has(nt, av, an, NT_ARG_SPLAT)) return 0;
  int kw = nt_kind(nt, av[an - 1]) == NK_KeywordHashNode ? av[an - 1] : -1, n = kw >= 0 ? an - 1 : an;
  if (n < 2) return 0;
  int base = nt->count, one[2] = { -1, kw };
  int *els = sp_xmalloc(sizeof(int) * (size_t)n);
  memcpy(els, av, sizeof(int) * (size_t)n);
  int list = nt_new_node(nt, "ArrayNode");
  nt_node_set_arr(nt, list, "elements", els, n);
  free(els);
  one[0] = nt_new_node(nt, "SplatNode");
  nt_node_set_ref(nt, one[0], "expression", list);
  nt_node_set_arr(nt, args, "arguments", one, kw >= 0 ? 2 : 1);
  comp_stamp_nodes_from(c, base, id);
  return 1;
}
/* `ary.fetch(0, *list)` with a list of `over` elements or more, on a receiver typed t whose builtin takes fewer: CRuby's
   ArgumentError for its counts, as the arguments of the raise; -1 for a method of any count, which would need the call
   itself. */
static int spl_over_cap_arity(Compiler *c, int id, TyKind t, int over) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *nm = nt_str(nt, id, "name");
  const char *cls = ty_is_array(t) || ty_is_obj_array(t) ? "Array" : ty_is_hash(t) ? "Hash" : ty_is_string(t) ? "String"
                  : t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE ? "Range" : NULL;
  int lo = 0, hi = 0, an = 0; const char *lo_exp = NULL, *hi_exp = NULL;
  const int *av = nt_call_args(nt, id, &an);   /* (the splat, and the fixed arguments, which count too) */
  if (!cls || !(nt_ref(nt, id, "block") >= 0 ? builtin_class_arity_spec_blk(cls, nm, &lo, &hi, &lo_exp, &hi_exp)
                                             : builtin_class_arity_spec(cls, nm, &lo, &hi, &lo_exp, &hi_exp)) ||
      hi >= over + an - 1 || !hi_exp) return -1;
  int list = nt_new_node(nt, "ArrayNode");
  nt_node_set_arr(nt, list, "elements", av, an);
  int size = spl_call(nt, list, "size", NULL, 0, -1);
  nt_mark_builtin_call(nt, size);
  return nt_ref(nt, spl_arity_raise_of(nt, NULL, size, lo, NULL, hi_exp), "arguments");
}
/* Does call id, on a receiver of type rt, take keywords as such: a method of the program's, or a value that calls one? */
static int fw_target_takes_keywords(Compiler *c, int id, TyKind rt, const char *name) {
  if (ty_is_untyped(rt) || rt == TY_CLASS || rt == TY_PROC || rt == TY_METHOD) return 1;
  if (!ty_is_object(rt)) return recv_may_reach_program_method(c, id, rt, name);
  int k = ty_object_class(rt);
  if (call_target(c, id, k, name, 0, NULL) >= 0) return 1;
  for (; k >= 0; k = c->classes[k].parent)
    for (int i = 0; i < c->n_native_methods; i++)
      if (c->native_methods[i].class_id == k && !c->native_methods[i].kind && sp_streq(c->native_methods[i].name, name)) return 0;
  return 1;
}
/* The arm of a delegator's method where keywords came, `recv.m(*_fw_a, **_fw_k)` (fw_build_def), whose receiver turns
   out a builtin: `_fw_a.push(_fw_k); recv.m(*_fw_a)`, the keywords one Hash behind the arguments. */
static int fw_keywords_as_hash(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  if (g_infer_optimistic) return 0;
  NT_FOREACH_KIND(nt, NK_StatementsNode, st) {
    int n = 0, an = 0;
    const int *body = nt_arr(nt, st, "body", &n);
    int id = n == 1 ? body[0] : -1;
    if (id < 0 || nt_kind(nt, id) != NK_CallNode || !nt_int(nt, id, "fw_keywords", 0)) continue;
    const char *name = nt_str(nt, id, "name");
    const int *av = nt_call_args(nt, id, &an);
    int recv = nt_ref(nt, id, "receiver");
    if (!name || recv < 0 || an != 2 || nt_kind(nt, av[1]) != NK_KeywordHashNode) continue;
    if (fw_target_takes_keywords(c, id, infer_type(c, recv), name)) continue;
    int base = nt->count, splat = av[0];
    int rest = nt_new_node(nt, "LocalVariableReadNode"), hash = nt_new_node(nt, "LocalVariableReadNode");
    nt_node_set_str(nt, rest, "name", "_fw_a");
    nt_node_set_str(nt, hash, "name", "_fw_k");
    int push = spl_call(nt, rest, "push", &hash, 1, -1);
    nt_mark_builtin_call(nt, push);
    nt_node_set_arr(nt, nt_ref(nt, id, "arguments"), "arguments", &splat, 1);
    nt_node_set_int(nt, id, "fw_keywords", 0);
    int two[2] = { push, id };
    nt_node_set_arr(nt, st, "body", two, 2);
    comp_grow_node_arrays(c);
    comp_stamp_nodes_from(c, base, id);
    changed = 1;
  }
  return changed;
}
int desugar_builtin_splat_forward(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = fw_keywords_as_hash(c);
  const char *held[16]; int nheld = -1;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    int args = nt_ref(nt, id, "arguments");
    if (!nm || args < 0) continue;
    if (recv >= 0) {
      /* a `**h` into Time's keyword constructors that a send's fold made
         after the lowering ran (`Time.public_send(:new, *a, **h)`): split
         first, the arms taken in the next round */
      if (an_time_kwsplat_split(c, id)) { changed = 1; continue; }
      if (sp_streq(nm, "new") && spl_time_new_one_list(c, id)) changed = 1;
      /* (one it left whole for the class a value may be, whose receiver is typed no class, takes the counts it had) */
      if (nt_int(nt, id, "spl_class_wait", 0) && !g_infer_optimistic) {
        TyKind wt = infer_type(c, recv);
        if (wt != TY_UNKNOWN && wt != TY_CLASS) {
          nt_node_set_int(nt, id, "spl_class_wait", 0);
          expand_static_splat_args(c, id, id + 1);
          changed = 1;
          continue;
        }
      }
    }
    /* Recheck keyword misses once the class structure is known. During
       optimistic rounds a concrete receiver can still widen to TY_POLY. */
    int wait = (int)nt_int(nt, id, "spl_typed_wait", 0);
    if (wait == SPL_WAIT_KEYWORDS && c->class_structure_done) {
      if (recv < 0 || (!g_infer_optimistic ? infer_type(c, recv) != TY_UNKNOWN
                                           : infer_type(c, recv) == TY_POLY)) {
        nt_node_set_int(nt, id, "spl_typed_wait", 0);
        expand_static_splat_args(c, id, id + 1);
        changed = 1;
        continue;
      }
    } else if ((wait == SPL_WAIT_BUILTIN || wait == SPL_WAIT_REST_OWNER || wait == SPL_WAIT_CONCRETE_BUILTIN) &&
               !g_infer_optimistic && recv >= 0) {
      TyKind wt = infer_type(c, recv);
      /* splat_rest_owner_dispatch may have run ahead of the program's aliases. */
      if (wait == SPL_WAIT_REST_OWNER && wt == TY_POLY && splat_name_aliased(c, nm)) {
        nt_node_set_int(nt, id, "spl_typed_wait", 0);
        continue;
      }
      /* (a String's start_with? and end_with? spread a list of any length themselves) */
      int affix = sp_streq(nm, "start_with?") || sp_streq(nm, "end_with?");
      /* (a boxed one too, which may hold either: each count's call is the boxed dispatch of fixed arguments, where the
         splat's had no builtin arm) */
      int plain = wt == TY_RANGE || wt == TY_STR_RANGE || wt == TY_FLOAT_RANGE || wt == TY_ENUMERATOR || wt == TY_INT || wt == TY_FLOAT;
      int any = wait != SPL_WAIT_CONCRETE_BUILTIN;
      /* (...nor for a boxed one, but where keywords came too, which no route of the boxed dispatch takes behind a splat) */
      int wan = 0;
      const int *wav = nt_call_args(nt, id, &wan);
      int wkw = nt_argv_kwh(nt, wav, wan);
      /* (`**k` that may be empty is parted first: a method of the program's that takes none gets no empty Hash) */
      const char *wkn = wt == TY_POLY && !any && wkw >= 0 && !kwh_never_empty(nt, wkw) ? spl_kwsplat_local(nt, wkw) : NULL;
      if (wkn) {
        nt_node_set_int(nt, id, "spl_typed_wait", SPL_WAIT_BUILTIN);
        spl_forward_optional_keywords(c, id, wt, wkn);
        nt_node_set_int(nt, wkw, "kwsplit_full", 1);
        changed = 1;
        continue;
      }
      if ((wt == TY_POLY && (any || wkw >= 0)) ||
          ((ty_is_array(wt) || ty_is_obj_array(wt) || ty_is_hash(wt) || plain || (ty_is_string(wt) && !affix)) &&
           !recv_may_reach_program_method(c, id, wt, nm))) {
        nt_node_set_int(nt, id, "spl_typed_wait", 0);
        /* (2: no method of the program's is counted. A call with no keywords counts them still: a def of the name that
           takes a rest lets a list past the cap reach the builtin, whose ArgumentError it is) */
        nt_node_set_int(nt, id, "spl_recv_typed", wt == TY_POLY || (any && wkw < 0) ? 1 : 2);
        expand_static_splat_args(c, id, id + 1);
        changed = 1;
        continue;
      }
    }
    if (recv < 0) continue;
    /* (the whole list past splat_dispatch_on_length's cap, for a method of the program's: a builtin takes no such list) */
    int over = (int)nt_int(nt, id, "spl_over", 0);   /* (the cap and 1) */
    if (over && !g_infer_optimistic) {
      TyKind wt = infer_type(c, recv);
      if (!ty_is_untyped(wt) && !ty_is_object(wt) && !recv_may_reach_program_method(c, id, wt, nm)) {
        int base = nt->count, ra = spl_over_cap_arity(c, id, wt, over);
        if (ra < 0) {
          char msg[160];
          snprintf(msg, sizeof msg, "spinel: a splat of more than %d arguments into %s is not supported", over - 1, nm);
          int ea[2] = { ast_const_read(nt, "NotImplementedError"), nt_new_str_like(nt, -1, msg) };
          ra = ast_args(nt, ea, 2);
        }
        nt_node_set_ref(nt, id, "arguments", ra);
        nt_node_set_ref(nt, id, "receiver", -1);
        nt_node_set_ref(nt, id, "block", -1);
        nt_node_set_str(nt, id, "name", "raise");
        nt_node_set_int(nt, id, "kernel_recv", 1);
        nt_node_set_int(nt, id, "spl_over", 0);
        nt_mark_builtin_call(nt, id);
        comp_grow_node_arrays(c);
        comp_stamp_nodes_from(c, base, id);
        changed = 1;
        continue;
      }
    }
    int an = 0; const int *av = nt_arr(nt, args, "arguments", &an);
    /* (Time.new's keywords after the splat, `Time.new(*fields, in: z)`: the
       arm desugar_builtin_kwsplat makes of `Time.new(*fields, **h)`) */
    int tkw = an == 2 && sp_streq(nm, "new") && spl_time_keywords(nt, av[1]) ? av[1] : -1;
    /* (the method's own `**kw` after the splat, a delegator's `t.m(*args,
       **kw, &block)`: on a boxed receiver, below) */
    int prefix = an > 2 && nt_int(nt, id, "fwd_mm_builtin", 0) ? an - 2 : 0;
    const char *kwn = an == prefix + 2 && tkw < 0 && !nt_int(nt, id, "spl_kw_kept", 0) ? spl_kwsplat_local(nt, av[an - 1]) : NULL;
    if ((an != 1 && tkw < 0 && !kwn) || nt_kind(nt, av[prefix]) != NK_SplatNode) continue;
    int sv = nt_ref(nt, av[prefix], "expression");
    if (sv < 0) continue;
    const char *rest = nt_kind(nt, sv) == NK_LocalVariableReadNode ? nt_str(nt, sv, "name") : NULL;
    Scope *ms = comp_scope_of(c, id);
    /* (the Hash a split of a `...` holds, in the branch where it is not empty: split_forwarded_kwsplat_calls) */
    int kw_full = kwn && nt_int(nt, id, "fwd_forwarded", 0) && nt_int(nt, av[an - 1], "kwsplit_full", 0);
    if (kwn && !kw_full && (!ms || ms->kwrest_idx < 0 || ms->kwrest_idx >= ms->nparams || !ms->pnames ||
                !ms->pnames[ms->kwrest_idx] || !sp_streq(ms->pnames[ms->kwrest_idx], kwn))) continue;
    /* Time.new takes the fields one by one: a splatted Array local
       (`Time.new(*fields)`) was read whole as the year. (Time's other
       makers, at, utc, local, gm and mktime, read a splat as it is.) */
    int tnew = nt_kind(nt, recv) == NK_ConstantReadNode && key_name(c, recv) &&
               sp_streq(key_name(c, recv), "Time") &&
               /* (a reopen of Time leaves Time.new alone unless it defines its own) */
               (comp_core_class(c, CORE_TIME) < 0 || cplan_user_new(c, id, comp_core_class(c, CORE_TIME)) < 0) &&
               sp_streq(nm, "new") && nt_ref(nt, id, "block") < 0 && ms;
    /* (an Enumerator's find takes any one splat: no emitter of it reads one) */
    int efind = !tnew && an == 1 && ms && (sp_streq(nm, "find") || sp_streq(nm, "detect")) &&
                infer_type(c, recv) == TY_ENUMERATOR && !recv_may_reach_program_method(c, id, TY_ENUMERATOR, nm);
    if (!tnew && !rest && !efind) continue;
    if (!tnew && (tkw >= 0 || (!efind && !comp_scope_rest_param_is(ms, rest)))) continue;
    if (tkw >= 0 && (c->nscope[id] < 0 || c->nscope[id] >= c->nscopes)) continue;
    /* the block: none, the method's own (`&block`, or the yielding literal
       a forward of it became), or the caller's own literal */
    int blk = nt_ref(nt, id, "block"), own = 0;
    if (blk >= 0) {
      if (nt_kind(nt, blk) == NK_BlockArgumentNode) {
        int ex = nt_ref(nt, blk, "expression");
        own = ex >= 0 && nt_kind(nt, ex) == NK_LocalVariableReadNode && ms->blk_param &&
              nt_str(nt, ex, "name") && sp_streq(nt_str(nt, ex, "name"), ms->blk_param);
        if (!own && (!efind || ex < 0)) continue;   /* (one arm runs, so a block argument of any other form runs once) */
      } else own = spl_has_yield(nt, blk);
    }
    TyKind rt = tnew ? TY_CLASS : infer_type(c, recv);
    /* (not on a type the optimistic rounds gave: a parameter an Array call typed may widen to a boxed value of a
       class of the program's own `last(*a)`, `ls(id(Ends).new, 1, 2)`, and the arms made now are not revisited) */
    if (g_infer_optimistic && !tnew) continue;
    /* (a Time subclass instance's builtin call, its `super` into Time
       included, is Time's) */
    const char *cls = tnew ? NULL : ty_is_array(rt) || ty_is_obj_array(rt) ? "Array" : ty_is_hash(rt) ? "Hash"
                    : ty_is_string(rt) ? "String" : rt == TY_TIME ? "Time"
                    : rt == TY_RANGE || rt == TY_FLOAT_RANGE || rt == TY_STR_RANGE ? "Range"
                    /* (its other iterators take no argument and drop the splat, desugar_enum_iter_splat_args) */
                    : rt == TY_ENUMERATOR && (efind || sp_streq(nm, "count")) &&
                      !recv_may_reach_program_method(c, id, rt, nm) ? "Enumerator"
                    : ty_is_object(rt) && comp_ary_is_time(c, ty_object_class(rt)) &&
                      cplan_builtin_call(c, id) ? "Time"
                    /* (an instance of a subclass of Array, Hash or String, of a name it leaves to the builtin, as a
                       builtin alias's forwarder there, `def sl(*a, &b) = slice(*a, &b)`, always does) */
                    : ty_is_object(rt) && (nt_int(nt, id, "alias_fwd", 0) || spl_sub_leaves_builtin(c, id, ty_object_class(rt), nm)) ? spl_alias_fwd_class(c, ty_object_class(rt), nm)
                    /* (Object's own method of self, bound there: bam_self_root_call) */
                    : ty_is_object(rt) && nt_int(nt, id, "root_rest", 0) ? "Object"
                    : NULL;
    /* CRuby's own counts (builtin_arity.inc, dumped from ruby itself); Time.new's,
       which it does not list, as CRuby's message gives them */
    int lo = 0, hi = 0; const char *lo_exp = NULL, *hi_exp = NULL;
    /* a boxed receiver's call with a block (a delegator's `t.sort(*args,
       &block)` over a value of several builtin classes): the counts of the
       classes it may hold, each arm a call of fixed arguments the boxed
       routes serve with a block, where the splat's had none */
    const char *bcls[SPL_BOXED_CLASSES]; int nbcls = 0;
    int boxed = !cls && !tnew && blk >= 0 && rt == TY_POLY && !g_infer_optimistic && !nt_int(nt, id, "spl_boxed_kept", 0);
    if (boxed && nheld < 0) nheld = dsend_poly_builtin_classes(c, held, 16);
    boxed = boxed && spl_boxed_counts(c, id, recv, nm, held, nheld, &lo, &hi, bcls, &nbcls);
    int mm_kw = kwn && (kw_full || nt_int(nt, id, "fwd_mm_builtin", 0));
    if (!mm_kw && ((!cls && !tnew && !boxed) || (kwn && !boxed))) {
      /* (a dynamic send's arm of a name no method of which takes keywords:
         the list its send held, spread as any splat call's) */
      if (kwn && !g_infer_optimistic && dsend_kwless_fallback(c, id)) {
        expand_static_splat_args(c, id, id + 1);
        changed = 1;
      }
      /* (a method of the program's of the name keeps the call whole for it, and a builtin's had no arm for the
         keywords: without any, the call is one with the splat alone) */
      else if (kwn && rt == TY_POLY && !g_infer_optimistic && builtin_name_below_object(nm) &&
               recv_may_reach_program_method(c, id, TY_POLY, nm)) {
        spl_forward_optional_keywords(c, id, rt, kwn);
        changed = 1;
      }
      continue;
    }
    int bounded = cls || tnew || boxed;
    if (tnew) { lo = 0; hi = 7; hi_exp = "0..7"; }
    else if (cls && !boxed && !builtin_class_arity_spec(cls, nm, &lo, &hi, &lo_exp, &hi_exp) && !(hi < 0 && lo_exp) &&
             /* (a count the probe could not prove without a block, where the
                blockless call answers an Enumerator that checks it only once
                run (rfind, permutation): the block's counts, which it did
                prove, for both) */
             !(builtin_class_arity_unproved(cls, nm) && builtin_class_arity_spec_blk(cls, nm, &lo, &hi, &lo_exp, &hi_exp)))
      bounded = 0;
    /* a method that counts its arguments in its body (bytesplice's
       "2..5", match's "1..2") lists no maximum but names it */
    int lm = 0, hm = 0;
    if (!tnew && hi < 0 && !hi_exp && lo_exp && sscanf(lo_exp, "%d..%d", &lm, &hm) == 2 && lm == lo && hm >= lo) {
      hi = hm; hi_exp = lo_exp;
    }
    if (!tnew && !boxed && (hi > SPL_MAX_ARITY || !hi_exp)) bounded = 0;
    int pack_kw = mm_kw && cls && bounded && builtin_kw_positional(cls, nm, 0) == 1;
    if (mm_kw && !pack_kw && !g_infer_optimistic) {
      spl_forward_optional_keywords(c, id, rt, kwn);
      changed = 1;
      continue;
    }
    if (!bounded || (kwn && !boxed && !pack_kw)) continue;
    int base = nt->count;
    /* the receiver held once, where reading it again could answer another */
    int hold = -1;
    if (prefix || !spl_pure_recv(nt, recv)) {
      char tn[64];
      snprintf(tn, sizeof tn, "_spsf%s", comp_node_tag(c, id));
      int encl = c->nscope[id];
      if (encl < 0 || encl >= c->nscopes) continue;
      scope_local_intern(&c->scopes[encl], tn);
      hold = hwi_lwrite(nt, tn, recv, -1);
      recv = hwi_lread(nt, tn);
    }
    int pack = -1;
    char packed[64];
    /* Time.new and an Enumerator's find dispatch on the expanded count.
       Materialize the splat once when the operand is not already an array local. */
    if ((tnew || efind) && (!rest || !ty_is_array(infer_type(c, sv)))) {
      snprintf(packed, sizeof packed, "_sptm%s", comp_node_tag(c, id));
      scope_local_intern(ms, packed);
      nt_node_set_int(nt, sv, "splat_value", 1);
      pack = hwi_lwrite(nt, packed, av[0], -1);
      rest = packed;
    }
    else if (pack_kw) {
      snprintf(packed, sizeof packed, "_spkw%s", comp_node_tag(c, id));
      scope_local_intern(comp_scope_of(c, id), packed);
      /* The prefix runs before the splat. An empty keyword hash contributes no element. */
      int list = nt_new_node(nt, "ArrayNode"), count = 0;
      const int *values = nt_call_args(nt, id, &count);
      nt_node_set_arr(nt, list, "elements", values, count);
      pack = hwi_lwrite(nt, packed, list, -1);
      rest = packed;
    }
    /* A block may move the counts (Array#fill takes 1..3 without one and
       0..2 with one): the block's call takes its own, and the method's own
       block, which its caller may not give, picks the chain by
       block_given? */
    int blo = lo, bhi = hi; const char *blo_exp = lo_exp, *bhi_exp = hi_exp;
    if (blk >= 0 && !tnew && !boxed && (!builtin_class_arity_spec_blk(cls, nm, &blo, &bhi, &blo_exp, &bhi_exp) ||
                              bhi > SPL_MAX_ARITY || !bhi_exp)) {
      blo = lo; bhi = hi; blo_exp = lo_exp; bhi_exp = hi_exp;
    }
    int bsame = boxed || (blo == lo && bhi == hi && sp_streq(bhi_exp, hi_exp) &&
                (lo_exp ? blo_exp && sp_streq(blo_exp, lo_exp) : !blo_exp));
    /* (a builtin that counts only when its Enumerator is walked takes the
       counts past its own too, blockless: each is that Enumerator) */
    int walked = !tnew && !boxed && builtin_counts_when_walked(cls, nm);
    /* (any other size of a boxed receiver's raises as the value's own
       class does: the ArgumentError of each class that has the method, by
       `t.is_a?(C)`, and for a value of any other class the blockless call,
       its NoMethodError) */
    int other = -1;
    if (boxed) {
      int ka[SPL_MAX_ARITY + 1];
      for (int i = 0; i < lo; i++) { int ix = hwi_new_int(nt, i); ka[i] = spl_call(nt, hwi_lread(nt, rest), "[]", &ix, 1, -1); }
      other = spl_arm(nt, id, recv, ka, lo, -1);
      an_blockless_arm_name(nt, other, id);
      for (int k = nbcls - 1; k >= 0; k--) {
        int l = 0, h = 0; const char *le = NULL, *he = NULL;
        (void)builtin_class_arity_spec_blk(bcls[k], nm, &l, &h, &le, &he);
        int cr = ast_const_read(nt, bcls[k]);
        int test = spl_call(nt, nt_clone_subtree(nt, recv), "is_a?", &cr, 1, -1);
        nt_mark_builtin_call(nt, test);
        other = disp_choose(nt, test, spl_arity_raise(nt, rest, l, le, he), other);
      }
    }
    int tail;
    if (blk < 0 || bsame)
      tail = spl_chain(c, id, recv, rest, lo, hi, walked && (blk < 0 || own) ? SPL_MAX_ARITY : hi, lo_exp, hi_exp, tkw, blk, own, other);
    else if (!own) tail = spl_chain(c, id, recv, rest, blo, bhi, bhi, blo_exp, bhi_exp, tkw, blk, 0, -1);
    else {
      int with = spl_chain(c, id, recv, rest, blo, bhi, bhi, blo_exp, bhi_exp, tkw, blk, 0, -1);
      int without = spl_chain(c, id, recv, rest, lo, hi, walked ? SPL_MAX_ARITY : hi, lo_exp, hi_exp, tkw, -1, 0, -1);
      int bg = spl_call(nt, -1, "block_given?", NULL, 0, -1);
      nt_mark_builtin_call(nt, bg);
      tail = disp_choose(nt, bg, with, without);
    }
    /* (an empty rest into a boxed receiver's any?, all?, none? or one? is
       the call as it was: it walks the value's own each, a generator's to
       its first decisive item, with the block or without, where the arms
       would hand the block to the predicate's Enumerable copy, which keeps
       it as a Proc, and a method forwarding its block there could no longer
       be spliced at its callers. A block written there is no forward: the
       call as it was has no code for it) */
    int fwd = nt_kind(nt, blk) == NK_BlockArgumentNode || nt_pass_flag(nt, blk, NT_PF_FWD_YIELD);
    if (boxed && fwd && lo == 0 && (sp_streq(nm, "any?") || sp_streq(nm, "all?") || sp_streq(nm, "none?") || sp_streq(nm, "one?"))) {
      int an3 = 0; const int *av3 = nt_call_args(nt, id, &an3);
      int keep_args[1] = { nt_clone_subtree(nt, av3[0]) };
      int kept = spl_arm(nt, id, recv, keep_args, 1, nt_clone_subtree(nt, blk));
      nt_node_set_int(nt, kept, "spl_boxed_kept", 1);
      tail = disp_choose(nt, spl_call(nt, hwi_lread(nt, rest), "empty?", NULL, 0, -1), kept, tail);
    }
    /* (the method's own `**kw` passes nothing where it is empty, as CRuby
       builds the call: the arms are that call's, and one with keywords is
       the call as it was) */
    if (kwn && !pack_kw) {
      int an2 = 0; const int *av2 = nt_call_args(nt, id, &an2);
      int rest_op = av2[0], kw_op = av2[1];
      int ka[2] = { nt_clone_subtree(nt, rest_op), nt_clone_subtree(nt, kw_op) };
      int kept = spl_arm(nt, id, recv, ka, 2, nt_clone_subtree(nt, blk));
      nt_node_set_int(nt, kept, "spl_kw_kept", 1);
      tail = disp_choose(nt, spl_call(nt, hwi_lread(nt, kwn), "empty?", NULL, 0, -1), tail, kept);
    }
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    int body = nt_new_node(nt, "StatementsNode");
    int stmts[3], nstmts = 0;
    if (hold >= 0) stmts[nstmts++] = hold;
    if (pack >= 0) stmts[nstmts++] = pack;
    stmts[nstmts++] = tail;
    nt_node_set_arr(nt, body, "body", stmts, nstmts);
    /* (an arm of a runtime-name send is found by its dyn_name: the sequence that replaces it carries the name,
       or the send's switch lost the case, `fwd(:first, 2)` through `__send__(m, *a, &b)`) */
    char *dn = nt_str(nt, id, "dyn_name") ? sp_xstrdup(nt_str(nt, id, "dyn_name")) : NULL;
    int dfwd = (int)nt_int(nt, id, "dyn_fwd", 0);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    if (dn) {
      nt_node_set_int(nt, id, "dyn_arm", 1);
      nt_node_set_str(nt, id, "dyn_name", dn);
      if (dfwd) nt_node_set_int(nt, id, "dyn_fwd", dfwd);
      free(dn);
    }
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = c->nscope[id];
      nt_node_set_int(nt, j, "node_line", line);
      nt_node_set_int(nt, j, "node_file", file);
      /* each arm runs where the call stood, in its frame, once: node_in_place says so to the load record
         (lr_unplaced), which places them there */
      nt_pass_flag_set(nt, j, NT_PF_NODE_IN_PLACE);
    }
    /* (a boxed receiver's arm `t.max(a[0], &b)` is max(n) with a block,
       which the load stage's lowering serves, by sort, and no boxed route
       does: the lowering is asked at the arm, as at a written one) */
    if (boxed && (sp_streq(nm, "max") || sp_streq(nm, "min")))
      for (int j = base, n1 = nt->count; j < n1; j++) {
        int jn = 0;
        if (nt_kind(nt, j) != NK_CallNode || !nt_str(nt, j, "name") || !sp_streq(nt_str(nt, j, "name"), nm)) continue;
        (void)nt_call_args(nt, j, &jn);
        if (nt_ref(nt, j, "block") >= 0 && jn == 1) lower_row_visit_at(c, LW_ENUM_CHAIN_SHAPES, j);
      }
    changed = 1;
  }
  return changed;
}

/* Does block argument blk hand a value that was converted already, a Proc, a Method or nil, though its type is boxed
   (desugar_poly_symbol_block_arg, for a send's call in the send's slot)? */
static int block_arg_converted(const NodeTable *nt, int blk) {
  int src = dsend_block_source(nt, blk);
  return (int)nt_int(nt, src >= 0 ? src : blk, "psb_done", 0);
}
/* `recv.index(v, &expr)` (rindex, find_index, and count, any?, all?, none?,
   one?): with a value the block is
   not used, so the emitters of the value form left `expr` out, and a
   `def mk = (puts "made"; proc { })` in `a.index(2, &mk)` never ran. CRuby
   evaluates it once, after the receiver and the value. It is bound to a
   local first, `(r = recv; x = v; b = expr; r.index(x, &b))`, and so are
   the receiver and the value, so the order stays: expr may assign the
   local the receiver reads (`a.index(2, &(a = [2]; mk))`). Only self, a
   constant or a literal is read as it is. A read of a local or an instance
   variable, a Symbol, nil or a lambda literal as expr does nothing, and
   the call stays as it is. */
static int value_block_pass_pure(const NodeTable *nt, int n) {
  NodeKind k = nt_kind(nt, n);
  return k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode || k == NK_SymbolNode ||
         k == NK_NilNode || k == NK_LambdaNode;
}
static int value_arg_pure(const NodeTable *nt, int n) {
  NodeKind k = nt_kind(nt, n);
  return (nt_is_simple_literal_kind(k) && k != NK_StringNode) || k == NK_SelfNode || nt_is_const_ref_kind(k);
}
int desugar_index_value_block_pass(Compiler *c) {
  static const char *const names[] = { "index", "rindex", "find_index", "count", "any?", "all?", "none?", "one?", NULL };
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  int *calls, ncalls = an_calls_named_any(c, names, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) continue;
    int recv = nt_ref(nt, id, "receiver"), args = nt_ref(nt, id, "arguments"), blk = nt_ref(nt, id, "block");
    if (recv < 0 || args < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) continue;
    int ex = nt_ref(nt, blk, "expression");
    if (ex < 0 || value_block_pass_pure(nt, ex)) continue;
    int argc = 0; const int *av = nt_arr(nt, args, "arguments", &argc);
    if (argc != 1 || nt_is_nonpos_arg_kind(nt_kind(nt, av[0]))) continue;
    int encl = c->nscope[id];
    if (encl < 0 || encl >= c->nscopes) continue;
    Scope *sc = &c->scopes[encl];
    int base = nt->count;
    int pre[3], npre = 0;
    char tn[64];
    if (!value_arg_pure(nt, recv)) {
      snprintf(tn, sizeof tn, "_spvr%s", comp_node_tag(c, id));
      scope_local_intern(sc, tn);
      pre[npre++] = hwi_lwrite(nt, tn, recv, -1);
      recv = hwi_lread(nt, tn);
    }
    int arg = av[0];
    if (!value_arg_pure(nt, arg)) {
      snprintf(tn, sizeof tn, "_spva%s", comp_node_tag(c, id));
      scope_local_intern(sc, tn);
      pre[npre++] = hwi_lwrite(nt, tn, arg, -1);
      arg = hwi_lread(nt, tn);
    }
    snprintf(tn, sizeof tn, "_spvb%s", comp_node_tag(c, id));
    scope_local_intern(sc, tn);
    pre[npre++] = hwi_lwrite(nt, tn, ex, -1);
    int nblk = nt_new_node(nt, "BlockArgumentNode");
    nt_node_set_ref(nt, nblk, "expression", hwi_lread(nt, tn));
    if (block_arg_converted(nt, blk)) nt_node_set_int(nt, nblk, "psb_done", 1);
    int call = nblk >= 0 ? spl_arm_on(nt, id, recv, &arg, 1, nblk) : -1;
    if (call < 0) break;
    /* An arm of a runtime-name send is found by its dyn_name and keeps the
       send's visibility rule: spl_arm_on already copied the call's flags and
       dyn_name/dyn_fwd onto `call`; save dn/dfwd for the enclosing sequence
       after nt_node_reset(id). */
    const char *dn = nt_str(nt, id, "dyn_name");
    int dfwd = (int)nt_int(nt, id, "dyn_fwd", 0);
    int stmts[4];
    for (int i = 0; i < npre; i++) stmts[i] = pre[i];
    stmts[npre] = call;
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    int body = ast_stmts(nt, stmts, npre + 1);
    nt_node_reset(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    if (dn) {
      nt_node_set_int(nt, id, "dyn_arm", 1);
      nt_node_set_str(nt, id, "dyn_name", nt_str(nt, call, "dyn_name"));
      if (dfwd) nt_node_set_int(nt, id, "dyn_fwd", dfwd);
    }
    nt_node_set_int(nt, id, "node_line", line);
    nt_node_set_int(nt, id, "node_file", file);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = c->nscope[id];
      nt_node_set_int(nt, j, "node_line", line);
      nt_node_set_int(nt, j, "node_file", file);
    }
    changed = 1;
  }
  free(calls);
  return changed;
}

/* `recv.display(port)`: Object#display writes the receiver to the port, as
   `port.write(recv)`, and answers nil. The emitters serve only the form
   with no argument (written to the standard output), so the port form
   raised NoMethodError on every receiver. It becomes
   `(t = recv; port.write(t); nil)`, the receiver evaluated ahead of the
   port as CRuby has it (self, a constant or a literal is read as it is).
   With no port, display writes to $stdout: in a program that assigns
   $stdout, `recv.display` becomes `(t = recv; $stdout.write(t); nil)`.
   A receiver that may answer a display of the program's own keeps the
   call as written (display_port_owners). */
/* 0: the program defines no display; 1: only on classes, its own or a
   builtin's reopening; 2: on Object, Kernel or the top level, or bound by
   a name only the run time knows (define_method, alias_method, attr_*) */
static int display_port_owners(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int own = 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (dn && !nt_int(nt, d, "node_bi", 0) && sp_streq(dn, "display")) { own = 1; break; }
  }
  if (!an_name_maker_free(c, "display", NB_NO_DEFS)) return 2;
  if (!own) return 0;
  if (call_target(c, id, -1, "display", CT_TOP, NULL) >= 0) return 2;
  for (int k = 0; k < c->nclasses; k++) {
    const char *kn = c->classes[k].name;
    if (kn && (sp_streq(kn, "Object") || sp_streq(kn, "Kernel") || sp_streq(kn, "BasicObject")) &&
        call_target(c, id, k, "display", 0, NULL) >= 0)
      return 2;
  }
  return 1;
}
/* Does a builtin's reopening that a value of type rt is an instance of
   (its class, or Numeric, Comparable or Enumerable above it) define
   display? */
static int display_port_builtin_owned(Compiler *c, int id, TyKind rt) {
  const char *bn = builtin_class_of_type(rt);
  for (int k = 0; k < c->nclasses; k++) {
    const char *kn = c->classes[k].name;
    if (!kn || !is_builtin_reopen(kn)) continue;
    if (!(bn && sp_streq(kn, bn)) && !sp_streq(kn, "Numeric") && !sp_streq(kn, "Comparable") &&
        !sp_streq(kn, "Enumerable") && bn)
      continue;
    if (call_target(c, id, k, "display", 0, NULL) >= 0) return 1;
  }
  return 0;
}
/* `(t.is_a?(K1) || ...) ? t.display(port) : <write>`, for the classes K
   with a display of their own (`t.display` where port is -1, the call
   written with none); the port is evaluated in either arm, after the
   receiver t. The kept call is marked, so this pass leaves it. -1 when
   no owner is found or one has no name to test by. */
static int display_port_split(Compiler *c, int id, int t, int port, int write) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (nt_kind(nt, t) != NK_LocalVariableReadNode && nt_kind(nt, t) != NK_SelfNode) return -1;
  int cond = -1;
  for (int k = 0; k < c->nclasses; k++) {
    if (call_target(c, id, k, "display", CT_OWN, NULL) < 0) continue;
    if (!class_ruby_name(c, k)) return -1;
    int kc = sus_class_const(c, k);
    if (kc < 0) return -1;
    int test = fwd_new_call(nt, nt_clone_subtree(nt, t), "is_a?", kc);
    nt_mark_builtin_call(nt, test);
    if (cond < 0) cond = test;
    else { int o = nt_new_node(nt, "OrNode"); nt_node_set_ref(nt, o, "left", cond); nt_node_set_ref(nt, o, "right", test); cond = o; }
  }
  if (cond < 0) return -1;
  int kargs = -1;
  if (port >= 0) {
    kargs = nt_new_node(nt, "ArgumentsNode");
    int kport = nt_clone_subtree(nt, port);
    nt_node_set_arr(nt, kargs, "arguments", &kport, 1);
  }
  int keep = ast_call(nt, nt_clone_subtree(nt, t), "display", kargs);
  nt_node_set_int(nt, keep, "display_kept", 1);
  return disp_choose(nt, cond, keep, write);
}
/* Kernel#Rational, #Complex, #Integer and #Float of a value whose class is
   a builtin's subclass or a reopened builtin (or that a module reaches)
   with a conversion method of the program's own (`class Own < Array; def
   to_r`, `class Array; def to_f`): CRuby calls the method, which the
   runtime's conversions, reading the builtin's value, do not. The operand
   becomes `(t = x; if t.is_a?(Integer) || ... then t elsif t.is_a?(K) ...
   then (a = t.to_r; a.is_a?(Rational) ? a : raise(TypeError, ...)) ...
   else t end)`, the methods in CRuby's order, and the call converts what it
   answers. A number, a String and nil keep their own conversion (CRuby
   parses a String subclass's text); an object of a plain class of the
   program converts through the conversion bridge as before. */
typedef struct { const char *kname, *meth[2], *ans[2]; } KconvRow;
static const KconvRow kconv_rows[] = {
  { "Rational", { "to_r", "to_int" }, { "Rational", "Integer" } },
  { "Complex",  { "to_c", NULL },     { "Complex", NULL } },
  { "Integer",  { "to_int", "to_i" }, { "Integer", "Integer" } },
  { "Float",    { "to_f", NULL },     { "Float", NULL } },
};
/* Is class k one whose own method can answer for a builtin's value: a
   module, a reopened builtin, or a builtin's subclass? */
static int kconv_builtin_owner(Compiler *c, int k) {
  ClassInfo *ci = &c->classes[k];
  /* (a number, a String and nil keep their own conversion, and an object
     of a Numeric subclass converts through the conversion bridge: a method
     a reopened number class has answers for none of the values the
     rewrite reaches) */
  static const char *const own[] = { "Numeric", "Integer", "Float", "Rational", "Complex", "String", "NilClass", NULL };
  int reopen = !comp_class_in_namespace(c, k) && is_builtin_reopen(ci->name);
  for (int i = 0; reopen && own[i]; i++) if (sp_streq(ci->name, own[i])) return 0;
  return comp_class_is_module(c, ci) || reopen || (ci->ary_root > 0 && !ci->ary_str);
}
/* Does a class kconv_builtin_owner holds define m itself? */
static int kconv_builtin_defines(Compiler *c, const char *m) {
  if (!m || !an_user_defines_method(c, m)) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (kconv_builtin_owner(c, k) && class_ruby_name(c, k) && call_target(c, -1, k, m, CT_OWN, NULL) >= 0) return 1;
  return 0;
}
/* `a.is_a?(K1) || a.is_a?(K2) ...` of the classes that define m
   themselves, or -1 for none */
static int kconv_owner_test(Compiler *c, const char *tn, const char *m) {
  NodeTable *nt = (NodeTable *)c->nt;
  int cond = -1;
  for (int k = 0; k < c->nclasses; k++) {
    if (call_target(c, -1, k, m, CT_OWN, NULL) < 0 || !class_ruby_name(c, k)) continue;
    int kc = sus_class_const(c, k);
    if (kc < 0) continue;
    int test = fwd_new_call(nt, hwi_lread(nt, tn), "is_a?", kc);
    nt_mark_builtin_call(nt, test);
    if (cond < 0) cond = test;
    else { int o = nt_new_node(nt, "OrNode"); nt_node_set_ref(nt, o, "left", cond); nt_node_set_ref(nt, o, "right", test); cond = o; }
  }
  return cond;
}
/* `if cond then then_v else else_v end` */
static int kconv_if(NodeTable *nt, int cond, int then_v, int else_v) {
  int ys = ast_stmts(nt, &then_v, 1), es = ast_stmts(nt, &else_v, 1);
  int el = nt_new_node(nt, "ElseNode"), ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, el, "statements", es);
  nt_node_set_ref(nt, ifn, "predicate", cond);
  nt_node_set_ref(nt, ifn, "statements", ys);
  nt_node_set_ref(nt, ifn, "subsequent", el);
  return ifn;
}
/* `s.to_s` */
static int kconv_cls_name(NodeTable *nt, const char *tn) {
  int k = fwd_new_call(nt, hwi_lread(nt, tn), "class", -1);
  return fwd_new_call(nt, k, "to_s", -1);
}
static int kconv_cat(NodeTable *nt, int a, int b) {
  int r = fwd_new_call(nt, a, "+", b);
  nt_mark_builtin_call(nt, r);
  return r;
}
/* `(a = t.m; a.is_a?(Ans) ? a : raise(TypeError, "can't convert #{t.class} to
   Kname (#{t.class}#m gives #{a.class})"))`, CRuby's rb_convert_type */
static int kconv_call_checked(Compiler *c, const char *tn, const char *an, const char *m,
                              const char *ans, const char *kname) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* (a private one too, as CRuby calls it: through send) */
  int priv = 0;
  for (int k = 0; k < c->nclasses && !priv; k++)
    if (call_target(c, -1, k, m, CT_OWN, NULL) >= 0 && cplan_method_vis(c, -1, k, m, 0, NULL) != SP_VIS_PUBLIC) priv = 1;
  int call = priv ? fwd_new_call(nt, hwi_lread(nt, tn), "send", ast_sym(nt, m)) : fwd_new_call(nt, hwi_lread(nt, tn), m, -1);
  int w = hwi_lwrite(nt, an, call, -1);
  int ok = fwd_new_call(nt, hwi_lread(nt, an), "is_a?", ast_const_read(nt, ans));
  nt_mark_builtin_call(nt, ok);
  char buf[96];
  int msg = nt_new_frozen_str_like(nt, -1, "can't convert ");
  msg = kconv_cat(nt, msg, kconv_cls_name(nt, tn));
  snprintf(buf, sizeof buf, " to %s (", kname);
  msg = kconv_cat(nt, msg, nt_new_frozen_str_like(nt, -1, buf));
  msg = kconv_cat(nt, msg, kconv_cls_name(nt, tn));
  snprintf(buf, sizeof buf, "#%s gives ", m);
  msg = kconv_cat(nt, msg, nt_new_frozen_str_like(nt, -1, buf));
  msg = kconv_cat(nt, msg, kconv_cls_name(nt, an));
  msg = kconv_cat(nt, msg, nt_new_frozen_str_like(nt, -1, ")"));
  int rargs[2] = { ast_const_read(nt, "TypeError"), msg };
  int raise = ast_call_args(nt, -1, "raise", rargs, 2);
  int body[2] = { w, kconv_if(nt, ok, hwi_lread(nt, an), raise) };
  return ast_paren(nt, ast_stmts(nt, body, 2));
}
/* Can a method m that a class of the program defines itself answer for an
   operand of type t: one of a module, or of a reopened Object, Kernel or
   BasicObject, any value's; a reopened builtin's, its values' (and its
   subclasses'); a class's, its own objects' and its descendants'. */
static int kconv_covers(Compiler *c, TyKind t, const char *m) {
  if (!m) return 0;
  int k0 = ty_is_object(t) ? ty_object_class(t) : -1;
  const char *bn = k0 < 0 ? builtin_class_of_type(t) : NULL;
  for (int k = 0; k < c->nclasses; k++) {
    if (call_target(c, -1, k, m, CT_OWN, NULL) < 0) continue;
    ClassInfo *ci = &c->classes[k];
    if (ty_is_untyped(t) || comp_class_is_module(c, ci)) return 1;
    int reopen = !comp_class_in_namespace(c, k) && is_builtin_reopen(ci->name);
    if (reopen && (sp_streq(ci->name, "Object") || sp_streq(ci->name, "Kernel") || sp_streq(ci->name, "BasicObject")))
      return 1;
    if (k0 >= 0 && is_descendant(c, k0, k)) return 1;
    if (k0 < 0 && reopen && bn && sp_streq(ci->name, bn)) return 1;
  }
  return 0;
}
int desugar_kernel_conv_builtin_owned(Compiler *c) {
  const char *names[5];
  _Static_assert(sizeof kconv_rows / sizeof kconv_rows[0] < sizeof names / sizeof names[0], "names buffer");
  int nn = 0;
  for (size_t r = 0; r < sizeof kconv_rows / sizeof kconv_rows[0]; r++) {
    if (!an_user_defines_method(c, kconv_rows[r].kname) &&
        (kconv_builtin_defines(c, kconv_rows[r].meth[0]) || kconv_builtin_defines(c, kconv_rows[r].meth[1])))
      names[nn++] = kconv_rows[r].kname;
  }
  if (nn == 0) return 0;
  names[nn] = NULL;
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  int *calls, ncalls = an_calls_named_any(c, names, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_int(nt, id, "kconv_done", 0) || nt_ref(nt, id, "block") >= 0) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv >= 0 && !(nt_kind(nt, recv) == NK_ConstantReadNode && nt_name_is(nt, recv, SYM_KERNEL))) continue;
    const char *nm = nt_str(nt, id, "name");
    const KconvRow *row = NULL;
    for (size_t r = 0; r < sizeof kconv_rows / sizeof kconv_rows[0]; r++)
      if (sp_streq(nm, kconv_rows[r].kname)) row = &kconv_rows[r];
    if (!row) continue;
    int args = nt_ref(nt, id, "arguments");
    int argc = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
    /* the positional operands a conversion method reads: both of Rational's
       and Complex's, Integer's first (its base is for a String) */
    int npos = 0, soft = 0;
    for (int i = 0; i < argc; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      if (ak == NK_KeywordHashNode) { soft = 1; continue; }   /* (exception: false) */
      if (nt_is_nonpos_arg_kind(ak)) { npos = -1; break; }
      npos++;
    }
    /* (Complex(a, b) takes real parts, which no #to_c gives) */
    if (npos < 1 || npos > (sp_streq(nm, "Float") || sp_streq(nm, "Complex") ? 1 : 2)) continue;
    int encl = c->nscope[id];
    if (encl < 0 || encl >= c->nscopes) continue;
    Scope *sc = &c->scopes[encl];
    int any = 0, base = nt->count;
    int lim = sp_streq(nm, "Integer") ? 1 : npos;
    int newv[8], nnew = 0;
    for (int i = 0; i < argc && nnew < 8; i++) {
      int x = av[i];
      if (nt_kind(nt, x) == NK_KeywordHashNode || nnew >= lim) { newv[nnew++] = x; continue; }
      TyKind t = infer_type(c, x);
      /* (a number, a String or nil converts as its own; a plain class's
         object through the conversion bridge) */
      if (ty_is_numeric(t) || t == TY_STRING || t == TY_RATIONAL || t == TY_COMPLEX || ty_is_nil_or_void(t) ||
          (ty_is_object(t) && c->classes[ty_object_class(t)].ary_root <= 0 &&
                           !kconv_builtin_owner(c, ty_object_class(t)))) { newv[nnew++] = x; continue; }
      /* (a String subclass's text is read as a String's, whatever its own
         #to_r; a value no method of the program's reaches converts as its own) */
      if (ty_is_object(t) && c->classes[ty_object_class(t)].ary_str) { newv[nnew++] = x; continue; }
      if (!kconv_covers(c, t, row->meth[0]) && !kconv_covers(c, t, row->meth[1])) { newv[nnew++] = x; continue; }
      char tn[64], an[64];
      snprintf(tn, sizeof tn, "_spkc%s_%d", comp_node_tag(c, id), i);
      snprintf(an, sizeof an, "_spka%s_%d", comp_node_tag(c, id), i);
      int tests[2] = { -1, -1 };
      for (int m = 0; m < 2; m++) if (row->meth[m]) tests[m] = kconv_owner_test(c, tn, row->meth[m]);
      scope_local_intern(sc, tn);
      scope_local_intern(sc, an);
      /* else: the value itself */
      int v = hwi_lread(nt, tn);
      for (int m = 1; m >= 0; m--)
        if (tests[m] >= 0) v = kconv_if(nt, tests[m], kconv_call_checked(c, tn, an, row->meth[m], row->ans[m], nm), v);
      /* a value boxed may be a number, a String or nil, which keep their own */
      if (ty_is_untyped(t)) {
        static const char *const own[] = { "Integer", "Float", "Rational", "Complex", "String", "NilClass" };
        int cond = -1;
        for (int k = 0; k < 6; k++) {
          int test = fwd_new_call(nt, hwi_lread(nt, tn), "is_a?", ast_const_read(nt, own[k]));
          nt_mark_builtin_call(nt, test);
          if (cond < 0) cond = test;
          else { int o = nt_new_node(nt, "OrNode"); nt_node_set_ref(nt, o, "left", cond); nt_node_set_ref(nt, o, "right", test); cond = o; }
        }
        v = kconv_if(nt, cond, hwi_lread(nt, tn), v);
      }
      int body[2] = { hwi_lwrite(nt, tn, x, -1), v };
      int conv = ast_paren(nt, ast_stmts(nt, body, 2));
      /* exception: false answers nil where the conversion raises */
      if (soft) {
        int rm = nt_new_node(nt, "RescueModifierNode");
        nt_node_set_ref(nt, rm, "expression", conv);
        nt_node_set_ref(nt, rm, "rescue_expression", nt_new_node(nt, "NilNode"));
        conv = rm;
      }
      newv[nnew++] = conv;
      any = 1;
    }
    if (!any) continue;
    nt_node_set_arr(nt, args, "arguments", newv, nnew);
    nt_node_set_int(nt, id, "kconv_done", 1);
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = c->nscope[id];
      nt_node_set_int(nt, j, "node_line", line);
      nt_node_set_int(nt, j, "node_file", file);
    }
    changed = 1;
  }
  free(calls);
  return changed;
}
int desugar_display_port(Compiler *c) {
  static const char *const names[] = { "display", NULL };
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0, free_name = -1, stdout_assigned = -1;
  int *calls, ncalls = an_calls_named_any(c, names, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id) || nt_int(nt, id, "node_bi", 0)) continue;
    int recv = nt_ref(nt, id, "receiver"), args = nt_ref(nt, id, "arguments");
    if (recv < 0 || nt_ref(nt, id, "block") >= 0) continue;
    int argc = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
    /* display with no port writes to $stdout: through it, once the program
       can store another object there */
    if (argc == 0 && stdout_assigned < 0) stdout_assigned = std_stream_assigned(c, "$stdout");
    if (argc == 0 ? !stdout_assigned : argc != 1 || nt_is_nonpos_arg_kind(nt_kind(nt, av[0]))) continue;
    if (free_name < 0) free_name = display_port_owners(c, id);
    /* with a display of the program's own on classes only, a receiver
       whose class (or a builtin's reopening above it) does not answer it
       still takes Object's; with one on Object, Kernel or the top level (or
       bound by name), every call stays */
    if (free_name == 2) break;
    int guard = 0;
    if (nt_int(nt, id, "display_kept", 0)) continue;
    if (free_name == 1) {
      TyKind rt = infer_type(c, recv);
      if (rt == TY_VOID) continue;
      if (ty_is_untyped(rt)) {
        /* a boxed receiver: the program's classes with a display of their
           own run it, every other value takes Object's (display_port_split) */
        if (display_port_builtin_owned(c, id, rt)) continue;
        guard = 1;
      }
      else if (ty_is_object(rt)) {
        int k = ty_object_class(rt);
        if (k < 0 || k >= c->nclasses || call_answers(c, id, k, "display", 0, NULL)) continue;
      }
      else if (display_port_builtin_owned(c, id, rt)) continue;
    }
    int encl = c->nscope[id];
    if (encl < 0 || encl >= c->nscopes) continue;
    Scope *sc = &c->scopes[encl];
    int base = nt->count;
    int stmts[3], ns = 0;
    if (!value_arg_pure(nt, recv)) {
      char tn[64];
      snprintf(tn, sizeof tn, "_spdr%s", comp_node_tag(c, id));
      scope_local_intern(sc, tn);
      stmts[ns++] = hwi_lwrite(nt, tn, recv, -1);
      recv = hwi_lread(nt, tn);
    }
    int port = argc ? av[0] : ast_gvar_read(nt, "$stdout");
    int wargs = nt_new_node(nt, "ArgumentsNode");
    nt_node_set_arr(nt, wargs, "arguments", &recv, 1);
    int write = ast_call(nt, port, "write", wargs);
    if (!argc) write = sbo_text_first(c, id, port, recv, write);
    if (write < 0) continue;
    if (guard) {
      write = display_port_split(c, id, recv, argc ? port : -1, write);
      if (write < 0) continue;
    }
    stmts[ns++] = write;
    stmts[ns++] = nt_new_node(nt, "NilNode");
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    int body = ast_stmts(nt, stmts, ns);
    nt_node_reset(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    nt_node_set_int(nt, id, "node_line", line);
    nt_node_set_int(nt, id, "node_file", file);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = c->nscope[id];
      nt_node_set_int(nt, j, "node_line", line);
      nt_node_set_int(nt, j, "node_file", file);
    }
    changed = 1;
  }
  free(calls);
  return changed;
}

/* `recv.count(v) { }` (any?, all?, none?, one?): with a value CRuby does
   not call the block (it warns), and counts or tests by the value. The
   value form's emitters take no block, so `[3, 2].count(2) { }` raised
   NoMethodError and `[3, 2].any?(2) { false }` used the block. The block is
   dropped when no method of the program can take the call: no def of the
   name or of method_missing, and no alias, alias_method, define_method,
   attr_* or Struct / Data member that names it (or names a method only the
   run time knows). A `&expr` that is not a
   plain read was bound to a local by desugar_index_value_block_pass, so
   what is dropped is a literal block, a Symbol, nil, a lambda literal,
   or a read of a local or an instance variable that holds a Proc or nil. */
/* Is every method named name of the program's a top-level def, private in Object at every call? No call on another
   object than self runs one. */
static int name_only_private_top_def(Compiler *c, const char *name) {
  int any = 0;
  for (int s = 0; s < c->nscopes; s++) {
    if (!c->scopes[s].name || !sp_streq(c->scopes[s].name, name)) continue;
    if (c->scopes[s].class_id >= 0 || c->scopes[s].is_cmethod) return 0;
    any = 1;
  }
  return any && elab_main_always_private(c, name);
}
int desugar_value_form_drop_block(Compiler *c) {
  static const char *const names[] = { "count", "any?", "all?", "none?", "one?", NULL };
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, top[5] = { -1, -1, -1, -1, -1 };
  int nok[2][5] = { { -1, -1, -1, -1, -1 }, { -1, -1, -1, -1, -1 } }, nodef[2][5] = { { -1, -1, -1, -1, -1 }, { -1, -1, -1, -1, -1 } };
  int *calls, ncalls = an_calls_named_any(c, names, nt->count, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_int(nt, id, "node_bi", 0)) continue;
    int blk = nt_ref(nt, id, "block");
    if (blk < 0 || nt_ref(nt, id, "receiver") < 0) continue;
    if (nt_kind(nt, blk) == NK_BlockArgumentNode) {
      int ex = nt_ref(nt, blk, "expression");
      if (ex < 0 || !value_block_pass_pure(nt, ex)) continue;
      /* a read of anything but a Proc or nil keeps the block-pass: CRuby
         calls its to_proc, or raises TypeError, before the call */
      NodeKind ek = nt_kind(nt, ex);
      if (nt_is_lvar_or_ivar_read_kind(ek)) {
        TyKind et = infer_type(c, ex);
        if (et != TY_PROC && et != TY_NIL && !block_arg_converted(nt, blk)) continue;
      }
    } else if (nt_kind(nt, blk) != NK_BlockNode) continue;
    /* (a keyword hash is the value where the call plan counts it as one
       positional, these names taking no keywords: a pair, or the `**` split's
       full branch; one the run time decides keeps the block) */
    int argc = 0; const int *av = call_args(nt, id, &argc);
    if (argc != 1 || nt_kind(nt, av[0]) == NK_SplatNode ||
        (nt_kind(nt, av[0]) == NK_KeywordHashNode && cplan_hash_positionals(c, id, 1) != 1) ||
        nt_kind(nt, av[0]) == NK_BlockArgumentNode) continue;
    const char *nm = nt_str(nt, id, "name");
    int w = 0;
    while (names[w] && !sp_streq(names[w], nm)) w++;
    if (!names[w]) continue;
    if (top[w] < 0) top[w] = name_only_private_top_def(c, nm);
    if (top[w] && nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_SelfNode) continue;
    int past = top[w] && !nt_send_blind(nt, id);   /* (a send reaches the private def on any object) */
    unsigned defs = past ? NB_NO_DEFS : 0;
    if (nok[past][w] < 0) nok[past][w] = an_name_maker_free(c, nm, NB_MM | defs);
    /* (a method_missing of the program's takes the block only from a class the receiver may be that misses
       the name: where none is one, a delegator's `target.__send__(m, *args, &block)` reaching count(v), the
       value form is the builtin's all the same, which counted by the nil block and answered 0) */
    if (!nok[past][w]) {
      if (nodef[past][w] < 0) nodef[past][w] = an_name_maker_free(c, nm, defs);
      if (!nodef[past][w] || !call_block_reaches_no_method_missing(c, id)) continue;
    }
    /* an Enumerator's any?(v) and its siblings have no value-form emitter:
       the call keeps its block, and the path it took before */
    if (w > 0) {
      TyKind rt = infer_type(c, nt_ref(nt, id, "receiver"));
      if (rt == TY_ENUMERATOR || rt == TY_UNKNOWN) continue;
    }
    nt_node_set_ref(nt, id, "block", -1);
    changed = 1;
  }
  free(calls);
  return changed;
}

/* Is `t` a builtin value with no Enumerable in CRuby, no `each` to walk? (An
   IO, ARGF or a Dir includes it, a Process::Tms is a Struct, and a class
   object may extend it.) */
static int ty_lacks_enumerable(TyKind t) {
  switch (t) {
  case TY_NIL: case TY_INT: case TY_BIGINT: case TY_FLOAT: case TY_STRING:
  case TY_SYMBOL: case TY_BOOL: case TY_TIME: case TY_COMPLEX: case TY_RATIONAL:
  case TY_MATCHDATA: case TY_REGEX: case TY_EXCEPTION: case TY_PROC: case TY_CURRY:
  case TY_METHOD: case TY_FIBER: case TY_THREAD: case TY_QUEUE: case TY_MUTEX: case TY_CONDVAR:
  case TY_RANDOM: case TY_ADDRINFO: case TY_SOCKOPT: case TY_PROCESS_STATUS:
  case TY_OPENSTRUCT: case TY_TIME_RANGE: case TY_OBJ_RANGE:
    return 1;
  default:
    return 0;
  }
}

/* Is the value of node `recv` one with no Enumerable? --int-overflow=promote
   holds a Rational boxed, typed poly and marked an_rat_value: the same
   Rational, with no each. */
/* Is call id, on an explicit receiver other than self, of the name of the
   instance method of a class it sits in? */
static int enum_call_names_own_method(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int encl = c->nscope[id], recv = nt_ref(nt, id, "receiver");
  if (encl < 0 || encl >= c->nscopes || recv < 0 || nt_kind(nt, recv) == NK_SelfNode) return 0;
  const Scope *m = &c->scopes[encl];
  const char *qn = nt_str(nt, id, "orig_name") ? nt_str(nt, id, "orig_name") : nt_str(nt, id, "name");
  return !m->is_cmethod && m->class_id >= 0 && m->name && qn && sp_streq(m->name, qn);
}

static int recv_lacks_enumerable(Compiler *c, int recv) {
  TyKind t = infer_type(c, recv);
  return ty_lacks_enumerable(t) || (t == TY_POLY && an_rat_value(c, recv));
}

/* The name a call had before the pre-pass renamed it to the builtin's
   (detect to find, collect_concat to flat_map), which is the name a class of
   the program may answer with a reader or a method of its own. Written back
   when the receiver turns out to be such a class: answers 1 if it was. */
int enum_unrename(NodeTable *nt, int id) {
  const char *orig = nt_str(nt, id, "orig_name"), *nm = nt_str(nt, id, "name");
  if (!orig || !nm || sp_streq(orig, nm)) return 0;
  nt_node_set_str(nt, id, "name", orig);
  return 1;
}

/* Does a receiver of type `rt` have a real method named `name`, among the
   generic Enumerable-sourced names this file clones per call site
   (builtin_enum_name_index, consumed by desugar_builtin_enum_calls below)
   or transform_keys!/transform_values! (desugar_enum_chain_shapes's bang
   rewrite)? Both rewrites run exactly once, in a pre-pass before any
   scope exists, so they never reach a respond_to? probe
   (desugar_respond_to_probe), which is synthesized later, during the
   analyzer's fixpoint: the probe's own inferred type stays at
   bop_rows's placeholder TY_UNKNOWN row forever (K-026 cause A). Used by
   rt_probe_answer (below) to answer those probes from the same
   receiver-type test desugar_builtin_enum_calls's "ok" gate uses below,
   which is the question respond_to? actually asks -- does the TYPE have
   this method -- not whether this one analysis-only probe happens to
   have been rewritten. */
static int enum_builtin_responds(Compiler *c, int id, const char *name, TyKind rt) {
  if (!name) return 0;
  if ((sp_streq(name, "transform_keys!") || sp_streq(name, "transform_values!")) && ty_is_hash(rt)) return 1;
  if (builtin_enum_name_index(name) < 0) return 0;
  if (ty_is_array(rt) || ty_is_hash(rt) || rt == TY_RANGE || rt == TY_FLOAT_RANGE ||
      rt == TY_STR_RANGE || rt == TY_ENUMERATOR) return 1;
  if (ty_is_object(rt)) {
    int ci = ty_object_class(rt);
    return (an_class_includes_enumerable(c, ci) || comp_ary_root(c, ci) >= 0) &&
           comp_enum_answers_first(c, id, ci, name);
  }
  return 0;
}

/* The answer a respond_to? with a literal method name gets from its `recv.<qm>` probes (desugar_respond_to_probe): a
   recognized method infers a concrete type, an unrecognized one stays UNKNOWN, and a probe the per-call-site rewrite
   never reached is asked the receiver-type question that rewrite's gate would have (enum_builtin_responds). Reading the
   settled types is side-effect free (unlike emitting, which mutates g_pre/g_tmp), so the codegen fold reads this
   inside a live fold. Returns 0 when no probe was synthesized (a non-literal method name). */
int rt_probe_answer(Compiler *c, int id, int *yes) {
  int pn = 0; const int *probes = nt_arr(c->nt, id, "rt_probes", &pn);
  if (!probes || pn <= 0) return 0;
  *yes = 0;
  for (int p = 0; p < pn; p++) {
    int precv = nt_ref(c->nt, probes[p], "receiver");
    if (comp_ntype(c, probes[p]) != TY_UNKNOWN ||
        (precv >= 0 && enum_builtin_responds(c, probes[p], nt_str(c->nt, probes[p], "name"), infer_type(c, precv)))) {
      *yes = 1;
      break;
    }
  }
  return 1;
}

/* Does the program give Enumerator a with_object of its own (a reopening
   of Enumerator, or a module it prepends or includes: a def, an alias, a
   define_method, an attr_reader, or an alias of a builtin method such as
   `alias with_object with_index`)? CRuby calls that one, which the
   each_with_object walk a with_object call is rewritten onto would pass
   by. Such a call is refused, once per call. (An attr_writer defines
   `with_object=`, which leaves with_object the builtin's.) */
int enumerator_own_with_object(Compiler *c, int id) {
  int ci = comp_core_class(c, CORE_ENUMERATOR);
  if (ci < 0) return 0;
  const char *rn = comp_resolve_alias(c, ci, "with_object");
  if (!call_answers(c, -1, ci, "with_object", 0, NULL) &&
      (!rn || sp_streq(rn, "with_object"))) return 0;
  if (!nt_int(c->nt, id, "wo_refused", 0)) {
    nt_node_set_int((NodeTable *)c->nt, id, "wo_refused", 1);
    unsupported_feature_collect(c, id, "Enumerator#with_object of the program's own (an Enumerator reopening, "
                                       "or a module it prepends or includes) is not supported");
  }
  return 1;
}

/* Is block blk the parser's `&:m`: `{ |_spx| _spx.m }`, its one required
   parameter `_spx` and its body one call of `m` on that parameter, with no
   arguments and no block (a block the program writes in that shape is the
   same block)? A desugar that met it already marks it (sym_proc). */
int enum_sym_proc_block(const NodeTable *nt, int blk) {
  if (nt_str(nt, blk, "sym_proc")) return 1;
  int bp = nt_ref(nt, blk, "parameters");
  int ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
  int rn = 0; const int *reqs = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  const char *pn = rn == 1 && nt_str(nt, reqs[0], "name") ? nt_wname(nt, reqs[0]) : NULL;
  if (!pn || !sp_streq(pn, "_spx")) return 0;
  int on = 0, kn = 0; nt_arr(nt, ps, "optionals", &on); nt_arr(nt, ps, "keywords", &kn);
  if (on || kn || nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "block") >= 0) return 0;
  int body = nt_ref(nt, blk, "body");
  int bn = 0; const int *bs = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn != 1 || nt_kind(nt, bs[0]) != NK_CallNode) return 0;
  int call = bs[0], r = nt_ref(nt, call, "receiver");
  const char *rn2 = r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode ? nt_wname(nt, r) : NULL;
  return rn2 && sp_streq(rn2, "_spx") && nt_ref(nt, call, "arguments") < 0 && nt_ref(nt, call, "block") < 0;
}
/* Does Struct have an Enumerable name of its own (CRuby 4.0's
   Struct.instance_methods(false) & Enumerable.instance_methods)? */
int enum_struct_owns(const char *nm) {
  return nm && (sp_streq(nm, "to_a") || sp_streq(nm, "to_h") || sp_streq(nm, "select") || sp_streq(nm, "filter"));
}
/* May the Enumerator recv have been made from an object of a program class
   with Enumerable: is it a call on one, or a value of another kind in a
   program that has such a class? */
static int enum_source_may_be_object(Compiler *c, int recv) {
  int src = nt_kind(c->nt, recv) == NK_CallNode ? nt_ref(c->nt, recv, "receiver") : -1;
  /* (through the element Array the analysis reads it by) */
  while (src >= 0 && nt_kind(c->nt, src) == NK_CallNode && nt_str(c->nt, src, "name") &&
         strncmp(nt_str(c->nt, src, "name"), "__enum_to_a", 11) == 0)
    src = nt_ref(c->nt, src, "receiver");
  TyKind st = src >= 0 ? infer_type(c, src) : TY_UNKNOWN;
  if (ty_is_array(st) || ty_is_hash(st) || st == TY_RANGE) return 0;
  if (ty_is_object(st)) return 1;
  for (int k = 0; k < c->nclasses; k++)
    if (!c->classes[k].is_native_class && !comp_class_is_module(c, &c->classes[k]) && !c->classes[k].is_struct &&
        comp_enum_behind(c, k)) return 1;
  return 0;
}
/* Does the receiver of call id, of type rt, have a method nm of its own
   class (enum_class_owns)? A receiver the analysis made (`to_a` or
   `__enum_to_a` over a Hash, a Range or a class with #each) is no Array of
   the program's. */
static int enum_recv_class_owns(Compiler *c, int id, TyKind rt, const char *nm) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0) return 0;
  if (nt_kind(nt, recv) == NK_CallNode) {
    const char *rn = nt_str(nt, recv, "name");
    if (nt_int(nt, recv, "made_to_a", 0) || nt_str(nt, recv, "enum_recv") || nt_str(nt, recv, "enum_each_wrap") ||
        (rn && strncmp(rn, "__enum_to_a", 11) == 0)) {
      /* (the member Array of a Struct: the Struct's own select answers) */
      int sr = nt_ref(nt, recv, "receiver");
      TyKind st = sr >= 0 ? infer_type(c, sr) : TY_UNKNOWN;
      int sc = ty_is_object(st) ? ty_object_class(st) : -1;
      return sc >= 0 && sc < c->nclasses && c->classes[sc].is_struct && enum_struct_owns(nm);
    }
  }
  /* (an Enumerator's size asks a program class it was made from for its size, a reopening's there) */
  if (rt == TY_ENUMERATOR && sp_streq(nm, "size")) return !enum_source_may_be_object(c, recv);
  const char *cls = NULL;
  if (ty_is_array(rt) || ty_is_obj_array(rt)) cls = "Array";
  else if (ty_is_object(rt) && comp_ary_root(c, ty_object_class(rt)) >= 0)
    cls = comp_ary_is_hash(c, ty_object_class(rt)) ? "Hash" : "Array";
  /* a Struct's own select or to_a */
  else if (ty_is_object(rt) && ty_object_class(rt) >= 0 && ty_object_class(rt) < c->nclasses &&
           c->classes[ty_object_class(rt)].is_struct)
    return enum_struct_owns(nm);
  else if (ty_is_hash(rt)) cls = "Hash";
  else if (rt == TY_RANGE || rt == TY_FLOAT_RANGE || rt == TY_STR_RANGE || rt == TY_TIME_RANGE || rt == TY_OBJ_RANGE) cls = "Range";
  else if (rt == TY_ENUMERATOR) cls = "Enumerator";
  /* (Range's to_a takes no argument, and passes a call with none on to Enumerable's) */
  if (cls && sp_streq(cls, "Range") && (sp_streq(nm, "to_a") || sp_streq(nm, "entries"))) {
    int ac = 0;
    (void)nt_call_args(nt, id, &ac);
    if (ac > 0) return 1;
  }
  /* (Range's count passes one with an argument, or over a bounded Range of
     other values than Integers, on to Enumerable's) */
  if (cls && sp_streq(cls, "Range") && sp_streq(nm, "count")) {
    int ac = 0; (void)nt_call_args(nt, id, &ac);
    int lit = nt_paren_single(nt, recv);
    if (ac > 0 || ((rt == TY_FLOAT_RANGE || rt == TY_STR_RANGE) && nt_kind(nt, lit) == NK_RangeNode && nt_ref(nt, lit, "left") >= 0 &&
                   nt_ref(nt, lit, "right") >= 0)) return 0;
  }
  return enum_class_owns(cls, nm, nt_ref(nt, id, "block") >= 0);
}

/* Is call id on an object, of type rt, of a Hash or Array subclass (its #each its own or not), and served by the copy of
   a reopened Enumerable's method: does neither the class nor the builtin have the name itself? */
int an_enum_reopen_takes_sub(Compiler *c, int id, TyKind rt, const char *nm) {
  const NodeTable *nt = c->nt;
  int copy = (int)nt_int(nt, id, "enum_copy", -1), ci = ty_is_object(rt) ? ty_object_class(rt) : -1;
  const char *on = nt_str(nt, id, "orig_name") ? nt_str(nt, id, "orig_name") : nm;
  return ci >= 0 && copy >= 0 && copy < nt->count && nt_pass_flag(nt, copy, NT_PF_ENUM_PROG_DEF) && !cplan_builtin_call(c, id) &&
         comp_ary_root(c, ci) >= 0 && comp_enum_answers_first(c, id, ci, on) && !enum_recv_class_owns(c, id, rt, on);
}

/* Object, Kernel or BasicObject, which stand behind Enumerable */
static int enum_root_class(const ClassInfo *ci) {
  return ci->name && ci->enclosing_class < 0 &&
         (sp_streq(ci->name, "Object") || sp_streq(ci->name, "Kernel") || sp_streq(ci->name, "BasicObject"));
}
/* Has call id a copy of a reopened Enumerable's method, whose reopening has
   run by the time the call does (desugar_builtins)? An inject or a reduce
   whose method calls super (2) is left to the fold, whose forms no super
   has. */
int an_enum_reopen_ran(Compiler *c, int id) {
  int ran = nt_int(c->nt, id, "enum_reopen_ran", 0);
  if (ran == 2 && is_reduce_alias(nt_str(c->nt, id, "name"))) return 0;
  if (ran && nt_name_is(c->nt, id, SYM_EACH)) return 0;   /* (a window's call the analysis made the each of its Enumerator) */
  int copy = ran ? (int)nt_int(c->nt, id, "enum_copy", -1) : -1;
  return copy >= 0 && copy < c->nt->count && !cplan_builtin_call(c, id);
}
/* Does such a call, on a receiver of type rt, run that method: has the
   receiver's class no nm of its own? */
int an_enum_reopen_serves(Compiler *c, int id, TyKind rt, const char *nm) {
  const NodeTable *nt = c->nt;
  return rt != TY_POLY && rt != TY_UNKNOWN && an_enum_reopen_ran(c, id) &&
         !enum_recv_class_owns(c, id, rt, nt_str(nt, id, "orig_name") ? nt_str(nt, id, "orig_name") : nm);
}
/* The copy of the reopening's method such a call runs, or -1 */
int an_enum_reopen_copy(Compiler *c, int id, TyKind rt, const char *nm) {
  return an_enum_reopen_serves(c, id, rt, nm) ? (int)nt_int(c->nt, id, "enum_copy", -1) : -1;
}
/* ...or does a boxed receiver, a call without a block of a name whose
   blockless form the builtins' definition does not serve (of a method with
   no super, which a copy on a boxed receiver has no route for)? */
static int enum_reopen_boxed(Compiler *c, int id, TyKind rt, const char *nm) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block"), sym = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  /* (`reduce(&:-)` is written as a block for it: enum_op_sym_block) */
  if (blk >= 0 && !(is_reduce_alias(nm) && sym >= 0 && nt_kind(nt, sym) == NK_SymbolNode)) return 0;
  return rt == TY_POLY && !nt_safe_nav(nt, id) && nt_int(nt, id, "enum_reopen_ran", 0) == 1 &&
         (sp_streq(nm, "count") || sp_streq(nm, "cycle") || sp_streq(nm, "find_index") || sp_streq(nm, "each_with_index") ||
          is_quantifier(nm) || is_reduce_alias(nm)) && an_enum_reopen_ran(c, id);
}

/* Does module or class ci include module k, at any depth? */
static int enum_includes(const Compiler *c, int ci, int k, int depth) {
  for (int i = 0; depth < 16 && i < c->classes[ci].nincluded_mods; i++) {
    int m = c->classes[ci].included_mods[i];
    if (m >= 0 && m < c->nclasses && (m == k || enum_includes(c, m, k, depth + 1))) return 1;
  }
  return 0;
}
/* ...or a module one of the three includes, which stands behind Enumerable with it */
static int enum_behind_root(Compiler *c, int k) {
  if (enum_root_class(&c->classes[k])) return 1;
  if (!comp_class_is_module(c, &c->classes[k])) return 0;
  for (int r = 0; r < c->nclasses; r++)
    if (enum_root_class(&c->classes[r]) && enum_includes(c, r, k, 0)) return 1;
  return 0;
}

typedef struct {
  int built;
  int nscopes;
  int total;
  int *scope_off;
  unsigned char *bad;
  int *whead;
  int *wval;
  int *wnext;
  int nwrites;
  unsigned char *state[2];
} EnumDefKindCache;

static void enum_dk_free(EnumDefKindCache *dk) {
  free(dk->scope_off);
  free(dk->bad);
  free(dk->whead);
  free(dk->wval);
  free(dk->wnext);
  free(dk->state[0]);
  free(dk->state[1]);
  memset(dk, 0, sizeof(*dk));
}

static int enum_dk_slot(const EnumDefKindCache *dk, Scope *sc, const char *name) {
  if (!dk || !sc || !name || sc->idx < 0 || sc->idx >= dk->nscopes) return -1;
  const LocalVar *lv = scope_local(sc, name);
  if (!lv || lv < sc->locals || lv >= sc->locals + sc->nlocals) return -1;
  if (lv->is_param || lv->is_block_param || lv->is_cell || lv->owner != sc->idx) return -1;
  int slot = dk->scope_off[sc->idx] + (int)(lv - sc->locals);
  return slot < dk->scope_off[sc->idx + 1] ? slot : -1;
}

static int enum_dk_build(Compiler *c, EnumDefKindCache *dk) {
  if (!dk) return 0;
  if (dk->built) return dk->scope_off != NULL;
  dk->built = 1;
  const NodeTable *nt = c->nt;
  int ns = c->nscopes;
  dk->nscopes = ns;
  dk->scope_off = (int *)malloc(sizeof(int) * (size_t)(ns + 1));
  if (!dk->scope_off) return 0;
  int tot = 0;
  for (int s = 0; s < ns; s++) {
    dk->scope_off[s] = tot;
    tot += c->scopes[s].nlocals;
  }
  dk->scope_off[ns] = tot;
  dk->total = tot;
  if (tot == 0) return 1;
  dk->bad = (unsigned char *)calloc((size_t)tot, 1);
  dk->whead = (int *)malloc(sizeof(int) * (size_t)tot);
  dk->state[0] = (unsigned char *)calloc((size_t)tot, 1);
  dk->state[1] = (unsigned char *)calloc((size_t)tot, 1);
  if (!dk->bad || !dk->whead || !dk->state[0] || !dk->state[1]) {
    enum_dk_free(dk);
    dk->built = 1;
    return 0;
  }
  for (int i = 0; i < tot; i++) dk->whead[i] = -1;
  for (int s = 0; s < ns; s++) {
    Scope *sc = &c->scopes[s];
    int base = dk->scope_off[s];
    for (int i = 0; i < sc->nlocals; i++)
      if (sc->locals[i].is_block_param) dk->bad[base + i] = 1;
    for (int i = 0; i < sc->nparams; i++) {
      int sl = enum_dk_slot(dk, sc, sc->pnames[i]);
      if (sl >= 0) dk->bad[sl] = 1;
    }
    if (sc->env_host > 0 && sc->env_host <= ns) {
      Scope *host = &c->scopes[sc->env_host - 1];
      for (int i = 0; i < sc->nenv_names; i++) {
        LocalVar *lv = scope_local(host, sc->env_names[i]);
        if (!lv || lv->owner < 0 || lv->owner >= ns) continue;
        Scope *own = &c->scopes[lv->owner];
        if (lv >= own->locals && lv < own->locals + own->nlocals)
          dk->bad[dk->scope_off[lv->owner] + (int)(lv - own->locals)] = 1;
      }
    }
  }
  static const NodeKind other_writes[] = {
    NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode,
    NK_LocalVariableOperatorWriteNode, NK_LocalVariableTargetNode
  };
  for (int q = 0; q < 4; q++) {
    NT_FOREACH_KIND(nt, other_writes[q], w) {
      int sl = enum_dk_slot(dk, (Scope *)comp_scope_of(c, w), nt_str(nt, w, "name"));
      if (sl >= 0) dk->bad[sl] = 1;
    }
  }
  int nw = 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    if (enum_dk_slot(dk, (Scope *)comp_scope_of(c, w), nt_str(nt, w, "name")) >= 0) nw++;
  }
  dk->nwrites = nw;
  if (nw > 0) {
    dk->wval = (int *)malloc(sizeof(int) * (size_t)nw);
    dk->wnext = (int *)malloc(sizeof(int) * (size_t)nw);
    if (!dk->wval || !dk->wnext) {
      enum_dk_free(dk);
      dk->built = 1;
      return 0;
    }
    int wi = 0;
    NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
      int sl = enum_dk_slot(dk, (Scope *)comp_scope_of(c, w), nt_str(nt, w, "name"));
      if (sl < 0) continue;
      dk->wval[wi] = nt_ref(nt, w, "value");
      dk->wnext[wi] = dk->whead[sl];
      dk->whead[sl] = wi++;
    }
  }
  return 1;
}

static int enum_alias_recv_owns(Compiler *c, EnumDefKindCache *dk, int id, TyKind rt, int cn, const char *nm);

/* Does the program's reopen of builtin core id cn alias call id's name
   (directly or through an alias chain on cn) to a method the reopen defines
   or to a builtin method the receiver owns ahead of Enumerable? */
static int enum_reopen_alias_owns(Compiler *c, EnumDefKindCache *dk, int id, TyKind rt, int cn) {
  const char *name = nt_str(c->nt, id, "orig_name") ? nt_str(c->nt, id, "orig_name") : nt_str(c->nt, id, "name");
  int aci = comp_core_class(c, cn);
  if (!name || aci < 0) return 0;
  const ClassInfo *ci = &c->classes[aci];
  const char *cur = name;
  int limit = ci->naliases;
  for (int hops = 0; cur && hops < 16; hops++) {
    int ai = -1;
    for (int i = limit - 1; i >= 0; i--)
      if (!ci->alias_sg[i] && sp_streq(ci->alias_new[i], cur)) { ai = i; break; }
    if (ai < 0) return 0;
    limit = ai;
    cur = ci->alias_old[ai];
    if (ci->alias_builtin && ci->alias_builtin[ai]) return cur && enum_alias_recv_owns(c, dk, id, rt, cn, cur);
    if (cur && an_reopen_owner_named(c, id, cn, cur) >= 0) return 1;
  }
  return 0;
}

static int enum_recv_is_definite_lit(const NodeTable *nt, int node, int cn) {
  NodeKind k = nt_kind(nt, node);
  if (cn == CORE_ARRAY && k == NK_ArrayNode) return 1;
  if (cn == CORE_RANGE && k == NK_RangeNode) return 1;
  if (k == NK_CallNode && nt_name_is(nt, node, SYM_NEW)) {
    int cr = nt_ref(nt, node, "receiver");
    if (cr >= 0 && nt_kind(nt, cr) == NK_ConstantReadNode) {
      const char *rn = nt_str(nt, cr, "name");
      if (cn == CORE_ARRAY && rn && sp_streq(rn, "Array")) return 1;
      if (cn == CORE_RANGE && rn && sp_streq(rn, "Range")) return 1;
    }
  }
  return 0;
}

/* Iterative 3-state DFS (0 unvisited, 1 visiting, 2 false, 3 true) over
   local-variable assignment edges; cycles stay conservative (false). */
static int enum_dk_eval_slot(Compiler *c, EnumDefKindCache *dk, int start_slot, int cn) {
  const NodeTable *nt = c->nt;
  unsigned char *st = dk->state[cn == CORE_ARRAY ? 0 : 1];
  if (st[start_slot] >= 2) return st[start_slot] == 3;
  if (dk->bad[start_slot] || dk->whead[start_slot] < 0) { st[start_slot] = 2; return 0; }
  int cap = 32, sp = 0;
  int *s_slot = (int *)malloc(sizeof(int) * (size_t)cap);
  int *s_edge = (int *)malloc(sizeof(int) * (size_t)cap);
  if (!s_slot || !s_edge) { free(s_slot); free(s_edge); return 0; }
  st[start_slot] = 1;
  s_slot[sp] = start_slot;
  s_edge[sp] = dk->whead[start_slot];
  sp++;
  while (sp > 0) {
    int cur = s_slot[sp - 1];
    int e = s_edge[sp - 1];
    if (e < 0) {
      st[cur] = 3;
      sp--;
      continue;
    }
    s_edge[sp - 1] = dk->wnext[e];
    int vnode = nt_paren_single(nt, dk->wval[e]);
    if (vnode >= 0 && enum_recv_is_definite_lit(nt, vnode, cn)) continue;
    int fail = 1;
    if (vnode >= 0 && nt_kind(nt, vnode) == NK_LocalVariableReadNode) {
      int nsl = enum_dk_slot(dk, (Scope *)comp_scope_of(c, vnode), nt_str(nt, vnode, "name"));
      if (nsl >= 0) {
        if (st[nsl] == 3) {
          fail = 0;
        } else if (st[nsl] == 0 && !dk->bad[nsl] && dk->whead[nsl] >= 0) {
          if (sp == cap) {
            int ncap = cap * 2;
            int *ns1 = (int *)realloc(s_slot, sizeof(int) * (size_t)ncap);
            if (!ns1) {
              while (sp > 0) st[s_slot[--sp]] = 2;
              free(s_slot);
              free(s_edge);
              return 0;
            }
            s_slot = ns1;
            int *ns2 = (int *)realloc(s_edge, sizeof(int) * (size_t)ncap);
            if (!ns2) {
              while (sp > 0) st[s_slot[--sp]] = 2;
              free(s_slot);
              free(s_edge);
              return 0;
            }
            s_edge = ns2;
            cap = ncap;
          }
          st[nsl] = 1;
          s_slot[sp] = nsl;
          s_edge[sp] = dk->whead[nsl];
          sp++;
          fail = 0;
        } else if (st[nsl] == 0) {
          st[nsl] = 2;
        }
      }
    }
    if (fail) {
      while (sp > 0) st[s_slot[--sp]] = 2;
      break;
    }
  }
  free(s_slot);
  free(s_edge);
  return st[start_slot] == 3;
}

/* Is recv guaranteed to evaluate to a real Array (cn == CORE_ARRAY) or Range
   (cn == CORE_RANGE) at run time, as opposed to an Enumerator such as
   `(1.0..3.0).step(1.0)` or `3.times` that the analysis types as one? */
static int enum_recv_is_definite_kind(Compiler *c, EnumDefKindCache *dk, int recv, int cn) {
  const NodeTable *nt = c->nt;
  int node = nt_paren_single(nt, recv);
  if (node < 0) return 0;
  if (enum_recv_is_definite_lit(nt, node, cn)) return 1;
  if (nt_kind(nt, node) != NK_LocalVariableReadNode) return 0;
  if (!enum_dk_build(c, dk)) return 0;
  int sl = enum_dk_slot(dk, (Scope *)comp_scope_of(c, node), nt_str(nt, node, "name"));
  return sl >= 0 ? enum_dk_eval_slot(c, dk, sl, cn) : 0;
}

/* Does call id's builtin receiver own method nm ahead of Enumerable?
   `size` is owned by Array, Hash, Range and Enumerator alike. Hash and
   Enumerator types are unambiguous; Array and Range receivers check for a
   literal, constructor, or local bound from those forms. */
static int enum_alias_recv_owns(Compiler *c, EnumDefKindCache *dk, int id, TyKind rt, int cn, const char *nm) {
  const NodeTable *nt = c->nt;
  if (!nm) return 0;
  if (sp_streq(nm, "size")) return 1;
  int has_blk = nt_ref(nt, id, "block") >= 0;
  if (cn == CORE_HASH) return enum_class_owns("Hash", nm, has_blk);
  if (cn == CORE_ENUMERATOR) return enum_class_owns("Enumerator", nm, has_blk);
  int recv = nt_ref(nt, id, "receiver");
  if (cn == CORE_ARRAY) {
    if (!enum_class_owns("Array", nm, has_blk)) return 0;
    if (rt == TY_POLY || enum_class_owns("Enumerator", nm, has_blk)) return 1;
    return enum_recv_is_definite_kind(c, dk, recv, CORE_ARRAY);
  }
  if (cn == CORE_RANGE) {
    if (!enum_class_owns("Range", nm, has_blk)) return 0;
    if (rt == TY_POLY) return 1;
    if (sp_streq(nm, "count")) {
      int ac = 0;
      (void)nt_call_args(nt, id, &ac);
      if (ac > 0 || rt != TY_RANGE) return 0;
    }
    if (sp_streq(nm, "max") && rt != TY_RANGE) return 0;
    if (sp_streq(nm, "reverse_each") && (rt != TY_RANGE || range_may_end_float(c, recv))) return 0;
    if ((sp_streq(nm, "include?") || sp_streq(nm, "member?")) &&
        rt != TY_RANGE && rt != TY_FLOAT_RANGE) return 0;
    return enum_recv_is_definite_kind(c, dk, recv, CORE_RANGE);
  }
  return 0;
}

/* A call, on an Array, a Hash, a Range or an Enumerator, of a name a
   `module Enumerable` body aliases with no def to copy (enum_alias_bare)
   is refused: the receiver has no method of the name, and CRuby runs the
   aliased one. A name the receiver's reopen, a def of the reopened
   Enumerable, or the receiver's own builtin method supplies is allowed. */
static void enum_alias_bare_refuse(Compiler *c, EnumDefKindCache *dk) {
  AnDesugarCaches *ad = ad_caches(c);
  NodeTable *nt = (NodeTable *)c->nt;
  for (int k = 0; k < ad->enum_alias_bare.n; k++) {
    const char *nm = ad->enum_alias_bare.s[k];
    if (an_enum_prog_method(c, nm)) continue;
    for (int id = an_calls_named_first(c, nm); id >= 0; id = an_calls_named_next(id)) {
      int recv = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "receiver") : -1;
      if (recv < 0 || nt_int(nt, id, "enum_alias_refused", 0) || nt_pass_flag(nt, id, NT_PF_RT_PROBE) ||
          nt_pass_flag(nt, id, NT_PF_BUILTIN_ONLY)) continue;
      TyKind rt = infer_type(c, recv);
      int cn = ty_is_array(rt) ? CORE_ARRAY : ty_is_hash(rt) ? CORE_HASH :
               (rt == TY_RANGE || rt == TY_FLOAT_RANGE || rt == TY_STR_RANGE || rt == TY_TIME_RANGE || rt == TY_OBJ_RANGE) ? CORE_RANGE :
               rt == TY_ENUMERATOR ? CORE_ENUMERATOR : -1;
      const char *written = nt_str(nt, id, "orig_name");
      if (cn < 0 || an_reopen_owner(c, id, cn) >= 0 || enum_reopen_alias_owns(c, dk, id, rt, cn) ||
          enum_alias_recv_owns(c, dk, id, rt, cn, written ? written : nm)) continue;
      nt_node_set_int(nt, id, "enum_alias_refused", 1);
      unsupported_feature_collect(c, id, "an alias in a reopened Enumerable of a method the same body does not define, "
                                         "called on an Array, a Hash, a Range or an Enumerator, is not supported");
    }
  }
}

/* builtins/enumerable.rb's copies that check an argument with __no_false,
   which a Range of the program's objects does not answer (cycle's copy
   does too, but a Range of objects never reaches it: its emitter walks one) */
static int enum_copy_checks_arg(const char *name, int blk) {
  if (sp_streq(name, "tally")) return 1;
  return blk && (sp_streq(name, "min_by") || sp_streq(name, "max_by"));
}

/* Sends a call of an Enumerable method that builtins/enumerable.rb defines
   to that definition's copy for the call (enum_copy), which walks the
   receiver's each: an Array, a Hash, a Range, an Enumerator, a program
   class with Enumerable behind it, or a boxed value, whose call first
   tests for the classes that answer the name themselves (and for an
   OpenStruct, which reads its member). Answers whether it rewrote one. */
/* Is class k's method of qn the shipped Gem::Specification's (builtins/gem.rb), which hands the call to `all`, the
   shipped one too: an empty registry, that runs no block? */
static int class_walks_empty_gem_registry(Compiler *c, int k, const char *qn) {
  const char *const nm[] = { qn, "all" };
  for (int i = 0; i < 2; i++) {
    int mi = comp_name_responder(c, k, nm[i], CT_CMETHOD);
    const Scope *s = mi >= 0 ? &c->scopes[mi] : NULL;
    if (!s || !s->is_cmethod || s->class_id < 0 || !sp_streq(c->classes[s->class_id].name, "Specification") ||
        s->def_node < 0 || !nt_int(c->nt, s->def_node, "node_bi", 0)) return 0;
  }
  return 1;
}
/* May a class or module value answer qn with no class method of the name: a method_missing of a class's own, or a
   method that every class or module has as an object? */
static int class_value_answers_otherwise(Compiler *c, int id, const char *qn) {
  static const int roots[] = { CORE_CLASS_REOPEN, CORE_OBJECT };
  for (size_t i = 0; i < sizeof roots / sizeof roots[0]; i++) {
    int k = comp_core_class(c, roots[i]);
    if (k >= 0 && (call_target(c, id, k, qn, CT_METHODS, NULL) >= 0 ||
                   call_target(c, id, k, METHOD_MISSING_NAME, CT_METHODS, NULL) >= 0)) return 1;
  }
  int m = module_reopen_class(c);
  if (m >= 0 && call_target(c, id, m, qn, CT_METHODS, NULL) >= 0) return 1;
  for (int k = 0; k < c->nclasses; k++)
    if (call_target(c, id, k, METHOD_MISSING_NAME, CT_CMETHOD, NULL) >= 0) return 1;
  return 0;
}
/* Can boxed receiver `id`'s call of `qn` reach a class method of the
   program: is there a class with one of the name in its chain whose Class
   value the receiver may hold (poly_cls_value_reaches)? 2: only ones that
   run no block (class_walks_empty_gem_registry). */
int poly_recv_cmethod_answers(Compiler *c, int id, const char *qn) {
  if (!qn) return 0;
  int gem = 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].is_native_class) continue;
    if (comp_name_responder(c, k, qn, CT_CMETHOD) < 0 || !poly_cls_value_reaches(c, id, k)) continue;
    if (!class_walks_empty_gem_registry(c, k, qn)) return 1;
    gem = 1;
  }
  return gem ? class_value_answers_otherwise(c, id, qn) ? 1 : 2 : 0;
}

/* The classes that may take an arm of their own at a boxed receiver's call of
   qn with `an` arguments (the arm loop of desugar_builtin_enum_calls_held):
   the ones whose tables answer qn, as a method, a binding or a reader, and
   the ones whose #each or #to_a the copy would walk where they may have no
   Enumerable (class_lacks_enumerable). A class with neither is not listed:
   the loop adds those the receiver's facts hold. The tables are read with no call, so
   a class the call's own point, pin or visibility rules out is listed too:
   the loop asks each listed class as before. Kept per name for one run of
   the pass, which changes no class, reader or method scope; asked at each
   call instead, every class answered the same for every call. */
typedef struct { char *qn; int an, n, *k; } EnumArmClasses;
typedef struct { EnumArmClasses *e; int n, cap; } EnumArmMemo;
static const EnumArmClasses *enum_arm_classes(Compiler *c, EnumArmMemo *m, const char *qn, int an) {
  for (int i = 0; i < m->n; i++)
    if (m->e[i].an == an && sp_streq(m->e[i].qn, qn)) return &m->e[i];
  SP_VEC_ENSURE(m->e, m->cap, m->n + 1, 8);
  EnumArmClasses *e = &m->e[m->n++];
  int cap = 0;
  *e = (EnumArmClasses){ .qn = sp_xstrdup(qn), .an = an };
  mtab_enter(c);   /* (a candidate scan: the loop asks the call's own point) */
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].is_native_class || is_enumerable_module_name(c->classes[k].name)) continue;
    /* (a call asked on Object may find a top-level def its tables do not hold) */
    if (k != comp_core_class(c, CORE_OBJECT) && !comp_poly_arm_defines_n(c, k, qn, an) &&
        !(an == 0 && comp_reader_in_chain(c, k, qn, NULL)) &&
        ((comp_method_in_chain(c, k, "each", NULL) < 0 && comp_method_in_chain(c, k, "to_a", NULL) < 0) ||
         comp_enum_behind(c, k))) continue;
    SP_VEC_ENSURE(e->k, cap, e->n + 1, 8);
    e->k[e->n++] = k;
  }
  mtab_leave(c);
  return e;
}
/* Is node n an Enumerator with an index, whose each yields two values? */
static int enum_with_index(const NodeTable *nt, int n) {
  int ac = 0;
  while (nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "block") < 0 && nt_name_is(nt, n, SYM_EACH) && !(nt_call_args(nt, n, &ac), ac))
    n = nt_ref(nt, n, "receiver");
  return nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "block") < 0 &&
         str_in(nt_str(nt, n, "name"), (const char *const[]){ "each_with_index", "with_index", NULL });
}
/* Under node n of a method whose block is blk (NULL for none): is each call of the block handed two values? pairs: the
   receiver, which the local self holds, if its each yields two (a map of it hands them on), or NULL */
static int enum_yields_two(const NodeTable *nt, int n, const char *blk, const char *pairs) {
  if (n < 0) return 1;
  NodeKind k = nt_kind(nt, n);
  int ba = k == NK_CallNode ? nt_ref(nt, n, "block") : -1;
  if (pairs && ba >= 0 && nt_kind(nt, ba) == NK_BlockArgumentNode &&
      str_in(nt_str(nt, n, "name"), (const char *const[]){ "map", "collect", "flat_map", "collect_concat", NULL })) {
    int own = nt_ref(nt, n, "receiver"), e = nt_ref(nt, ba, "expression");
    if (own >= 0 && nt_kind(nt, own) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, own, "name"), pairs) &&
        (e < 0 || (blk && nt_kind(nt, e) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, e, "name"), blk)))) return 1;
  }
  int rv = k == NK_CallNode ? nt_ref(nt, n, "receiver") : -1;
  int on_blk = rv >= 0 && blk && nt_kind(nt, rv) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, rv, "name"), blk) &&
               (nt_name_is(nt, n, SYM_CALL) || nt_name_is(nt, n, SYM_YIELD));
  if (k == NK_YieldNode || on_blk) {
    int an = nt_ref(nt, n, "arguments"), ac = 0;
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
    if (ac != 2 || nt_is_nonpos_arg_kind(nt_kind(nt, av[0])) || nt_is_nonpos_arg_kind(nt_kind(nt, av[1]))) return 0;
    return enum_yields_two(nt, an, blk, pairs);
  }
  if (k == NK_LocalVariableReadNode && blk && sp_streq(nt_str(nt, n, "name"), blk)) return 0;
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); ) if (!enum_yields_two(nt, ch, blk, pairs)) return 0;
  return 1;
}
/* v.size <op> n */
static int ast_size_cmp(NodeTable *nt, const char *v, const char *op, int n) {
  int a = ast_int(nt, n);
  return ast_call(nt, ast_call(nt, ast_lvar_read(nt, v), "size", -1), op, ast_args(nt, &a, 1));
}
/* `raise ArgumentError, msg` where cond holds */
static int ast_arg_error_if(NodeTable *nt, int cond, int msg) {
  int av[2] = { ast_const_read(nt, "ArgumentError"), msg };
  int st = ast_call(nt, -1, "raise", ast_args(nt, av, 2)), ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, ifn, "predicate", cond);
  nt_node_set_ref(nt, ifn, "statements", ast_stmts(nt, &st, 1));
  return ifn;
}
/* `x.inject(&:+)` of the program's own method def -> `x.inject { |a, b| a + b }`, or, where def may hand its block
   another number of values, `{ |*v| ...; v[0] + v[1] }` behind the operator's argument count: the parser leaves an operator's Symbol for the builtin's
   fold to read */
static int enum_op_sym_block(Compiler *c, int id, int def) {
  static const char *const unary[] = { "+@", "-@", "~", "!", NULL };
  NodeTable *nt = (NodeTable *)c->nt;
  int ba = nt_ref(nt, id, "block"), ex = ba >= 0 && nt_kind(nt, ba) == NK_BlockArgumentNode ? nt_ref(nt, ba, "expression") : -1;
  const char *op = ex >= 0 && nt_kind(nt, ex) == NK_SymbolNode ? nt_str(nt, ex, "value") : NULL;
  if (!op) return 0;
  int un = 0, base = nt->count;
  for (int i = 0; unary[i] && !un; i++) un = sp_streq(op, unary[i]);
  char on[16], pn[2][64];
  snprintf(on, sizeof on, "%s", op);
  int req[2], n = un ? 1 : 2;
  for (int i = 0; i < n; i++) {
    snprintf(pn[i], sizeof pn[i], "__eop_%d_%s", i, comp_node_tag(c, id));
    req[i] = nt_new_node(nt, "RequiredParameterNode");
    nt_node_set_str(nt, req[i], "name", pn[i]);
  }
  int ps = nt_new_node(nt, "ParametersNode"), bp = nt_new_node(nt, "BlockParametersNode"), bl = nt_new_node(nt, "BlockNode");
  nt_node_set_arr(nt, ps, "requireds", req, n);
  nt_node_set_ref(nt, bp, "parameters", ps);
  int dp = nt_ref(nt, def, "parameters"), db = dp >= 0 ? nt_ref(nt, dp, "block") : -1;
  int body[3], nb = 0, first, arg;
  int rq = 0;
  const int *rs = dp >= 0 ? nt_arr(nt, dp, "requireds", &rq) : NULL;
  const char *pairs = rq > 0 && enum_with_index(nt, nt_ref(nt, id, "receiver")) ? nt_str(nt, rs[0], "name") : NULL;
  if (!un && !enum_yields_two(nt, nt_ref(nt, def, "body"), db >= 0 ? nt_str(nt, db, "name") : NULL, pairs)) {
    int rest = nt_new_node(nt, "RestParameterNode"), i0 = ast_int(nt, 0), i1 = ast_int(nt, 1), to = ast_str(nt, ", expected 1)");
    nt_node_set_str(nt, rest, "name", pn[0]);
    nt_node_set_arr(nt, ps, "requireds", req, 0);
    nt_node_set_ref(nt, ps, "rest", rest);
    int given = ast_call(nt, ast_size_cmp(nt, pn[0], "-", 1), "to_s", -1);
    int msg = ast_call(nt, ast_str(nt, "wrong number of arguments (given "), "+", ast_args(nt, &given, 1));
    body[nb++] = ast_arg_error_if(nt, ast_size_cmp(nt, pn[0], "==", 0), ast_str(nt, "no receiver given"));
    body[nb++] = ast_arg_error_if(nt, ast_size_cmp(nt, pn[0], "!=", 2), ast_call(nt, msg, "+", ast_args(nt, &to, 1)));
    first = ast_call(nt, ast_lvar_read(nt, pn[0]), "[]", ast_args(nt, &i0, 1));
    arg = ast_call(nt, ast_lvar_read(nt, pn[0]), "[]", ast_args(nt, &i1, 1));
  }
  else {
    first = ast_lvar_read(nt, pn[0]);
    arg = un ? -1 : ast_lvar_read(nt, pn[1]);
  }
  body[nb++] = ast_call(nt, first, on, un ? -1 : ast_args(nt, &arg, 1));
  nt_node_set_ref(nt, bl, "parameters", bp);
  nt_node_set_ref(nt, bl, "body", ast_stmts(nt, body, nb));
  nt_node_set_ref(nt, id, "block", bl);
  comp_stamp_scope_from(c, base, id);
  if (nb > 1) {   /* (as type_block_rest_params, which has run) */
    LocalVar *lv = scope_local_intern(comp_scope_of(c, bl), pn[0]);
    lv->is_block_param = 1;
    lv_set_type(lv, TY_POLY_ARRAY);
  }
  return 1;
}
/* The copy serves a call on a Hash or Array subclass with its own #each, for a name the builtin defines itself
   (an_builtin_sub_own_each): CRuby's Array#find or Hash#any? walks the stored elements, not the subclass's #each.
   So each `each` in the copy on self or on a value it holds (`recv = self`, a local Array) is the builtin's own each
   (nt_mark_builtin_call). An `each` on a call's result (`to_a.reverse.each`) is left as it is. */
static void enum_copy_walks_elements(Compiler *c, int copy, int site) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* (only a builtin copy made for this call: not an enclosing copy that a nested call reuses, and not a body the
     program wrote, a reopened Enumerable's method, whose other calls keep their own receivers' each) */
  if (copy < 0 || nt_int(nt, copy, "enum_site", -1) != site || nt_pass_flag(nt, copy, NT_PF_ENUM_PROG_DEF)) return;
  an_reach_wake(c, copy);   /* (a call not run yet: its body is changed ahead of the rounds that read it) */
  int end = (int)nt_int(nt, copy, "enum_copy_end", -1);
  for (int j = copy; j >= 0 && j < end && j < nt->count; j++) {
    if (nt_kind(nt, j) != NK_CallNode || !sp_streq(nt_str(nt, j, "name"), "each")) continue;
    int r = nt_ref(nt, j, "receiver");
    if (r < 0 || nt_kind(nt, r) != NK_CallNode) nt_mark_builtin_call(nt, j);
  }
}

/* ...and where the receiver is boxed, one copy serves the objects of such a class and every other value: each such
   `each` has the name the call asks for ("enum_elems_of"), and a dispatch of it takes an object of a class whose
   builtin defines that name for the builtin it is, past the class's own #each (comp_arysub_walks_elements). */
static void enum_copy_marks_elements(Compiler *c, int id, int recv, const char *qn) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (sp_streq(qn, "minmax") && nt_ref(nt, id, "block") >= 0) return;   /* (Array#minmax with a block is Enumerable's) */
  int any = 0;
  for (int k = 0; !any && k < c->nclasses; k++)
    any = comp_ary_root(c, k) >= 0 && !comp_ary_is_range(c, k) && an_builtin_sub_own_each(c, k, qn) && !cls_fact_excludes(c, recv, k);
  if (!any) return;
  static const char *const which[] = { "enum_copy", "enum_copy_own" };
  for (int w = 0; w < 2; w++) {
    int copy = (int)nt_int(nt, id, which[w], -1);
    if (copy < 0 || nt_int(nt, copy, "enum_site", -1) != id || nt_pass_flag(nt, copy, NT_PF_ENUM_PROG_DEF)) continue;
    an_reach_wake(c, copy);   /* (as enum_copy_walks_elements) */
    int end = (int)nt_int(nt, copy, "enum_copy_end", -1);
    for (int j = copy; j < end && j < nt->count; j++) {
      if (nt_kind(nt, j) != NK_CallNode || !nt_name_is(nt, j, SYM_EACH) || nt_str(nt, j, "enum_elems_of")) continue;
      int r = nt_ref(nt, j, "receiver");
      if (r < 0 || nt_kind(nt, r) != NK_CallNode) nt_node_set_str(nt, j, "enum_elems_of", qn);
    }
  }
}

typedef struct {
  struct { int id; int ans; char *qn; } *e;
  int n, cap, at, asked;
  unsigned ver;
} BecCmethodCache;

typedef struct {
  const char *name;
  const char *bname;
  const char *wo_cls;
  int wo_more;   /* wo_arm takes, beside wo_cls, the classes from this index of enum_owner_classes on that have no method of the name (bec_wo_class); -1 for none */
  const char *gn;
  const char *qn;
  const int *av;
  TyKind rt;
  int recv;
  int wo_arm;
  int prog_takes;
  int boxed_ran;
  int reopened;
  int cls_arm;   /* a test of a class or module; 2: whose own methods run no block (poly_recv_cmethod_answers) */
  int copy;
  int bi_marked;
  int own_copy;
  int own_arm;
  int args;
  int an;
  int safe_nav;
  int blk;
  int ndef;
  int root_def;
  int range_arm;
  int scal_arm;
  int wo_nd;
  int os_arm;
} BecSite;

/* Return the written name before Enumerable aliasing, or `name` if unaliased. */
static const char *bec_orig_name(const NodeTable *nt, int id, const char *name) {
  const char *o = nt_str(nt, id, "orig_name");
  return o ? o : name;
}

/* Combine two predicate AST nodes with an OrNode; returns -1 on failure. */
static int bec_or_pred(NodeTable *nt, int left, int right) {
  if (left < 0 || right < 0) return -1;
  int orn = nt_new_node(nt, "OrNode");
  if (orn < 0) return -1;
  nt_node_set_ref(nt, orn, "left", left);
  nt_node_set_ref(nt, orn, "right", right);
  return orn;
}

/* Rebuild the Enumerable candidate-call cache (`ad->bec`) when the NodeTable changes. */
static void bec_cache_sync(Compiler *c, NodeTable *nt, int n0) {
  AnDesugarCaches *ad = ad_caches(c);
  if (ad->bec.stamp.nt == nt && ad->bec.stamp.count == n0 && ad->bec.stamp.version == nt->version &&
      ad->bec.stamp.edits == nt->edits && ad->bec.nenum == sp_builtin_enum_names_n)
    return;
  ad->bec.ncalls = 0;
  /* Collect only calls whose name can match an Enumerable builtin, alias,
     LR_INDEX_BLOCK, LR_WITH_OBJECT, or rfind via an_calls_named_first. */
  static const char *const extra_names[5] = {
    "collect_concat", "detect", "index", "with_object", "rfind" };
  for (int i = 0; i < sp_builtin_enum_names_n + 5; i++) {
    const char *nm = i < sp_builtin_enum_names_n ? sp_builtin_enum_names[i]
                                                 : extra_names[i - sp_builtin_enum_names_n];
    if (!nm) continue;
    for (int id = an_calls_named_first(c, nm); id >= 0 && id < n0; id = an_calls_named_next(id)) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      SP_VEC_ENSURE(ad->bec.calls, ad->bec.ccalls, ad->bec.ncalls + 1, 128);
      ad->bec.calls[ad->bec.ncalls++] = id;
    }
  }
  if (ad->bec.ncalls > 1) {
    qsort(ad->bec.calls, (size_t)ad->bec.ncalls, sizeof(int), sp_int_cmp);
    int out = 0;
    for (int i = 0; i < ad->bec.ncalls; i++)
      if (i == 0 || ad->bec.calls[i] != ad->bec.calls[i - 1])
        ad->bec.calls[out++] = ad->bec.calls[i];
    ad->bec.ncalls = out;
  }
  free(ad->bec.in_default); ad->bec.in_default = NULL;
  free(ad->bec.chained); ad->bec.chained = NULL;
  if (ad->bec.ncalls > 0) {
    ad->bec.in_default = find_calls_in_param_defaults(nt, n0);
    /* `recv.m(args).each { blk }` is `recv.m(args) { blk }` (#4332), and that
       chain rule keys on the inner call's receiver: leave blockless chained
       calls for it so they return here with the block. */
    ad->bec.chained = (unsigned char *)sp_xcalloc((size_t)(n0 ? n0 : 1), 1);
    const char *ec_names[3] = { "each", "with_index", "each_with_index" };
    for (int ni = 0; ni < 3; ni++)
      for (int id = an_calls_named_first(c, ec_names[ni]); id >= 0 && id < n0; id = an_calls_named_next(id)) {
        if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") < 0) continue;
        if (nt_pass_flag(nt, id, NT_PF_RT_PROBE)) continue;
        int er = nt_ref(nt, id, "receiver");
        /* grep/grep_v return an Array blockless, never an Enumerator. */
        const char *ern = (er >= 0 && er < n0) ? nt_str(nt, er, "name") : NULL;
        if (ern && (sp_streq(ern, "grep") || sp_streq(ern, "grep_v"))) continue;
        /* (min_by(n)'s Enumerator runs its counted walk with the block: no chain rule takes the count; a splat may give none) */
        int en = 0; const int *ev = ern ? nt_call_args(nt, er, &en) : NULL;
        if (ern && (sp_streq(ern, "min_by") || sp_streq(ern, "max_by")) && en == 1 && nt_kind(nt, ev[0]) != NK_SplatNode) continue;
        if (er >= 0 && er < n0 && nt_kind(nt, er) == NK_CallNode && nt_ref(nt, er, "block") < 0)
          ad->bec.chained[er] = 1;
      }
  }
  ad->bec.stamp.nt = nt; ad->bec.stamp.count = n0; ad->bec.stamp.version = nt->version;
  ad->bec.stamp.edits = nt->edits; ad->bec.nenum = sp_builtin_enum_names_n;
}

/* Batch-query `poly_recv_cmethod_answers` across remaining TY_POLY calls once
   the NodeTable mutates, avoiding repeated whole-program index rebuilds. */
static int bec_cmethod_lookup(Compiler *c, const NodeTable *nt, BecCmethodCache *cm, MtabMark mt_pass,
                              const int *calls, int ncalls, int q, int n0, const unsigned char *chained,
                              int id, const char *cq) {
  if (!cm->asked && nt->version != cm->ver) {
    cm->asked = 1;
    for (int q2 = q + 1; q2 < ncalls && calls[q2] < n0; q2++) {
      int id2 = calls[q2];
      if (nt_kind(nt, id2) != NK_CallNode || chained[id2]) continue;
      int r2 = nt_ref(nt, id2, "receiver");
      const char *n2 = nt_str(nt, id2, "name");
      if (r2 < 0 || !n2) continue;
      if (builtin_enum_name_index(n2) < 0 && !lower_row_nt(nt, id2, LR_INDEX_BLOCK) &&
          !lower_row_nt(nt, id2, LR_WITH_OBJECT))
        continue;
      if (nt_int(nt, id2, "enum_range_own", 0) || nt_int(nt, id2, "enum_os_own", 0) ||
          nt_int(nt, id2, "enum_cls_own", 0))
        continue;
      if (infer_type(c, r2) != TY_POLY) continue;
      const char *q2n = bec_orig_name(nt, id2, n2);
      mtab_pop(c, mt_pass);
      mtab_push_in(c, id2);
      SP_VEC_ENSURE(cm->e, cm->cap, cm->n + 1, 64);
      cm->e[cm->n].id = id2;
      cm->e[cm->n].qn = sp_xstrdup(q2n);
      cm->e[cm->n].ans = poly_recv_cmethod_answers(c, id2, q2n);
      cm->n++;
    }
    mtab_pop(c, mt_pass);
    mtab_push_in(c, id);
  }
  while (cm->at < cm->n && cm->e[cm->at].id < id) cm->at++;
  /* (a call the loop renamed since asks under its name now) */
  if (cm->at < cm->n && cm->e[cm->at].id == id && cq && sp_streq(cm->e[cm->at].qn, cq))
    return cm->e[cm->at].ans;
  return poly_recv_cmethod_answers(c, id, cq);
}

/* Resolve re-renames and special builtin-alias forms (`index`, `with_object`, `rfind`).
   Returns 1 if the call matches a builtin Enumerable target and has a receiver. */
static int bec_prepare_call(Compiler *c, NodeTable *nt, int id, BecSite *s, int *changed) {
  s->name = nt_str(nt, id, "name");
  s->bname = NULL;
  s->wo_arm = 0;
  s->wo_cls = "Enumerator";
  s->wo_more = -1;
  /* Restore an unrenamed Enumerable alias once the receiver types to one with Enumerable
     (excluding TY_POLY and TY_IO, which may hold a Rational or File::Stat at run time). */
  if (nt_int(nt, id, "enum_scalar_unrenamed", 0)) {
    TyKind wt = infer_type(c, nt_ref(nt, id, "receiver"));
    if (wt != TY_POLY && wt != TY_UNKNOWN && wt != TY_IO && !ty_lacks_enumerable(wt)) {
      const LowerRow *al = lower_row_named(LR_ENUM_NAME, s->name);
      if (al) {
        nt_node_set_str(nt, id, "name", al->target);
        s->name = nt_str(nt, id, "name");
        *changed = 1;
      }
      nt_node_set_int(nt, id, "enum_scalar_unrenamed", 0);
    }
  }
  /* Array#index with a block and no argument routes to find_index (rb_ary_index). */
  const LowerRow *ixr = lower_row_nt(nt, id, LR_INDEX_BLOCK);
  if (ixr && builtin_enum_name_index(ixr->target) >= 0) {
    TyKind irt = infer_type(c, nt_ref(nt, id, "receiver"));
    /* (a program's reopened Array with an index of its own answers the call: no rename) */
    int own_ix = comp_builtin_kind_reopen_mi(c, id, TY_POLY_ARRAY, "index") >= 0;
    if (!own_ix && (ty_is_array(irt) || ty_is_obj_array(irt))) {
      nt_node_set_str(nt, id, "name", ixr->target);
      s->name = nt_str(nt, id, "name");
      *changed = 1;
    } else if (!own_ix && irt == TY_POLY) {
      s->bname = ixr->target;
    }
  }
  /* Enumerator#with_object on TY_POLY dispatches Enumerator to each_with_object. */
  const LowerRow *wor = lower_row_nt(nt, id, LR_WITH_OBJECT);
  if (wor && !nt_int(nt, id, "enum_wo_own", 0) && !nt_safe_nav(nt, id) &&
      builtin_enum_name_index(wor->target) >= 0 &&
      infer_type(c, nt_ref(nt, id, "receiver")) == TY_POLY && !enumerator_own_with_object(c, id)) {
    s->bname = wor->target;
    s->wo_arm = 1;
  }
  /* Array#rfind is answered only by Array (TY_POLY dispatches Array to the builtin copy). */
  if (s->name && sp_streq(s->name, "rfind")) {
    int rfr = nt_ref(nt, id, "receiver");
    TyKind rft = rfr >= 0 ? infer_type(c, rfr) : TY_UNKNOWN;
    int rf_lit = rfr >= 0 && nt_kind(nt, rfr) == NK_ArrayNode;
    if (rft == TY_POLY && !nt_int(nt, id, "enum_wo_own", 0) && builtin_enum_name_index("rfind") >= 0) {
      s->bname = "rfind";
      s->wo_arm = 1;
      s->wo_cls = "Array";
    } else if (!ty_is_array(rft) && !rf_lit) {
      return 0;
    }
  }
  if (builtin_enum_name_index(s->bname ? s->bname : s->name) < 0) return 0;
  s->recv = nt_ref(nt, id, "receiver");
  return s->recv >= 0;
}

/* Does call id, on a value of type rt, take the copy of a reopening's method where nothing says the reopening has run?
   (An object's class has its own versions of the name too: an_guard_enum_reopen tests both.) */
int enum_reopen_unsure(Compiler *c, int id, TyKind rt, const char *name) {
  const NodeTable *nt = c->nt;
  int copy = (int)nt_int(nt, id, "enum_copy", -1);
  if (rt == TY_UNKNOWN || copy < 0 || copy >= nt->count || !nt_pass_flag(nt, copy, NT_PF_ENUM_PROG_DEF) ||
      nt_int(nt, id, "enum_reopen_ran", 0) || nt_int(nt, id, "enum_in_copy", -1) >= 0 || nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) ||
      cplan_builtin_call(c, id)) return 0;
  if (ty_is_object(rt) && comp_ary_root(c, ty_object_class(rt)) >= 0) return an_enum_reopen_takes_sub(c, id, rt, name);
  if (ty_is_object(rt))
    return comp_enum_reaches(c, ty_object_class(rt)) &&
           call_target(c, id, ty_object_class(rt), "__enum_to_a", CT_METHODS, NULL) >= 0;
  return rt == TY_POLY || !enum_recv_class_owns(c, id, rt, bec_orig_name(nt, id, name));
}
/* The definition's cycle has no Enumerator of its own (the emitter builds it), so a `cycle(n, &b)` whose b may be nil
   is parted from its blockless form ahead of the rewrite. 1 when it was. */
static int enum_cycle_nil_split(Compiler *c, int id, int blk) {
  const NodeTable *nt = c->nt;
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode || nt_safe_nav(nt, id) ||
      nt_int(nt, blk, "fwd_non_nil", 0) || nt_pass_flag(nt, blk, NT_PF_FWD_NIL_TESTED)) return 0;
  int ex = nt_ref(nt, blk, "expression");
  if (ex < 0 || (nt_kind(nt, ex) != NK_InstanceVariableReadNode && !an_fwd_block_may_be_nil(c, id)) ||
      !nt_is_lvar_or_ivar_read_kind(nt_kind(nt, ex))) return 0;
  return fwd_nil_test_after_operands(c, id, blk, ex);
}
/* Check early waits, unrenames, specialized typed-emitter carve-outs, and core-class reopens.
   Returns 1 if the call should be skipped (`continue`), 0 to proceed. */
static int bec_call_declined(Compiler *c, NodeTable *nt, int id, int n0,
                             const unsigned char *in_default, const unsigned char *chained,
                             int *fi_own, EnumDefKindCache *dk, BecSite *s, int *changed) {
  const char *name = s->name;
  int recv = s->recv;
  /* Wait for `&cmp` type on sort/min/max/minmax so desugar_value_callable_forwards runs first. */
  if (!g_enum_late && (sp_streq(name, "sort") || sp_streq(name, "min") ||
                       sp_streq(name, "max") || sp_streq(name, "minmax"))) {
    int cb = nt_ref(nt, id, "block");
    int ce = cb >= 0 && nt_kind(nt, cb) == NK_BlockArgumentNode ? nt_ref(nt, cb, "expression") : -1;
    if (ce >= 0 && nt_kind(nt, ce) != NK_SymbolNode && infer_type(c, ce) == TY_UNKNOWN) return 1;
  }
  if (sp_streq(name, "each_with_index") && sbwi_waits(c, id, n0)) return 1;
  TyKind rt = infer_type(c, recv);
  if (enum_reopen_unsure(c, id, rt, name) && an_guard_enum_reopen(c, id, recv) >= 0) {
    *changed = 1;
    return 1;
  }
  /* (the Enumerator of an object's call ahead of a reopening is made as with none: desugar_enum_method_recv) */
  if (ty_is_object(rt) && nt_int(nt, id, "enum_ahead", 0) && nt_ref(nt, id, "block") < 0 && !sp_streq(name, "each_with_index")) return 1;
  s->rt = rt;
  /* (an arm of a send by a run-time name, made in the last round: the method_missing passes, which run after this one,
     first take it for an object whose hook answers the name) */
  if (!g_enum_late && rt == TY_POLY && nt_int(nt, id, "dyn_arm", 0) && !nt_int(nt, id, "bec_mm_wait", 0) &&
      !nt_pass_flag(nt, id, NT_PF_MM_SPLIT) && iter_program_missing(c)) {
    nt_node_set_int(nt, id, "bec_mm_wait", 1);
    *changed = 1;
    return 1;
  }
  s->prog_takes = 0;
  if (ty_is_array(rt) || ty_is_hash(rt) || rt == TY_RANGE) {
    int pc = (int)nt_int(nt, id, "enum_copy", -1);
    int late = c->an_desugar ? c->an_desugar->enum_reopen.late : 0;
    s->prog_takes = !late && pc >= 0 && pc < nt->count &&
                    nt_pass_flag(nt, pc, NT_PF_ENUM_PROG_DEF) &&
                    !enum_recv_class_owns(c, id, rt, bec_orig_name(nt, id, name));
  }
  if (recv_lacks_enumerable(c, recv) && !(rt == TY_OBJ_RANGE && obj_range_stop_walk(nt, id)) &&
      enum_unrename(nt, id)) {
    nt_node_set_int(nt, id, "enum_scalar_unrenamed", 1);
    *changed = 1;
    return 1;
  }
  if (chained[id]) {
    const char *cq = nt_str(nt, id, "orig_name");
    if (cq && ty_is_object(rt) && !comp_enum_answers_first(c, id, ty_object_class(rt), cq) &&
        enum_unrename(nt, id)) {
      *changed = 1;
      return 1;
    }
    if (!(an_enum_reopen_copy(c, id, rt, name) >= 0 && demr_user_method_ignores_block(c, id))) {
      /* (a take_while or drop_while that no chain rule took by the late phase is the Enumerator the chain walks, and
         under an `each { }` the walk itself, with that block) */
      if (!g_enum_late || nt_ref(nt, id, "arguments") >= 0 || !(ty_is_hash(rt) || rt == TY_RANGE) ||
          !(sp_streq(name, "take_while") || sp_streq(name, "drop_while"))) return 1;
      /* (a program's own Hash#take_while or Range#drop_while is no walk: its answer's each has the block) */
      if (an_reopen_owner(c, id, ty_is_hash(rt) ? CORE_HASH : CORE_RANGE) >= 0) return 1;
      int up = comp_recv_parent(c, id);
      if (up >= 0 && nt_name_is(nt, up, SYM_EACH) && nt_ref(nt, up, "arguments") < 0) {
        nt_node_set_ref(nt, id, "block", nt_ref(nt, up, "block"));
        nt_node_set_ref(nt, up, "block", -1);
        nt_set_itself_call(nt, up);
        c->an.pivs_hold_ready = 0;
      }
    }
  }
  if (g_infer_optimistic && !ty_is_object(rt) && rt != TY_POLY && enum_call_names_own_method(c, id))
    return 1;
  if (g_infer_optimistic && rt == TY_RANGE && enum_copy_checks_arg(name, nt_ref(nt, id, "block") >= 0) &&
      range_lit_ends_pending(c, recv) == 1)
    return 1;
  if (nt_int(nt, id, "rfind", 0)) return 1;
  /* Range overrides these in CRuby with an O(1) endpoint answer without calling each. */
  int range_own = (rt == TY_RANGE || rt == TY_FLOAT_RANGE || rt == TY_STR_RANGE) &&
                  (sp_streq(name, "min") || sp_streq(name, "max") || sp_streq(name, "minmax") ||
                   sp_streq(name, "sum") || sp_streq(name, "count") || sp_streq(name, "size") ||
                   sp_streq(name, "first") || sp_streq(name, "last") || sp_streq(name, "include?") ||
                   sp_streq(name, "member?"));
  s->boxed_ran = enum_reopen_boxed(c, id, rt, name);
  s->reopened = s->boxed_ran || an_enum_reopen_serves(c, id, rt, name);
  if (s->reopened && enum_op_sym_block(c, id, (int)nt_int(nt, id, "enum_copy", -1))) *changed = 1;
  int blk = nt_ref(nt, id, "block");
  if (!s->reopened && range_own && blk < 0 &&
      !(an_enum_prog_call(c, id, name) && !builtin_method_known("Range", name)))
    return 1;
  if (nt_int(nt, id, "enum_range_own", 0) || nt_int(nt, id, "enum_os_own", 0) ||
      nt_int(nt, id, "enum_cls_own", 0))
    return 1;
  if (!s->reopened && !s->prog_takes && sp_streq(name, "cycle") && enum_cycle_nil_split(c, id, blk)) {
    *changed = 1;
    return 1;
  }
  /* Dedicated typed-emitter carve-outs for blockless forms when not served by a reopen. */
  if (blk < 0 && !s->prog_takes && !s->reopened) {
    if ((sp_streq(name, "minmax") && (ty_is_array(rt) || ty_is_hash(rt))) ||
        sp_streq(name, "count") || sp_streq(name, "cycle") || is_quantifier(name) ||
        sp_streq(name, "find_index") || is_reduce_alias(name) ||
        (sp_streq(name, "each_with_index") && !ty_is_object(rt)))
      return 1;
  }
  if (!s->reopened && sp_streq(name, "find_index")) {
    int fac = 0; call_args(nt, id, &fac);
    if (fac > 0 && *fi_own < 0) *fi_own = find_index_program_own(nt);
    if (fac > 0 && !*fi_own) return 1;
  }
  if (!s->reopened && is_reduce_alias(name)) {
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) {
      int ex9 = nt_ref(nt, blk, "expression");
      if (ex9 < 0 || nt_kind(nt, ex9) == NK_SymbolNode) return 1;
    }
    if ((int)nt_int(nt, id, "sym_fold", 0)) return 1;
  }
  if (sp_streq(name, "each_with_index") && rt == TY_ENUMERATOR) return 1;
  if (nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "enum_each_wrap")) return 1;
  if (is_each_walk_or_with_index(name) && nt_kind(nt, recv) == NK_CallNode &&
      nt_str(nt, recv, "enum_recv"))
    return 1;
  if (in_default[id] && rt != TY_OBJ_RANGE && rt != TY_STR_RANGE &&
      (sp_streq(name, "find") || sp_streq(name, "detect") || is_quantifier(name)))
    return 1;
  int reopen_cn = ty_is_array(rt) ? CORE_ARRAY : ty_is_hash(rt) ? CORE_HASH :
                  (rt == TY_RANGE || rt == TY_OBJ_RANGE) ? CORE_RANGE :
                  rt == TY_ENUMERATOR ? CORE_ENUMERATOR : -1;
  if (reopen_cn >= 0 && (an_reopen_owner(c, id, reopen_cn) >= 0 || enum_reopen_alias_owns(c, dk, id, rt, reopen_cn))) {
    if (enum_unrename(nt, id)) *changed = 1;
    return 1;
  }
  return 0;
}

/* find(x) where x is no Proc: its #call answers a miss, which the pull loop of an Enumerator's find does not write */
static int find_calls_value(Compiler *c, int id, const char *name) {
  int argc = 0;
  const int *argv = nt_call_args(c->nt, id, &argc);
  if (argc != 1 || sp_streq(name, "take_while") || nt_argv_has(c->nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS)) return 0;
  TyKind t = infer_type(c, argv[0]);
  return t != TY_UNKNOWN && t != TY_PROC;
}
/* Decide whether `s->rt` is eligible for Enumerable copy rewriting (setting `s->cls_arm` for TY_POLY). */
static int bec_recv_eligible(Compiler *c, NodeTable *nt, int id, BecSite *s, BecCmethodCache *cm,
                             MtabMark mt_pass, const int *calls, int ncalls, int q, int n0,
                             const unsigned char *chained, int *changed) {
  TyKind rt = s->rt;
  const char *name = s->name;
  int recv = s->recv;
  int ok = 0;
  s->cls_arm = 0;
  int lazy_driven = rt == TY_ENUMERATOR && is_find_or_take_while(name) && !find_calls_value(c, id, name) &&
                    /* (a reopening's own find takes the block itself; detect is still the builtin's) */
                    !(s->reopened && sp_streq(bec_orig_name(nt, id, name), name));
  if (ty_is_array(rt) || ty_is_hash(rt) || rt == TY_RANGE || rt == TY_FLOAT_RANGE ||
      rt == TY_STR_RANGE || (rt == TY_ENUMERATOR && !lazy_driven)) {
    ok = 1;
  } else if (rt == TY_OBJ_RANGE &&
             (obj_range_stop_walk(nt, id) || sp_streq(name, "cycle") ||
              nt_int(nt, id, "enum_in_copy", -1) >= 0)) {
    ok = 1;
  } else if (rt == TY_UNKNOWN && (nt_kind(nt, recv) == NK_ArrayNode || nt_kind(nt, recv) == NK_HashNode)) {
    ok = 1;
  } else if (ty_is_object(rt)) {
    int ci = ty_object_class(rt);
    const char *qn = bec_orig_name(nt, id, name);
    int nca = 0; nt_call_args(nt, id, &nca);
    ok = (an_class_includes_enumerable(c, ci) || comp_ary_root(c, ci) >= 0 ||
          (s->reopened && comp_enum_reaches(c, ci)) ||
          ((nt_int(nt, id, "enum_stream_walk", 0) || nt_int(nt, id, "enum_in_copy", -1) >= 0 ||
            (sp_streq(name, "each_with_index") && nca == 0)) && (comp_enum_reaches(c, ci) || struct_walks_own_each(c, ci)))) &&
         comp_enum_answers_first(c, id, ci, qn);
    if (ok && an_builtin_sub_own_call(c, id, ci, qn) && !(sp_streq(qn, "minmax") && nt_ref(nt, id, "block") >= 0)) {
      enum_copy_walks_elements(c, (int)nt_int(nt, id, "enum_copy", -1), id);
      enum_copy_walks_elements(c, (int)nt_int(nt, id, "enum_copy_own", -1), id);   /* (the one a reopening left behind) */
    }
    if (ok && nt_kind(nt, recv) == NK_SelfNode && !cplan_builtin_call(c, id) &&
        cplan_enum_may_undef(c, ci, qn, 1) && enum_call_runs_each_first(nt, id) &&
        cplan_enum_missing_each(c, id, ci))
      ok = 0;
    /* (a call marked the builtin's on an Array subclass's object, whose class may have its own method of the name:
       a super's, or a version entry's before the def has run) */
    if (!ok && cplan_builtin_call(c, id) && !nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) && an_array_sub_answers(c, ci, qn)) {
      ok = 1;
      if (an_builtin_sub_own_call(c, id, ci, qn)) enum_copy_walks_elements(c, (int)nt_int(nt, id, "enum_copy", -1), id);
    }
    /* (a lowered super's call: of Enumerable's own method, or of the one a reopening of Enumerable has) */
    int sc = (int)nt_int(nt, id, "enum_copy", -1);
    if (!ok && nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) && cplan_builtin_call(c, id) &&
        (comp_enum_reaches(c, ci) || an_builtin_root_enum_super(c, ci, qn) ||
         (sc >= 0 && sc < nt->count && (nt_pass_flag(nt, sc, NT_PF_ENUM_PROG_DEF) || nt_pass_flag(nt, sc, NT_PF_ENUM_OWN_DEF)))))
      ok = 1;
    if (!ok && enum_unrename(nt, id)) *changed = 1;
  } else if (rt == TY_POLY) {
    const char *cq = bec_orig_name(nt, id, name);
    ok = 1;
    if (!nt_int(nt, id, "cls_split", 0)) s->cls_arm = bec_cmethod_lookup(c, nt, cm, mt_pass, calls, ncalls, q, n0, chained, id, cq);
    enum_copy_marks_elements(c, id, recv, cq);
  }
  if (!ok) return 0;
  /* (an Array or a Hash whose #each the program reopened walks its elements in a method of its own, Array#any?) */
  if ((ty_is_array(rt) || ty_is_hash(rt)) && an_container_own_walk(c, id, rt, bec_orig_name(nt, id, name)))
    enum_copy_walks_elements(c, (int)nt_int(nt, id, "enum_copy", -1), id);
  if (g_enum_late) {
    int lb = nt_ref(nt, id, "block");
    if (lb >= 0 && nt_kind(nt, lb) != NK_BlockNode && !nt_int(nt, id, "enum_stream_walk", 0)) return 0;
    if (lb >= 0 && enum_sym_proc_block(nt, lb) &&
        !(ty_is_array(rt) && (sp_streq(name, "group_by") || rt == TY_POLY_ARRAY)))
      return 0;
  }
  return 1;
}

/* The next builtin class, from index *k of enum_owner_classes on, a boxed value of which runs a reopened Enumerable's
   method nm where another of them has its own (Hash for `first`, which Array and Range have): neither the class nor a
   reopening of it has the name. NULL past the last. */
static const char *bec_wo_class(Compiler *c, int id, const char *nm, int blk, int *k) {
  static const int core[] = { CORE_ARRAY, CORE_HASH, CORE_RANGE, CORE_ENUMERATOR };
  for (; enum_owner_classes[*k]; ++*k) {
    const char *cls = enum_owner_classes[*k];
    if (enum_class_owns(cls, nm, blk) || an_builtin_reopen_owner(c, id, core[*k], nm) >= 0 || enum_reopen_alias_owns(c, NULL, id, TY_POLY, core[*k])) continue;
    if (core[*k] == CORE_ENUMERATOR && builtin_method_known("Enumerator::Lazy", nm)) continue;   /* (a Lazy is one too) */
    ++*k;
    return cls;
  }
  return NULL;
}
/* wo_arm's test of the receiver in rn */
static int bec_wo_pred(Compiler *c, int id, const char *rn, const BecSite *s, const int *defcls, const int *exact) {
  int pred = enum_array_not_own(c, rn, s->wo_cls, defcls, exact, s->wo_nd);
  int k = s->wo_more;
  for (const char *cls; pred >= 0 && k >= 0 && (cls = bec_wo_class(c, id, s->qn, s->blk >= 0, &k)); )
    pred = bec_or_pred((NodeTable *)c->nt, pred, enum_array_not_own(c, rn, cls, defcls, exact, s->wo_nd));
  return pred;
}

/* Select the target Enumerable copy, optional builtin `own_arm` copy, and check arity. */
static int bec_select_copy(Compiler *c, NodeTable *nt, int id, BecSite *s, int *changed) {
  int copy = (int)nt_int(nt, id, "enum_copy", -1);
  if (copy < 0 || copy >= nt->count) return 0;
  s->bi_marked = cplan_builtin_call(c, id) && !nt_pass_flag(nt, id, NT_PF_ENUM_SUPER);
  if (s->bi_marked && (nt_pass_flag(nt, copy, NT_PF_ENUM_PROG_DEF) || nt_pass_flag(nt, copy, NT_PF_ENUM_OWN_DEF)))
    return 0;
  const char *oq = bec_orig_name(nt, id, s->name);
  if (nt_pass_flag(nt, copy, NT_PF_ENUM_PROG_DEF) && enum_recv_class_owns(c, id, s->rt, oq)) {
    copy = (int)nt_int(nt, id, "enum_copy_own", -1);
    if (copy < 0 || copy >= nt->count) return 0;
  }
  s->own_copy = -1;
  s->own_arm = 0;
  if (s->rt == TY_POLY && !s->boxed_ran && nt_pass_flag(nt, copy, NT_PF_ENUM_PROG_DEF)) {
    int own_copy = (int)nt_int(nt, id, "enum_copy_own", -1);
    int has_blk = nt_ref(nt, id, "block") >= 0;
    int own_any = 0;
    for (int k = 0; enum_owner_classes[k]; k++)
      if (enum_class_owns(enum_owner_classes[k], oq, has_blk)) { own_any = 1; break; }
    s->own_copy = own_copy;
    if (own_any && own_copy >= 0 && own_copy < nt->count &&
        call_target(c, id, -1, nt_str(nt, own_copy, "name"), CT_TOP, NULL) >= 0)
      s->own_arm = 1;
    if ((own_copy < 0 || own_copy >= nt->count) && bi_enum_receivers_answer(oq) &&
        (own_any || !an_enum_prog_call(c, id, oq))) {
      /* (a Hash's `first` is the reopening's where Array and Range have their own: the call stays as written for all
         but the classes with none, once the reopening has run) */
      int k = 0;
      const char *cls = own_any && !s->wo_arm && !s->cls_arm && nt_int(nt, id, "enum_reopen_ran", 0) == 1 && an_enum_reopen_ran(c, id)
                      ? bec_wo_class(c, id, oq, has_blk, &k) : NULL;
      if (!cls) return 0;
      s->wo_arm = 1;
      s->wo_cls = cls;
      s->wo_more = k;
    }
  }
  const char *gn = nt_str(nt, copy, "name");
  if (!gn || call_target(c, id, -1, gn, CT_TOP, NULL) < 0) return 0;
  int args = nt_ref(nt, id, "arguments");
  int an = 0;
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  int cpn = nt_ref(nt, copy, "parameters");
  int crn = 0; if (cpn >= 0) nt_arr(nt, cpn, "requireds", &crn);
  int con = 0; if (cpn >= 0) nt_arr(nt, cpn, "optionals", &con);
  int ckn = 0; if (cpn >= 0) nt_arr(nt, cpn, "keywords", &ckn);
  int crest = cpn >= 0 && nt_ref(nt, cpn, "rest") >= 0;
  int pos = an, splat = nt_argv_has_splat(nt, av, an);
  int none = splat && !nt_int(nt, copy, "node_bi", 0);
  if (ckn > 0 && nt_argv_kwh(nt, av, an) >= 0) pos--;
  if (!s->reopened && ((!splat && pos + 1 < crn) || (!crest && pos - none + 1 > crn + con))) {
    if (s->rt == TY_POLY && enum_unrename(nt, id)) *changed = 1;
    return 0;
  }
  s->copy = copy;
  s->gn = gn;
  s->args = args;
  s->an = an;
  s->av = av;
  s->qn = oq;
  return 1;
}

/* Collect program classes that must bypass the generic copy on a TY_POLY receiver. */
static void bec_collect_poly_arms(Compiler *c, const NodeTable *nt, int id, BecSite *s,
                                  EnumArmMemo *arms, int *defcls, int *exact) {
  s->ndef = 0;
  s->root_def = 0;
  if (ty_is_object(s->rt) && !nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) && !cplan_builtin_call(c, id) && !cplan_pinned(c, id)) {
    if (call_answers(c, id, ty_object_class(s->rt), s->qn, 0, NULL) || !comp_chain_builtin_answers(c, ty_object_class(s->rt), s->qn)) return;
    /* a class whose descendant has a method of the name (cplan_sub_over_builtin):
       that object runs its own */
    int nd = 0;
    const int *ds = comp_descendants(c, ty_object_class(s->rt), &nd);
    for (int i = 0; i < nd; i++) {
      int k = ds[i];
      if (k == ty_object_class(s->rt) ||
          !(comp_poly_arm_defines_n(c, k, s->qn, s->an) ||
            (s->an == 0 && call_attr_target(c, id, k, s->qn, CT_ATTR, NULL)))) continue;
      exact[s->ndef] = 0;
      defcls[s->ndef++] = k;
    }
    return;
  }
  if (s->rt != TY_POLY || nt_pass_flag(nt, id, NT_PF_ENUM_SUPER)) return;
  int in_copy = nt_int(nt, id, "enum_in_copy", -1) >= 0;
  const ClsSet *held = cls_fact_node(c, s->recv);
  int bounded = held && !held->all;
  const char *iwa = nt_str(nt, s->copy, "enum_walk_as");
  int is_str_idx = iwa && is_string_index(iwa);
  const EnumArmClasses *may = cplan_pinned(c, id) || is_str_idx ? NULL : enum_arm_classes(c, arms, s->qn, s->an);
  const int root_behind = !s->cls_arm && (!nt_safe_nav(nt, id) || s->wo_more >= 0);
  for (int k = -1, kq = 0;;) {
    if (!may) k++;
    else {
      int hk = bounded && !in_copy ? cls_set_next(held, k) : -1;
      while (kq < may->n && may->k[kq] <= k) kq++;
      k = kq < may->n ? may->k[kq] : c->nclasses;
      if (hk >= 0 && hk < k) k = hk;
    }
    if (k >= c->nclasses) break;
    if (c->classes[k].is_native_class || is_enumerable_module_name(c->classes[k].name)) continue;
    if (bounded && !in_copy && cls_fact_excludes(c, s->recv, k)) continue;   /* (no object of the class reaches the call) */
    int defines = comp_poly_arm_defines_n(c, k, s->qn, s->an) ||
                  (s->an == 0 && call_attr_target(c, id, k, s->qn, CT_ATTR, NULL));
    if (root_behind && enum_behind_root(c, k)) { s->root_def |= defines; continue; }
    if (root_behind && defines) {
      int mi = call_target(c, id, k, s->qn, 0, NULL);
      if (mi >= 0 && c->scopes[mi].class_id >= 0 &&
          (enum_behind_root(c, c->scopes[mi].class_id) ||
           (c->scopes[mi].origin_module_ci > 0 && enum_behind_root(c, c->scopes[mi].origin_module_ci - 1))))
        defines = 0;
    }
    int idx_walk = !in_copy && is_str_idx && (!bounded || cls_set_has(held, k));
    if (!defines && !idx_walk &&
        (in_copy || !(class_lacks_enumerable(c, id, k) ||
                      (bounded && cls_set_has(held, k) && !class_is_builtin_or_standin(c, k) &&
                       comp_plain_class(c, k) && class_lacks_enumerable_any(c, id, k, 1)))))
      continue;
    exact[s->ndef] = !defines;
    defcls[s->ndef++] = k;
  }
}

/* Build `!(rn.is_a?(Array) || ...)` for `scal_arm` and OR it into `pred` if `pred >= 0`. */
static int bec_build_scal_pred(Compiler *c, NodeTable *nt, const BecSite *s, const char *rn, int pred) {
  static const char *const enums[] = { "Array", "Hash", "Range", "Enumerator", "Struct", "IO", "Dir" };
  const int nenums = (int)(sizeof enums / sizeof enums[0]);
  const char *sw = nt_str(nt, s->copy, "enum_walk_as");
  const int nclasses = s->root_def && sw && is_string_index(sw) ? 1 - nenums : c->nclasses;
  int is_enum = -1;
  for (int k = 0; k < nenums + nclasses; k++) {
    int ia;
    if (k < nenums) {
      if (s->boxed_ran && enum_class_owns(enums[k], s->qn, s->an > 0)) continue;
      ia = enum_is_a_named(c, rn, enums[k]);
    } else {
      int ck = k - nenums;
      ClassInfo *ci = &c->classes[ck];
      if (ci->is_native_class || comp_class_is_module(c, ci) || !(ci->instantiated || ci->ctor_reachable) ||
          !comp_enum_behind(c, ck) || (s->boxed_ran && comp_ary_root(c, ck) >= 0 && enum_class_owns("Array", s->qn, 0)))
        continue;
      int zero = 0;
      ia = enum_is_a_chain(c, rn, &ck, &zero, 1);
    }
    if (ia < 0) return -1;
    is_enum = is_enum < 0 ? ia : bec_or_pred(nt, is_enum, ia);
    if (is_enum < 0) return -1;
  }
  int par = nt_new_node(nt, "ParenthesesNode"), pst = nt_new_node(nt, "StatementsNode");
  int notn = nt_new_node(nt, "CallNode");
  if (par < 0 || pst < 0 || notn < 0) return -1;
  nt_node_set_arr(nt, pst, "body", &is_enum, 1);
  nt_node_set_ref(nt, par, "body", pst);
  nt_node_set_str(nt, notn, "name", "!");
  nt_node_set_ref(nt, notn, "receiver", par);
  return pred < 0 ? notn : bec_or_pred(nt, pred, notn);
}

/* The call `own` is call id as written, on the same receiver: where id is an arm of a split by the receiver's class
   (enum_split_build) so is own, and it is not split again, which wrote every class's arm within every class's arm */
static void bec_keep_split_marks(NodeTable *nt, int id, int own) {
  /* (and the arm runs where the call does, so on the same side of a reopening of Enumerable) */
  int ran = (int)nt_int(nt, id, "enum_reopen_ran", 0);
  if (ran) nt_node_set_int(nt, own, "enum_reopen_ran", ran);
  if (nt_int(nt, id, "enum_ahead", 0)) nt_node_set_int(nt, own, "enum_ahead", 1);
  if (nt_pass_flag(nt, id, NT_PF_ENUM_STREAM_SPLIT)) nt_pass_flag_set(nt, own, NT_PF_ENUM_STREAM_SPLIT);
  int arm = (int)nt_int(nt, id, "enum_ver_arm", 0);
  if (arm) nt_node_set_int(nt, own, "enum_ver_arm", arm);
  if (nt_int(nt, id, "cls_split", 0)) nt_node_set_int(nt, own, "cls_split", 1);   /* (nor by csb_split) */
}
/* Where the empty gem registry alone has a class method of the name (cls_arm 2), a call with a literal block runs
     if rn.is_a?(Module)
       if rn.equal?(Gem::Specification) then rn = [] else raise NoMethodError, ... end
     end
   ahead of itself: the call's own copy answers for `[]` as the registry does, and no other class or module has the
   method. An arm that called the registry's typed the call by a method that takes any arguments and any block, and
   held one more copy of the block, at every level of a nested one. -1 where the call keeps that arm. */
static int bec_gem_registry_walk(Compiler *c, const char *rn, const BecSite *s) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (s->cls_arm != 2 || s->safe_nav || s->blk < 0 || nt_kind(nt, s->blk) != NK_BlockNode ||
      nt_argv_has(nt, s->av, s->an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_FORWARDING) ||
      core_method_vis("Kernel", s->qn, 0, NULL) != 0) return -1;
  int pred = -1;
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].is_native_class || !class_walks_empty_gem_registry(c, k, s->qn)) continue;
    int zero = 0, eq = enum_is_a_chain(c, rn, &k, &zero, 1);
    if (eq < 0) return -1;
    nt_node_set_str(nt, eq, "name", "equal?");
    pred = pred < 0 ? eq : bec_or_pred(nt, pred, eq);
  }
  int w = nt_new_node(nt, "LocalVariableWriteNode"), none = nt_new_node(nt, "ArrayNode"), rd = nt_new_node(nt, "LocalVariableReadNode");
  int is_mod = enum_is_a_named(c, rn, "Module"), eqn = nt_new_node(nt, "IfNode"), modn = nt_new_node(nt, "IfNode"), eln = nt_new_node(nt, "ElseNode");
  if (pred < 0 || w < 0 || none < 0 || rd < 0 || is_mod < 0 || eqn < 0 || modn < 0 || eln < 0) return -1;
  nt_node_set_str(nt, w, "name", rn); nt_node_set_int(nt, w, "depth", 0);
  nt_node_set_ref(nt, w, "value", none);
  nt_node_set_str(nt, rd, "name", rn); nt_node_set_int(nt, rd, "depth", 0);
  int rs = disp_missing_call(c, rd, s->qn, s->av, s->an);
  nt_node_set_ref(nt, eln, "statements", ast_stmts(nt, &rs, 1));
  nt_node_set_ref(nt, eqn, "predicate", pred);
  nt_node_set_ref(nt, eqn, "statements", ast_stmts(nt, &w, 1));
  nt_node_set_ref(nt, eqn, "subsequent", eln);
  nt_node_set_ref(nt, modn, "predicate", is_mod);
  nt_node_set_ref(nt, modn, "statements", ast_stmts(nt, &eqn, 1));
  return modn;
}
/* Wrap `id` in `(__enumrecv = recv; if pred ... else ...)` when runtime dispatch or safe-nav is needed.
   Returns 1 on success, -1 on allocation failure. */
static int bec_wrap_dispatch(Compiler *c, NodeTable *nt, int id, const BecSite *s,
                             const int *defcls, const int *exact,
                             int *recv_read_out, int *generic_out, int *own_stmts_out) {
  char rn[64];
  snprintf(rn, sizeof rn, "__enumrecv_%s", comp_node_tag(c, id));
  int w = nt_new_node(nt, "LocalVariableWriteNode");
  int own = nt_new_node(nt, "CallNode");
  int ownr = nt_new_node(nt, "LocalVariableReadNode");
  int genr = nt_new_node(nt, "LocalVariableReadNode");
  int gen = nt_new_node(nt, "CallNode");
  int ifn = nt_new_node(nt, "IfNode");
  int ts = nt_new_node(nt, "StatementsNode");
  int es = nt_new_node(nt, "StatementsNode");
  int eln = nt_new_node(nt, "ElseNode");
  int body = nt_new_node(nt, "StatementsNode");
  if (w < 0 || own < 0 || ownr < 0 || genr < 0 || gen < 0 || ifn < 0 || ts < 0 || es < 0 || eln < 0 || body < 0)
    return -1;
  nt_node_set_str(nt, w, "name", rn); nt_node_set_int(nt, w, "depth", 0);
  nt_node_set_ref(nt, w, "value", s->recv);
  if (g_ext_classes && s->qn) nt_node_set_str(nt, w, "ext_name", s->qn);   /* (ext_sub_receiver) */
  if (an_call_vis_exempt(nt, id, s->recv)) nt_set_ignore_visibility(nt, own, 1);
  nt_node_set_str(nt, ownr, "name", rn); nt_node_set_int(nt, ownr, "depth", 0);
  nt_node_set_str(nt, genr, "name", rn); nt_node_set_int(nt, genr, "depth", 0);
  int pred = -1;
  if (s->safe_nav) {
    int nr = nt_new_node(nt, "LocalVariableReadNode");
    int nq = nt_new_node(nt, "CallNode");
    if (nr < 0 || nq < 0) return -1;
    nt_node_set_str(nt, nr, "name", rn); nt_node_set_int(nt, nr, "depth", 0);
    nt_node_set_str(nt, nq, "name", "nil?");
    nt_node_set_ref(nt, nq, "receiver", nr);
    pred = nq;
  }
  int own_only = s->own_arm && s->ndef == 0 && !s->safe_nav && !s->range_arm;
  const int gem = bec_gem_registry_walk(c, rn, s), alone = gem >= 0 && s->ndef == 0;   /* (alone: no arm is left beside the copy's) */
  if (own_only) pred = enum_owner_chain(c, rn, s->qn, s->blk >= 0);
  else if (!s->safe_nav) pred = s->range_arm ? enum_is_a_named(c, rn, "Range")
                              : s->wo_arm ? bec_wo_pred(c, id, rn, s, defcls, exact)
                              : s->os_arm ? enum_is_a_named(c, rn, "OpenStruct")
                              : s->cls_arm && gem < 0 ? enum_is_a_named(c, rn, "Module")
                              : enum_is_a_chain(c, rn, defcls, exact, s->ndef);
  if (s->os_arm && s->range_arm && pred >= 0) pred = bec_or_pred(nt, pred, enum_is_a_named(c, rn, "OpenStruct"));
  if (s->scal_arm) {
    pred = bec_build_scal_pred(c, nt, s, rn, pred);
    if (pred < 0) return -1;
  }
  if (alone) pred = enum_is_a_named(c, rn, "Module");
  if ((s->range_arm || (s->cls_arm && gem < 0)) && s->ndef > 0 && pred >= 0)
    pred = bec_or_pred(nt, pred, enum_is_a_chain(c, rn, defcls, exact, s->ndef));
  if (pred < 0) return -1;
  int own_stmts = -1;
  if (s->safe_nav && s->ndef == 0 && !s->wo_arm) {
    nt_node_set_type(nt, own, "NilNode");
    nt_node_set_arr(nt, ts, "body", &own, 1);
  } else if (s->safe_nav) {
    int nil_n = nt_new_node(nt, "NilNode");
    int ifc = nt_new_node(nt, "IfNode");
    int cts = nt_new_node(nt, "StatementsNode");
    int ces = nt_new_node(nt, "StatementsNode");
    int celse = nt_new_node(nt, "ElseNode");
    if (nil_n < 0 || ifc < 0 || cts < 0 || ces < 0 || celse < 0) return -1;
    int cpred = s->wo_arm ? bec_wo_pred(c, id, rn, s, defcls, exact)
                          : enum_is_a_chain(c, rn, defcls, exact, s->ndef);
    if (cpred < 0) return -1;
    nt_node_set_str(nt, own, "name", s->qn);
    nt_node_set_ref(nt, own, "receiver", ownr);
    bec_keep_split_marks(nt, id, own);
    nt_node_set_int(nt, own, s->wo_arm ? "enum_wo_own" : "enum_own", 1);
    if (s->args >= 0) nt_node_set_ref(nt, own, "arguments", s->args);
    if (s->blk >= 0) nt_node_set_ref(nt, own, "block", s->blk);
    nt_node_set_arr(nt, s->wo_arm ? ces : cts, "body", &own, 1);
    nt_node_set_arr(nt, s->wo_arm ? cts : ces, "body", &gen, 1);
    nt_node_set_ref(nt, celse, "statements", ces);
    nt_node_set_ref(nt, ifc, "predicate", cpred);
    nt_node_set_ref(nt, ifc, "statements", cts);
    nt_node_set_ref(nt, ifc, "subsequent", celse);
    nt_node_set_arr(nt, ts, "body", &nil_n, 1);
    nt_node_set_arr(nt, es, "body", &ifc, 1);
  } else if (alone) {
    nt_node_set_type(nt, own, "NilNode");
    nt_node_set_arr(nt, ts, "body", &own, 1);
  } else if (own_only) {
    nt_node_set_type(nt, own, "NilNode");
    own_stmts = ts;
  } else {
    nt_node_set_str(nt, own, "name", s->qn);
    nt_node_set_ref(nt, own, "receiver", ownr);
    bec_keep_split_marks(nt, id, own);
    nt_node_set_int(nt, own, s->range_arm ? "enum_range_own" : s->wo_arm ? "enum_wo_own" :
                             s->os_arm ? "enum_os_own" : s->cls_arm && gem < 0 ? "enum_cls_own" : "enum_own", 1);
    if (s->args >= 0) nt_node_set_ref(nt, own, "arguments", s->args);
    if (s->blk >= 0) nt_node_set_ref(nt, own, "block", s->blk);
    nt_node_set_arr(nt, s->wo_arm ? es : ts, "body", &own, 1);
  }
  if (!alone && !(s->safe_nav && (s->ndef > 0 || s->wo_arm))) nt_node_set_arr(nt, s->wo_arm ? ts : es, "body", &gen, 1);
  if (s->own_arm && !own_only) {
    int cel = -1;
    if (s->safe_nav && s->ndef > 0) {
      int ib = 0; const int *ibb = nt_arr(nt, es, "body", &ib);
      if (ib == 1 && nt_kind(nt, ibb[0]) == NK_IfNode) cel = nt_ref(nt, ibb[0], "subsequent");
    }
    if (s->safe_nav && s->ndef > 0)
      own_stmts = cel >= 0 && nt_ref(nt, cel, "statements") >= 0 ? -3 - nt_ref(nt, cel, "statements") : -1;
    else own_stmts = -3 - es;
  }
  nt_node_set_ref(nt, eln, "statements", es);
  nt_node_set_ref(nt, ifn, "predicate", pred);
  nt_node_set_ref(nt, ifn, "statements", ts);
  nt_node_set_ref(nt, ifn, "subsequent", eln);
  int stmts[3] = { w, gem >= 0 ? gem : ifn, alone ? gen : ifn };
  nt_node_set_arr(nt, body, "body", stmts, gem >= 0 ? 3 : 2);
  nt_node_set_type(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
  nt_set_safe_nav(nt, id, 0);
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  nt_node_set_ref(nt, id, "block", -1);
  if (s->blk >= 0) {
    int bc = alone ? s->blk : nt_clone_subtree(nt, s->blk);
    if (bc >= 0) nt_node_set_ref(nt, gen, "block", bc);
    c->an.pivs_hold_ready = 0;
  }
  *recv_read_out = genr;
  *generic_out = gen;
  *own_stmts_out = own_stmts;
  Scope *es2 = comp_scope_of(c, id);
  if (es2) scope_local_intern(es2, rn);
  return 1;
}

/* Finalize the rewritten generic copy call, optional `own_arm` clone, and scope stamping. */
static int bec_finish_rewrite(Compiler *c, NodeTable *nt, int id, const BecSite *s,
                              int recv_read, int generic, int own_stmts, int base, int encl) {
  int *na = (int *)malloc(sizeof(int) * (size_t)(s->an + 1));
  if (!na) return -1;
  /* (undone where the receiver's type widens to a boxed one: undo_enum_direct_calls) */
  if (generic == id && s->rt != TY_POLY && !s->bi_marked && !nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) &&
      !nt_str(nt, id, "enum_direct")) {
    AnDesugarCaches *ad = ad_caches(c);
    char was[256]; snprintf(was, sizeof was, "%s", s->name);
    nt_node_set_str(nt, id, "enum_direct", was);
    if (id < ad->bec_direct.upto) {
      SP_VEC_ENSURE(ad->bec_direct.ids, ad->bec_direct.cap, ad->bec_direct.n + 1, 32);
      ad->bec_direct.ids[ad->bec_direct.n++] = id;
    }
  }
  na[0] = recv_read;
  for (int j = 0; j < s->an; j++) na[j + 1] = s->av[j];
  int nargs = nt_new_node(nt, "ArgumentsNode");
  if (nargs < 0) { free(na); return -1; }
  nt_node_set_arr(nt, nargs, "arguments", na, s->an + 1);
  nt_node_set_ref(nt, generic, "arguments", nargs);
  free(na);
  nt_node_set_ref(nt, generic, "receiver", -1);
  { char gnb[256]; snprintf(gnb, sizeof gnb, "%s", s->gn); nt_node_set_str(nt, generic, "name", gnb); }
  an_reach_called(c, s->gn);
  if (nt_pass_flag(nt, generic, NT_PF_ENUM_SUPER) || s->bi_marked) nt_clear_builtin_call(nt, generic);
  if (s->own_arm && own_stmts != -1) {
    int g2 = nt_clone_subtree(nt, generic);
    if (g2 >= 0) {
      nt_node_set_str(nt, g2, "name", nt_str(nt, s->own_copy, "name"));
      an_reach_called(c, nt_str(nt, g2, "name"));
      if (own_stmts >= 0) nt_node_set_arr(nt, own_stmts, "body", &g2, 1);
      else {
        int st = -3 - own_stmts;
        char rn2[64]; snprintf(rn2, sizeof rn2, "__enumrecv_%s", comp_node_tag(c, id));
        int pr = enum_owner_chain(c, rn2, s->qn, s->blk >= 0);
        int ifo = nt_new_node(nt, "IfNode"), ts2 = nt_new_node(nt, "StatementsNode");
        int es2 = nt_new_node(nt, "StatementsNode"), el2 = nt_new_node(nt, "ElseNode");
        if (pr >= 0 && ifo >= 0 && ts2 >= 0 && es2 >= 0 && el2 >= 0) {
          nt_node_set_arr(nt, ts2, "body", &g2, 1);
          nt_node_set_arr(nt, es2, "body", &generic, 1);
          nt_node_set_ref(nt, el2, "statements", es2);
          nt_node_set_ref(nt, ifo, "predicate", pr);
          nt_node_set_ref(nt, ifo, "statements", ts2);
          nt_node_set_ref(nt, ifo, "subsequent", el2);
          nt_node_set_arr(nt, st, "body", &ifo, 1);
        }
      }
    }
  }
  comp_stamp_new_scope(c, base, encl);
  return 1;
}

/* A call on a receiver of a known class is made one of the copy alone (bec_finish_rewrite), with no test of a class
   that has its own method of the name. "enum_direct" keeps the name it had, and where the receiver's type has widened
   to a boxed one since, as a parameter's does when another call passes an object, the call is as it was before, to be
   rewritten with those tests: once, so that the rounds end. It runs once the round has bound the parameters and ahead
   of the splits by the receiver's class, so that they and the rewrite take the call in the same round. 1 if any was. */
int undo_enum_direct_calls(Compiler *c) {
  AnDesugarCaches *ad = ad_caches(c);
  NodeTable *nt = (NodeTable *)c->nt;
  int undone = 0;
  if (ad->bec_direct.nt != nt) { ad->bec_direct.nt = nt; ad->bec_direct.n = ad->bec_direct.upto = 0; }
  /* (a copy of such a call is one too) */
  for (; ad->bec_direct.upto < nt->count; ad->bec_direct.upto++) {
    if (nt_kind(nt, ad->bec_direct.upto) != NK_CallNode || !nt_str(nt, ad->bec_direct.upto, "enum_direct")) continue;
    SP_VEC_ENSURE(ad->bec_direct.ids, ad->bec_direct.cap, ad->bec_direct.n + 1, 32);
    ad->bec_direct.ids[ad->bec_direct.n++] = ad->bec_direct.upto;
  }
  int kept = 0;
  for (int i = 0; i < ad->bec_direct.n; i++) {
    int id = ad->bec_direct.ids[i], an = 0;
    const char *was = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "enum_direct") : NULL;
    const int *av = was && *was && nt_ref(nt, id, "receiver") < 0 ? nt_call_args(nt, id, &an) : NULL;
    if (!av || an < 1) continue;
    if (infer_type(c, av[0]) != TY_POLY) { ad->bec_direct.ids[kept++] = id; continue; }
    int args = nt_ref(nt, id, "arguments");
    int *all = sp_xmalloc(sizeof(int) * (size_t)an);
    memcpy(all, av, sizeof(int) * (size_t)an);
    char nm[256], copy[256];
    snprintf(nm, sizeof nm, "%s", was);
    snprintf(copy, sizeof copy, "%s", nt_str(nt, id, "name"));
    /* (emptied too where it goes: the receiver's parent is the call) */
    nt_node_set_arr(nt, args, "arguments", all + 1, an - 1);
    if (an == 1) nt_node_set_ref(nt, id, "arguments", -1);
    nt_node_set_ref(nt, id, "receiver", all[0]);
    nt_node_set_str(nt, id, "name", nm);
    /* (a yield's type goes by where it stands: boxed as the copy's argument, it may be an Array as a receiver) */
    int y = nt_paren_single(nt, all[0]);
    int boxed = infer_type(c, all[0]) == TY_POLY ||
                (y >= 0 && nt_kind(nt, y) == NK_YieldNode && yield_mixes_objects(c, c->nscope[y]));   /* (desugar_yield_recv_hold's) */
    if (!boxed) {
      nt_node_set_ref(nt, id, "receiver", -1);
      nt_node_set_arr(nt, args, "arguments", all, an);
      nt_node_set_ref(nt, id, "arguments", args);
      nt_node_set_str(nt, id, "name", copy);
    }
    free(all);
    if (!boxed) { ad->bec_direct.ids[kept++] = id; continue; }
    nt_node_set_str(nt, id, "enum_direct", "");
    c->an.pivs_hold_ready = 0;
    undone = 1;
  }
  ad->bec_direct.n = kept;
  return undone;
}
static int desugar_builtin_enum_calls_held(Compiler *c) {
  if (sp_builtin_enum_names_n == 0) return 0;
  AnDesugarCaches *ad = ad_caches(c);
  NodeTable *nt = (NodeTable *)c->nt;
  int restored = enum_name_alias_checks(c);
  EnumDefKindCache dk = { 0 };
  if (ad->enum_alias_bare.n) enum_alias_bare_refuse(c, &dk);
  int n0 = nt->count;
  int changed = 0;
  bec_cache_sync(c, nt, n0);
  if (ad->bec.ncalls == 0) { enum_dk_free(&dk); return restored; }
  const unsigned char *in_default = ad->bec.in_default;
  const unsigned char *chained = ad->bec.chained;
  int *defcls = (int *)malloc(sizeof(int) * 2 * (size_t)(c->nclasses + 1));
  if (!defcls) { enum_dk_free(&dk); return restored; }
  int *exact = defcls + c->nclasses + 1;
  int fi_own = -1;
  int ncalls = ad->bec.ncalls;
  const int *calls = ad->bec.calls;
  MtabMark mt_pass = mtab_mark(c);
  BecCmethodCache cm = { .ver = nt->version };
  EnumArmMemo arms = { 0 };
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (id >= n0) break;
    mtab_pop(c, mt_pass);
    if (nt_kind(nt, id) != NK_CallNode) continue;
    mtab_push_in(c, id);
    BecSite s = { 0 };
    if (!bec_prepare_call(c, nt, id, &s, &changed)) continue;
    if (bec_call_declined(c, nt, id, n0, in_default, chained, &fi_own, &dk, &s, &changed)) continue;
    if (!bec_recv_eligible(c, nt, id, &s, &cm, mt_pass, calls, ncalls, q, n0, chained, &changed)) continue;
    if (!bec_select_copy(c, nt, id, &s, &changed)) continue;
    int base = nt->count;
    int encl = c->nscope[id];
    bec_collect_poly_arms(c, nt, id, &s, &arms, defcls, exact);
    s.safe_nav = nt_safe_nav(nt, id);
    s.blk = nt_ref(nt, id, "block");
    s.range_arm = s.rt == TY_POLY && !s.safe_nav && s.blk < 0 && s.an == 0 && is_minmax_pair(s.name);
    s.scal_arm = s.rt == TY_POLY && !s.safe_nav && !s.range_arm && !s.wo_arm &&
                 (s.root_def || s.boxed_ran || nt_pass_flag(nt, s.copy, NT_PF_ENUM_OWN_DEF));
    s.wo_nd = s.wo_arm ? s.ndef : 0;
    if (s.wo_arm) { s.ndef = 0; s.own_arm = 0; }
    s.os_arm = s.rt == TY_POLY && !s.safe_nav && s.ndef == 0 && !s.wo_arm && !s.scal_arm && !s.own_arm &&
               !s.cls_arm && ostruct_member_read(c, id, s.rt);
    if (s.cls_arm && (s.safe_nav || s.range_arm || s.wo_arm || s.scal_arm || s.own_arm)) {
      if (enum_unrename(nt, id)) changed = 1;
      continue;
    }
    int recv_read = s.recv;
    int generic = id;
    /* A dynamic send's arms share one receiver node; clone it so mutating arms stay isolated. One whose evaluation acts
       stays the send's own node, which the emitter runs once and holds for the arms (emit_dsend_hold_recv): a copy of it
       would run again */
    if (nt_int(nt, id, "dyn_arm", 0) && s.recv >= 0 && !subtree_has_side_effect(c, s.recv)) {
      int rbase = nt->count;
      int rc = nt_clone_subtree(nt, s.recv);
      if (rc < 0) continue;
      comp_stamp_new_nodes(c, rbase, c->nscope[id], c->node_cbody[id]);
      nt_node_set_ref(nt, id, "receiver", rc);
      s.recv = rc;
      recv_read = rc;
    }
    int own_stmts = -1;
    if (s.ndef > 0 || s.safe_nav || s.range_arm || s.wo_arm || s.scal_arm || s.own_arm || s.os_arm || s.cls_arm) {
      if (bec_wrap_dispatch(c, nt, id, &s, defcls, exact, &recv_read, &generic, &own_stmts) < 0) goto done;
    }
    if (bec_finish_rewrite(c, nt, id, &s, recv_read, generic, own_stmts, base, encl) < 0) goto done;
    changed = 1;
  }
done:
  mtab_pop(c, mt_pass);
  for (int i = 0; i < cm.n; i++) free(cm.e[i].qn);
  free(cm.e);
  for (int i = 0; i < arms.n; i++) { free(arms.e[i].qn); free(arms.e[i].k); }
  free(arms.e);
  free(defcls);
  enum_dk_free(&dk);
  return changed || restored;
}
/* `v.map { }`, v boxed, where v may hold a class or module with a map of its own: the names desugar_builtin_enum_calls_held
   has a copy for test for one (cls_arm), and the others, whose loops the emitter writes in place over a container, had
   no arm for it and raised NoMethodError. They are split the same way:
     (t = v; if t.is_a?(Module) then t.map { } else t.map { } end) */
static int split_class_own_iterators(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const names[] = {
    "map", "collect", "select", "filter", "reject", "sum", "sort_by", "sort", "zip", "times", "uniq", "to_h",
    "each_with_object", "min", "max", "each_index", "each_char", "each_byte", "each_line", "upto", "downto", "step" };
  enum { NN = sizeof names / sizeof *names };
  int has[NN], any = 0;
  for (int i = 0; i < NN; i++) {
    int n = 0;
    comp_cmethod_candidates(c, names[i], &n);
    /* (each_with_object has a copy, which is not taken beside a class value) */
    any |= has[i] = n > 0 && (builtin_enum_name_index(names[i]) < 0 || sp_streq(names[i], "each_with_object"));
  }
  if (!any) return 0;
  /* (all asked ahead of the first rewrite: one between two asks has the receiver walk's indexes built again) */
  struct { int id, w; } *site = NULL;
  int nsite = 0, cap = 0, n0 = nt->count;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || nt_int(nt, id, "cls_iter_split", 0) || nt_int(nt, id, "enum_cls_own", 0)) continue;
    int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), w = 0;
    const char *name = nt_str(nt, id, "name");
    if (recv < 0 || !name || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_safe_nav(nt, id) || nt_int(nt, id, "dyn_arm", 0)) continue;
    while (w < NN && !(has[w] && sp_streq(names[w], name))) w++;
    if (w == NN || nt_int(nt, id, "cls_split", 0) || cls_value_block_waits(c, id)) continue;   /* (desugar_cls_value_blocks splits it, or did) */
    if (cplan_builtin_call(c, id) || infer_type(c, recv) != TY_POLY || poly_recv_cmethod_answers(c, id, names[w]) != 1) continue;
    SP_VEC_ENSURE(site, cap, nsite + 1, 16);
    site[nsite].id = id;
    site[nsite++].w = w;
  }
  for (int q = 0; q < nsite; q++) {
    int id = site[q].id, w = site[q].w, recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
    int base = nt->count, encl = c->nscope[id];
    char rn[64];
    snprintf(rn, sizeof rn, "__clsrecv_%s", comp_node_tag(c, id));
    /* (the call moves, and is copied whole for the class: each arm keeps the marks other passes left on it, without
       which they split it again, as this one does theirs) */
    int own_vis = an_call_vis_exempt(nt, id, recv), rd = nt_new_node(nt, "LocalVariableReadNode");
    int arm[2] = { -1, nt_new_node(nt, "CallNode") };
    nt_node_set_str(nt, rd, "name", rn); nt_node_set_int(nt, rd, "depth", 0);
    fwd_move_call(c, id, arm[1], "ParenthesesNode");
    nt_node_set_str(nt, arm[1], "name", names[w]);
    nt_node_set_ref(nt, arm[1], "receiver", rd);
    if (own_vis) nt_set_ignore_visibility(nt, arm[1], 1);
    arm[0] = nt_clone_subtree(nt, arm[1]);
    nt_node_set_int(nt, arm[0], "enum_cls_own", 1);
    nt_node_set_int(nt, arm[1], "cls_iter_split", 1);
    int wr = nt_new_node(nt, "LocalVariableWriteNode"), ifn = nt_new_node(nt, "IfNode"), eln = nt_new_node(nt, "ElseNode");
    nt_node_set_str(nt, wr, "name", rn); nt_node_set_int(nt, wr, "depth", 0);
    nt_node_set_ref(nt, wr, "value", recv);
    nt_node_set_ref(nt, eln, "statements", ast_stmts(nt, &arm[1], 1));
    nt_node_set_ref(nt, ifn, "predicate", enum_is_a_named(c, rn, "Module"));
    nt_node_set_ref(nt, ifn, "statements", ast_stmts(nt, &arm[0], 1));
    nt_node_set_ref(nt, ifn, "subsequent", eln);
    int st[2] = { wr, ifn };
    nt_node_set_ref(nt, id, "body", ast_stmts(nt, st, 2));
    Scope *es = comp_scope_of(c, id);
    if (es) scope_local_intern(es, rn);
    comp_stamp_new_scope(c, base, encl);
    copy_nscope_along(c, blk, nt_ref(nt, arm[0], "block"));
    c->an.pivs_hold_ready = 0;
  }
  free(site);
  return nsite > 0;
}
int desugar_builtin_enum_calls(Compiler *c) {
  /* the variable-site index held for the pass, as in the method_missing
     pass: each rewrite moved the node table's version, and the next
     recv_lacks_enumerable (an_rat_value's write sites) rebuilt the whole
     index, once per call site, every round */
  int hold = c->an.vsite_hold;
  int phold = c->an.pivs_hold;
  c->an.vsite_hold = 1;
  c->an.vsite_hold_ready = 0;
  c->an.pivs_hold = 1;
  c->an.pivs_hold_ready = 0;
  unsigned long long work = nt_work_now();
  /* (in the fixpoint this is a pass of its own, ahead of the splits by the receiver's class) */
  int changed = g_enum_late ? undo_enum_direct_calls(c) : 0;
  changed |= desugar_builtin_enum_calls_held(c);
  changed |= split_class_own_iterators(c);
  an_reach_wake_called(c);   /* (the copies the calls run now, typed in this round as the calls are) */
  nt_work_step("desugar_builtin_enum_calls", work);
  c->an.vsite_hold = hold;
  c->an.vsite_hold_ready = 0;
  c->an.pivs_hold = phold;
  c->an.pivs_hold_ready = 0;
  return changed;
}

/* ---- builtins/: Integer, Float, Comparable, Monitor (builtins/integer.rb etc,
   spliced by sp_splice_builtin_extras, spinel_parse.c). Unlike
   Enumerable, these methods take no block and never answer an
   Enumerator, so the generic def is a plain method: no block_given?
   split, no lazy-Enumerator carve-outs, no `each`-chain rule. The
   receiver rule is correspondingly simpler than desugar_builtin_enum_calls
   above: a call is rewritten only for a CONCRETE Integer/Bignum (the
   Integer container), a concrete Float (the Float container), or a
   receiver Comparable's methods can already answer without going through
   an open-ended is_a? split (the Comparable container, added with its
   own methods). A run-time-typed (poly) receiver is deliberately left on
   the existing runtime dispatch (sp_poly_int_*, sp_poly_float_* and
   friends in lib/spinel_rt.h): those already switch on the boxed tag
   correctly for every name this mechanism's first callers migrate
   (verified against CRuby per method, in each method's own probe and
   commit), so reproducing Enumerable's is_a? split here -- built for an
   open-ended set of user classes, which Integer/Float/Comparable are not
   -- would only add AST-rewrite surface for a receiver shape whose
   answer does not change. A program's own reopen (`class Integer; def
   digits`) wins the same way an Enumerable includer's own method does:
   checked per call site against the container's real class index,
   not by skipping the splice outright the way
   enumerable.rb's `module Enumerable` guard does. */
enum { SP_BX_INTEGER = 0, SP_BX_FLOAT = 1, SP_BX_COMPARABLE = 2, SP_BX_MONITOR = 3, SP_BX_N = 4 };
static const char *const sp_bx_class_name[SP_BX_N] = { "Integer", "Float", "Comparable", "Monitor" };
static const char *const sp_bx_prefix[SP_BX_N]     = { "__int_", "__flt_", "__cmp_", "__mon_" };
static int bx_of_name(const char *mn) {
  for (int k = 0; k < SP_BX_N; k++) if (mn && sp_streq(mn, sp_bx_class_name[k])) return k;
  return -1;
}


/* The placed top-level statement a reopen of the core class runs within,
   or -1 to leave it out. From `node` up, only bodies stand between: a
   statements list, a `module` or a `class` (a `class Integer` without
   `::` inside one of them is that body's own constant). Anything else (an
   `if`, a def, a block, a lambda) runs at a time only the run knows, and
   the reopen is left out, as the load order leaves it. The root of a
   required file goes on from the `require` of that file (its LoadNode)
   that runs first (bx_file_anchor). */
typedef struct {
  const NodeTable *nt; const int *par; const unsigned char *placed;
  const int *pos;   /* a placed statement's index in the load order */
  int *file;        /* per file: -2 not asked, -3 being asked, -1 none, else the anchor */
  int nfile;
  int *fld;         /* per file: the `require` of it that runs first (its anchor's), or -1 */
} BxAnchor;
static int bx_file_anchor(BxAnchor *A, int f);
static int bx_reopen_anchor(BxAnchor *A, int node, int rooted, int is_reopen) {
  const NodeTable *nt = A->nt;
  int in_body = 0;
  int at = A->par[node];
  while (at >= 0 && !A->placed[at]) {
    NodeKind ak = nt_kind(nt, at);
    if (ak == NK_ModuleNode || ak == NK_ClassNode) in_body = 1;
    else if (ak != NK_StatementsNode && ak != NK_ProgramNode && ak != NK_LoadNode) return -1;
    at = A->par[at];
  }
  if (at >= 0) {
    NodeKind ak = nt_kind(nt, at);
    /* (a placed body, or a placed `require`: a placed def, `if` or call
       with a block runs its inside later, or not at all) */
    if (ak == NK_ModuleNode || ak == NK_ClassNode) in_body = 1;
    else if (ak != NK_LoadNode) return -1;
    if (is_reopen && in_body && !rooted) return -1;
    return at;
  }
  /* the root of a file: the entry's is placed, a required one's goes on */
  if (is_reopen && in_body && !rooted) return -1;
  /* (the file that holds the node: a `#<SPINEL_SOURCE>` marker moves
     node_file to the file it shows) */
  long long sf = nt_int(nt, node, "node_src_file", -1);
  return bx_file_anchor(A, (int)(sf >= 0 ? sf : nt_int(nt, node, "node_file", 0)));
}
/* The anchor of required file f's top level: of the requires that may load
   f, the one whose anchor comes first in the load order, as CRuby loads f
   there and the later ones load nothing. -1 when one of them may run at
   another time: a require the parser marks req_deferred (in a def, a block,
   a branch, after a `return` of its file), a `load`, a require whose path
   is computed, or one in a cycle of requires; and when f has a `return`
   of its own. `module Early; require
   "shared"; end` in a file the entry requires first, and `module Late;
   require "shared"; end` in the entry, anchor shared.rb at Early's module.
   One answer per file for the pass. */
static int bx_file_anchor(BxAnchor *A, int f) {
  const NodeTable *nt = A->nt;
  if (f <= 0 || f >= A->nfile) return -1;
  if (A->file[f] != -2) return A->file[f] == -3 ? -1 : A->file[f];
  A->file[f] = -3;
  int bld = -1;
  /* (a `return` of the file's own, `return if ARGV.empty?` among its
     statements, may end the load before a later reopen) */
  int best = -1, ok = !subtree_has_return(nt, nt_root(nt, f), -1);
  NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
    int hit = (int)nt_int(nt, ld, "target_file", -1) == f;
    for (int k = 0; !hit && k < prog_load_ncand(nt, ld); k++) hit = prog_load_cand(nt, ld, k) == f;
    if (!hit && !prog_load_open(nt, ld)) continue;
    const char *how = nt_str(nt, ld, "method");
    if (prog_load_ncand(nt, ld) > 0 || prog_load_open(nt, ld) || nt_int(nt, ld, "req_deferred", 0) ||
        (how && is_load_name(how))) { ok = 0; break; }
    int a = A->placed[ld] ? ld : bx_reopen_anchor(A, ld, 1, 0);
    if (a < 0) { ok = 0; break; }
    if (best < 0 || A->pos[a] < A->pos[best]) { best = a; bld = ld; }
  }
  A->file[f] = ok ? best : -1;
  A->fld[f] = ok ? bld : -1;
  return A->file[f];
}


/* The node of the entry file that stands for node n's point in the load
   order: n, or for a node of a required file, the `require` of that file
   that runs first (bx_file_anchor), followed up to the entry; -1 where a
   file has no such `require` */
static int bx_entry_node(BxAnchor *A, int n) {
  for (int hop = 0; n >= 0 && hop <= A->nfile; hop++) {
    long long sf = nt_int(A->nt, n, "node_src_file", -1);
    int f = (int)(sf >= 0 ? sf : nt_int(A->nt, n, "node_file", 0));
    if (f == 0) return n;
    if (bx_file_anchor(A, f) < 0) return -1;
    n = A->fld[f];
  }
  return -1;
}
/* Where node a runs against node b (PROG_*): the load order's answer, or
   where that knows none (another file's region), its answer for the
   `require`s that load them (bx_entry_node) */
static int bx_order(Compiler *c, BxAnchor *A, int a, int b) {
  int r = elab_cmp(elab_point_of(c, a), elab_point_of(c, b));
  if (r != PROG_UNKNOWN) return r;
  int ea = bx_entry_node(A, a), eb = bx_entry_node(A, b);
  if (ea < 0 || eb < 0 || (ea == a && eb == b)) return PROG_UNKNOWN;
  r = elab_cmp(elab_point_of(c, ea), elab_point_of(c, eb));
  return r == PROG_SAME ? PROG_UNKNOWN : r;
}
/* The def a version stands for: its original (bx_orig_def), or itself */
static int bx_ver_def(const NodeTable *nt, int v) {
  int od = (int)nt_int(nt, v, "bx_orig_def", 0) - 1;
  return od >= 0 ? od : v;
}


/* The defs a placed statement `top` makes for reopens of the core class,
   in the order they run: a def in the body of `cur` (a reopen of the core
   class, or -1), and through module and class bodies and requires, each
   nested reopen whose anchor (xanchor) is `top`, at its place in the body.
   `class Integer; class ::Integer; def m = 1; end; def m = 2; end` makes
   the inner `m`, then the outer one, and the outer one is the method. */
typedef struct { const char *name; int shadowed; } BxHome;
typedef struct { int *def, *cls, n, cap; unsigned char *file_done; int nfile; BxHome *home; } BxSeq;
static void bx_seq_push(BxSeq *q, int def, int cls) {
  if (q->n >= q->cap) {
    q->cap = q->cap > 0 ? q->cap * 2 : 16;
    q->def = (int *)sp_xrealloc(q->def, sizeof(int) * (size_t)q->cap);
    q->cls = (int *)sp_xrealloc(q->cls, sizeof(int) * (size_t)q->cap);
    q->home = sp_xrealloc(q->home, sizeof(*q->home) * (size_t)q->cap);
  }
  q->def[q->n] = def; q->cls[q->n] = cls; q->home[q->n++] = (BxHome){0};
}
static void bx_seq_walk(const NodeTable *nt, const int *xanchor, int xcount, int top, int own_top,
                        int n, int cur, BxSeq *q) {
  if (n < 0) return;
  switch (nt_kind(nt, n)) {
  case NK_StatementsNode: {
    int bn = 0; const int *bb = nt_arr(nt, n, "body", &bn);
    for (int k = 0; k < bn; k++) bx_seq_walk(nt, xanchor, xcount, top, own_top, bb[k], cur, q);
    break; }
  case NK_ProgramNode:
    bx_seq_walk(nt, xanchor, xcount, top, own_top, nt_ref(nt, n, "statements"), cur, q);
    break;
  case NK_ClassNode: case NK_ModuleNode: {
    /* (another class's body: its defs are its own) */
    int is_top = n == top ? own_top : (n < xcount && xanchor[n] == top);
    bx_seq_walk(nt, xanchor, xcount, top, own_top, class_def_body(nt, n), is_top ? n : -1, q);
    break; }
  case NK_LoadNode: {
    /* a required file runs its top level once, where it is first required */
    int f = (int)nt_int(nt, n, "target_file", -1);
    if (f <= 0 || f >= q->nfile || q->file_done[f]) break;
    q->file_done[f] = 1;
    bx_seq_walk(nt, xanchor, xcount, top, own_top, nt_root(nt, f), -1, q);
    break; }
  case NK_DefNode:
    if (cur >= 0) bx_seq_push(q, n, cur);
    break;
  default:
    /* (the arms of the conditional defs the statement holds in its
       branches: the dispatcher, a bare def of the body, calls them) */
    if (cur >= 0) {
      int *arms = NULL, na = 0;
      cdef_stmt_arms(nt, n, &arms, &na);
      for (int k = 0; k < na; k++) bx_seq_push(q, arms[k], cur);
      free(arms);
    }
    break;
  }
}


/* The constants the program defines at the top level (top) and in a class or a module, or through a path
   (nested). One that is only the former reads the same from a copy at the top level as in the body of the def. */
typedef struct { ANameHash top, nested; int ready; } BxConsts;
static void bx_consts_build(const NodeTable *nt, BxConsts *k) {
  const int *par = nt_parents((NodeTable *)nt);
  k->ready = 1;
  for (int id = 0; id < nt->count; id++) {
    NodeKind nk = nt_kind(nt, id);
    const char *name = NULL;
    int path = 0;
    if (nk == NK_ClassNode || nk == NK_ModuleNode) {
      int cp = nt_ref(nt, id, "constant_path");
      name = nt_str(nt, cp >= 0 ? cp : id, "name");
      path = cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode && nt_ref(nt, cp, "parent") >= 0;
    }
    else if (nk == NK_ConstantWriteNode || nk == NK_ConstantTargetNode || nk == NK_ConstantOrWriteNode ||
             nk == NK_ConstantAndWriteNode || nk == NK_ConstantOperatorWriteNode) name = nt_str(nt, id, "name");
    else if (nk == NK_ConstantPathNode) {
      /* (a read through a path says nothing, but a write's target is one too) */
      int w = par[id];
      if (w < 0 || nt_kind(nt, w) == NK_CallNode || nt_kind(nt, w) == NK_StatementsNode) continue;
      name = nt_str(nt, id, "name");
      path = nt_ref(nt, id, "parent") >= 0;
      if (!path || nt_kind(nt, w) == NK_ClassNode || nt_kind(nt, w) == NK_ModuleNode) continue;
    }
    else if (nk == NK_CallNode && nt_name_is(nt, id, SYM_CONST_SET)) {
      int an; const int *av = nt_call_args(nt, id, &an);
      name = an >= 1 ? vis_arg_name(nt, av[0]) : NULL;
      path = 1;
    }
    if (!name) continue;
    for (int a = par[id]; a >= 0 && !path; a = par[a]) path = nt_is_module_body_kind(nt_kind(nt, a));
    anh_add(path ? &k->nested : &k->top, name);
  }
}
static int bx_const_is_top(const NodeTable *nt, int id, BxConsts *k) {
  const char *name = nt_str(nt, id, "name");
  if (!k->ready) bx_consts_build(nt, k);
  return name && !anh_has(&k->nested, name) && (anh_has(&k->top, name) || is_builtin_toplevel_const(name));
}

/* Can a copy outside the defining body account for each bare constant?
   For an included method, keep the direct writes preceding the def. */
static int bx_const_reads_ok(const NodeTable *nt, int id, const ANameHash *writes, const char *home, BxConsts *k) {
  if (id < 0 || id >= nt->count) return 1;
  if (nt_kind(nt, id) == NK_ConstantReadNode)
    return (home && sp_streq(home, nt_str(nt, id, "name"))) ||
           (writes && !nt_int(nt, id, "root_anchored", 0) && anh_has(writes, nt_str(nt, id, "name"))) ||
           bx_const_is_top(nt, id, k);
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); )
    if (!bx_const_reads_ok(nt, ch, writes, home, k)) return 0;
  return 1;
}

static void bx_qualify_consts(NodeTable *nt, int clone, BxHome home, BxConsts *k) {
  int n = 0;
  int *ids = nt_subtree_ids(nt, &clone, 1, &n);
  for (int i = 0; i < n; i++) {
    int id = ids[i];
    if (nt_kind(nt, id) != NK_ConstantReadNode || bx_const_is_top(nt, id, k)) continue;
    /* A top-level module can name itself to call its module functions.
       Only constants defined inside it need the lexical prefix. */
    if ((!home.shadowed || nt_int(nt, id, "root_anchored", 0)) && sp_streq(home.name, nt_str(nt, id, "name"))) continue;
    int path = incl_const_path_node(nt, id, home.name);
    nt_node_set_type(nt, id, "ConstantPathNode");
    nt_node_set_ref(nt, id, "parent", path);
    nt_node_set_int(nt, id, "lexical_read", 1);
  }
  free(ids);
}

/* An own reopen's clone, with the clones of the earlier defs of its name
   it replaced (bx_prev): blank them all */
static void bx_blank_versions(NodeTable *nt, int d) {
  while (d >= 0) {
    int p = (int)nt_int(nt, d, "bx_prev", 0) - 1;
    nt_subtree_blank(nt, d);
    d = p;
  }
}


/* Version chain head (bx_prev) gains the def d the walk did not place (in
   a reopen under an `if`, say) as a version with no clone (bx_opaque), at
   its place in the load order, that of the top-level statement that holds
   it: a call ahead of that keeps the versions before it, and one at or
   after it takes the ordinary path. The new
   head; or, where d may run within a def, a block or a lambda, or its
   order against a version is unknown, -1 with every version blanked */
static int bx_insert_opaque(Compiler *c, BxAnchor *A, int head, int d) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = nt_parents(nt);
  int ok = 1, newer = -1, v = head, at = d;
  /* (its point: the statement of its file's top level that holds it) */
  for (int a = par[d]; a >= 0 && ok; a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    ok = k != NK_DefNode && k != NK_BlockNode && k != NK_LambdaNode;
    if (k == NK_StatementsNode && par[a] >= 0 && nt_kind(nt, par[a]) == NK_ProgramNode) break;
    at = a;
  }
  while (ok && v >= 0) {
    int r = bx_order(c, A, bx_ver_def(nt, v), at);
    if (r == PROG_BEFORE) break;
    if (r != PROG_AFTER) ok = 0;
    else { newer = v; v = (int)nt_int(nt, v, "bx_prev", 0) - 1; }
  }
  int op = ok ? nt_new_node(nt, "NilNode") : -1;
  if (op < 0) { bx_blank_versions(nt, head); return -1; }
  nt_pass_flag_set(nt, op, NT_PF_BX_OPAQUE);
  nt_node_set_int(nt, op, "bx_orig_def", at + 1);
  if (v >= 0) nt_node_set_int(nt, op, "bx_prev", v + 1);
  if (newer < 0) return op;
  nt_node_set_int(nt, newer, "bx_prev", op + 1);
  return head;
}


/* Has each version of a method (gd, then each it replaced, bx_prev) run
   its def by the time code in closure node cl can run? Each def runs
   ahead of cl's own definition, or cl is a top-level def whose name is
   called only outside any def, block or lambda, after each version's def
   (a name some call can reach by a value, `send(:look)`, is not settled). */
static int bx_closure_settled(Compiler *c, BxAnchor *A, int cl, int gd) {
  const NodeTable *nt = c->nt;
  int early = 1;
  for (int v = gd; v >= 0; v = (int)nt_int(nt, v, "bx_prev", 0) - 1)
    if (bx_order(c, A, bx_ver_def(nt, v), cl) != PROG_BEFORE) { early = 0; break; }
  if (early) return 1;
  if (nt_kind(nt, cl) != NK_DefNode || nt_ref(nt, cl, "receiver") >= 0) return 0;
  const int *par = nt_parents((NodeTable *)nt);
  for (int a = par[cl]; a >= 0; a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k != NK_StatementsNode && k != NK_ProgramNode) return 0;
  }
  const char *dn = nt_str(nt, cl, "name");
  if (!dn) return 0;
  /* the name as a value: a Symbol or String of it, one made at run time
     (an interpolated Symbol, to_sym, intern, a send or method by a name
     that is no literal) or code given as a String */
  for (int i = 0; i < nt->count; i++) {
    NodeKind k = nt_kind(nt, i);
    if (k == NK_InterpolatedSymbolNode) return 0;
    if (k == NK_SymbolNode || k == NK_StringNode) {
      const char *v = nt_str(nt, i, k == NK_SymbolNode ? "value" : "content");
      const char *u = nt_str(nt, i, "unescaped");
      if ((v && sp_streq(v, dn)) || (u && sp_streq(u, dn))) return 0;
    }
    if (k == NK_CallNode) {
      const char *n = nt_str(nt, i, "name");
      if (n && (is_code_eval_name(n) || is_symbol_conversion(n))) return 0;
      /* a send, method or respond_to? by a name the run makes */
      if (n && is_method_name_reflection(n)) {
        int ac; const int *av = nt_call_args(nt, i, &ac);
        NodeKind k0 = ac >= 1 && av ? nt_kind(nt, av[0]) : NK_NONE;
        if (ac >= 1 && k0 != NK_SymbolNode && k0 != NK_StringNode) return 0;
      }
    }
  }
  int any = 0;
  for (int call = an_calls_named_first(c, dn); call >= 0; call = an_calls_named_next(call)) {
    if (nt_kind(nt, call) != NK_CallNode || !sp_streq(nt_str(nt, call, "name"), dn)) continue;
    any = 1;
    for (int a = par[call]; a >= 0; a = par[a]) {
      NodeKind k = nt_kind(nt, a);
      if (k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode) return 0;
    }
    for (int v = gd; v >= 0; v = (int)nt_int(nt, v, "bx_prev", 0) - 1)
      if (bx_order(c, A, bx_ver_def(nt, v), call) != PROG_BEFORE) return 0;
  }
  return any;
}
/* A private helper clone of an instance def `def_node` whose self is the
   leading `__self` parameter, with its self reads and receiverless calls
   rewritten onto that local (as desugar_builtin_scalar_defs makes its
   per-call copies). Used by an unbound capture of a reopened Integer
   method, whose wrapper takes a receiver that may be a fixnum or a boxed
   Bignum. -1 on failure. */
int bam_boxed_reopen_clone(Compiler *c, int def_node, const char *name) {
  NodeTable *nt = (NodeTable *)c->nt;
  BiRoots br = { .n = 0 };
  int copy = nt_clone_subtree(nt, def_node);
  if (copy < 0) return -1;
  bi_self_to_local(nt, &br, copy, "Integer", 1);
  int pn = nt_ref(nt, copy, "parameters");
  if (pn < 0) {
    pn = nt_new_node(nt, "ParametersNode");
    if (pn < 0) { bi_roots_free(&br); return -1; }
    nt_node_set_ref(nt, copy, "parameters", pn);
  }
  int spself = nt_new_node(nt, "RequiredParameterNode");
  if (spself < 0) { bi_roots_free(&br); return -1; }
  nt_node_set_str(nt, spself, "name", "__self");
  nt_arr_prepend(nt, pn, "requireds", spself);
  nt_node_set_str(nt, copy, "name", name);
  nt_pass_flag_set(nt, copy, NT_PF_PRIVATE_HELPER);
  bi_roots_free(&br);
  return copy;
}

typedef struct {
  int *gdef[SP_BX_N];
  char **odef_name[SP_BX_N];
  int *odef_def[SP_BX_N];
  int odef_n[SP_BX_N];
  int odef_cap[SP_BX_N];
  BxConsts consts;
} BxTables;

static void bx_tables_init(BxTables *T) {
  memset(&T->consts, 0, sizeof T->consts);
  for (int bx = 0; bx < SP_BX_N; bx++) {
    int n = sp_builtin_extra_names_n(bx);
    T->gdef[bx] = n > 0 ? (int *)sp_xmalloc(sizeof(int) * (size_t)n) : NULL;
    for (int i = 0; i < n; i++) T->gdef[bx][i] = -1;
    T->odef_name[bx] = NULL;
    T->odef_def[bx] = NULL;
    T->odef_n[bx] = 0;
    T->odef_cap[bx] = 0;
  }
}

static void bx_tables_free(NodeTable *nt, BxTables *T, int blank) {
  anh_free(&T->consts.top);
  anh_free(&T->consts.nested);
  for (int bx = 0; bx < SP_BX_N; bx++) {
    int n = sp_builtin_extra_names_n(bx);
    if (blank && T->gdef[bx])
      for (int i = 0; i < n; i++) if (T->gdef[bx][i] >= 0) bx_blank_versions(nt, T->gdef[bx][i]);
    free(T->gdef[bx]);
    for (int i = 0; i < T->odef_n[bx]; i++) {
      if (blank && T->odef_def[bx][i] >= 0) bx_blank_versions(nt, T->odef_def[bx][i]);
      free(T->odef_name[bx][i]);
    }
    free(T->odef_name[bx]);
    free(T->odef_def[bx]);
  }
}

static int bx_tables_find(const BxTables *T, int bx, const char *name) {
  int idx = sp_builtin_extra_name_index(bx, name);
  if (idx >= 0 && T->gdef[bx] && T->gdef[bx][idx] >= 0) return T->gdef[bx][idx];
  if (!name) return -1;
  for (int m = 0; m < T->odef_n[bx]; m++)
    if (sp_streq(T->odef_name[bx][m], name) && T->odef_def[bx][m] >= 0) return T->odef_def[bx][m];
  return -1;
}

static void bx_nb_push(int **nb, int *nbn, int *cap, int node) {
  if (*nbn >= *cap) {
    *cap = *cap > 0 ? *cap * 2 : 64;
    *nb = (int *)sp_xrealloc(*nb, sizeof(int) * (size_t)*cap);
  }
  (*nb)[(*nbn)++] = node;
}

static int bx_prepend_self_param(NodeTable *nt, int def) {
  int pn = nt_ref(nt, def, "parameters");
  if (pn < 0) {
    pn = nt_new_node(nt, "ParametersNode");
    if (pn < 0) return 0;
    nt_node_set_ref(nt, def, "parameters", pn);
  }
  int spself = nt_new_node(nt, "RequiredParameterNode");
  if (spself < 0) return 0;
  nt_node_set_str(nt, spself, "name", "__self");
  nt_arr_prepend(nt, pn, "requireds", spself);
  return 1;
}

static void bx_init_anchors(Compiler *c, const int *tb, int tn, int xcount,
                            int **out_xanchor, unsigned char **out_is_anchor,
                            unsigned char **out_xnest, int *out_nx, BxAnchor *out_A) {
  NodeTable *nt = (NodeTable *)c->nt;
  int *xanchor = (int *)sp_xmalloc(sizeof(int) * (size_t)(xcount + 1));
  unsigned char *is_anchor = (unsigned char *)sp_xcalloc((size_t)xcount + 1, 1);
  /* a reopen in a module or class body (`module Scope; class ::Integer`):
     a bare constant in its methods is looked up in Scope first, which the
     copy below, made outside Scope, reads differently */
  unsigned char *xnest = (unsigned char *)sp_xcalloc((size_t)xcount + 1, 1);
  for (int i = 0; i <= xcount; i++) xanchor[i] = -1;
  const int *par = nt_parents(nt);
  unsigned char *placed = (unsigned char *)sp_xcalloc((size_t)xcount + 1, 1);
  int *pos = (int *)sp_xmalloc(sizeof(int) * ((size_t)xcount + 1));
  for (int i = 0; i <= xcount; i++) pos[i] = -1;
  for (int i = 0; i < tn; i++)
    if (tb[i] >= 0 && tb[i] < xcount) { placed[tb[i]] = 1; if (pos[tb[i]] < 0) pos[tb[i]] = i; }
  int nfile = nt_nroots(nt);
  int *fanchor = (int *)sp_xmalloc(sizeof(int) * ((size_t)nfile + 1));
  int *fld = (int *)sp_xmalloc(sizeof(int) * ((size_t)nfile + 1));
  for (int i = 0; i <= nfile; i++) { fanchor[i] = -2; fld[i] = -1; }
  *out_A = (BxAnchor){ nt, par, placed, pos, fanchor, nfile, fld };
  int nx = 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    if (placed[k] || !class_def_opens_frame(nt, k)) continue;
    int cp0 = nt_ref(nt, k, "constant_path");
    if (cp0 < 0 || bx_of_name(key_name(c, cp0)) < 0) continue;
    int rooted = nt_kind(nt, cp0) == NK_ConstantPathNode && nt_ref(nt, cp0, "parent") < 0;
    int bare = nt_kind(nt, cp0) == NK_ConstantReadNode;
    if (!rooted && !bare) continue;
    int at = bx_reopen_anchor(out_A, k, rooted, 1);
    if (at < 0 || at >= xcount) continue;
    xanchor[k] = at;
    is_anchor[at] = 1;
    nx++;
    for (int p = par[k]; p >= 0 && nt_kind(nt, p) != NK_ProgramNode; p = par[p])
      if (nt_is_module_body_kind(nt_kind(nt, p))) { xnest[k] = 1; break; }
  }
  /* (each file's answer now, while the parent map is this one) */
  for (int f = 1; f < nfile; f++) (void)bx_file_anchor(out_A, f);
  *out_xanchor = xanchor;
  *out_is_anchor = is_anchor;
  *out_xnest = xnest;
  *out_nx = nx;
}

static void bx_free_anchor(BxAnchor *A) {
  free((void *)A->placed);
  free((void *)A->pos);
  free(A->file);
  free(A->fld);
}

/* A Bignum needs a copy of a method included in Integer. Record included
   methods before the class's own definitions, in reverse lookup order. */
enum { BX_OWN = 1, BX_INCLUDED = 2 };

static void bx_group_defs(const NodeTable *nt, const int *parent, const ScgQual *q, int g, int cls, char *seen, BxConsts *consts, BxSeq *out) {
  if (g < 0 || seen[g]) return;
  seen[g] = 1;
  for (int x = q->head[g]; x >= 0; x = q->next[x]) {   /* Included methods precede the module's own. */
    int inc[64], n = scg_qual_includes(nt, parent, q, x, 0, inc, 64);
    for (int k = n - 1; k >= 0; k--) bx_group_defs(nt, parent, q, inc[k], cls, seen, consts, out);
  }
  for (int x = q->head[g]; x >= 0; x = q->next[x]) {
    if (nt_kind(nt, x) != NK_ModuleNode) continue;
    int body = class_def_body(nt, x), bn = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    ANameHash writes = {0};
    for (int k = 0; k < bn; k++) {
      if (nt_kind(nt, bb[k]) == NK_ConstantWriteNode) {
        anh_add(&writes, nt_str(nt, bb[k], "name"));
        continue;
      }
      /* (a class or a module written there is a constant of it as well) */
      int cp = nt_kind(nt, bb[k]) == NK_ClassNode || nt_kind(nt, bb[k]) == NK_ModuleNode ? nt_ref(nt, bb[k], "constant_path") : -1;
      if (cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode) {
        anh_add(&writes, nt_str(nt, cp, "name"));
        continue;
      }
      if (nt_kind(nt, bb[k]) == NK_DefNode) {
        bx_seq_push(out, bb[k], cls);
        if (incl_const_path_ok(q->qn[x]) && bx_const_reads_ok(nt, bb[k], &writes, q->qn[x], consts))
          out->home[out->n - 1] = (BxHome){q->qn[x], anh_has(&writes, q->qn[x])};
        continue;
      }
      int *arms = NULL, na = 0;
      cdef_stmt_arms(nt, bb[k], &arms, &na);
      for (int j = 0; j < na; j++) bx_seq_push(out, arms[j], cls);
      free(arms);
    }
    anh_free(&writes);
  }
}

static void bx_include_defs(NodeTable *nt, int cls, const int *bb, int bn, ScgQual *q, int *n0, BxConsts *consts, BxSeq *seq) {
  int k = 0;
  while (k < bn && !(nt_kind(nt, bb[k]) == NK_CallNode && nt_name_is(nt, bb[k], SYM_INCLUDE))) k++;
  if (k == bn) return;
  const int *parent = nt_parents(nt);
  if (!q->qn) {
    *n0 = nt->count;
    scg_qual_build(nt, parent, *n0, q);
  }
  int inc[64], n = scg_qual_includes(nt, parent, q, cls, 0, inc, 64);
  char *seen = sp_xcalloc((size_t)q->names.n + 1, 1);
  for (int i = n - 1; i >= 0; i--) bx_group_defs(nt, parent, q, inc[i], cls, seen, consts, seq);
  free(seen);
}

static int bx_register_reopen_def(Compiler *c, BiRoots *br, BxTables *T, int def, int ocls,
                                  int xcount, const unsigned char *xnest, int included, BxHome home) {
  NodeTable *nt = (NodeTable *)c->nt;
  int ocp = nt_ref(nt, ocls, "constant_path");
  const char *mn = ocp >= 0 ? key_name(c, ocp) : nt_str(nt, ocls, "name");
  int bx = bx_of_name(mn);
  if (bx < 0 || sp_builtin_extra_names_n(bx) == 0) return 0;
  /* `def self.times`: a method of the class, never the instance generic for `3.times` */
  if (nt_ref(nt, def, "receiver") >= 0) return 0;
  const char *name = nt_str(nt, def, "name");
  if (!name) return 0;
  if (included) {
    const char *owner = builtin_method_owner("Integer", name);
    if (sp_builtin_extra_name_index(bx, name) >= 0 || (owner && sp_streq(owner, "Integer"))) return 0;
    int prev = bx_tables_find(T, bx, name);
    if (prev >= 0 && nt_int(nt, prev, "bx_own", 0) != BX_INCLUDED) return 0;
  }
  /* a method the body leaves private or protected (`private :m`, a bare `private`
     above it): its copy serves the class's own calls (bare, `self.`), and a call
     with another receiver keeps its name, so the visibility check refuses it
     (bx_closed, below). Each version has its own (bi_version_visibility) */
  int byname = 0, closed = bi_version_visibility(nt, def, &byname) != BVIS_PUBLIC;
  int pn0 = nt_ref(nt, def, "parameters");
  int shape_ok = 1;
  /* keywords and a **rest clone too: a call with a block (`3.times { }`) that
     the generic does not take stays on the builtin iteration, which ignores the
     reopen and types the call as the reopen's answer */
  if (pn0 >= 0) { int psn = 0; nt_arr(nt, pn0, "posts", &psn); if (psn > 0) shape_ok = 0; }
  /* a method of a reopen in a module body that reads a bare constant (xnest):
     `module Scope; TOKEN = :nested; class ::Integer; def token = TOKEN` reads
     Scope::TOKEN, and the copy would read the top-level TOKEN. It stands the
     name down as below, and a call on a Bignum is refused. */
  if (!home.name && (included || (ocls < xcount && xnest[ocls])) && !bx_const_reads_ok(nt, def, NULL, NULL, &T->consts)) shape_ok = 0;
  if (included && (nt_subtree_has_kind(nt, def, NK_SuperNode) ||
                   nt_subtree_has_kind(nt, def, NK_ForwardingSuperNode))) shape_ok = 0;
  /* An included method becomes available after both its definition
     and the reopening that includes its module. */
  int origin = included && elab_cmp(elab_point_of(c, ocls), elab_point_of(c, def)) == PROG_AFTER ? ocls : def;
  int bi = sp_builtin_extra_name_index(bx, name);
  if (!shape_ok) {
    /* A reopen this registration cannot clone (post-splat parameters) still
       REPLACES the name for the program. Stand the generic down as a version
       with no clone (bx_opaque), so calls at or after it take the ordinary path. */
    int op = nt_new_node(nt, "NilNode");
    if (op < 0) return 0;
    nt_pass_flag_set(nt, op, NT_PF_BX_OPAQUE);
    if (included) nt_node_set_int(nt, op, "bx_own", BX_INCLUDED);
    nt_node_set_int(nt, op, "bx_orig_def", origin + 1);
    if (bi >= 0 && T->gdef[bx]) {
      int g = T->gdef[bx][bi];
      if (g >= 0 && nt_int(nt, g, "bx_orig_def", 0)) nt_node_set_int(nt, op, "bx_prev", g + 1);
      else if (g >= 0) nt_subtree_blank(nt, g);
      T->gdef[bx][bi] = op;
    } else {
      for (int m = 0; m < T->odef_n[bx]; m++)
        if (T->odef_def[bx][m] >= 0 && sp_streq(T->odef_name[bx][m], name)) {
          nt_node_set_int(nt, op, "bx_prev", T->odef_def[bx][m] + 1);
          T->odef_def[bx][m] = op;
        }
    }
    return 0;
  }
  int clone = nt_clone_subtree(nt, def);
  if (clone < 0) return 0;
  if (home.name) bx_qualify_consts(nt, clone, home, &T->consts);
  /* (the def it copies, which stands at a point of the program:
     desugar_builtin_scalar_calls keeps a call ahead of it builtin) */
  nt_node_set_int(nt, clone, "bx_orig_def", origin + 1);
  if (!bx_prepend_self_param(nt, clone)) return 0;
  bi_self_to_local(nt, br, clone, mn, 1);
  char gn[256];
  snprintf(gn, sizeof gn, "%s%s", sp_bx_prefix[bx], name);
  nt_node_set_str(nt, clone, "name", gn);
  if (closed) nt_node_set_int(nt, clone, "bx_closed", 1);
  if (byname) nt_node_set_int(nt, clone, "bx_vis_byname", 1);
  /* An earlier own def of the name stays, as the version a call ahead of this
     def runs (bx_prev); the spliced generic goes. */
  if (bi >= 0) {
    if (T->gdef[bx][bi] >= 0) {
      if (nt_int(nt, T->gdef[bx][bi], "bx_orig_def", 0)) nt_node_set_int(nt, clone, "bx_prev", T->gdef[bx][bi] + 1);
      else nt_subtree_blank(nt, T->gdef[bx][bi]);
    }
    T->gdef[bx][bi] = clone;
    /* (`module Comparable; def clamp`: a method of the program's, as its `def >` is, for every value Comparable is in) */
    if (bx == SP_BX_COMPARABLE) nt_node_set_int(nt, clone, "bx_own", BX_OWN);
  } else {
    /* a method the program adds, not one builtins/ defines (bx_recv_takes) */
    nt_node_set_int(nt, clone, "bx_own", included ? BX_INCLUDED : BX_OWN);
    int j = -1;
    for (int m = 0; m < T->odef_n[bx]; m++)
      if (sp_streq(T->odef_name[bx][m], name)) { j = m; break; }
    if (j >= 0) {
      if (T->odef_def[bx][j] >= 0) nt_node_set_int(nt, clone, "bx_prev", T->odef_def[bx][j] + 1);
      T->odef_def[bx][j] = clone;
    } else {
      if (T->odef_n[bx] >= T->odef_cap[bx]) {
        int newcap = T->odef_cap[bx] > 0 ? T->odef_cap[bx] * 2 : 8;
        T->odef_name[bx] = (char **)sp_xrealloc(T->odef_name[bx], sizeof(char *) * (size_t)newcap);
        T->odef_def[bx] = (int *)sp_xrealloc(T->odef_def[bx], sizeof(int) * (size_t)newcap);
        T->odef_cap[bx] = newcap;
      }
      T->odef_name[bx][T->odef_n[bx]] = sp_xstrdup(name);
      T->odef_def[bx][T->odef_n[bx]] = clone;
      T->odef_n[bx]++;
    }
  }
  return 1;
}

static void bx_mark_unseen_reopens(Compiler *c, BxAnchor *A, BxTables *T, int xcount, const unsigned char *bx_seen) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* A def of the core class's method the walk did not reach (in a reopen under
     an `if` or in a block, wrapped in `private`, or in a file with no anchor)
     may replace the copied method where the walk cannot tell: join versions as
     bx_opaque so calls at or after it take the ordinary path. */
  for (int d = 0; d < xcount; d++) {
    if (nt_kind(nt, d) != NK_DefNode || bx_seen[d] || nt_ref(nt, d, "receiver") >= 0 ||
        nt_int(nt, d, "node_bi", 0)) continue;
    const char *name = nt_str(nt, d, "name");
    const int *par = nt_parents(nt);   /* (asked again for each def: bx_insert_opaque adds nodes) */
    int ct = par[d];
    while (ct >= 0 && !nt_is_scope_owner_kind(nt_kind(nt, ct)) && nt_kind(nt, ct) != NK_ProgramNode) ct = par[ct];
    if (!name || ct < 0 || !class_def_opens_frame(nt, ct)) continue;
    int cp = nt_ref(nt, ct, "constant_path");
    int bx = cp >= 0 ? bx_of_name(key_name(c, cp)) : -1;
    if (bx < 0) continue;
    /* (`class ::Integer`, or a `class Integer` in no other body) */
    if (nt_kind(nt, cp) != NK_ConstantPathNode || nt_ref(nt, cp, "parent") >= 0) {
      if (nt_kind(nt, cp) != NK_ConstantReadNode) continue;
      int p = par[ct];
      while (p >= 0 && !nt_is_scope_owner_kind(nt_kind(nt, p)) && nt_kind(nt, p) != NK_ProgramNode) p = par[p];
      if (p >= 0 && nt_kind(nt, p) != NK_ProgramNode && nt_kind(nt, p) != NK_DefNode) continue;
    }
    int bi = sp_builtin_extra_name_index(bx, name);
    if (bi >= 0 && T->gdef[bx] && T->gdef[bx][bi] >= 0)
      T->gdef[bx][bi] = bx_insert_opaque(c, A, T->gdef[bx][bi], d);
    for (int m = 0; m < T->odef_n[bx]; m++)
      if (T->odef_def[bx][m] >= 0 && sp_streq(T->odef_name[bx][m], name))
        T->odef_def[bx][m] = bx_insert_opaque(c, A, T->odef_def[bx][m], d);
  }
}

static int bx_clone_site_copy(NodeTable *nt, int ver, int in_copy, const char *cn,
                              int **nb, int *nbn, int *cap) {
  int cbase = nt->count;
  int copy = nt_clone_subtree(nt, ver);
  if (copy < 0) return -1;
  /* the calls in the copy the clone did not bring a copy for are its sites,
     the walk reaches them below */
  nt_node_set_int(nt, copy, "bx_def", ver);
  nt_node_set_int(nt, copy, "bx_in_copy", in_copy);
  for (int j = cbase; j < nt->count; j++)
    if (j != copy && nt_kind(nt, j) == NK_CallNode && nt_int(nt, j, "bx_copy", -1) < 0)
      nt_node_set_int(nt, j, "bx_in_copy", copy);
  nt_node_set_str(nt, copy, "name", cn);
  nt_pass_flag_set(nt, copy, NT_PF_PRIVATE_HELPER);   /* no Ruby method (comp_scope_is_private_helper) */
  bx_nb_push(nb, nbn, cap, copy);
  return copy;
}

/* Does a `remove_method :name` of the program name the method? (Asked of the tree: this runs ahead of the record.) */
static int bx_name_removed(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  for (int call = an_calls_named_first(c, "remove_method"); call >= 0; call = an_calls_named_next(call)) {
    if (nt_kind(nt, call) != NK_CallNode || !sp_streq(nt_str(nt, call, "name"), "remove_method")) continue;
    int ac = 0; const int *av = nt_call_args(nt, call, &ac);
    for (int a = 0; a < ac; a++) {
      const char *v = vis_arg_name(nt, av[a]);
      if (v && sp_streq(v, name)) return 1;
    }
  }
  return 0;
}
static void bx_instantiate_call_sites(Compiler *c, BxAnchor *A, const BxTables *T, int n0,
                                      int **nb, int *nbn, int *cap) {
  NodeTable *nt = (NodeTable *)c->nt;
  AnDesugarCaches *ad = ad_caches(c);
  /* one copy per call site, exactly as desugar_builtins does for enumerable.rb
     (a shared definition would carry the union of every call site's argument
     types onto every site). The program's own sites come in prog_sort order;
     sites inside cloned copies follow after site_lo. */
  int site_lo = nt->count, nfirst = 0;
  int *first = (int *)sp_xmalloc(sizeof(int) * (size_t)(n0 > 0 ? n0 : 1));
  for (int id = 0; id < n0; id++) if (nt_kind(nt, id) == NK_CallNode) first[nfirst++] = id;
  prog_sort(c, first, nfirst, NULL);
  /* the program's calls in a def, a block or a lambda (they run later):
     the outermost such node, plus one; 0 for a call outside them */
  int *site_closure = (int *)sp_xcalloc((size_t)n0 + 1, sizeof(int));
  const int *par = nt_parents(nt);
  for (int q = 0; q < nfirst; q++)
    for (int a = par[first[q]]; a >= 0; a = par[a])
      if (nt_is_callable_kind(nt_kind(nt, a))) site_closure[first[q]] = a + 1;
  for (int q = 0; ; q++) {
    int id = q < nfirst ? first[q] : site_lo + (q - nfirst);
    if (id >= nt->count) break;
    if (nt_kind(nt, id) != NK_CallNode) continue;
    if (id >= site_lo && (nt_int(nt, id, "bx_copy", -1) >= 0 || nt_int(nt, id, "bx_in_copy", -1) < 0)) continue;
    /* (a forwarder's call of the builtin's method an alias captured, prim_alias_rewrite_stmt) */
    if (nt_int(nt, id, "prim_alias_call", 0)) continue;
    /* (nor a call marked the builtin's own, a dispatch's test of its version cell among them) */
    if (cplan_builtin_call(c, id)) continue;
    const char *cn0 = nt_str(nt, id, "name");
    /* a send of a literal name (`3.send(:near, 3)`), which desugar_public_send_recv retargets onto the name later */
    int sent_lit = 0, pub_sent = cn0 && sp_streq(cn0, "public_send");
    if (cn0 && is_send_family(cn0) && nt_ref(nt, id, "receiver") >= 0) {
      int sa = 0; const int *sv = nt_call_args(nt, id, &sa);
      NodeKind sk = sa >= 1 ? nt_kind(nt, sv[0]) : NK_NilNode;
      const char *sn = sk == NK_SymbolNode ? nt_str(nt, sv[0], "value") : sk == NK_StringNode ? nt_str(nt, sv[0], "content") : NULL;
      if (sn && *sn) { cn0 = sn; sent_lit = 1; }
    }
    int bx = -1, gd = -1;
    for (int k = 0; k < SP_BX_N && gd < 0; k++) {
      int found = bx_tables_find(T, k, cn0);
      if (found >= 0) { bx = k; gd = found; }
    }
    if (gd < 0) continue;
    /* (a def a remove_method takes away again: the ordinary call asks the record whether it is there) */
    if (bx_name_removed(c, cn0)) continue;
    /* (a reopening of Integer and a method the program adds to `module Comparable` of the same name) */
    int alt_gd = -1, alt_bx = -1;
    if (bx == SP_BX_INTEGER && cn0) {
      alt_gd = bx_tables_find(T, SP_BX_COMPARABLE, cn0);
      if (alt_gd >= 0 && (nt_int(nt, alt_gd, "bx_prev", 0) > 0 || nt_pass_flag(nt, alt_gd, NT_PF_BX_OPAQUE) || nt_int(nt, alt_gd, "bx_closed", 0)))
        alt_gd = -1;
      alt_bx = SP_BX_COMPARABLE;
      /* (a send takes the Comparable copy first, as below, and Integer's beside it) */
      if (alt_gd >= 0 && sent_lit && !nt_int(nt, gd, "bx_prev", 0) && !nt_pass_flag(nt, gd, NT_PF_BX_OPAQUE) && !nt_int(nt, gd, "bx_closed", 0)) {
        int t = gd; gd = alt_gd; alt_gd = t; bx = SP_BX_COMPARABLE; alt_bx = SP_BX_INTEGER;
      }
    }
    /* (public_send of a private or protected method: NoMethodError, as the ordinary call raises) */
    if (sent_lit && pub_sent && nt_int(nt, gd, "bx_closed", 0)) continue;
    if (sent_lit && ((bx != SP_BX_COMPARABLE && bx != SP_BX_INTEGER) || !nt_int(nt, gd, "bx_own", 0) || nt_int(nt, gd, "bx_prev", 0) > 0 || nt_pass_flag(nt, gd, NT_PF_BX_OPAQUE))) continue;
    /* a private or protected method's copy takes no call with an explicit receiver other than self (`__self`) */
    int multi = nt_int(nt, gd, "bx_prev", 0) > 0;
    if (nt_int(nt, gd, "bx_closed", 0) && !multi) {
      int r = nt_ref(nt, id, "receiver");
      const char *rn = r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode ? nt_str(nt, r, "name") : NULL;
      if (r >= 0 && nt_kind(nt, r) != NK_SelfNode && !(rn && sp_streq(rn, "__self"))) continue;
    }
    int in_copy = (int)nt_int(nt, id, "bx_in_copy", -1), rec = -1;
    for (int a = in_copy; a >= 0 && rec < 0; a = (int)nt_int(nt, a, "bx_in_copy", -1))
      if ((int)nt_int(nt, a, "bx_def", -1) == gd) rec = a;
    if (rec >= 0) {
      nt_node_set_int(nt, id, "bx_copy", rec);
      nt_node_set_int(nt, id, "bx_container", bx);
      continue;
    }
    int closure = id >= n0 || site_closure[id];
    /* (the program's only def of a name the class's builtin answers, `class Integer; def succ`) */
    int own_builtin = !multi && !nt_pass_flag(nt, gd, NT_PF_BX_OPAQUE) && cn0 && builtin_method_known(sp_bx_class_name[bx], cn0) &&
                      sp_builtin_extra_name_index(bx, cn0) < 0;
    if (closure && (multi || own_builtin) &&
        (id >= n0 || !bx_closure_settled(c, A, site_closure[id] - 1, gd))) continue;
    if (nt_pass_flag(nt, gd, NT_PF_BX_OPAQUE) && (closure || !multi)) continue;
    int nver = 0, *ord = NULL;
    if (!closure && multi) {
      for (int ver = gd; ver >= 0; ver = (int)nt_int(nt, ver, "bx_prev", 0) - 1) nver++;
      ord = (int *)sp_xmalloc(sizeof(int) * (size_t)nver);
      nver = 0;
      for (int ver = gd; ver >= 0; ver = (int)nt_int(nt, ver, "bx_prev", 0) - 1)
        ord[nver++] = bx_order(c, A, bx_ver_def(nt, ver), id);
    }
    int last = -1, vk = 0;
    for (int ver = gd; ver >= 0;
         ver = !closure ? (int)nt_int(nt, ver, "bx_prev", 0) - 1 : -1, vk++) {
      /* (a version the call runs ahead of takes no copy, and none past the first it does not) */
      if (ord && ord[vk] == PROG_AFTER) continue;
      if (ord && last >= 0) break;
      int entry = -1;
      if (nt_pass_flag(nt, ver, NT_PF_BX_OPAQUE)) {
        entry = nt_new_node(nt, "NilNode");
        if (entry < 0) break;
        nt_pass_flag_set(nt, entry, NT_PF_BX_OPAQUE);
        nt_node_set_int(nt, entry, "bx_def", ver);
      } else {
        /* numbered per method in source order, as desugar_builtins numbers its copies */
        char base[224]; snprintf(base, sizeof base, "%s%s", sp_bx_prefix[bx], cn0);
        int seq = -1;
        for (int si = 0; si < ad->bx_seq.len; si++)
          if (sp_streq(ad->bx_seq.name[si], base)) { seq = ad->bx_seq.n[si]++; break; }
        if (seq < 0 && ad->bx_seq.len < (int)(sizeof ad->bx_seq.n / sizeof ad->bx_seq.n[0])) {
          ad->bx_seq.name[ad->bx_seq.len] = sp_xstrdup(base);
          seq = 0; ad->bx_seq.n[ad->bx_seq.len++] = 1;
        }
        char cn[256];
        if (seq >= 0) snprintf(cn, sizeof cn, "%s__%d", base, seq);
        else snprintf(cn, sizeof cn, "%s__n%s", base, comp_node_tag(c, id));   /* past the table: the node id, still unique */
        entry = bx_clone_site_copy(nt, ver, in_copy, cn, nb, nbn, cap);
        if (entry < 0) break;
        /* (a call that may run ahead of the program's clamp or between? keeps a boxed or a String receiver's builtin) */
        if (closure && bx == SP_BX_COMPARABLE && nt_int(nt, gd, "bx_own", 0) && sp_builtin_extra_name_index(bx, cn0) >= 0 &&
            (id >= n0 || !bx_closure_settled(c, A, site_closure[id] - 1, gd))) nt_node_set_int(nt, entry, "bx_unsettled", 1);
        if (ver != gd) nt_node_set_int(nt, entry, "bx_earlier", 1);   /* (a later version follows it) */
      }
      /* (...as does a call that may run ahead of the program's digits or gcd: desugar_builtin_scalar_calls) */
      if (closure && bx == SP_BX_INTEGER && !multi && nt_int(nt, gd, "bx_orig_def", 0) && sp_builtin_extra_name_index(bx, cn0) >= 0 &&
          (id >= n0 || !bx_closure_settled(c, A, site_closure[id] - 1, gd))) nt_node_set_int(nt, entry, "bx_unsettled", 1);
      if (ord) nt_node_set_int(nt, entry, "bx_ord", ord[vk] + 10);
      if (last < 0) {
        nt_node_set_int(nt, id, "bx_copy", entry);
        nt_node_set_int(nt, id, "bx_container", bx);
      }
      else nt_node_set_int(nt, last, "bx_prev_copy", entry);
      last = entry;
    }
    free(ord);
    if (alt_gd >= 0 && last >= 0) {
      char cn[256];
      snprintf(cn, sizeof cn, "%s%s__a%s", sp_bx_prefix[alt_bx], cn0, comp_node_tag(c, id));
      int cp = bx_clone_site_copy(nt, alt_gd, in_copy, cn, nb, nbn, cap);
      if (cp < 0) continue;
      nt_node_set_int(nt, id, "bx_cmp_alt", cp);
      nt_node_set_int(nt, id, "bx_alt_bx", alt_bx);
    }
  }
  free(first);
  free(site_closure);
}

int desugar_builtin_scalar_defs(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  BiRoots br = { .n = 0 };
  int root = nt->root_id;
  int top = root >= 0 ? nt_ref(nt, root, "statements") : -1;
  if (top < 0) return 0;
  int any_names = 0;
  for (int bx = 0; bx < SP_BX_N; bx++) if (sp_builtin_extra_names_n(bx) > 0) any_names = 1;
  if (!any_names) return 0;
  /* the top-level statements in load order, as desugar_builtins reads them */
  int tn = 0, *tfile = NULL, *tb = prog_top_seq(c, &tn, &tfile);
  if (tn == 0) { free(tb); free(tfile); return 0; }
  int cap = tn + 64, nbn = 0;
  int *nb = (int *)sp_xmalloc(sizeof(int) * (size_t)cap);
  int xcount = nt->count, nx = 0;
  int *xanchor = NULL;
  unsigned char *is_anchor = NULL, *xnest = NULL;
  /* (kept to the pass's end: the order of a version against a call asks it, bx_order) */
  BxAnchor A;
  bx_init_anchors(c, tb, tn, xcount, &xanchor, &is_anchor, &xnest, &nx, &A);
  ScgQual mix = {0};
  int mix_n = 0;
  BxSeq seq = { NULL, NULL, 0, 0, NULL, nt_nroots(nt), NULL };
  seq.file_done = (unsigned char *)sp_xcalloc((size_t)seq.nfile + 1, 1);
  BxTables T;
  bx_tables_init(&T);
  int n0 = nt->count, changed = 0;
  /* Consume only the first occurrence per container as the spliced generic;
     every later reopen runs through clone-registration so user reopens stay
     intact for ordinary class compilation and poly dispatch. */
  int bx_done[SP_BX_N] = { 0 };
  /* the defs the walk below reaches (the rest: after the walk) */
  unsigned char *bx_seen = (unsigned char *)sp_xcalloc((size_t)xcount + 1, 1);
  for (int i = 0; i < tn; i++) {
    int st = tb[i];
    int anchors = nx > 0 && st >= 0 && st < xcount && is_anchor[st];
    int cp = -1, bx = -1;
    const char *mn = NULL;
    if (class_def_opens_frame(nt, st)) {
      cp = nt_ref(nt, st, "constant_path");
      mn = cp >= 0 ? key_name(c, cp) : nt_str(nt, st, "name");
      bx = bx_of_name(mn);
    }
    if (bx < 0 || sp_builtin_extra_names_n(bx) == 0) {
      if (!tfile[i]) bx_nb_push(&nb, &nbn, &cap, st);
      if (!anchors) continue;
      bx = -1;
    }
    int body = bx >= 0 ? class_def_body(nt, st) : -1;
    int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    int all_builtin = 0;
    if (bx >= 0 && !bx_done[bx] && bn > 0) {
      all_builtin = 1;
      for (int k = 0; k < bn; k++)
        if (nt_kind(nt, bb[k]) != NK_DefNode || sp_builtin_extra_name_index(bx, nt_str(nt, bb[k], "name")) < 0) { all_builtin = 0; break; }
    }
    if (all_builtin) {
      bx_done[bx] = 1;
      for (int k = 0; k < bn; k++) {
        int def = bb[k];
        const char *name = nt_str(nt, def, "name");
        int bi = sp_builtin_extra_name_index(bx, name);
        if (!bx_prepend_self_param(nt, def)) break;
        int dbody = nt_ref(nt, def, "body");
        bi_self_to_local(nt, &br, dbody >= 0 ? dbody : def, mn, 0);
        char gn[256]; snprintf(gn, sizeof gn, "%s%s", sp_bx_prefix[bx], name);
        nt_node_set_str(nt, def, "name", gn);
        if (bi >= 0) T.gdef[bx][bi] = def;
      }
      nt_subtree_blank(nt, cp);
      nt_node_set_type(nt, st, "NilNode");
      changed = 1;
      continue;
    }
    if (bx >= 0 && !tfile[i]) bx_nb_push(&nb, &nbn, &cap, st);
    /* the defs in the order they run: the statement's own, with the reopens nested in it at their places */
    seq.n = 0;
    if (bx == SP_BX_INTEGER) bx_include_defs(nt, st, bb, bn, &mix, &mix_n, &T.consts, &seq);
    int included = seq.n;
    if (anchors) {
      memset(seq.file_done, 0, (size_t)seq.nfile + 1);
      bx_seq_walk(nt, xanchor, xcount, st, bx >= 0, st, -1, &seq);
    } else {
      for (int k = 0; k < bn; k++) {
        if (nt_kind(nt, bb[k]) == NK_DefNode) { bx_seq_push(&seq, bb[k], st); continue; }
        int *arms = NULL, na = 0;
        cdef_stmt_arms(nt, bb[k], &arms, &na);
        for (int j = 0; j < na; j++) bx_seq_push(&seq, arms[j], st);
        free(arms);
      }
    }
    for (int s = 0; s < seq.n; s++) {
      int def = seq.def[s];
      if (nt_kind(nt, def) != NK_DefNode) continue;
      if (def < xcount) bx_seen[def] = 1;
      if (bx_register_reopen_def(c, &br, &T, def, seq.cls[s], xcount, xnest, s < included, seq.home[s])) changed = 1;
    }
  }
  if (mix.qn) scg_qual_free(&mix, mix_n);
  bx_mark_unseen_reopens(c, &A, &T, xcount, bx_seen);
  free(bx_seen);
  bi_roots_free(&br);
  free(tb); free(tfile);
  free(seq.def); free(seq.cls); free(seq.home); free(seq.file_done); free(xanchor); free(is_anchor); free(xnest);
  if (!changed) {
    bx_free_anchor(&A);
    bx_tables_free(nt, &T, 0);
    free(nb);
    return 0;
  }
  bx_instantiate_call_sites(c, &A, &T, n0, &nb, &nbn, &cap);
  bx_free_anchor(&A);
  nt_node_set_arr(nt, top, "body", nb, nbn);
  bx_tables_free(nt, &T, 1);
  comp_grow_node_arrays(c);
  free(nb);
  return 1;
}

/* `recv.m(args)` (no block, ever, for these containers) on a receiver
   the container's method serves: rewritten into the per-call-site copy,
   `<prefix>m__N(recv, args)`, once the receiver's type has settled. Runs
   in the fixpoint alongside desugar_builtin_enum_calls. */
/* The concrete receiver kinds a call onto container bx's generic is
   rewritten for (desugar_builtin_scalar_calls, which says why) */
static int bx_recv_concrete(int bx, TyKind rt) {
  if (bx == SP_BX_INTEGER) return rt == TY_INT || rt == TY_BIGINT;
  if (bx == SP_BX_FLOAT) return rt == TY_FLOAT;
  if (bx == SP_BX_COMPARABLE) return ty_is_numeric(rt);
  if (bx == SP_BX_MONITOR) return rt == TY_MUTEX;
  return 0;
}

/* bit_length of a Bignum: builtins/integer.rb's method shifts the receiver
   16 bits a pass into a new Bignum, so an L-bit receiver costs O(L^2). The
   call is left as written, and codegen's Bignum arm calls
   sp_bigint_bit_length. A program's own reopen (bx_orig_def) is rewritten
   as before. */
static int bx_bigint_direct(const NodeTable *nt, int bx, TyKind rt, const char *name, int argc, int copy) {
  return bx == SP_BX_INTEGER && rt == TY_BIGINT && argc == 0 && name && sp_streq(name, "bit_length") &&
         copy >= 0 && !nt_int(nt, copy, "bx_orig_def", 0);
}

/* The Comparable builtins (other than Integer and Float) whose call to a
   method the program adds to `module Comparable` takes the method's copy
   (bx_cmp_own_class). NULL ends the list. */
static const char *const bx_cmp_recv_cls[] = { "String", "Symbol", "Time", "Rational", "Complex", NULL };
/* Does the program def nm in a `class cls` body? A Rational or Complex
   reopening's def has by now moved onto Object behind a
   `self.is_a?(cls)` arm (desugar_builtin_reopen_methods), so that arm
   counts too. An alias or other call in such a body may define anything:
   it counts as well. Read from the program's text: no class is
   registered yet. */
static int bx_guard_arm_names(const NodeTable *nt, int def, const char *cls) {
  int body = nt_ref(nt, def, "body"), bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int f = bn > 0 ? bb[0] : -1, g = 0; f >= 0 && nt_kind(nt, f) == NK_IfNode && g < 64; f = nt_ref(nt, f, "subsequent"), g++) {
    int pr = nt_ref(nt, f, "predicate"), an = 0;
    if (pr >= 0 && nt_kind(nt, pr) == NK_AndNode) pr = nt_ref(nt, pr, "left");   /* (`is_a?(K) && $mark`) */
    const char *pn = pr >= 0 && nt_kind(nt, pr) == NK_CallNode ? nt_str(nt, pr, "name") : NULL;
    if (!pn || !sp_streq(pn, "is_a?")) continue;
    int args = nt_ref(nt, pr, "arguments");
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    /* (only an arm desugar made: mo_guard_pred gives the call and its
       argument one place, where a written `is_a?(Complex)` has the
       argument after the call) */
    if (an == 1 && nt_kind(nt, av[0]) == NK_ConstantReadNode && nt_str(nt, av[0], "name") &&
        sp_streq(nt_str(nt, av[0], "name"), cls) &&
        nt_int(nt, av[0], "node_line", -1) == nt_int(nt, pr, "node_line", -2) &&
        nt_int(nt, av[0], "node_col", -1) == nt_int(nt, pr, "node_col", -2)) return 1;
  }
  return 0;
}
static int bx_class_body_defines(const NodeTable *nt, const char *cls, const char *nm) {
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    const char *cn = class_def_name(nt, k);
    int own = cn && sp_streq(cn, cls), obj = cn && sp_streq(cn, "Object");
    if (!own && !obj) continue;
    int body = class_def_body(nt, k), bn = 0;
    const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int j = 0; j < bn; j++) {
      NodeKind bk = nt_kind(nt, bb[j]);
      const char *dn = bk == NK_DefNode && nt_ref(nt, bb[j], "receiver") < 0 ? nt_str(nt, bb[j], "name") : NULL;
      if (dn && sp_streq(dn, nm) && (own || bx_guard_arm_names(nt, bb[j], cls))) return 1;
      if (own && (bk == NK_AliasMethodNode || bk == NK_CallNode)) return 1;
    }
  }
  return 0;
}
/* Does core class cls undefine a method its builtin ancestors have
   (Complex undefines Numeric's `round` and Comparable's `<`)? */
static int bx_cmp_core_undefines(const char *cls, const char *nm) {
  return nm && core_method_vis(cls, nm, 1, NULL) == 0 &&
         (core_method_vis("Numeric", nm, 1, NULL) > 0 || core_method_vis("Comparable", nm, 1, NULL) > 0);
}
/* Is class or module k one of bx_cmp_recv_cls, Numeric, Comparable,
   Object, Kernel, BasicObject or the top level, or a module one of them or
   the top level mixes in, as the class table holds them? (k < 0: a class
   the caller does not know, so yes.) */
static int bx_owner_in_string_chain(Compiler *c, int k) {
  if (k < 0 || k >= c->nclasses || k == c->toplevel_class) return 1;
  static const char *const more[] = { "Numeric", "Comparable", "Object", "Kernel", "BasicObject", NULL };
  int nr = 0;
  while (bx_cmp_recv_cls[nr]) nr++;
  for (int i = 0; i < nr || more[i - nr]; i++) {
    int r = comp_builtin_class_named(c, i < nr ? bx_cmp_recv_cls[i] : more[i - nr]);
    if (r == k) return 1;
    for (int a = r, d = 0; a >= 0 && a < c->nclasses && d < 64; a = c->classes[a].parent, d++)
      if (comp_mixes_in(c, a, k, 1)) return 1;
  }
  for (int i = 0; i < c->ntoplevel_includes; i++)
    if (comp_mixes_in(c, c->toplevel_includes[i], k, 1)) return 1;
  return 0;
}
/* A Module method that can put a method of one class onto another, or
   make a `class X` body reopen a builtin: const_set, define_method, the
   evals, instance_method */
static int bx_reflective_name(const char *n) {
  static const char *const names[] = { "const_set", "define_method", "instance_method", "class_eval",
    "module_eval", "class_exec", "module_exec", "instance_eval", "instance_exec", "eval", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(n, names[i])) return 1;
  return 0;
}
/* Is program class k surely a class of its own, which no String reaches?
   Not when the program writes a constant of k's last name (`Other =
   String.itself; class Other`: the class table opens a new class where
   CRuby reopens String), or names a Module method that can move a method
   or a class body (bx_reflective_name: `define_method(:p,
   &Other.new.method(:p))`, `alias dm define_method`), or sends a name the
   walk can not read. */
static int bx_class_surely_own(Compiler *c, int k) {
  const NodeTable *nt = c->nt;
  const char *full = k >= 0 && k < c->nclasses ? c->classes[k].name : NULL;
  if (!full) return 0;
  const char *leaf = strrchr(full, ':');
  leaf = leaf ? leaf + 1 : full;
  for (int id = 0; id < nt->count; id++) {
    const char *wn = NULL;
    switch (nt_kind(nt, id)) {
    case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
    case NK_ConstantOperatorWriteNode:
      wn = nt_str(nt, id, "name"); break;
    case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
    case NK_ConstantPathOperatorWriteNode: {
      int t = nt_ref(nt, id, "target");
      wn = t >= 0 ? nt_str(nt, t, "name") : NULL;
      if (!wn) return 0;
      break;
    }
    case NK_CallNode: {
      const char *cn = nt_str(nt, id, "name");
      if (!cn || bx_reflective_name(cn)) return 0;
      /* a send of a name the walk can not read */
      int ac = 0;
      const int *av = call_args(nt, id, &ac);
      if ((is_send_family(cn)) &&
          !(ac > 0 && vis_arg_name(nt, av[0]))) return 0;
      break;
    }
    /* the name as a symbol or a string: an alias of it, a send of it,
       instance_method(:define_method) */
    case NK_SymbolNode: case NK_StringNode: {
      const char *v = vis_arg_name(nt, id);
      if (v && bx_reflective_name(v)) return 0;
      break;
    }
    default: break;
    }
    if (wn && sp_streq(wn, leaf)) return 0;
  }
  return 1;
}
/* May an alias on class side k answer an instance method for a String or
   a Symbol? A module may: the program can mix it in where the class table
   does not show it (`send(:include, Foo.ancestors[1])`), or copy its
   method by define_method. A class is never mixed in, so only the chain
   classes themselves answer, and a class whose identity the table may
   have wrong (bx_class_surely_own). */
static int bx_owner_reaches_string(Compiler *c, int k) {
  if (k >= 0 && k < c->nclasses && comp_class_is_module(c, &c->classes[k])) return 1;
  return bx_owner_in_string_chain(c, k) || !bx_class_surely_own(c, k);
}
/* Does an alias or alias_method of the program name a method nm that a
   String or a Symbol may answer? (It may capture a builtin method, which no
   scope holds.) The load record gives the class side each alias it can
   follow binds on: an instance alias in a class no String reaches
   (bx_owner_reaches_string), or a singleton alias, does not count. An alias
   the record does not place (class_eval, a computed receiver) counts. */
static int bx_program_aliases(Compiler *c, const char *nm) {
  const NodeTable *nt = c->nt;
  int ne = 0, hit = 0;
  ElabEntry *ents = NULL;
  for (int id = 0; id < nt->count && !hit; id++) {
    NodeKind k = nt_kind(nt, id);
    int names = 0;
    if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, id, "new_name");
      names = nn >= 0 && nt_str(nt, nn, "value") && sp_streq(nt_str(nt, nn, "value"), nm);
    }
    else if (k == NK_CallNode && nt_name_is(nt, id, SYM_ALIAS_METHOD)) {
      int ac = 0; const int *av = call_args(nt, id, &ac);
      const char *an = ac > 0 ? vis_arg_name(nt, av[0]) : NULL;
      names = !an || sp_streq(an, nm);
    }
    if (!names) continue;
    if (!ents) ents = elab_entries(c, 1u << LR_ALIAS | ELAB_ENTRY_MAY, &ne);
    int placed = 0, reaches = 0;
    for (int e = 0; e < ne; e++) {
      if (ents[e].node != id) continue;
      placed = 1;
      /* (cls -1 is main's: the top level) */
      if (!ents[e].sg && (ents[e].cls < 0 || bx_owner_reaches_string(c, ents[e].cls))) reaches = 1;
    }
    if (!placed || reaches) hit = 1;
  }
  free(ents);
  return hit;
}
/* Does the program have its own instance method nm that a String,
   Symbol, Time or Rational answers before Kernel's: on one of them,
   Numeric or a module they mix in, on Object, Kernel or BasicObject, at
   the top level or in a module the top level includes
   (bx_owner_in_string_chain), or by an alias? */
static int bx_kernel_name_own(Compiler *c, const char *nm) {
  if (cplan_object_method_named(c, nm) || bx_program_aliases(c, nm)) return 1;
  for (int i = 0; bx_cmp_recv_cls[i]; i++) {
    int k = comp_builtin_class_named(c, bx_cmp_recv_cls[i]);
    mtab_enter(c);   /* (a survey of the program's own def of nm on each builtin class and top-level include: no call's question) */
    int mi = k >= 0 ? call_target(c, -1, k, nm, CT_METHODS, NULL) : -1;
    mtab_leave(c);
    if (mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
        !nt_int(c->nt, c->scopes[mi].def_node, "node_bi", 0)) return 1;
  }
  int inc = 0;
  mtab_enter(c);
  for (int i = 0; i < c->ntoplevel_includes && !inc; i++)
    inc = call_target(c, -1, c->toplevel_includes[i], nm, CT_METHODS, NULL) >= 0;
  mtab_leave(c);
  if (inc) return 1;
  /* a def in a module the chains above do not walk: one a mixed-in module
     prepends */
  for (int si = 1; si < c->nscopes; si++) {
    const Scope *sc = &c->scopes[si];
    if (sc->is_cmethod || !sc->name || !sp_streq(sc->name, nm) || sc->def_node < 0 ||
        nt_int(c->nt, sc->def_node, "node_bi", 0)) continue;
    if (sc->class_id >= 0 && bx_owner_in_string_chain(c, sc->class_id)) return 1;
  }
  return 0;
}

/* Does the keyword hash kwh (-1 for none) of a call fit the keywords of
   parameters pn: every required keyword given by a literal key, and no
   literal key the parameters lack unless they take a **rest? A `**h` in
   the call is not read: it does not fit. */
static int bx_call_keywords_fit(const NodeTable *nt, int pn, int kwh) {
  int kn = 0; const int *kv = nt_arr(nt, pn, "keywords", &kn);
  int krest = nt_ref(nt, pn, "keyword_rest") >= 0;
  int en = 0; const int *ev = kwh >= 0 ? nt_arr(nt, kwh, "elements", &en) : NULL;
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, ev[e]) != NK_AssocNode) return 0;
    int key = nt_ref(nt, ev[e], "key");
    const char *ks = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    if (!ks) return 0;
    int known = 0;
    for (int k = 0; k < kn && !known; k++) known = nt_str(nt, kv[k], "name") && sp_streq(nt_str(nt, kv[k], "name"), ks);
    if (!known && !krest) return 0;
  }
  for (int k = 0; k < kn; k++) {
    if (nt_kind(nt, kv[k]) != NK_RequiredKeywordParameterNode) continue;
    const char *kn_ = nt_str(nt, kv[k], "name");
    int given = 0;
    for (int e = 0; e < en && !given; e++) {
      int key = nt_ref(nt, ev[e], "key");
      given = kn_ && sp_streq(nt_str(nt, key, "value"), kn_);
    }
    if (!given) return 0;
  }
  return 1;
}

/* Does the copy read its receiver only as `__self`? An instance variable
   in it is one slot for every receiver, where CRuby keeps one per String,
   and a call left with no receiver (bi_keeps_receiverless) goes to main,
   where CRuby sends it to the String. A call to another of the container's methods
   (bx_copy) or a Kernel function that ignores self is fine. Kept on the
   copy (bx_self_free: 1 yes, 2 no). */
static int bx_subtree_self_free(Compiler *c, int copy, int depth);
/* A receiverless call of a top-level def of the program's: CRuby sends it
   to the receiver, which finds the def on Object, the same method main's
   call finds. It is the same call where the def's body reads no self
   either (bx_subtree_self_free), and no class of the program's or core
   class a receiver may be of has a method of the name. */
static int bx_toplevel_call_self_free(Compiler *c, const char *cn, int depth) {
  if (!cn || depth > 4) return 0;
  int top = -1;
  for (int i = 1; i < c->nscopes; i++) {
    const Scope *sc = &c->scopes[i];
    if (!sc->name || sc->def_node < 0 || !sp_streq(sc->name, cn)) continue;
    if (sc->class_id >= 0 || sc->is_cmethod || top >= 0) return 0;
    top = i;
  }
  if (top < 0) return 0;
  for (int r = 0; bx_cmp_recv_cls[r]; r++)
    if (core_method_vis(bx_cmp_recv_cls[r], cn, 0, NULL) > 0) return 0;
  int body = nt_ref(c->nt, c->scopes[top].def_node, "body");
  return body < 0 || bx_subtree_self_free(c, body, depth + 1);
}
static int bx_copy_self_free(Compiler *c, int copy) {
  NodeTable *nt = (NodeTable *)c->nt;
  int known = (int)nt_int(nt, copy, "bx_self_free", 0);
  if (known) return known == 1;
  int ok = bx_subtree_self_free(c, copy, 0);
  nt_node_set_int(nt, copy, "bx_self_free", ok ? 1 : 2);
  return ok;
}
static int bx_subtree_self_free(Compiler *c, int copy, int depth) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const self_free[] = { "raise", "puts", "p", "print", "format", "sprintf",
                                           "block_given?", "loop", "lambda", "proc", NULL };
  int n = 0, ok = 1;
  int *ids = nt_subtree_ids(nt, &copy, 1, &n);
  for (int i = 0; ids && i < n && ok; i++) {
    int id = ids[i];
    switch (nt_kind(nt, id)) {
    case NK_InstanceVariableReadNode: case NK_InstanceVariableWriteNode:
    case NK_InstanceVariableOperatorWriteNode: case NK_InstanceVariableOrWriteNode:
    case NK_InstanceVariableAndWriteNode: case NK_InstanceVariableTargetNode:
    case NK_SelfNode:
      ok = 0; break;
    case NK_CallNode: {
      if (nt_ref(nt, id, "receiver") >= 0) break;
      const char *cn = nt_str(nt, id, "name");
      /* another container method, unless a String, Symbol, Time... method
         of the name answers first in CRuby (`to_s` in Comparable) */
      if (nt_int(nt, id, "bx_copy", -1) >= 0) {
        for (int r = 0; bx_cmp_recv_cls[r] && ok; r++)
          if (!cn || core_method_vis(bx_cmp_recv_cls[r], cn, 0, NULL) > 0 ||
              (sp_streq(bx_cmp_recv_cls[r], "Complex") && bx_cmp_core_undefines("Complex", cn))) ok = 0;
        break;
      }
      int k = 0;
      while (cn && self_free[k] && !sp_streq(cn, self_free[k])) k++;
      /* the program's own String#p (or Object#format) answers in CRuby,
         not Kernel's */
      if (!cn || ((!self_free[k] || (!nt_int(nt, id, "kernel_recv", 0) && bx_kernel_name_own(c, cn))) && !bx_toplevel_call_self_free(c, cn, depth))) ok = 0;
      break;
    }
    default: break;
    }
  }
  free(ids);
  return ok;
}

/* A String, Symbol, Time, Rational or Complex is Comparable too. A
   method the program adds to `module Comparable` (bx_own) takes them; the
   gaps in desugar_builtin_scalar_calls are the builtins/ generic's own
   body. A builtin method of the receiver's class with the name answers
   before Comparable's, as in CRuby. The receiver's class name, or NULL.
   A boxed receiver that is a Rational (--int-overflow=promote holds one
   boxed, an_rat_value) is a Rational's: the dispatch of a boxed value has
   no arm for Comparable's methods. So is the self of a copy a call on
   such a Rational was rewritten onto (bx_self_rat), which a call in the
   copy reads as `__self`. */
static int bx_boxed_rat_recv(Compiler *c, int id, int recv) {
  const NodeTable *nt = c->nt;
  if (an_rat_value(c, recv)) return 1;
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(nt, recv, "name");
  int in_copy = (int)nt_int(nt, id, "bx_in_copy", -1);
  return rn && sp_streq(rn, "__self") && in_copy >= 0 && nt_int(nt, in_copy, "bx_self_rat", 0);
}
static const char *bx_cmp_own_class(Compiler *c, int id, int bx, int copy, int recv, TyKind rt, const char *name) {
  const NodeTable *nt = c->nt;
  if (bx != SP_BX_COMPARABLE || copy < 0 || !name) return NULL;
  if (rt == TY_POLY && bx_boxed_rat_recv(c, id, recv)) rt = TY_RATIONAL;
  if (!nt_int(nt, (int)nt_int(nt, copy, "bx_def", -1), "bx_own", 0) || nt_int(nt, copy, "bx_unsettled", 0)) return NULL;
  const char *cls = ty_is_string(rt) ? "String" : rt == TY_SYMBOL ? "Symbol"
                  : rt == TY_TIME ? "Time" : rt == TY_RATIONAL ? "Rational" : rt == TY_COMPLEX ? "Complex" : NULL;
  if (!cls || core_method_vis(cls, name, 0, NULL) > 0) return NULL;
  /* A Complex undefines many Comparable and Numeric methods (`round`,
     `<`, `positive?`): CRuby raises NoMethodError for those, so the
     call keeps its old dispatch. */
  if (rt == TY_COMPLEX && bx_cmp_core_undefines(cls, name)) return NULL;
  /* the program's own method of the receiver's class answers first */
  if (rt == TY_COMPLEX || rt == TY_RATIONAL) {
    if (bx_class_body_defines(nt, cls, name)) return NULL;
  }
  /* Numeric comes before Comparable in a Rational's and a Complex's
     ancestors: a builtin Numeric method of the name (`integer?`) or the
     program's own one answers first. */
  if (rt == TY_RATIONAL || rt == TY_COMPLEX) {
    if (core_method_vis("Numeric", name, 0, NULL) > 0) return NULL;
    int k = comp_builtin_class_named(c, "Numeric");
    int mi = k >= 0 ? call_target(c, id, k, name, CT_METHODS, NULL) : -1;
    if (mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
        !nt_int(nt, c->scopes[mi].def_node, "node_bi", 0)) return NULL;
  }
  return bx_copy_self_free(c, copy) ? cls : NULL;
}

/* A proc form takes boxed parameters. Resolve calls on them again, using
   the clone's own arguments, since bx_args still names the original's. */
void unrewrite_cloned_scalar_calls(Compiler *c, int base) {
  NodeTable *nt = (NodeTable *)c->nt;
  for (int id = base, n = nt->count; id < n; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    if (nt_int(nt, id, "bx_big_call", -1) >= 0) nt_node_set_int(nt, id, "bx_big_call", -1);
    if (!nt_pass_flag(nt, id, NT_PF_BX_DONE)) continue;
    int rn; const int *rv = nt_call_args(nt, id, &rn);
    if (!rv || rn < 1) continue;
    int recv = rv[0], args = nt_ref(nt, id, "arguments");
    if (rn > 1) nt_node_set_arr(nt, args, "arguments", rv + 1, rn - 1);
    else nt_node_set_ref(nt, id, "arguments", -1);
    nt_node_set_ref(nt, id, "receiver", recv);
    nt_node_set_str(nt, id, "name", nt_str(nt, id, "bx_name"));
    nt_pass_flag_clear(nt, id, NT_PF_BX_DONE);
  }
}

/* Call `id`, rewritten in an earlier round while its receiver was
   concrete. A parameter is typed by the calls the rounds have reached so
   far, so it can widen after (`def f(m) = m.bit_length` called with 255,
   then with an object whose class reads `bit_length`), and an ivar can
   widen in the backstops after the fixpoint (a module's write of it that
   no round typed): the call goes back onto the receiver's own dispatch,
   for good. */
static int bx_revert_widened(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!nt_pass_flag(nt, id, NT_PF_BX_DONE)) return 0;
  int bx = (int)nt_int(nt, id, "bx_container", -1);
  int rn; const int *rv = nt_call_args(nt, id, &rn);
  if (!rv || rn < 1) return 0;
  int copy = (int)nt_int(nt, id, "bx_copy", -1);
  TyKind rt = infer_type(c, rv[0]);
  const char *bname = nt_str(nt, id, "bx_name");
  if ((bx_recv_concrete(bx, rt) && !bx_bigint_direct(nt, bx, rt, bname, rn - 1, copy)) ||
      bx_cmp_own_class(c, id, bx, copy, rv[0], rt, bname))
    return 0;
  nt_node_set_ref(nt, id, "receiver", rv[0]);
  nt_node_set_ref(nt, id, "arguments", (int)nt_int(nt, id, "bx_args", -1));
  nt_node_set_str(nt, id, "name", nt_str(nt, id, "bx_name"));
  nt_pass_flag_clear(nt, id, NT_PF_BX_DONE);
  if (copy >= 0) nt_node_set_int(nt, copy, "bx_self_rat", 0);
  nt_node_set_int(nt, id, "bx_copy", -1);
  return 1;
}

/* After the fixpoint: the rewritten calls whose receiver has widened since.
   For numeric containers, not under --int-overflow=promote: an Integer the backstops boxed is
   still the Integer-or-Bignum the copy serves (its Bignum arithmetic, its
   messages, the reopened methods taken into the copies), and the dispatch
   it would go back to has the machine-Integer arms, or none. */
int revert_widened_builtin_scalar_calls(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  for (int id = 0; id < nt->count; id++) {
    if (g_promote_mode && nt_int(nt, id, "bx_container", -1) != SP_BX_MONITOR) continue;
    if (nt_kind(nt, id) == NK_CallNode && nt_ref(nt, id, "receiver") < 0)
      changed |= bx_revert_widened(c, id);
  }
  return changed;
}

/* Do the arguments av[0..an) of a call fit the parameters of copy, which
   takes the receiver ahead of them? */
static int bx_args_fit_copy(const NodeTable *nt, int copy, const int *av, int an) {
  int cpn = nt_ref(nt, copy, "parameters");
  int crn = 0; if (cpn >= 0) nt_arr(nt, cpn, "requireds", &crn);
  int con = 0; if (cpn >= 0) nt_arr(nt, cpn, "optionals", &con);
  int crest = cpn >= 0 && nt_ref(nt, cpn, "rest") >= 0;
  /* a `*arr` argument left after expand_static_splat_args can
     stand for any count of arguments */
  int csplat = av && nt_argv_has_splat(nt, av, an);
  /* keywords the copy takes are no positional argument */
  int ckn = 0; if (cpn >= 0) nt_arr(nt, cpn, "keywords", &ckn);
  int pos = an;
  if ((ckn > 0 || (cpn >= 0 && nt_ref(nt, cpn, "keyword_rest") >= 0)) && av && nt_argv_kwh(nt, av, an) >= 0) pos--;
  /* A splat can be empty. The copy checks the expanded count at run time. */
  if (csplat && nt_int(nt, copy, "bx_own", 0))
    for (int i = 0; i < an; i++) pos -= nt_kind(nt, av[i]) == NK_SplatNode;
  if ((!csplat && pos + 1 < crn) || (!crest && pos + 1 > crn + con)) return 0;
  /* ...and a call that may miss a required keyword or pass an unknown
     one keeps the ordinary path, which raises CRuby's ArgumentError */
  if (ckn > 0 && !bx_call_keywords_fit(nt, cpn, av ? nt_argv_kwh(nt, av, an) : -1)) return 0;
  return 1;
}

/* A boxed receiver of a method the program's own Integer reopening
   defines may hold a Bignum at run time, which the dispatch's Integer arm
   (the class's method over a machine Integer) cannot take. The call keeps
   its dispatch, and gets beside it (bx_big_call) a call of its copy with a
   Bignum in the receiver's place: analysis-only, it types the copy for a
   Bignum self and the call's arguments, and the dispatch's Bignum arm
   emits it over the box's Bignum (emit_poly_bigint_prearm). */
static int bx_bignum_arm_call(Compiler *c, int id, int bx, int copy, TyKind rt) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (bx != SP_BX_INTEGER || rt != TY_POLY || cplan_builtin_call(c, id) || (int)nt_int(nt, id, "bx_big_call", -1) >= 0) return 0;
  int od = (int)nt_int(nt, copy, "bx_orig_def", 0) - 1;
  int block = nt_ref(nt, id, "block");
  if (od < 0 || (block >= 0 && !nt_int(nt, copy, "bx_own", 0))) return 0;
  const char *gn = nt_str(nt, copy, "name");
  if (!gn || call_target(c, id, -1, gn, CT_TOP, NULL) < 0) return 0;
  /* (ahead of the def the builtin's method answers, as in CRuby) */
  if (cplan_runs_before_def_node(c, id, od)) return 0;
  int args = nt_ref(nt, id, "arguments");
  int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  if (block >= 0 && av && nt_argv_has_splat(nt, av, an)) return 0;
  if (!bx_args_fit_copy(nt, copy, av, an)) return 0;
  int *na = (int *)malloc(sizeof(int) * (size_t)(an + 1));
  if (!na) return 0;
  int base = nt->count;
  /* the receiver's stand-in: a Bignum, which codegen binds to the box's */
  int big = nt_new_node(nt, "IntegerNode");
  int nargs = nt_new_node(nt, "ArgumentsNode");
  int call = nt_new_node(nt, "CallNode");
  if (big < 0 || nargs < 0 || call < 0) { free(na); return 0; }
  nt_node_set_str(nt, big, "bigval", "18446744073709551616");
  na[0] = big;
  for (int j = 0; j < an; j++) na[j + 1] = av[j];
  nt_node_set_arr(nt, nargs, "arguments", na, an + 1);
  free(na);
  nt_node_set_str(nt, call, "name", gn);
  nt_node_set_ref(nt, call, "arguments", nargs);
  nt_node_set_int(nt, call, "node_line", nt_int(nt, id, "node_line", 0));
  if (block >= 0) nt_node_set_int(nt, call, "bx_big_block", 1);
  nt_node_set_int(nt, id, "bx_big_call", call);
  comp_stamp_new_scope(c, base, c->nscope[id]);
  return 1;
}

/* A boxed receiver of a method the program adds to `module Comparable`
   may be an Integer, a Float, a String, a Symbol, a Time, a Rational or a
   Complex at run time, each of which is Comparable: the dispatch of a boxed
   value has no arm for the module's method (its def takes a module's
   object), so CRuby's answer was a NoMethodError. Of those classes, the
   ones that reach the method as a typed receiver of the class does
   (bx_recv_concrete, bx_cmp_own_class: no builtin method of the class or
   of Numeric, and no method of the program's in them, answers first) take
   the call's copy:
     (__cmprecv = recv; __cmprecv.is_a?(Integer) || ... ? <copy>(__cmprecv, args) : __cmprecv.m(args))
   the call as written answering any other value (an object of the
   program's that includes Comparable, by its dispatch). 1 when rewritten. */
static int bx_cmp_boxed_split(Compiler *c, int id, int copy, int recv, const char *name) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!name || nt_ref(nt, id, "block") >= 0) return 0;
  if (!nt_int(nt, (int)nt_int(nt, copy, "bx_def", -1), "bx_own", 0) || nt_int(nt, copy, "bx_unsettled", 0)) return 0;
  const char *gn = nt_str(nt, copy, "name");
  if (!gn || call_target(c, id, -1, gn, CT_TOP, NULL) < 0) return 0;
  { int od = (int)nt_int(nt, copy, "bx_orig_def", 0) - 1;
    if (od >= 0 && cplan_runs_before_def_node(c, id, od)) return 0; }
  int args = nt_ref(nt, id, "arguments");
  int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  if (!bx_args_fit_copy(nt, copy, av, an)) return 0;
  static const struct { const char *cls; TyKind t; } rows[] = {
    { "Integer", TY_INT }, { "Float", TY_FLOAT }, { "String", TY_STRING }, { "Symbol", TY_SYMBOL },
    { "Time", TY_TIME }, { "Rational", TY_RATIONAL }, { "Complex", TY_COMPLEX } };
  const char *take[8]; int ntake = 0;
  for (unsigned r = 0; r < sizeof rows / sizeof rows[0]; r++) {
    if (rows[r].t == TY_INT || rows[r].t == TY_FLOAT) {
      /* (as desugar_builtin_scalar_calls has a typed one: a builtin method
         of the class or of Numeric, or the program's own of the class's
         chain, answers first) */
      if (core_method_vis(rows[r].cls, name, 0, NULL) > 0 || core_method_vis("Numeric", name, 0, NULL) > 0) continue;
      int cci = comp_builtin_class_named(c, rows[r].cls);
      if (cci >= 0 && call_target(c, id, cci, name, 0, NULL) >= 0) continue;
      int nmi = comp_builtin_class_named(c, "Numeric");
      int mi = nmi >= 0 ? call_target(c, id, nmi, name, CT_METHODS, NULL) : -1;
      if (mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
          !nt_int(nt, c->scopes[mi].def_node, "node_bi", 0)) continue;
    }
    else if (!bx_cmp_own_class(c, id, SP_BX_COMPARABLE, copy, recv, rows[r].t, name)) continue;
    /* (a method of the program's in the class's chain answers first, as
       desugar_builtin_scalar_calls asks a typed receiver's class) */
    int cci = comp_builtin_class_named(c, rows[r].cls);
    if (cci >= 0 && call_target(c, id, cci, name, 0, NULL) >= 0) continue;
    take[ntake++] = rows[r].cls;
  }
  if (ntake == 0) return 0;
  int base = nt->count, encl = c->nscope[id];
  char rn[64]; snprintf(rn, sizeof rn, "__cmprecv_%s", comp_node_tag(c, id));
  /* the call as written, on the receiver's local: a copy of it, its
     arguments with it, and no copy of its own any more */
  nt_node_set_ref(nt, id, "receiver", -1);
  int gen = nt_clone_subtree(nt, id);
  nt_node_set_ref(nt, id, "receiver", recv);
  if (gen < 0) return 0;
  int w = nt_new_node(nt, "LocalVariableWriteNode");
  int genr = nt_new_node(nt, "LocalVariableReadNode");
  int ownr = nt_new_node(nt, "LocalVariableReadNode");
  int own = nt_new_node(nt, "CallNode");
  int oargs = nt_new_node(nt, "ArgumentsNode");
  int ifn = nt_new_node(nt, "IfNode");
  int ts = nt_new_node(nt, "StatementsNode");
  int es = nt_new_node(nt, "StatementsNode");
  int eln = nt_new_node(nt, "ElseNode");
  int body = nt_new_node(nt, "StatementsNode");
  if (w < 0 || genr < 0 || ownr < 0 || own < 0 || oargs < 0 || ifn < 0 || ts < 0 || es < 0 || eln < 0 || body < 0) return 0;
  int pred = -1;
  for (int k = 0; k < ntake; k++) {
    int ia = enum_is_a_named(c, rn, take[k]);
    if (ia < 0) return 0;
    if (pred < 0) { pred = ia; continue; }
    int orn = nt_new_node(nt, "OrNode");
    if (orn < 0) return 0;
    nt_node_set_ref(nt, orn, "left", pred); nt_node_set_ref(nt, orn, "right", ia);
    pred = orn;
  }
  nt_node_set_str(nt, w, "name", rn); nt_node_set_int(nt, w, "depth", 0);
  nt_node_set_ref(nt, w, "value", recv);
  nt_node_set_str(nt, genr, "name", rn); nt_node_set_int(nt, genr, "depth", 0);
  nt_node_set_str(nt, ownr, "name", rn); nt_node_set_int(nt, ownr, "depth", 0);
  nt_node_set_ref(nt, gen, "receiver", genr);
  nt_node_set_int(nt, gen, "bx_copy", -1);
  int *na = (int *)malloc(sizeof(int) * (size_t)(an + 1));
  if (!na) return 0;
  na[0] = ownr; for (int j = 0; j < an; j++) na[j + 1] = av[j];
  nt_node_set_arr(nt, oargs, "arguments", na, an + 1);
  free(na);
  nt_node_set_str(nt, own, "name", gn);
  nt_node_set_ref(nt, own, "arguments", oargs);
  nt_node_set_int(nt, own, "node_line", nt_int(nt, id, "node_line", 0));
  nt_node_set_arr(nt, ts, "body", &own, 1);
  nt_node_set_arr(nt, es, "body", &gen, 1);
  nt_node_set_ref(nt, eln, "statements", es);
  nt_node_set_ref(nt, ifn, "predicate", pred);
  nt_node_set_ref(nt, ifn, "statements", ts);
  nt_node_set_ref(nt, ifn, "subsequent", eln);
  int stmts[2] = { w, ifn };
  nt_node_set_arr(nt, body, "body", stmts, 2);
  nt_node_set_type(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  nt_node_set_int(nt, id, "bx_copy", -1);
  Scope *sc = comp_scope_of(c, id);
  if (sc) scope_local_intern(sc, rn);
  comp_stamp_new_scope(c, base, encl);
  return 1;
}

int desugar_builtin_scalar_calls(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int any_names = 0;
  for (int bx = 0; bx < SP_BX_N; bx++) if (sp_builtin_extra_names_n(bx) > 0) any_names = 1;
  if (!any_names) return 0;
  AnDesugarCaches *ad = ad_caches(c);
  if (!ad_nt_fresh(&ad->bsc.stamp, nt)) {
    ad->bsc.ncalls = 0;
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      int copy = (int)nt_int(nt, id, "bx_copy", -1);
      if (copy < 0 || copy >= nt->count) continue;
      SP_VEC_ENSURE(ad->bsc.calls, ad->bsc.ccalls, ad->bsc.ncalls + 1, 32);
      ad->bsc.calls[ad->bsc.ncalls++] = id;
    }
    ad_nt_set(&ad->bsc.stamp, nt);
  }
  if (ad->bsc.ncalls == 0) return 0;
  int changed = 0;
  MtabMark mt_pass = mtab_mark(c);
  for (int q = 0; q < ad->bsc.ncalls; q++) {
    int id = ad->bsc.calls[q];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int copy = (int)nt_int(nt, id, "bx_copy", -1);
    if (copy < 0 || copy >= nt->count) continue;
    mtab_pop(c, mt_pass);
    mtab_push_in(c, id);   /* (what the call's name asks of the tables is the call's) */
    int recv = nt_ref(nt, id, "receiver");
    int bx = (int)nt_int(nt, id, "bx_container", -1);
    if (recv < 0) {
      int back = bx_revert_widened(c, id);
      changed |= back;
      /* (a call of a method the program adds to Comparable whose receiver has widened to a boxed value since:
         split by the value's class, as a call first met on a boxed receiver is) */
      int nr = back ? nt_ref(nt, id, "receiver") : -1;
      if (nr >= 0 && bx == SP_BX_COMPARABLE && infer_type(c, nr) == TY_POLY && !nt_safe_nav(nt, id))
        bx_cmp_boxed_split(c, id, copy, nr, nt_str(nt, id, "name"));
      continue;
    }
    /* the version of the method that has run at the call: a later def of
       its name the call runs ahead of is not the method yet (bx_prev_copy,
       desugar_builtin_scalar_defs) */
    /* With more than one version, each copy keeps the order of its def
       against the call (bx_ord): the first whose def has run is the one;
       where the order is unknown, where the version has no clone
       (bx_opaque) or where the call runs ahead of each, the call takes the
       ordinary path, where a call on a Bignum is refused */
    if (nt_int(nt, copy, "bx_ord", 0)) {
      int pick = -1;
      for (int sel = copy; sel >= 0; sel = (int)nt_int(nt, sel, "bx_prev_copy", -1)) {
        int r = (int)nt_int(nt, sel, "bx_ord", 0) - 10;
        if (r == PROG_AFTER) continue;
        if (r == PROG_BEFORE && !nt_pass_flag(nt, sel, NT_PF_BX_OPAQUE)) pick = sel;
        break;
      }
      /* (an earlier version whose visibility a `private :m` of another
         body may change ahead of the call: not told, bx_vis_byname) */
      if (pick >= 0 && nt_int(nt, pick, "bx_earlier", 0) && nt_int(nt, (int)nt_int(nt, pick, "bx_def", -1), "bx_vis_byname", 0)) pick = -1;
      if (pick < 0) { nt_node_set_int(nt, id, "bx_copy", -1); continue; }
      if (pick != copy) { copy = pick; nt_node_set_int(nt, id, "bx_copy", copy); }
    }
    else
    for (int sel = copy; sel >= 0; sel = (int)nt_int(nt, sel, "bx_prev_copy", -1)) {
      int od = (int)nt_int(nt, sel, "bx_orig_def", 0) - 1;
      if (od >= 0 && cplan_runs_before_def_node(c, id, od)) continue;
      if (sel != copy) { copy = sel; nt_node_set_int(nt, id, "bx_copy", copy); }
      break;
    }
    /* (the version picked private or protected: as at the copy, the call
       takes the ordinary path) */
    if (nt_int(nt, copy, "bx_closed", 0) && nt_kind(nt, recv) != NK_SelfNode) {
      const char *rn = nt_kind(nt, recv) == NK_LocalVariableReadNode ? nt_str(nt, recv, "name") : NULL;
      if (!(rn && sp_streq(rn, "__self"))) { nt_node_set_int(nt, id, "bx_copy", -1); continue; }
    }
    const char *name = nt_str(nt, id, "name");
    TyKind rt = infer_type(c, recv);
    /* (a call that may run ahead of the program's def takes the ordinary path, whose entry asks whether the def has
       run. Not on a Bignum: that path has no entry for one) */
    if (bx == SP_BX_INTEGER && rt == TY_INT && nt_int(nt, copy, "bx_unsettled", 0)) continue;
    /* (Integer's copy on a receiver that is no Integer takes the Comparable method's, and a send's Comparable copy
       on an Integer takes Integer's: desugar_builtin_scalar_defs) */
    int alt = (int)nt_int(nt, id, "bx_cmp_alt", -1);
    int intish = rt == TY_INT || rt == TY_BIGINT;
    if (alt >= 0 && alt < nt->count && rt != TY_POLY && rt != TY_UNKNOWN &&
        (bx == SP_BX_INTEGER ? !intish : bx == SP_BX_COMPARABLE && intish && nt_int(nt, id, "bx_alt_bx", -1) == SP_BX_INTEGER)) {
      copy = alt; bx = (int)nt_int(nt, id, "bx_alt_bx", SP_BX_COMPARABLE);
      nt_node_set_int(nt, id, "bx_copy", copy);
      nt_node_set_int(nt, id, "bx_container", bx);
      changed = 1;
    }
    /* Only a CONCRETE receiver is rewritten (Integer: TY_INT/TY_BIGINT,
       Float: TY_FLOAT, Comparable: as below). A run-time-typed (poly)
       receiver is deliberately left on the existing dispatch (the
       sp_poly_int_ and sp_poly_float_ runtime helpers in lib/spinel_rt.h,
       or the face table fallback in codegen_call_recv.c/codegen_call.c
       that a program-wide name collision with an unrelated class routes
       a poly value through): an is_a?-split rewrite for a poly receiver
       was tried and measured (a 1,000,000-call loop) at 1.7 to 3.5 times
       the cost of that existing dispatch, past the ~10% bound this
       migration is held to -- the split's own overhead (a write, a
       runtime is_a? check, and a box/unbox round trip for the argument)
       is comparable to or larger than a method like digits' own O(digit
       count) work, unlike Enumerable's poly split where that overhead is
       negligible next to a whole iteration. The concrete-type C emitter
       arms this migration removes for the COMMON case stay present in a
       narrower form specifically for that face-table fallback to call:
       see the comment where they are re-added. */
    /* `v&.fdiv(2)`: the rewrite onto the generic's copy is a plain call,
       which loses the safe navigation, so a nil `v` reached the method;
       the call keeps its `&.` and its typed emitter. A boxed Bignum
       uses the copy inside the non-nil branch. */
    if (nt_safe_nav(nt, id)) {
      changed |= bx_bignum_arm_call(c, id, bx, copy, rt);
      continue;
    }
    /* (a Bignum, an Integer or a Float that may be nil, whose NilClass method the program defines: the nil split
       comes first, which keeps this call for its non-nil arm, desugar_nilable_object_nil_methods) */
    if ((rt == TY_BIGINT || ((rt == TY_INT || rt == TY_FLOAT) && nil_split_onum_name(name))) && !nt_pass_flag(nt, id, NT_PF_NIL_SPLIT_KEPT) && name && nil_split_prog_name(c, id, name) &&
        nil_split_may_nil(c, recv, 0)) continue;
    /* A String, Integer or Float call that may dispatch to NilClass's public
       method (cplan_nil_scalar_target): keep the call intact so inference
       widens it to TY_POLY and emit_call_reboxed dispatches nil to NilClass. */
    if (name && cplan_nil_scalar_target(c, id, cplan_call_name(nt, id), rt) >= 0) continue;
    int cargc = 0; nt_call_args(nt, id, &cargc);
    /* A machine Integer uses the module method through its class. */
    if (rt == TY_INT && nt_int(nt, copy, "bx_own", 0) == BX_INCLUDED) continue;
    int ok = bx_recv_concrete(bx, rt) && !bx_bigint_direct(nt, bx, rt, name, cargc, copy);
    const char *cmp_cls = ok ? NULL : bx_cmp_own_class(c, id, bx, copy, recv, rt, name);
    if (cmp_cls) ok = 1;
    if (!ok) changed |= bx_bignum_arm_call(c, id, bx, copy, rt);
    if (!ok && bx == SP_BX_COMPARABLE && rt == TY_POLY && bx_cmp_boxed_split(c, id, copy, recv, name)) {
      changed = 1;
      continue;
    }
    if (bx == SP_BX_COMPARABLE) {
      /* Integer/Bignum/Float only, narrower than builtins/comparable.rb's
         own surface suggests. Two SEPARATE pre-existing gaps rule the
         other two receiver shapes out, both found writing that file and
         both reproducing with no Comparable migration involved at all:

         A String receiver: `self <=> min` inside the generic method,
         with `min` some other concrete non-String type at a given call
         site's clone (an object with no `<=>`, say), reaches the
         compiler's generic "no dispatch arm for this receiver/argument
         pair" fallback and hard-compiles an unconditional NoMethodError
         -- where the same `"str" <=> obj` written directly, outside any
         generic/cloned method body, correctly compiles a run-time nil
         check (test/numeric_coerce_protocol.rb's `"abc".between?(money,
         "b")`, for a `money` with no `<=>`, answered "undefined method
         '<=>' for an instance of String" instead of CRuby's "comparison
         of String with Money failed").

         A user class with its own `<=>`: writing `lo <=> hi` with the
         operands concretely that class is a genuinely NEW kind of call
         site for the class's own `<=>` -- every existing route to it
         (the `<`/`>`/`between?` operators, `sort`/`min`/`max`, the
         object-clamp emitter) calls it through the boxed runtime hook
         (sp_obj_cmp_hook), never as a plain statically typed Ruby
         expression. That one concretely-typed call site settles the
         method's OWN parameter type to the class, and a program that
         also uses the same `<=>` with a different argument type
         elsewhere (any `x.clamp(range)`, whose emitter calls `<=>` with
         an Integer endpoint through that hook) then miscompiles: the
         parameter stays typed as the class while a real Integer flows
         into it, read back through a pointer that was never one. A bare
         `a <=> b` beside an unrelated `x.clamp(1..5)` already breaks the
         same way on a compiler with no builtins/comparable.rb at all.

         Both are general method-typing gaps (a parameter's type has to
         account for every REACHABLE caller, hook-based ones included),
         not something one migration should paper over. */
    }
    if (!ok) continue;
    /* Comparable's names are the one CROSS-container case: they are
       reopened on Integer/Float (`class Integer; def clamp`), never on
       `module Comparable`, so the registration below -- which keys a
       reopen to the container whose CLASS NAME the reopen spells -- files
       such a def under Integer, where the name is not a builtins name at
       all, and the Comparable generic stays live for every call site.
       The reopen was then ignored outright. Ask the receiver's own
       concrete class instead, and leave the call on the ordinary
       open-class path when it answers. */
    if (bx == SP_BX_COMPARABLE) {
      const char *concrete = cmp_cls ? cmp_cls : rt == TY_FLOAT ? "Float" : "Integer";
      int cci = comp_builtin_class_named(c, concrete);
      if (cci >= 0 && call_target(c, id, cci, name, 0, NULL) >= 0) continue;
      /* (so does a Numeric reopening's, which an Integer's or a Float's
         lookup reaches ahead of Comparable's: `class Numeric; def kind`) */
      if (!cmp_cls) {
        /* (as a builtin method of theirs does: Integer has its own `>`, which a
           `>` the program adds to Comparable is behind, bx_cmp_boxed_split) */
        if (core_method_vis(concrete, name, 0, NULL) > 0 || core_method_vis("Numeric", name, 0, NULL) > 0) continue;
        int nci = comp_builtin_class_named(c, "Numeric");
        if (nci >= 0 && call_target(c, id, nci, name, 0, NULL) >= 0) continue;
      }
    }
    /* Which def `copy` clones -- the spliced generic, or a program's own
       reopen -- was already decided in desugar_builtin_scalar_defs' name
       table (the program's own reopen overwrites the spliced generic's
       entry there), so bx_copy alone says which one this call rewrites
       onto; no separate "does the program's own class chain define this
       name" check is needed here. */
    const char *gn = nt_str(nt, copy, "name");
    if (!gn || call_target(c, id, -1, gn, CT_TOP, NULL) < 0) continue;
    /* a call of a reopening's method ahead of its def at the top level:
       the builtin's method answers it there, as in CRuby (#10719), which
       the call left as written reaches (call_target finds no reopening
       there). That holds for a name builtins/ writes in Ruby too (digits,
       gcd): the call reaches the runtime's own method of it, the one the
       generic stands in for. */
    { int od = (int)nt_int(nt, copy, "bx_orig_def", 0) - 1;
      if (od >= 0 && cplan_runs_before_def_node(c, id, od)) continue; }
    int args = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    /* Integer#fdiv by an object is the Float of what its #coerce's pair
       answers to fdiv, which the runtime asks (sp_poly_named_div_obj); the
       generic divides the receiver's Float by it */
    if (bx == SP_BX_INTEGER && an == 1 && sp_streq(name, "fdiv") && nt_int(nt, copy, "bx_orig_def", 0) == 0 &&
        an_user_defines_method(c, "coerce")) {
      TyKind at = infer_type(c, av[0]);
      if (ty_is_object(at) || ty_is_untyped(at)) continue;
    }
    if (!bx_args_fit_copy(nt, copy, av, an)) continue;
    int encl = c->nscope[id];
    int base = nt->count;
    int *na = (int *)malloc(sizeof(int) * (size_t)(an + 1));
    if (!na) continue;
    na[0] = recv; for (int j = 0; j < an; j++) na[j + 1] = av[j];
    int nargs = nt_new_node(nt, "ArgumentsNode");
    if (nargs < 0) { free(na); continue; }
    nt_node_set_arr(nt, nargs, "arguments", na, an + 1);
    free(na);
    /* what the round above puts back if the receiver widens */
    nt_node_set_int(nt, id, "bx_args", args);
    nt_node_set_str(nt, id, "bx_name", name);
    nt_pass_flag_set(nt, id, NT_PF_BX_DONE);
    nt_node_set_ref(nt, id, "arguments", nargs);
    nt_node_set_ref(nt, id, "receiver", -1);
    nt_node_set_str(nt, id, "name", gn);
    /* (a boxed Rational's copy: the calls on its self are a Rational's too) */
    if (cmp_cls && rt == TY_POLY) nt_node_set_int(nt, copy, "bx_self_rat", 1);
    comp_stamp_new_scope(c, base, encl);
    changed = 1;
  }
  mtab_pop(c, mt_pass);
  return changed;
}
