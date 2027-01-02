/* codegen_call_refl.c -- method lists for objects, classes, modules and
   builtin values. The call planner supplies the presence and visibility
   checks for names whose definitions can change at run time. */

#include "codegen_internal.h"
#include "method_table_check.h"
#include "repr.h"
#include "builtin_names.h"
#include "call_plan.h"
#include "codegen_call_arms.h"

/* ReflNames: codegen_call_arms.h */

int refl_find(const ReflNames *r, const char *m) {
  if (!r->nslot) {
    for (int i = 0; i < r->n; i++) if (sp_streq(r->v[i], m)) return i;
    return -1;
  }
  unsigned mask = (unsigned)r->nslot - 1, mh = sp_strhash(m);
  for (unsigned h = mh & mask; r->slot[h] >= 0; h = (h + 1) & mask)
    if (r->hash[r->slot[h]] == mh && sp_streq(r->v[r->slot[h]], m)) return r->slot[h];
  return -1;
}
static void refl_index(ReflNames *r, int i) {
  unsigned mask = (unsigned)r->nslot - 1, h = r->hash[i] & mask;
  while (r->slot[h] >= 0) h = (h + 1) & mask;
  r->slot[h] = i;
}
/* (1 where m is new to r) */
int refl_note(ReflNames *r, const char *m, int show) {
  if (refl_find(r, m) >= 0) return 0;
  if (r->n >= r->cap) {
    r->cap = r->cap ? r->cap * 2 : 32;
    r->v = sp_xrealloc(r->v, sizeof(char *) * (size_t)r->cap);
    r->hash = sp_xrealloc(r->hash, sizeof(unsigned) * (size_t)r->cap);
    r->show = sp_xrealloc(r->show, (size_t)r->cap);
  }
  r->v[r->n] = sp_xstrdup(m);
  r->hash[r->n] = sp_strhash(m);
  r->show[r->n] = (unsigned char)(show ? REFL_SHOWN : 0);
  r->n++;
  if (r->n > 16 && r->n * 2 > r->nslot) {
    r->nslot = r->nslot ? r->nslot * 2 : 64;
    r->slot = sp_xrealloc(r->slot, sizeof(int) * (size_t)r->nslot);
    for (int i = 0; i < r->nslot; i++) r->slot[i] = -1;
    for (int i = 0; i < r->n; i++) refl_index(r, i);
  }
  else if (r->nslot) refl_index(r, r->n - 1);
  return 1;
}
/* ...a builtin row's name, which the row answers (REFL_ROW). A name the
   program's methods noted first, shown, is the row's too: the builtin's
   method answers it from the start, ahead of the program's def of the
   name (a reopened String's `def self.try_convert`), so the list does not
   leave it out where that def has not run yet. One noted hidden (made
   private where the list runs) stays hidden. */
static void refl_note_row(ReflNames *r, const char *m, int show) {
  if (refl_note(r, m, show)) { r->show[r->n - 1] |= REFL_ROW; return; }
  /* (a builtin row's name answers from the row, so not from Object where a reopened Object's def noted it: REFL_OBJ off) */
  int i = refl_find(r, m);
  if (i >= 0 && (r->show[i] & REFL_SHOWN)) r->show[i] = (unsigned char)((r->show[i] | REFL_ROW) & ~REFL_OBJ);
}
/* See codegen_call_arms.h. */
void refl_at(ReflNames *r, int id, int cls, unsigned side) {
  r->at = id + 1;
  r->at_cls = cls;
  r->at_side = side;
}

void refl_free(ReflNames *r) {
  for (int i = 0; i < r->n; i++) free(r->v[i]);
  free(r->v); free(r->show); free(r->hash); free(r->slot);
}

static int refl_vis_wanted(int v, int pub, int prot, int priv) {
  return (v == SP_VIS_PUBLIC && pub) || (v == SP_VIS_PROTECTED && prot) ||
         (v == SP_VIS_PRIVATE && priv);
}

/* refl_member_of_struct_superclass is defined in analyze_scope.c. */

/* A candidate of a method list (cplan_list_candidates), noted shown where
   its visibility is one the form asks. A list leaves out the helpers the
   compiler synthesizes (name_is_synth_method), whatever the tables hold. */
typedef struct { Compiler *c; ReflNames *r; int pub, prot, priv, cls, own; } ReflCand;
/* (the visibilities a list shows, as ReflNames.vis_mask holds them) */
static int refl_vis_mask(int pub, int prot, int priv) { return (!!pub) | ((!!prot) << 1) | ((!!priv) << 2); }
static ReflNames *g_refl_skip;   /* (names the list being made leaves to a later pass, or out; NULL for none) */
static void refl_cand_note(void *ud, const char *nm, int vis) {
  ReflCand *n = ud;
  if (name_is_synth_method(n->c, nm) || (g_refl_skip && refl_find(g_refl_skip, nm) >= 0)) return;
  /* (the visibility where the list runs: its own class's, or for the inherited form the receiving class's as its
     chain has it there) */
  if (n->r->at && !(n->r->at_side & CT_CMETHOD)) vis = cplan_own_list_vis(n->c, n->r->at - 1, n->r->at_cls, nm, vis);
  refl_note(n->r, nm, refl_vis_wanted(vis, n->pub, n->prot, n->priv));
}
/* The instance methods class `ci` itself defines, as
   Module#instance_methods(false) sees them. A method copied in from an
   included module belongs to the module, and a `class T < Struct.new(:a)`
   member accessor to the anonymous superclass, so both are listed only with
   `with_modules` (the whole-chain walk of Object#methods). */
/* Note the name a word of class ci gives over a method ci does not define: told by the word's cells, or, for an
   unconditional word placed ahead of the list, by the record, which has no cell for it. */
typedef struct { Compiler *c; ReflNames *r; int ci, pub, prot, priv; } ReflWordCtx;
static void refl_note_word(void *ud, const char *nm) {
  ReflWordCtx *w = ud;
  CplanCells cs;
  int v;
  if (cplan_own_word_cells(w->c, w->r->at - 1, w->ci, nm, w->r->vis_mask, &cs)) refl_note(w->r, nm, 1);
  else if (cplan_word_on_unowned(w->c, w->ci, nm) && (v = elab_word_vis_before(w->c, w->ci, nm, w->r->at - 1)) >= 0 &&
           refl_note(w->r, nm, refl_vis_wanted(v, w->pub, w->prot, w->priv)))
    w->r->show[w->r->n - 1] |= REFL_OWN;
}
void refl_own_instance_methods(Compiler *c, int ci, int pub, int prot, int priv,
                                      int with_modules, ReflNames *r) {
  ReflCand n = { c, r, pub, prot, priv };
  r->vis_mask = refl_vis_mask(pub, prot, priv);
  mtab_build_enter(c);
  cplan_list_candidates(c, ci, with_modules ? 0 : CT_OWN, refl_cand_note, &n);
  /* (a word over an inherited method or a module's: the name is the class's own once the word has run) */
  if (!with_modules && r->at) {
    ReflWordCtx w = { c, r, ci, pub, prot, priv };
    cplan_word_names_each(c, ci, refl_note_word, &w);
  }
  mtab_build_leave(c);
}
/* main's defs, Object's methods: private until a word makes them public, as the root lookup has them where the
   list runs (r->at), private where the list has no point. With `kernel` 0 or 1, only those a reopened Kernel's def
   made (cplan_kernel_def: Kernel's methods, hoisted to main) or only the others; -1 every one. */
/* Is sc a def inside a statement of a reopened Kernel's body, which is Object's only (kr_object_arms)? */
static int refl_kernel_inner_def(Compiler *c, const Scope *sc) {
  return sc->class_id >= 0 && sc->class_id == comp_core_class(c, CORE_OBJECT) && sc->def_node >= 0 &&
         nt_int(c->nt, sc->def_node, "kernel_inner", 0);
}
static void refl_note_top_defs_of(Compiler *c, int pub, int prot, int priv, int kernel, ReflNames *r) {
  for (int s = 1; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    int inner = kernel == 1 && refl_kernel_inner_def(c, sc);
    if ((sc->class_id >= 0 && !inner) || sc->is_cmethod || sc->entry != ENTRY_NONE || sc->def_node < 0 || sc->is_proc_form ||
        !sc->name || name_is_synth_method(c, sc->name))
      continue;
    int kd = kernel >= 0 && cplan_kernel_def(c, sc->name);
    if (kernel >= 0 && kd != kernel) continue;
    /* (Kernel's def, public unless a word of the reopening says otherwise, where it has run) */
    int v = !r->at ? (kd ? SP_VIS_PUBLIC : -1)
          : kd ? elab_kernel_def_vis_at(c, r->at - 1, sc->name) : cplan_top_def_vis(c, r->at - 1, sc->name);
    if (inner && r->at && v < 0) v = cplan_program_method_vis(c, r->at - 1, sc->class_id, sc->name, 0);
    if (kd && v < 0) continue;
    /* (listed where Object's entry is there: its statement may not have run) */
    if (refl_note(r, sc->name, refl_vis_wanted(v < 0 ? SP_VIS_PRIVATE : v, pub, prot, priv)) && inner) r->show[r->n - 1] |= REFL_OBJ;
  }
}
static void refl_note_top_defs(Compiler *c, int pub, int prot, int priv, ReflNames *r) {
  refl_note_top_defs_of(c, pub, prot, priv, -1, r);
}
typedef struct { ReflNames *r; int pub, priv; } ReflCoreCtx;
static void refl_note_core_public(void *ud, const char *m, int vis) {
  ReflCoreCtx *x = ud;
  if (vis == 1) refl_note_row(x->r, m, x->pub);
  else if (vis == 4 && x->priv) refl_note_row(x->r, m, 1);
}

/* The class the plan asks of name i of list r where it runs: Object for a reopened Object's own (REFL_OBJ), else the
   list's receiver class */
static int refl_at_cls(Compiler *c, const ReflNames *r, int i) {
  return (r->show[i] & REFL_OBJ) ? comp_core_class(c, CORE_OBJECT) : r->at_cls;
}
/* The names an instance of `cid` answers Object#methods (pub+prot) or
   #public_methods (pub) with: its class chain's own methods, then the core
   Struct/Data, Enumerable and Comparable surfaces it carries, then Object's.
   Below an explicit `< BasicObject` the root is BasicObject's rows instead,
   and Kernel's where the chain surely includes it (an_blank_slate_kernel).
   `singleton_only` stops at the singleton links (Object#singleton_methods). */
static void refl_object_methods_vis(Compiler *c, int cid, int pub, int prot, int priv, int singleton_only,
                                    ReflNames *r) {
  int bk = singleton_only ? -1 : an_blank_slate_kernel(c, cid);
  mtab_build_enter(c);
  for (int k = cid, g = 0; k >= 0 && g <= c->nclasses; k = c->classes[k].parent, g++) {
    if (singleton_only && !c->classes[k].is_singleton_of) break;
    refl_own_instance_methods(c, k, pub, prot, priv, 1, r);
  }
  if (singleton_only) { mtab_build_leave(c); return; }
  /* A class below BasicObject (`class B < BasicObject`) whose Kernel only the
     run time decides: BasicObject's own methods, and the program's reopening
     of it, follow the chain, and no Object or Kernel method is among them.
     (One whose chain surely has Kernel or surely lacks it, bk, takes the
     rows below.) */
  if (bk < 0 && class_is_blank_slate(c, cid)) {
    int bo = comp_core_class(c, CORE_BASIC_OBJECT), in_chain = 0;
    for (int k = cid, g = 0; k >= 0 && g <= c->nclasses; k = c->classes[k].parent, g++)
      if (k == bo) in_chain = 1;
    if (bo >= 0 && !in_chain) refl_own_instance_methods(c, bo, pub, prot, priv, 1, r);
    ReflCoreCtx bx = { r, pub, priv };
    core_own_methods_each("BasicObject", 11, refl_note_core_public, &bx);
    if (class_mixes_in(c, cid, elab_module_named(c, "Enumerable"), 0))
      core_own_methods_each("Enumerable", 10, refl_note_core_public, &bx);
    if (class_is_comparable(c, cid))
      core_own_methods_each("Comparable", 10, refl_note_core_public, &bx);
    mtab_build_leave(c);
    return;
  }
  /* (the private and protected forms: then the program's Object, Kernel and BasicObject reopenings, the top-level
     defs among them, which the chain does not reach) */
  if (priv || !pub) {
    if (bk < 0) refl_note_top_defs(c, pub, prot, priv, r);
    static const int roots[] = { CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT, -1 };
    for (int u = 0; roots[u] >= 0; u++) {
      /* (a blank slate's chain reaches no Object, and Kernel only where it includes it) */
      if (bk >= 0 && (roots[u] == CORE_OBJECT || (roots[u] == CORE_KERNEL && !bk))) continue;
      int k = comp_core_class(c, roots[u]);
      if (k >= 0) refl_own_instance_methods(c, k, pub, prot, priv, 1, r);
    }
  } else if (bk < 0 && r->at) {
    /* (the public forms: a reopened Object's own methods that the chain does not reach and that the class
       inherits (cplan_object_def_reaches), at Object's visibility and presence where the list runs: the plan asks
       Object of each, REFL_OBJ; not in a list made with no call to ask at, such as a boxed value's table, which
       would show such a name before its def runs) */
    /* (only the names shown: one noted hidden here would hide a builtin row of the name that the rows below show) */
    int k = comp_core_class(c, CORE_OBJECT);
    if (k >= 0) {
      ReflNames o = { 0 };
      refl_at(&o, r->at - 1, k, r->at_side);
      refl_own_instance_methods(c, k, pub, prot, priv, 1, &o);
      /* (and only a name whose one def the record places before every run of the list, or whose cells the list can
         test there: a name listed by the final table would show before its def runs) */
      for (int i = 0; i < o.n; i++) {
        CplanCells cs;
        if (!(o.show[i] & REFL_SHOWN) || !cplan_object_def_reaches(c, cid, o.v[i])) continue;
        int vm = r->vis_mask ? r->vis_mask : 3;
        int known = cplan_own_def_before(c, k, o.v[i], r->at - 1) ||
                    (cplan_list_cells(c, r->at - 1, r->at_cls, r->at_side, o.v[i], vm, &cs) && cplan_cells_testable(c, &cs)) ||
                    (cplan_list_cells(c, r->at - 1, k, r->at_side, o.v[i], vm, &cs) && cplan_cells_testable(c, &cs));
        if (known && refl_note(r, o.v[i], 1)) r->show[r->n - 1] |= REFL_OBJ;
      }
      refl_free(&o);
    }
  }
  int sk = class_struct_kind(c, cid);
  ReflCoreCtx x = { r, pub, priv };
  if (sk == 1) core_own_methods_each("Struct", 6, refl_note_core_public, &x);
  else if (sk == 2) core_own_methods_each("Data", 4, refl_note_core_public, &x);
  if (sk == 1 || class_mixes_in(c, cid, elab_module_named(c, "Enumerable"), 0))
    core_own_methods_each("Enumerable", 10, refl_note_core_public, &x);
  if (class_is_comparable(c, cid))
    core_own_methods_each("Comparable", 10, refl_note_core_public, &x);
  if (bk >= 0) {
    /* (the program's reopening of BasicObject, where the chain does not reach it) */
    int bo = comp_core_class(c, CORE_BASIC_OBJECT), in_chain = 0;
    for (int k = cid, g = 0; k >= 0 && g <= c->nclasses; k = c->classes[k].parent, g++)
      if (k == bo) in_chain = 1;
    if (bo >= 0 && !in_chain && !(priv || !pub)) refl_own_instance_methods(c, bo, pub, prot, priv, 1, r);
    core_own_methods_each("BasicObject", 11, refl_note_core_public, &x);
    if (bk) core_own_methods_each("Kernel", 6, refl_note_core_public, &x);
    mtab_build_leave(c);
    return;
  }
  for (int i = 0; respond_universal[i]; i++) refl_note_row(r, respond_universal[i], pub);
  if (priv) {
    const char *const *pv = object_private_method_names();
    for (int i = 0; pv[i]; i++) refl_note_row(r, pv[i], 1);
  }
  mtab_build_leave(c);
}
static void refl_object_methods(Compiler *c, int cid, int pub, int prot, int singleton_only,
                                ReflNames *r) {
  refl_object_methods_vis(c, cid, pub, prot, 0, singleton_only, r);
}

/* Klass.instance_methods / public_instance_methods with inherited methods
   (no argument, or `true`): what an instance of the class answers
   #methods / #public_methods with, the same static chain. */
void refl_class_instance_methods(Compiler *c, int ci, int pub, int prot, ReflNames *r) {
  refl_object_methods(c, ci, pub, prot, 0, r);
}
/* ...of the visibilities asked, private_instance_methods's too: the chain's
   private methods, then the core surfaces' and Object's (Kernel's puts, ...) */
void refl_class_instance_methods_vis(Compiler *c, int ci, int pub, int prot, int priv, ReflNames *r) {
  refl_object_methods_vis(c, ci, pub, prot, priv, 0, r);
  r->vis_mask = refl_vis_mask(pub, prot, priv);
}

/* A name of a module's list, noted shown where its visibility is one the form asks (the plan has left out the
   compiler's helpers). */
static void refl_module_note(void *ud, const char *nm, int vis) {
  ReflCand *n = ud;
  if (n->r->at && !(n->r->at_side & CT_CMETHOD)) vis = cplan_own_list_vis(n->c, n->r->at - 1, n->r->at_cls, nm, vis);
  refl_note(n->r, nm, refl_vis_wanted(vis, n->pub, n->prot, n->priv));
}
/* Mod.instance_methods / public_instance_methods with the inherited ones (no argument, or `true`): what the module
   and the modules it includes define, each name as the nearest of them that answers for it has it (the call plan's
   question, cplan_module_methods). */
void refl_module_instance_methods(Compiler *c, int m, int prot, ReflNames *r) {
  ReflCand n = { c, r, 1, prot, 0 };
  mtab_build_enter(c);
  cplan_module_methods(c, m, 0, refl_module_note, &n);
  mtab_build_leave(c);
}
/* ...of the visibilities asked (Mod.private_instance_methods, protected_instance_methods) */
void refl_module_instance_methods_vis(Compiler *c, int m, int pub, int prot, int priv, ReflNames *r) {
  ReflCand n = { c, r, pub, prot, priv };
  r->vis_mask = refl_vis_mask(pub, prot, priv);
  mtab_build_enter(c);
  cplan_module_methods(c, m, 0, refl_module_note, &n);
  mtab_build_leave(c);
}
/* Mod.{,public_,private_,protected_}instance_methods(false): the names the module itself answers for. */
void refl_module_own_methods(Compiler *c, int m, int pub, int prot, int priv, ReflNames *r) {
  ReflCand n = { c, r, pub, prot, priv };
  r->vis_mask = refl_vis_mask(pub, prot, priv);
  mtab_build_enter(c);
  cplan_module_methods(c, m, 1, refl_module_note, &n);
  mtab_build_leave(c);
}

/* Is class method `nm` of `cls` the copy of a `class Module` or `class Class`
   reopening's instance method? Every class object answers it, and none has it
   as a singleton method. */
static int refl_metaclass_copy(Compiler *c, int cls, const char *nm) {
  const int reopen[2] = { comp_core_class(c, CORE_CLASS_REOPEN), module_reopen_class(c) };
  int mi = reopen[0] >= 0 || reopen[1] >= 0 ? cplan_method_target(c, -1, cls, nm, CT_CMETHOD, NULL) : -1;
  for (int i = 0; mi >= 0 && i < 2; i++) {
    int src = reopen[i] >= 0 ? cplan_method_target(c, -1, reopen[i], nm, 0, NULL) : -1;
    if (src >= 0 && c->scopes[src].def_node == c->scopes[mi].def_node) return 1;
  }
  return 0;
}
/* A class-side candidate: listed with the visibility it has where the list
   runs (cplan_cmethod_list_vis), where that is one the form asks. */
static void refl_cmethod_cand_note(void *ud, const char *nm, int vis) {
  const ReflCand *n = ud;
  /* (a name only defs that never run define, `def make = (def K.v = 1)` with make never called: no cell of it
     says it is live, and the list shows it nowhere) */
  if (cplan_cmethod_never_defined(n->c, n->cls, n->own, nm) || refl_metaclass_copy(n->c, n->cls, nm)) return;
  /* (sp_ext_names, a list at no call, keeps the row: a host refuses a new def of what compiled code calls) */
  if (n->r->at && cplan_cmethod_of_twin(n->c, n->cls, nm)) return;
  /* (a module's alias bound to the class's copy is no method of its own) */
  if (n->own && cplan_module_alias_bound(n->c, n->cls, nm)) return;
  if (n->r->at) vis = cplan_cmethod_list_vis(n->c, n->r->at - 1, n->r->at_cls, nm, vis);
  refl_cand_note(ud, nm, vis);
}
/* The class can change the visibility of a method installed by its hook. */
static void refl_hook_method_note(void *ud, const char *nm, int vis) {
  const ReflCand *n = ud;
  if (n->r->at) vis = cplan_method_vis(n->c, n->r->at - 1, n->cls, nm, CPV_CMETHOD, NULL);
  refl_cand_note(ud, nm, vis);
}
/* The class methods `ci` defines (defs, `class << self` aliases and
   accessors) of the visibilities asked, then with `all` those of its
   superclasses and extended modules. */
static void refl_class_cmethods(Compiler *c, int ci, int all, int pub, int prot, int priv, ReflNames *r) {
  ReflCand n = { c, r, pub, prot, priv, ci, !all };
  r->vis_mask = (!!pub) | ((!!prot) << 1) | ((!!priv) << 2);
  mtab_build_enter(c);
  cplan_list_candidates(c, ci, CT_CMETHOD | (all ? 0 : CT_OWN), refl_cmethod_cand_note, &n);
  /* (a hook's `def base.m` is the class's own: the module desugar_hook_param_defs made for it is extended) */
  for (int e = 0; !all && e < c->classes[ci].nextended_mods; e++) {
    int m = c->classes[ci].extended_mods[e];
    if (m >= 0 && c->classes[m].def_node >= 0 && nt_int(c->nt, c->classes[m].def_node, "hook_defs", 0))
      cplan_module_methods(c, m, 1, refl_hook_method_note, &n);
  }
  mtab_build_leave(c);
}
/* The names Klass.singleton_methods lists (a class's methods(false) is the
   same list): its public and protected class methods. */
void refl_class_singleton_methods(Compiler *c, int ci, int all, ReflNames *r) {
  refl_class_cmethods(c, ci, all, 1, 1, 0, r);
}
/* Has the statement of mixin m surely run where the call id does: one that stands in the bodies of classes and modules
   alone, with no block, condition or rescue around it? */
static int refl_mixin_ran(Compiler *c, const LrMixin *m, int id) {
  const int *par = nt_parents((NodeTable *)c->nt);
  for (int p = m->node >= 0 ? par[m->node] : -1; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(c->nt, p);
    if (k == NK_BeginNode && nt_ref(c->nt, p, "rescue_clause") < 0 && nt_ref(c->nt, p, "ensure_clause") < 0) continue;
    if (k != NK_StatementsNode && k != NK_ClassNode && k != NK_ModuleNode && k != NK_SingletonClassNode && k != NK_ProgramNode) return 0;
  }
  return m->node >= 0 && !m->cond && !elab_mixin_may(c, m) && !m->unplaced && elab_order(c, m->node, id) == PROG_BEFORE;
}
/* The public methods of the builtin modules that mod is, or includes where the list at call id runs: Comparable's,
   Enumerable's, Forwardable's. seen: the program's modules visited, by class index */
static void refl_builtin_module_methods(Compiler *c, int mod, int id, unsigned char *seen, ReflNames *r) {
  static const char *const core[] = { "Comparable", "Enumerable", NULL };
  static const char *const fwd[] = { "def_instance_delegators", "delegate", "def_delegators", "def_delegator",
                                     "def_instance_delegator", "instance_delegate", NULL };
  ReflCoreCtx x = { r, 1, 0 };
  if (mod == -1 || (mod >= 0 && seen[mod])) return;
  for (int i = 0; core[i]; i++)
    if (mod == elab_module_named(c, core[i])) core_own_methods_each(core[i], strlen(core[i]), refl_note_core_public, &x);
  if (mod < 0) return;
  seen[mod] = 1;
  /* (the package's, whose stub declares no method) */
  if (sp_streq(c->classes[mod].name, "Forwardable") &&
      nt_file_tier(c->nt, (int)nt_int(c->nt, c->classes[mod].def_node, "node_file", 0)) == SP_LIB_PACKAGE)
    for (int i = 0; fwd[i]; i++) refl_note_row(r, fwd[i], 1);
  int n = 0; const LrMixin *m = elab_class_mixins(c, mod, &n);
  for (int i = n - 1; i >= 0; i--)
    if ((m[i].kind == LR_INCLUDE || m[i].kind == LR_PREPEND) && refl_mixin_ran(c, &m[i], id))
      refl_builtin_module_methods(c, elab_mixin_module(c, &m[i]), id, seen, r);
}
/* ...of those class ci or a superclass extends by a statement that has run where the list at call id does */
void refl_class_extended_builtins(Compiler *c, int ci, int id, ReflNames *r) {
  unsigned char *seen = sp_xcalloc((size_t)c->nclasses + 1, 1);
  for (int k = ci, g = 0; k >= 0 && g <= c->nclasses; k = c->classes[k].parent, g++) {
    int n = 0; const LrMixin *m = elab_class_mixins(c, k, &n);
    for (int i = n - 1; i >= 0; i--)
      if ((m[i].kind == LR_EXTEND || m[i].kind == LR_SG_PREPEND) && refl_mixin_ran(c, &m[i], id))
        refl_builtin_module_methods(c, elab_mixin_module(c, &m[i]), id, seen, r);
  }
  free(seen);
}
/* The names Klass.private_methods(false) lists: the private class methods
   the class defines, beside Class's own private instance methods (inherited,
   initialize) where no class method of the program's answers the name. */
void refl_class_private_methods(Compiler *c, int ci, ReflNames *r) {
  static const char *const own[] = { "inherited", "initialize", NULL };
  refl_class_cmethods(c, ci, 0, 0, 0, 1, r);
  for (int i = 0; own[i]; i++)
    if (comp_name_responder(c, ci, own[i], CT_CMETHOD) < 0) refl_note_row(r, own[i], 1);
}

/* Does name i of list r, at its call, read cells: a conditional def's guard (*guarded, its cells in cs), or the version
   cells of a name whose versions the record cannot order against the list: listed where one of its cells says it is
   live (cplan_list_cells), as a respond_to? there answers, of the visibilities the list shows; the cells answer its
   visibility, so the table's, which the list shows the name by otherwise, is not asked */
static int refl_name_cells(Compiler *c, const ReflNames *r, int i, CplanCells *cs, int *guarded) {
  int ac = refl_at_cls(c, r, i);
  *guarded = 0;
  if (r->at && r->vis_mask && (r->at_side & CT_OWN) && !(r->at_side & CT_CMETHOD) && !(r->show[i] & (REFL_ROW | REFL_OWN)) &&
      cplan_own_word_cells(c, r->at - 1, ac, r->v[i], r->vis_mask, cs))
    return 1;
  *guarded = r->at && r->vis_mask && !(r->at_side & CT_CMETHOD) && !(r->show[i] & REFL_OWN) &&
             cplan_guarded_presence(c, ac, r->v[i], (r->at_side & CT_OWN) != 0, cs);
  if (!r->at || *guarded || (r->show[i] & (REFL_ROW | REFL_OWN))) return 0;
  /* (a def inside a statement of Kernel's body, in Kernel's list: Object's cells of it, refl_kernel_inner_def) */
  if ((r->show[i] & REFL_OBJ) && r->at_cls >= 0 && r->at_cls == comp_core_class(c, CORE_KERNEL))
    return cplan_list_cells(c, r->at - 1, ac, r->at_side, r->v[i], r->vis_mask ? r->vis_mask : 3, cs) && cplan_cells_testable(c, cs);
  /* (Object's own name: the cells the list's class reads of it, where its chain's record holds them, else Object's) */
  if ((r->show[i] & REFL_OBJ) && cplan_list_cells(c, r->at - 1, r->at_cls, r->at_side, r->v[i], r->vis_mask ? r->vis_mask : 3, cs) &&
      cplan_cells_testable(c, cs))
    return 1;
  return cplan_list_cells(c, r->at - 1, ac, r->at_side, r->v[i], r->vis_mask ? r->vis_mask : 3, cs) &&
         cplan_cells_testable(c, cs);
}
/* Push the `n` names gathered in `names` (each with its NUL after it) onto list ta, in one call: a boxed receiver's
   list is written out for each class it can be, and a push per name was most of such a line. */
static void refl_flush_names(int ta, Buf *names, int *n, Buf *b) {
  if (!*n) return;
  buf_printf(b, "sp_PolyArray_push_names(_t%d, \"%s\", %d); ", ta, names->p, *n);
  names->len = 0;
  *n = 0;
}
/* A list with this many names whose cells only a run tells is written as a table (refl_table_ref) */
enum { REFL_TABLE_MIN = 8 };
/* One name a list may show: listed always (REN_NAME), where one of its one or two integer cells holds its version
   (REN_FLAG), or as its own statement says (REN_STMT). text: the statement of the last two */
enum { REN_NAME, REN_FLAG, REN_STMT };
typedef struct { int kind, n; const char *name; const char *cell[2]; int val[2]; char *text; } ReflEntry;
/* The tables the lists read, each once whatever number of lists have it, named by its text's hash as a frozen literal
   is (fzl_name), so that a table added renames no other */
typedef struct { char *text; unsigned hash; int dup, n, next; } ReflTable;
static ReflTable *refl_tabs;
static int refl_ntabs, refl_ctabs, refl_tab_head[256];
/* The table whose rows are text, n of them */
static const ReflTable *refl_table_ref(const char *text, int n) {
  unsigned h = sp_strhash(text);
  int dup = 0;
  for (int i = refl_ntabs ? refl_tab_head[h & 255] : 0; i > 0; i = refl_tabs[i - 1].next) {
    if (refl_tabs[i - 1].hash != h) continue;
    if (sp_streq(refl_tabs[i - 1].text, text)) return &refl_tabs[i - 1];
    dup++;
  }
  SP_VEC_ENSURE(refl_tabs, refl_ctabs, refl_ntabs + 1, 32);
  ReflTable *t = &refl_tabs[refl_ntabs++];
  *t = (ReflTable){ sp_xstrdup(text), h, dup, n, refl_tab_head[h & 255] };
  refl_tab_head[h & 255] = refl_ntabs;
  return t;
}
/* The tables' definitions, ahead of the program's text. A row names the cells it reads by address, so each is
   declared first (a tentative definition, as emit_cell_gvar_decls writes). The next program starts with none. */
void refl_tables_emit(Buf *out) {
  for (int i = 0; i < refl_ntabs; i++) {
    const ReflTable *t = &refl_tabs[i];
    for (const char *q = t->text; (q = strstr(q, "&gv_")); ) {
      size_t n = strcspn(++q, ",");
      buf_printf(out, "static sp_int %.*s;\n", (int)n, q);
      q += n;
    }
    buf_printf(out, "static const struct sp_flagged_name _rfl_%08x_%d[%d] = {\n%s};\n", t->hash, t->dup, t->n, t->text);
    free(t->text);
  }
  free(refl_tabs);
  refl_tabs = NULL;
  refl_ntabs = refl_ctabs = 0;
  memset(refl_tab_head, 0, sizeof refl_tab_head);
}
/* Where the test of cells cs is an or of one or two integer cells' versions, that test in *e */
static int refl_flag_entry(Compiler *c, const CplanCells *cs, ReflEntry *e) {
  int n = cs->n;
  if (cs->els) return 0;
  while (n > 0 && !cs->vis[n - 1][0] && !cs->ans[n - 1]) n--;
  if (n < 1 || n > 2) return 0;
  for (int i = 0; i < n; i++) {
    if (!cs->ans[i] || cs->vis[i][0] || !cell_is_plain_int(c, cs->cell[i])) return 0;
    e->cell[i] = sp_xstrdup(cs->cell[i] + 1);
    e->val[i] = cs->val[i];
  }
  e->n = n;
  return 1;
}
/* What list r shows of its name i, in *e; 0 where it leaves the name out. A name of the program's is left out where
   the call plan proves that no method of it is live at the list's call (cplan_list_omits); a row's is the row's. */
static int refl_entry(Compiler *c, int cid, const ReflNames *r, int i, int ta, ReflEntry *e) {
  CplanCells cs;
  int guarded, cells = refl_name_cells(c, r, i, &cs, &guarded);
  Buf t = {0};
  *e = (ReflEntry){ .kind = REN_NAME, .name = r->v[i] };
  if (!guarded && !cells) {
    if (!(r->show[i] & REFL_SHOWN)) return 0;
    if (cplan_undefined(c, cid, 0, r->v[i])) return 0;
    /* (a remove_method that has run where the list is made: the class's own def gone, for an own list; every
       method of the chain, for a chain's) */
    if (r->at && !(r->at_side & CT_CMETHOD) && cplan_removed_at(c, r->at - 1, refl_at_cls(c, r, i), r->at_side & CT_OWN, r->v[i])) return 0;
  }
  if (guarded) {
    e->kind = REN_STMT;
    buf_puts(&t, "if (");
    emit_guarded_presence(c, &cs, &t);
    buf_printf(&t, " & %d) ", r->vis_mask);
  }
  else if (cells) {
    /* (where no version answers for the visibilities the list shows, the plan fixes that answer, its else that
       no version has run: the name is not listed, or always, a builtin's own singleton method; the else is the
       test's last operand too, where a version a cell tells answers otherwise) */
    if (cplan_cells_fixed(&cs)) {
      if (!cs.els) return 0;
      cells = 0;
    }
    else {
      e->kind = refl_flag_entry(c, &cs, e) ? REN_FLAG : REN_STMT;
      buf_puts(&t, "if (");
      int open = emit_cells_test(c, &cs, cs.els, &t);
      buf_printf(&t, "%d", cs.els);
      while (open-- > 0) buf_puts(&t, ")");
      buf_puts(&t, ") ");
    }
    if (!cells && r->at && !(r->show[i] & (REFL_ROW | REFL_OWN)) && cplan_list_omits(c, r->at - 1, refl_at_cls(c, r, i), r->at_side, r->v[i])) return 0;
  }
  else {
    if (r->at && !(r->show[i] & (REFL_ROW | REFL_OWN)) && cplan_list_omits(c, r->at - 1, refl_at_cls(c, r, i), r->at_side, r->v[i])) return 0;
    /* (an own list where the record places every def of the name after it, which the table answers where the cells
       are off: a list of a class the run gives, refl_inst_value) */
    if (r->at && (r->at_side & CT_OWN) && !(r->at_side & CT_CMETHOD) && !(r->show[i] & (REFL_ROW | REFL_OWN)) &&
        elab_own_defs_all_after(c, r->at_cls, r->v[i], r->at - 1))
      return 0;
  }
  if (e->kind == REN_NAME) {
    /* (a name the object's class answers as well is listed whatever has run) */
    if (!r->obj || cid < 0 || !c->classes[cid].is_singleton_of ||
        (!r->own && (cplan_method_target(c, -1, c->classes[cid].is_singleton_of - 1, r->v[i], CT_METHODS, NULL) >= 0 ||
                     builtin_object_method_known(r->v[i])))) return 1;
    Buf run = {0};
    if (!emit_sg_name_run(c, cid, r->v[i], r->obj, &run)) return 1;
    e->kind = REN_STMT;
    buf_printf(&t, "if %s ", run.p);
    free(run.p);
  }
  buf_printf(&t, "sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", ta);
  emit_str_literal(&t, r->v[i]);
  buf_puts(&t, "))); ");
  e->text = t.p;
  return 1;
}
/* Emit the listed names of `r` as a PolyArray of symbols. Interned at run
   time: a name the source never spells is not in the generated symbol
   table. A list with many names that a cell tells (REFL_TABLE_MIN: a delegator's, which lists each method of each
   class it may stand for) is a table that sp_PolyArray_push_flagged reads, with the names between them, in place of
   a test and a push for each. */
void refl_emit_sym_array(Compiler *c, int cid, ReflNames *r, Buf *b) {
  mtab_build_enter(c);
  int ta = ++g_tmp;
  int run = 0, ne = 0, nflag = 0;
  Buf names = {0};
  ReflEntry *es = sp_xmalloc(sizeof *es * (size_t)(r->n ? r->n : 1));
  for (int i = 0; i < r->n; i++)
    if (refl_entry(c, cid, r, i, ta, &es[ne])) nflag += es[ne++].kind == REN_FLAG;
  buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", ta, " ");
  for (int i = 0; i < ne; ) {
    int j = i, nf = 0;
    if (nflag >= REFL_TABLE_MIN)
      for (; j < ne && es[j].kind != REN_STMT; j++) nf += es[j].kind == REN_FLAG;
    if (nf) {
      Buf rows = {0};
      for (int k = i; k < j; k++) {
        buf_puts(&rows, "  { \"");
        emit_c_escaped(&rows, es[k].name);
        buf_puts(&rows, "\"");
        for (int q = 0; q < es[k].n; q++) buf_printf(&rows, ", &gv_%s, %d", es[k].cell[q], es[k].val[q]);
        buf_puts(&rows, " },\n");
      }
      const ReflTable *t = refl_table_ref(rows.p, j - i);
      refl_flush_names(ta, &names, &run, b);
      buf_printf(b, "sp_PolyArray_push_flagged(_t%d, _rfl_%08x_%d, %d); ", ta, t->hash, t->dup, t->n);
      free(rows.p);
      i = j;
      continue;
    }
    if (es[i].kind == REN_NAME) {
      emit_c_escaped(&names, es[i].name);
      buf_puts(&names, "\\000");
      run++;
    }
    else {
      refl_flush_names(ta, &names, &run, b);
      buf_puts(b, es[i].text);
    }
    i++;
  }
  refl_flush_names(ta, &names, &run, b);
  free(names.p);
  for (int i = 0; i < ne; i++) {
    free(es[i].text);
    for (int q = 0; q < es[i].n; q++) free((char *)es[i].cell[q]);
  }
  free(es);
  buf_printf(b, "_t%d; })", ta);
  mtab_build_leave(c);
}

/* See codegen_call_arms.h. */
int refl_names_may_list(Compiler *c, const ReflNames *r) {
  int n = 0;
  mtab_build_enter(c);
  for (int i = 0; i < r->n; i++) {
    CplanCells cs;
    int guarded, cells = refl_name_cells(c, r, i, &cs, &guarded);
    n += guarded || cells || (r->show[i] & REFL_SHOWN);
  }
  mtab_build_leave(c);
  return n;
}

/* The names a module singleton class cid is extended with sets the visibility of by a word the run decides
   (`private :m if x`), into out. The list takes a module's word as run, so such a name is not listed from the
   module: the class's method of the name stays as it is. */
static void refl_extended_vis_unsure(Compiler *c, int cid, ReflNames *out) {
  ReflNames all = {0};
  refl_own_instance_methods(c, cid, 1, 1, 1, 1, &all);
  int *mods = NULL, cap = 0, n = class_mixin_set(c, cid, &mods, &cap);
  for (int i = 0; i < all.n; i++) {
    mtab_enter(c);   /* (a question about the name, not an answer the list gives) */
    int si = comp_method_in_class(c, cid, all.v[i]);
    mtab_leave(c);
    if (si >= 0 && c->scopes[si].origin_module_ci == 0) continue;   /* (the object's own def) */
    for (int j = 0; j < n; j++)
      if (elab_history_vis_word(c, mods[j], 0, all.v[i]) && !elab_history_words_sure(c, mods[j], all.v[i])) {
        refl_note(out, all.v[i], 1);
        break;
      }
  }
  free(mods);
  refl_free(&all);
}

/* The names obj.methods(false) / public_methods(false) /
   singleton_methods(false) answer for an instance of `cid`: the singleton
   methods the object has of its own (public and protected), and for
   public_methods the public ones of its class's own besides. */
static void refl_object_own_methods(Compiler *c, int id, int cid, const char *name, ReflNames *r) {
  int vm = method_list_vis_mask(name);
  int pub = (vm >> SP_VIS_PUBLIC) & 1, prot = (vm >> SP_VIS_PROTECTED) & 1, priv = (vm >> SP_VIS_PRIVATE) & 1;
  int k = cid;
  /* (public_methods, private_methods and protected_methods, unlike methods(false) and singleton_methods(false)) */
  int by_vis = sp_streq(name, "public_methods") || sp_streq(name, "private_methods") || sp_streq(name, "protected_methods");
  mtab_build_enter(c);
  if (c->classes[cid].is_singleton_of) {
    /* (by_vis: the modules the object is extended with are its own too, and hide the class's method of a name) */
    ReflNames unsure = {0};
    if (by_vis) refl_extended_vis_unsure(c, cid, &unsure);
    if (by_vis) refl_at(r, id, cid, CT_OWN);   /* (a module's later word hides its method from this call on) */
    g_refl_skip = &unsure;
    refl_own_instance_methods(c, cid, pub, prot, priv, by_vis, r);
    g_refl_skip = NULL;
    refl_free(&unsure);
    for (int i = 0; i < r->n; i++) r->show[i] |= REFL_OWN;   /* (the object's own, whatever the class's cells say of the name) */
    k = c->classes[cid].is_singleton_of - 1;
  }
  /* (methods(false) and singleton_methods(false) are the singleton methods alone; public_methods(false),
     private_methods(false) and protected_methods(false) add the class's own of their visibility) */
  if (by_vis && k >= 0) {
    refl_at(r, id, k, CT_OWN);   /* (the class's own methods ask the plan at the call, as a chain's list does) */
    refl_own_instance_methods(c, k, pub, prot, priv, 0, r);
  }
  mtab_build_leave(c);
}

/* The list emit_object_methods_reflection answers for an instance of cid,
   at list call id (-1 for the table every site shares): the whole chain's
   asks the plan there (refl_at) */
static void emit_object_methods_list(Compiler *c, int id, int cid, const char *name, int pub, int prot,
                                     int sg, int all, int arg, const char *obj, Buf *b) {
  ReflNames ra = {0}, ro = {0};
  ra.obj = ro.obj = obj;
  ra.own = sg;
  ro.own = 1;
  /* (private_methods and protected_methods: that visibility alone) */
  int vm = method_list_vis_mask(name), priv = !sg && ((vm >> SP_VIS_PRIVATE) & 1);
  if (!sg && !((vm >> SP_VIS_PUBLIC) & 1)) pub = 0, prot = (vm >> SP_VIS_PROTECTED) & 1;
  if (!sg) refl_at(&ra, id, cid, 0);
  if (all != 0) refl_object_methods_vis(c, cid, pub, prot, priv, sg, &ra);
  if (all != 1) refl_object_own_methods(c, id, cid, name, &ro);
  if (all == 2) {
    buf_puts(b, "((");
    emit_cond(c, arg, b);
    buf_puts(b, ") ? ");
    refl_emit_sym_array(c, cid, &ra, b);
    buf_puts(b, " : ");
    refl_emit_sym_array(c, cid, &ro, b);
    buf_puts(b, ")");
  }
  else refl_emit_sym_array(c, cid, all ? &ra : &ro, b);
  refl_free(&ra);
  refl_free(&ro);
}

/* The list emit_object_methods_list makes, into _t<ta>, for _t<tv>, a boxed instance of class k: where k is an object's
   singleton class, a dup of that object has the layout, and so the box, of k and the id of its class in the object
   (sp_poly_copy), and has that class's list. */
static void emit_boxed_methods_list(Compiler *c, int id, int k, const char *name, int pub, int prot, int sg, int all,
                                    int arg, int tv, int ta, const char *obj, Buf *b) {
  int v = c->classes[k].is_singleton_of ? visible_cls_id(c, k) : k;
  if (v != k && v >= 0) {
    /* (an object of a class under a builtin has no id there, and no box of k) */
    buf_printf(b, "if (_t%d.cls_id == %d && *(sp_int *)%s != %d) _t%d = ", tv, k, obj, k, ta);
    emit_object_methods_list(c, id, v, name, pub, prot, sg, all, arg, obj, b);
    buf_puts(b, "; else ");
  }
  buf_printf(b, "_t%d = ", ta);
  emit_object_methods_list(c, id, k, name, pub, prot, sg, all, arg, obj, b);
  buf_puts(b, "; break;");
}

/* The form of an object's method list `name` (methods, public_methods,
   singleton_methods): 1, with *prot whether it shows protected methods
   and *sg whether it is the singleton list; 0 for any other name */
static int object_method_list_form(const char *name, int *prot, int *sg) {
  int vm = method_list_vis_mask(name);
  if (!vm || is_instance_method_list(name)) return 0;
  *prot = (vm >> SP_VIS_PROTECTED) & 1;
  *sg = is_singleton_method_list(name);
  return 1;
}
/* Is the singleton list of an instance of class k made whatever its class is below (an exception, a native class, a
   class under a builtin, whose other lists are not made ahead of time)? It reads the object's singleton classes alone. */
static int poly_singleton_list_made(Compiler *c, int k, const char *name) {
  return !class_is_blank_slate(c, k) && comp_name_responder(c, k, name, 0) < 0;
}

/* obj.methods / obj.public_methods / obj.singleton_methods on a boxed
   receiver that may be an instance of several classes of the program: each
   class's static list (emit_object_methods_list), picked by the object's
   class at run time, as a typed receiver's is picked at compile time. The
   classes are those the receiver can hold (poly_recv_classes; every
   instantiated class of the program when the walk bounds none); any other
   value is CRuby's NoMethodError, and an instance of a class whose list
   cannot be made ahead of time a NotImplementedError naming it. 0, for the
   caller's own handling, when the arguments are not a list's, a class the
   receiver can hold defines the name, or none lists it
   (an_poly_object_methods_listable, which also types the call). */
int emit_poly_object_methods_reflection(Compiler *c, int id, const char *name, int recv, int argc,
                                        const int *argv, Buf *b) {
  int pub = 1, prot = 0, sg = 0;
  if (!object_method_list_form(name, &prot, &sg)) return 0;
  if (!an_poly_object_methods_listable(c, id, name, argc, argv)) return 0;
  int nk = 0;
  const int *ks = poly_recv_classes(c, id, &nk);
  int n = ks ? nk : c->nclasses;
  int tv = ++g_tmp, ta = ++g_tmp;
  char obj[24];
  snprintf(obj, sizeof obj, "_t%d.v.p", tv);
  TyKind ct = repr_as_ty(c, id);
  buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tv, " ", b);
  buf_printf(b, "sp_PolyArray *_t%d = NULL; ", ta);
  /* (an object of a class under a builtin is boxed as the builtin's value, which holds its class) */
  if (sg)
    buf_printf(b, "switch (sp_poly_is_user_obj(_t%d) ? _t%d.cls_id : sp_bsub_cls_fn ? sp_bsub_cls_fn(_t%d) : -1) {",
               tv, tv, tv);
  else buf_printf(b, "if (sp_poly_is_user_obj(_t%d)) switch (_t%d.cls_id) {", tv, tv);
  for (int i = 0; i < n; i++) {
    int k = ks ? ks[i] : i;
    if (k < 0 || k >= c->nclasses || !c->classes[k].instantiated || is_builtin_reopen(c->classes[k].name)) continue;
    /* (an object without Kernel has no such method: CRuby's NoMethodError) */
    if (sg && an_blank_slate_kernel(c, k) == 0) continue;
    if (!(sg && poly_singleton_list_made(c, k, name)) && !an_object_methods_listable(c, id, k, name)) {
      /* a class whose list cannot be made ahead of time: said so, should
         the receiver be its instance, rather than CRuby's answer missed */
      buf_printf(b, " case %d: sp_raise_cls(\"NotImplementedError\", \"spinel: %s of an instance of %s is not listed:"
                    " an exception, a native class or a class under a builtin; see docs/limitations.md\"); break;",
                 k, name, c->classes[k].name);
      continue;
    }
    buf_printf(b, " case %d: ", k);
    emit_boxed_methods_list(c, id, k, name, pub, prot, sg, an_object_methods_all_arg(c, k, argc, argv),
                            argc > 0 ? argv[0] : -1, tv, ta, obj, b);
  }
  buf_puts(b, " default: break; }");
  /* (a builtin value has no singleton method, the forms that would give it one being refused: its singleton list is
     empty. main and ENV have some of their own, a bare BasicObject has no such method, and a class's list is made
     elsewhere) */
  if (sg)
    buf_printf(b, " if (!_t%d && _t%d.tag != SP_TAG_CLASS && !(_t%d.tag == SP_TAG_OBJ && (_t%d.cls_id >= 0 ||"
                  " _t%d.cls_id == SP_BUILTIN_BASIC_OBJECT || _t%d.cls_id == SP_BUILTIN_ENV || _t%d.v.p == sp_main_obj)))"
                  " _t%d = sp_PolyArray_new();",
               ta, tv, tv, tv, tv, tv, tv, ta);
  buf_printf(b, " if (!_t%d) sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));", ta, name, tv);
  if (ct == TY_POLY_ARRAY) buf_printf(b, " _t%d; })", ta);
  else buf_printf(b, " sp_box_poly_array(_t%d); })", ta);
  return 1;
}

/* The builtin default arm of a boxed list call (methods, public_methods,
   private_methods, singleton_methods) beside a class of
   the program that defines the name itself, for a list the shared helper
   (sp_value_methods_poly, the whole list) does not make: one with a
   `false` or a run-time argument, or the singleton list. The receivers the
   arm meets are those no class's own method took: each other instantiated
   class's list, as the boxed list without an override makes it; a builtin
   value's whole list by the shared helper, and any other of its lists a
   NotImplementedError naming the limit, where the arm raised NoMethodError
   for every object. 0 for a list the shared helper makes (or none). */
static int value_methods_form(const char *name);
static int emit_poly_default_object_list(Compiler *c, int id, const char *name, int recv, int argc,
                                         const int *argv, Buf *b) {
  int prot = 0, sg = 0;
  if (!object_method_list_form(name, &prot, &sg)) return 0;
  int all = an_object_methods_all_arg(c, -1, argc, argv);
  int helper = !sg;
  if (all < 0 || (all == 1 && helper)) return 0;
  int tv = ++g_tmp, ta = ++g_tmp;
  char obj[24];
  snprintf(obj, sizeof obj, "_t%d.v.p", tv);
  TyKind ct = repr_as_ty(c, id);
  buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tv, " ", b);
  buf_printf(b, "sp_PolyArray *_t%d = NULL; if (sp_poly_is_user_obj(_t%d)) switch (_t%d.cls_id) {", ta, tv, tv);
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].instantiated || is_builtin_reopen(c->classes[k].name)) continue;
    /* (a class that defines the name is the dispatch's own arm; one whose list cannot be made ahead of time says so) */
    if (comp_name_responder(c, k, name, 0) >= 0 || call_answers(c, id, k, name, 0, NULL)) continue;
    if (!an_object_methods_listable(c, id, k, name)) {
      buf_printf(b, " case %d: sp_raise_cls(\"NotImplementedError\", \"spinel: %s of an instance of %s is not listed:"
                    " an exception, a native class or a class under a builtin; see docs/limitations.md\"); break;",
                 k, name, c->classes[k].name);
      continue;
    }
    buf_printf(b, " case %d: ", k);
    emit_boxed_methods_list(c, id, k, name, 1, prot, sg, all, argc > 0 ? argv[0] : -1, tv, ta, obj, b);
  }
  buf_printf(b, " default: break; } if (!_t%d) ", ta);
  /* (a builtin value: its whole list where the call asks it and the shared helper makes it) */
  if (helper && all == 2) {
    buf_puts(b, "{ if (");
    emit_cond(c, argv[0], b);
    buf_printf(b, ") _t%d = sp_value_methods_poly(_t%d, %d); else ", ta, tv, value_methods_form(name));
  }
  buf_printf(b, "sp_raise_cls(\"NotImplementedError\", \"spinel: this %s list of a builtin value is not made; see docs/limitations.md\");",
             name);
  if (helper && all == 2) buf_puts(b, " }");
  if (ct == TY_POLY_ARRAY) buf_printf(b, " _t%d; })", ta);
  else buf_printf(b, " sp_box_poly_array(_t%d); })", ta);
  return 1;
}

/* obj.methods / obj.public_methods / obj.singleton_methods on a typed user
   object: the class chain is static, so the list is too. The receiver is
   evaluated for its effects. `all` is an_object_methods_all_arg's answer:
   1 the whole list, 0 the object's own (refl_object_own_methods), 2 the one
   the truth of the argument `arg` picks at run time. */
int emit_object_methods_reflection(Compiler *c, int id, int recv, int cid, const char *name, int all,
                                   int arg, Buf *b) {
  int pub = 1, prot = 0, sg = 0;
  if (!object_method_list_form(name, &prot, &sg)) return 0;
  if (!an_object_methods_listable(c, id, cid, name)) return 0;
  /* an object typed as its singleton class has those methods only once its
     `def obj.m` has run, and not in a #dup: until then it lists as the class
     before it */
  int pid = c->classes[cid].is_singleton_of && !c->classes[cid].is_value_type
            ? c->classes[cid].parent : -1;
  if (pid >= 0 && !an_object_methods_listable(c, id, pid, name)) pid = -1;
  /* a slot typed as a class may hold an object of a class below it, whose
     list is its own: the object's class picks the list at run time */
  if (pid < 0 && !c->classes[cid].is_value_type) {
    int nd = 0, nk = 0;
    const int *ds = comp_descendants(c, cid, &nd);
    int *ks = nd > 0 ? sp_xcalloc((size_t)nd, sizeof *ks) : NULL;
    for (int i = 0; i < nd; i++) {
      int k = ds[i];
      if (!c->classes[k].instantiated) continue;
      /* (an object of a singleton class lists as the class it was made from
         until its `def obj.m` runs: listed as that class, as a boxed one is) */
      if (c->classes[k].is_singleton_of && !(c->classes[k].sg_self == 2 && an_object_methods_listable(c, id, k, name)))
        k = c->classes[k].is_singleton_of - 1;
      if (k == cid) continue;
      /* (one that answers the name itself, or whose list is not made here,
         leaves the class's list for every object, as before) */
      if (!an_object_methods_listable(c, id, k, name)) { nk = 0; break; }
      ks[nk++] = ds[i];
    }
    if (nk > 0) {
      int t = ++g_tmp;
      char obj[24];
      snprintf(obj, sizeof obj, "_r%d", t);
      buf_printf(b, "({ void *_r%d = (void *)(", t);
      emit_expr(c, recv, b);
      buf_printf(b, "); sp_PolyArray *_a%d; switch (_r%d ? sp_obj_cls_id_of(_r%d) : -1) {", t, t, t);
      for (int i = 0; i < nk; i++) {
        int k = c->classes[ks[i]].is_singleton_of ? c->classes[ks[i]].is_singleton_of - 1 : ks[i];
        buf_printf(b, " case %d: _a%d = ", ks[i], t);
        emit_object_methods_list(c, id, an_object_methods_listable(c, id, ks[i], name) ? ks[i] : k, name, pub, prot, sg, all, arg, obj, b);
        buf_puts(b, "; break;");
      }
      buf_printf(b, " default: _a%d = ", t);
      emit_object_methods_list(c, id, cid, name, pub, prot, sg, all, arg, obj, b);
      buf_printf(b, "; break; } _a%d; })", t);
      free(ks);
      return 1;
    }
    free(ks);
  }
  int t = ++g_tmp;
  char obj[24];
  snprintf(obj, sizeof obj, "_r%d", t);
  if (pid >= 0) {
    buf_printf(b, "({ void *_r%d = (void *)(", t);
    emit_expr(c, recv, b);
    buf_printf(b, "); sp_class_le((sp_Class){sp_obj_cls_id_of(_r%d)}, (sp_Class){%d}) ? ", t, cid);
  }
  else {
    buf_puts(b, "({ (void)(");
    emit_expr_for_effect(c, recv, b);
    buf_puts(b, "); ");
  }
  emit_object_methods_list(c, id, cid, name, pub, prot, sg, all, arg, pid >= 0 ? obj : NULL, b);
  if (pid >= 0) {
    buf_puts(b, " : ");
    emit_object_methods_list(c, id, pid, name, pub, prot, sg, all, arg, obj, b);
  }
  buf_puts(b, "; })");
  return 1;
}
/* The names a builtin value of core class `cls` answers #methods (`prot`
   set) or #public_methods with: CRuby's list, through the class's
   ancestors, each with the methods the program gives it ahead of its own
   (a reopened Integer, Object or Kernel). */
typedef struct { ReflNames *r; int form; } ReflCoreNote;
static void refl_core_note(void *ud, const char *m, int vis) {
  ReflCoreNote *n = ud;
  refl_note_row(n->r, m, n->form == 2 ? vis == 4 : n->form == 3 ? vis == 2 : vis == 1 || (n->form == 1 && vis == 2));
}
static void refl_value_methods(Compiler *c, const char *cls, int form, ReflNames *r) {
  ReflCoreNote n = { r, form };
  int pub = form < 2, prot = form == 1 || form == 3, priv = form == 2;
  mtab_build_enter(c);
  for (const char *p = core_class_ancestors(cls); p && *p;) {
    size_t l;
    const char *next = core_ancestor_step(p, &l);
    char an[64];
    snprintf(an, sizeof an, "%.*s", (int)l, p);
    int uk = comp_builtin_class_named(c, an);
    if (uk >= 0 && c->classes[uk].is_builtin_const && c->classes[uk].enclosing_class < 0)
      refl_own_instance_methods(c, uk, pub, prot, priv, 1, r);
    if (priv && builtin_core_class_slot(an) == CORE_OBJECT) refl_note_top_defs(c, 0, 0, 1, r);
    core_own_methods_each(p, l, refl_core_note, &n);
    p = next;
  }
  mtab_build_leave(c);
}

/* The instance methods builtin class or module `cls` lists (instance_methods and its kin on the constant, mask vm
   of SP_VIS_* bits, inherit for the inherited form), where the program does not reopen it as a class of its own:
   CRuby's rows of it, and with inherit of its ancestors, nearest first, each ancestor the program reopens (Object,
   Kernel) with its own methods ahead of the rows, and Object with main's defs. A name a nearer one holds or
   undefines is not listed again. */
typedef struct { ReflNames *r; int vm; } ReflCoreList;
static void refl_core_list_note(void *ud, const char *m, int vis) {
  ReflCoreList *n = ud;
  int bit = vis == 1 ? SP_VIS_PUBLIC : vis == 2 ? SP_VIS_PROTECTED : vis == 4 ? SP_VIS_PRIVATE : -1;
  refl_note_row(n->r, m, bit >= 0 && ((n->vm >> bit) & 1));
}
void refl_core_instance_methods(Compiler *c, const char *cls, int vm, int inherit, ReflNames *r) {
  ReflCoreList n = { r, vm };
  int pub = (vm >> SP_VIS_PUBLIC) & 1, prot = (vm >> SP_VIS_PROTECTED) & 1, priv = (vm >> SP_VIS_PRIVATE) & 1;
  mtab_build_enter(c);
  const char *anc = core_class_ancestors(cls);
  for (const char *p = anc && *anc ? anc : NULL; p && *p;) {
    size_t l;
    const char *next = core_ancestor_step(p, &l);
    char an[64];
    snprintf(an, sizeof an, "%.*s", (int)l, p);
    int uk = comp_builtin_class_named(c, an), slot = builtin_core_class_slot(an);
    /* (Object's own: not the reopened Kernel's defs, which its table holds beside its own) */
    if (slot == CORE_OBJECT && !inherit)
      for (int s = 1; s < c->nscopes; s++)
        if ((c->scopes[s].class_id < 0 || refl_kernel_inner_def(c, &c->scopes[s])) && c->scopes[s].name && cplan_kernel_def(c, c->scopes[s].name))
          refl_note_row(r, c->scopes[s].name, 0);
    if (uk >= 0 && c->classes[uk].is_builtin_const && c->classes[uk].enclosing_class < 0)
      refl_own_instance_methods(c, uk, pub, prot, priv, 1, r);
    /* (main's defs are Object's methods, and a reopened Kernel's defs, hoisted beside them, Kernel's) */
    if (slot == CORE_OBJECT || slot == CORE_KERNEL) refl_note_top_defs_of(c, pub, prot, priv, slot == CORE_KERNEL, r);
    core_own_methods_each_undef(p, l, refl_core_list_note, &n);
    if (!inherit) break;
    p = next;
  }
  mtab_build_leave(c);
}

/* The builtin classes a value's #methods lists (an_value_methods_class),
   in the order sp_value_methods numbers them: class i's #public_methods is
   4i, its #methods 4i+1, its #private_methods 4i+2 and its
   #protected_methods 4i+3 (the list's form). */
static const char *const value_methods_classes[] = {
  "NilClass", "TrueClass", "FalseClass", "Integer", "Float", "Symbol", "String", "Array", "Hash",
  "Range", "Regexp", "Rational", "Proc", "Time", "Object", NULL };
/* the ones a boxed receiver finds by its class's name, after the tags */
static const int value_methods_by_name_from = 6;

/* The list of form `form` (value_methods_index) and back */
static const char *value_methods_form_name(int form) {
  return form == 3 ? "protected_methods" : form == 2 ? "private_methods" : form ? "methods" : "public_methods";
}
static int value_methods_form(const char *name) {
  return sp_streq(name, "protected_methods") ? 3 : sp_streq(name, "private_methods") ? 2 : sp_streq(name, "methods") ? 1 : 0;
}
static int value_methods_index(const char *cls, int form) {
  for (int i = 0; value_methods_classes[i]; i++)
    if (sp_streq(value_methods_classes[i], cls)) return 4 * i + form;
  return -1;
}

/* A fresh Array of class `cls`'s names, from the one table per class the
   program carries (emit_value_methods_helpers). A Boolean's class is the
   value's: TrueClass's list for true, FalseClass's for false (`bv`, the
   C text of the value, read once). */
static void emit_value_methods_list(Compiler *c, const char *cls, int form, const char *bv, Buf *b) {
  (void)c;
  if (bv && sp_streq(cls, "TrueClass")) {
    buf_printf(b, "(%s ? sp_value_methods(%d) : sp_value_methods(%d))", bv,
               value_methods_index("TrueClass", form), value_methods_index("FalseClass", form));
    return;
  }
  buf_printf(b, "sp_value_methods(%d)", value_methods_index(cls, form));
}

static void emit_refl_names_table(Compiler *c, int cid, const ReflNames *r, Buf *b) {
  mtab_build_enter(c);
  for (int j = 0; j < r->n; j++) {
    if (!(r->show[j] & REFL_SHOWN) || cplan_undefined(c, cid, 0, r->v[j])) continue;
    emit_str_literal(b, r->v[j]);
    buf_puts(b, ", ");
  }
  mtab_build_leave(c);
}
/* The cases of the boxed list for the objects whose methods may give them accessors of their own
   (register_self_accessors): the names of the statements that have run on the object, then its class's */
static void emit_self_attr_lists(Compiler *c, const char *form, int pub, int prot, int priv, Buf *b) {
  for (int k = 0; c->n_self_attrs && k < c->nclasses; k++) {
    int up = c->classes[k].parent;
    if (c->classes[k].sg_self != 2 || up < 0 || !an_object_methods_listable(c, -1, up, form)) continue;
    ReflNames r = {0};
    int nown = 1;
    for (int s = 1; s < c->nscopes; s++) nown += c->scopes[s].class_id == k;
    refl_object_methods_vis(c, up, pub, prot, priv, 0, &r);
    buf_printf(b, "    case %d: { static const char *const t[] = { ", k);
    emit_refl_names_table(c, up, &r, b);
    buf_printf(b, "NULL }; const char *v1[sizeof t / sizeof *t + %d]; int i1 = 0;\n"
                  "      uint32_t on = ((const struct { sp_int cls_id; uint32_t sgdefs; } *)v.v.p)->sgdefs; (void)on;\n", nown);
    for (int s = 1; s < c->nscopes; s++) {
      const Scope *o = &c->scopes[s];
      if (o->class_id != k || o->is_cmethod || !o->name || o->sg_def <= 0) continue;
      unsigned mask = 0;
      int first = 1, listed = 0;
      for (int q = 1; q < c->nscopes; q++) {
        const Scope *w = &c->scopes[q];
        if (w->class_id != k || w->is_cmethod || w->sg_def <= 0 || !sp_streq(w->name, o->name)) continue;
        first &= q >= s;
        mask |= 1u << (w->sg_def - 1);
      }
      for (int i = 0; i < r.n && !listed; i++) listed = sp_streq(r.v[i], o->name);
      int vis = cplan_method_vis(c, -1, k, o->name, 0, NULL);
      if (!first || listed || !(vis == SP_VIS_PRIVATE ? priv : vis == SP_VIS_PROTECTED ? prot : pub)) continue;
      buf_printf(b, "      if (on & 0x%xu) v1[i1++] = \"%s\";\n", mask, c_lit_text(o->name));
    }
    buf_puts(b, "      for (int i = 0; t[i]; i++) v1[i1++] = t[i];\n"
                "      v1[i1] = NULL;\n      return sp_value_methods_from_table(v1); }\n");
    refl_free(&r);
  }
}

/* sp_value_methods(k): a fresh Array of the names of class k/4 of
   value_methods_classes, the list of form k%4 (value_methods_index,
   refl_value_methods), one static table per list. sp_value_methods_poly(v,
   form): the list of a boxed
   value's class -- an immediate's by its tag, an instance of one of the
   program's classes by its class (emit_object_methods_list), any other by
   its class's name; a BasicObject has no #methods, and a builtin class the
   lists do not hold is refused. Written, with their prototypes, when the
   finished program calls them (as pd_emit_used writes its helpers). */
void emit_value_methods_helpers(Compiler *c, const char *const *texts, int ntexts, Buf *protos,
                                Buf *defs) {
  enum { NVM = 4 * (int)(sizeof value_methods_classes / sizeof value_methods_classes[0]) };
  unsigned char used[NVM] = {0};
  int poly = 0, any = 0;
  for (int t = 0; t < ntexts; t++) {
    if (!texts[t]) continue;
    if (strstr(texts[t], "sp_value_methods_poly(")) poly = any = 1;
    for (const char *p = strstr(texts[t], "sp_value_methods("); p; p = strstr(p + 1, "sp_value_methods(")) {
      int k = atoi(p + strlen("sp_value_methods("));
      if (k >= 0 && k < NVM) used[k] = 1, any = 1;
    }
  }
  if (!any) return;
  buf_puts(protos, "static sp_PolyArray *sp_value_methods_from_table(const char *const *n);\n");
  buf_puts(protos, "static sp_PolyArray *sp_value_methods(int k);\n");
  if (poly) buf_puts(protos, "static sp_PolyArray *sp_value_methods_poly(sp_RbVal v, int form);\n");
  Buf *b = defs;
  buf_puts(b, "static sp_PolyArray *sp_value_methods_from_table(const char *const *n) {\n"
              "  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);\n"
              "  for (int i = 0; n && n[i]; i++) sp_PolyArray_push(a, sp_box_sym(sp_sym_intern(n[i])));\n"
              "  return a;\n}\n");
  buf_puts(b, "static sp_PolyArray *sp_value_methods(int k) {\n  const char *const *n = NULL;\n  switch (k) {\n");
  for (int form = 0; form < 4; form++) {
    for (int i = 0; value_methods_classes[i]; i++) {
      if (!poly && !used[4 * i + form]) continue;
      ReflNames r = {0};
      refl_value_methods(c, value_methods_classes[i], form, &r);
      int leaf = comp_builtin_class_named(c, value_methods_classes[i]);
      buf_printf(b, "  case %d: { static const char *const t[] = { ", 4 * i + form);
      emit_refl_names_table(c, leaf, &r, b);
      buf_puts(b, "NULL }; n = t; break; }\n");
      refl_free(&r);
    }
  }
  buf_puts(b, "  }\n  return sp_value_methods_from_table(n);\n}\n");
  if (!poly) return;
  buf_puts(b, "static sp_PolyArray *sp_value_methods_poly(sp_RbVal v, int form) {\n  SP_GC_ROOT_RBVAL(v);\n"
              "  if (v.tag == SP_TAG_NIL) return sp_value_methods(form);\n"
              "  if (v.tag == SP_TAG_BOOL) return sp_value_methods((v.v.b ? 4 : 8) + form);\n"
              "  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT) return sp_value_methods(12 + form);\n"
              "  if (v.tag == SP_TAG_FLT) return sp_value_methods(16 + form);\n"
              "  if (v.tag == SP_TAG_SYM) return sp_value_methods(20 + form);\n"
              "  if (sp_poly_is_user_obj(v)) {\n    const char *const *n = NULL;\n");
  for (int form = 0; form < 4; form++) {
    const char *name = value_methods_form_name(form);
    int pub = form < 2, prot = form == 1 || form == 3, priv = form == 2;
    buf_printf(b, "    if (form == %d) switch (v.cls_id) {\n", form);
    for (int k = 0; k < c->nclasses; k++) {
      if (!c->classes[k].instantiated || c->classes[k].is_singleton_of ||
          !an_object_methods_listable(c, -1, k, name)) continue;
      ReflNames r = {0};
      refl_object_methods_vis(c, k, pub, prot, priv, 0, &r);
      buf_printf(b, "    case %d: { static const char *const t[] = { ", k);
      emit_refl_names_table(c, k, &r, b);
      buf_puts(b, "NULL }; n = t; break; }\n");
      refl_free(&r);
    }
    emit_self_attr_lists(c, name, pub, prot, priv, b);
    buf_puts(b, "    default: break;\n    }\n");
  }
  buf_puts(b, "    if (n) return sp_value_methods_from_table(n);\n  } else {\n    const char *cn = sp_poly_class_name(v);\n");
  for (int i = value_methods_by_name_from; value_methods_classes[i]; i++)
    buf_printf(b, "    if (!strcmp(cn, \"%s\")) return sp_value_methods(%d + form);\n",
               value_methods_classes[i], 4 * i);
  buf_puts(b, "    if (!strcmp(cn, \"BasicObject\")) sp_raise_poly_nomethod(form == 3 ? \"protected_methods\" : form == 2 ? \"private_methods\" : form ? \"methods\" : \"public_methods\", v);\n"
              "  }\n  sp_raise_cls(\"NotImplementedError\", sp_sprintf(SPL(\"spinel: the methods of an instance of %s are not listed\"),"
              " sp_poly_class_name(v)));\n  return NULL;\n}\n");
}

/* nil.methods / 1.public_methods / "s".methods(true) on a builtin value
   (an_value_methods_class): its class's list, as CRuby answers it. A
   receiver that may hold nil picks NilClass's at run time, and a Boolean
   TrueClass's or FalseClass's by its value. The receiver is evaluated for
   its effects. */
int emit_value_methods_reflection(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  const char *name = nt_str(nt, id, "name");
  TyKind rt = repr_as_ty(c, recv);
  const char *cls = an_value_methods_class_at(c, id, recv, rt, name, argc, argv);
  /* ...and the same default for a list the shared helper does not make (a
     class's own, `false`, or one a run-time value picks; the singleton
     list): each class's, as the boxed list without a program override
     makes it (emit_poly_object_methods_reflection) */
  if (!cls && rt == TY_POLY && g_arm.builtin_arm && g_arm.pd_skip == id && nt_kind(nt, recv) != NK_SelfNode &&
      emit_poly_default_object_list(c, id, name, recv, argc, argv, b))
    return 1;
  /* the builtin default of a boxed call beside a class's own `methods`
     (emit_poly_builtin_default): the list, for the receivers no arm took */
  if (!cls && rt == TY_POLY && g_arm.builtin_arm && g_arm.pd_skip == id && nt_kind(nt, recv) != NK_SelfNode &&
      is_object_method_list(name) &&
      an_object_methods_all_arg(c, -1, argc, argv) == 1) cls = "";
  if (!cls) return 0;
  int form = value_methods_form(name), prot = form == 1;
  if (!cls[0]) {
    /* an instance of a class whose list reads version cells here is listed at this site, where the cells are the
       call's (emit_object_methods_list); every other value by the shared helper's tables */
    int ncand = 0, nsite = 0;
    int *cand = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1),
                           sizeof *cand);
    int *site = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1),
                           sizeof *site);
    for (int k = 0; k < c->nclasses; k++)
      if (c->classes[k].instantiated && !c->classes[k].is_singleton_of && an_object_methods_listable(c, id, k, name)) cand[ncand++] = k;
    nsite = cplan_list_site_classes(c, id, cand, ncand, site);
    free(cand);
    if (nsite) {
      int tv = ++g_tmp, ta = ++g_tmp;
      buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tv, " ", b);
      buf_printf(b, "sp_PolyArray *_t%d = NULL; if (sp_poly_is_user_obj(_t%d)) switch (_t%d.cls_id) {", ta, tv, tv);
      for (int i = 0; i < nsite; i++) {
        buf_printf(b, " case %d: _t%d = ", site[i], ta);
        emit_object_methods_list(c, id, site[i], name, 1, prot, 0, 1, -1, NULL, b);
        buf_puts(b, "; break;");
      }
      buf_printf(b, " default: break; } _t%d ? _t%d : sp_value_methods_poly(_t%d, %d); })", ta, ta, tv, form);
      free(site);
      return 1;
    }
    free(site);
    buf_puts(b, "sp_value_methods_poly(");
    emit_boxed(c, recv, b);
    buf_printf(b, ", %d)", form);
    return 1;
  }
  Repr rr = repr_of(c, recv);
  int nilable = rt != TY_NIL &&
                (rr.kind == RK_BOXED || rr.kind == RK_OPT ||
                 ((ty_null_is_nil(rt) || rt == TY_SYMBOL) && node_may_be_null_nil(c, recv)));
  int t = ++g_tmp;
  char bv[48];
  if (nilable) {
    snprintf(bv, sizeof bv, "_v%d.v.b", t);
    buf_printf(b, "({ sp_RbVal _v%d = ", t);
    emit_boxed(c, recv, b);
    buf_printf(b, "; _v%d.tag == SP_TAG_NIL ? ", t);
    emit_value_methods_list(c, "NilClass", form, NULL, b);
    buf_puts(b, " : ");
    emit_value_methods_list(c, cls, form, bv, b);
    buf_puts(b, "; })");
    return 1;
  }
  if (sp_streq(cls, "TrueClass")) {
    snprintf(bv, sizeof bv, "_b%d", t);
    buf_printf(b, "({ sp_bool _b%d = ", t);
    emit_expr(c, recv, b);
    buf_puts(b, "; ");
    emit_value_methods_list(c, cls, form, bv, b);
    buf_puts(b, "; })");
    return 1;
  }
  buf_puts(b, "({ (void)(");
  emit_expr_for_effect(c, recv, b);
  buf_puts(b, "); ");
  emit_value_methods_list(c, cls, form, NULL, b);
  buf_puts(b, "; })");
  return 1;
}

typedef struct { const char *k; const char *skip; int own_new; ReflNames *r; } ReflClsCtx;
static void refl_builtin_cls_cb(void *ud, const char *m) {
  ReflClsCtx *ctx = ud;
  if ((ctx->own_new || !is_new_name(m)) &&
      !(is_kernel_module_name(ctx->k) && !is_kernel_module_function(m)) &&   /* (Kernel's arity rows also hold its private methods) */
      !(ctx->skip && builtin_cmethod_known(ctx->skip, m)))
    refl_note_row(ctx->r, m, 1);
}
static void refl_builtin_cls_rows(const char *k, const char *skip, ReflNames *r) {
  ReflClsCtx ctx = { k, skip,
    sp_streq(k, "IO") || sp_streq(k, "Array") || sp_streq(k, "String") || sp_streq(k, "StringIO"), r };
  builtin_cmethod_each(k, refl_builtin_cls_cb, &ctx);
}

void refl_builtin_singleton_methods(const char *cls, int all, ReflNames *r) {
  int bid = builtin_class_id(cls);
  const char *par = bid && builtin_class_parent_id(bid) == builtin_class_id("IO") ? "IO" : NULL;
  if (!bid) return;
  refl_builtin_cls_rows(cls, all ? NULL : par, r);
  if (all) for (const char *p = io_super_name(cls); p; p = io_super_name(p)) refl_builtin_cls_rows(p, NULL, r);
}
