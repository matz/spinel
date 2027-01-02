/* analyze_desugar_mm.c -- method_missing, nilable-object nil methods, and
 * OpenStruct/Exception missing-method desugaring, split out of analyze_desugar.c. */
#include <ctype.h>
#include "analyze_desugar_mm.h"
#include "call_plan.h"
#include "holder.h"
#include "sp_buf.h"
#include "method_table_check.h"
#include "value_origin.h"
/* ---- a call no method answers, on a class with its own method_missing ----
 * `proxy.transitions(...)` (aasm's DslHelper::Proxy, `self.transitions` in
 * the block it instance_evals) on a class that defines no `transitions`
 * but a method_missing of the program's: CRuby calls
 * `proxy.method_missing(:transitions, ...)`. Only where the receiver's
 * class set (cls_fact_node) is known, so the arm is added for the classes
 * the value can be and no other call widens:
 *   r.m(a)  ->  r.method_missing(:m, a)                      every class misses m
 *   r.m(a)  ->  r.instance_of?(K) ? r.method_missing(:m, a) : r.m(a)  some do
 * A receiver that is read again in each place (self, a local, an ivar). */

/* Does every object answer nm without method_missing by a method CRuby gives it: Object's or Kernel's? */
int mm_object_builtin_answers(const char *nm) {
  for (int i = 0; object_methods[i]; i++) if (sp_streq(nm, object_methods[i])) return 1;
  for (int i = 0; object_ivar_reflections[i]; i++) if (sp_streq(nm, object_ivar_reflections[i])) return 1;
  return object_instance_method_name(nm) || builtin_object_method_known(nm) || is_kernel_module_function(nm);
}
/* Is nm, a method of root class cls that the load record does not place before call id, missing for the call: 0 only
   where an include gave it. The copy's def is made by the compiler and has no point, so the includes in cls whose
   module has nm are asked: unless every one runs after the call's last run, the copy's guard decides at run time. */
static int mm_include_unmade(Compiler *c, int id, int cls, const char *nm) {
  int n = 0;
  const LrMixin *mx = elab_class_mixins(c, cls, &n);
  ElabWindow w;
  int framed = elab_plan_enter(c, id);
  int closed = elab_call_window(c, id, &w) == ELAB_YES && w.closed, unmade = 1;
  for (int j = 0; j < n && unmade; j++) {
    int m = mx[j].kind == LR_INCLUDE ? elab_mixin_module(c, &mx[j]) : -1;
    if (m < 0 || call_target(c, -1, m, nm, 0, NULL) < 0) continue;
    int o = closed ? elab_cmp(elab_point_of(c, mx[j].node), w.to) : PROG_UNKNOWN;
    unmade = o == PROG_SAME || o == PROG_AFTER;
  }
  if (framed) elab_plan_leave(c);
  return unmade;
}
/* A Kernel method copied onto Object may have no load point on the copy.
   The hoisted definition still tells when the method became available. */
static int mm_kernel_def_before(Compiler *c, int id, const char *nm) {
  for (int s = an_scopes_named_first(c, nm); s >= 0; s = an_scopes_named_next(c, nm, s)) {
    int d = c->scopes[s].def_node;
    if (c->scopes[s].class_id < 0 && d >= 0 && nt_int(c->nt, d, "kernel_def", 0) &&
        elab_def_before_call(c, id, d)) return 1;
  }
  return 0;
}
/* Does Object, Kernel or main have a def of nm the call id runs after, where the last one, mi, may still be to come (a
   class_eval in a method replaces it)? The name is there then, whichever def answers. */
static int mm_root_def_before(Compiler *c, int id, int mi, const char *nm) {
  int n = 0, *named = comp_scopes_user_named(c, nm, &n), before = 0;
  int oc = comp_core_class(c, CORE_OBJECT), kc = comp_core_class(c, CORE_KERNEL);
  for (int i = 0; i < n && !before; i++) {
    const Scope *s = &c->scopes[named[i]];
    if (named[i] == mi || s->is_cmethod || s->def_node < 0 || (s->class_id >= 0 && s->class_id != oc && s->class_id != kc)) continue;
    before = elab_def_before_call(c, id, s->def_node);
  }
  free(named);
  return before;
}
/* Does self (an instance of a class, a class value's side, or BARE_SELF_ANY for every object that reaches Object)
   answer nm without method_missing past its own chain: a method of the roots every object has, a top-level def among
   them, as the bare-call owner finds it (cplan_root_answers), else Object's or Kernel's method? The part of
   mm_answers that asks nothing else of the class; the call's visibility is the caller's to ask, but a private
   top-level def a call that enforces visibility cannot reach answers none (cplan_top_def_closed), and a reopened
   Object's or Kernel's def the load record cannot place before the call (elab_def_before_call) is not known to
   answer it yet: self's method_missing keeps the call. Of the roots' answer for self, ra (cplan_root_answers, its
   method mi), which the caller asked. */
static int mm_object_answers_of(Compiler *c, int id, const char *nm, int ra, int mi) {
  int oc = comp_core_class(c, CORE_OBJECT), kc = comp_core_class(c, CORE_KERNEL);
  if (cplan_top_def_closed(c, id, nm) || !ra) return mm_object_builtin_answers(nm);
  int cls = mi >= 0 ? c->scopes[mi].class_id : -1, def = mi >= 0 ? c->scopes[mi].def_node : -1;
  /* (a Kernel reopening's def hoisted to the top level, kernel_def, is the reopening's) */
  int reopen = cls >= 0 ? cls == oc || cls == kc : def >= 0 && nt_int(c->nt, def, "kernel_def", 0);
  if (id >= 0 && reopen && !elab_def_before_call(c, id, def) && !(cls == oc && mm_kernel_def_before(c, id, nm)) &&
      !mm_root_def_before(c, id, mi, nm) &&
      (cls < 0 || mm_include_unmade(c, id, cls, nm)))
    return mm_object_builtin_answers(nm);
  return 1;
}
/* See analyze_internal.h. */
int mm_object_answers(Compiler *c, int id, const char *nm, int self, int roots_none) {
  int mi = -1, ra = !roots_none && cplan_root_answers(c, id, self, nm, &mi);
  return mm_object_answers_of(c, id, nm, ra, mi);
}
/* The builtin whose methods stand above class k's chain: the one the
   chain's root reopens (under a program's `class String`, a String subclass's
   root is String itself, which class_builtin_parent reads as a class under
   Object), else the builtin above the root. */
static int mm_builtin_above(Compiler *c, int k) {
  int root = k;
  while (root >= 0 && c->classes[root].parent >= 0) root = c->classes[root].parent;
  if (root >= 0 && c->classes[root].name && is_builtin_reopen(c->classes[root].name)) {
    int bid = builtin_class_id(c->classes[root].name);
    if (bid != 0) return bid;
  }
  return class_builtin_parent(c, k);
}
/* Does a method or an accessor of class k's chain answer nm, the writer of an
   attr_writer or attr_accessor included, whatever its visibility? */
/* Does Enumerable, included in class k's chain, answer nm for it: one of its methods, which a class whose each only
   method_missing answers has though it has no each (the materializer reaches the hook)? */
static int mm_core_mixin_answers(Compiler *c, int k, const char *nm) {
  return (extend_enumerable_name_index(nm) >= 0 && comp_enum_reaches(c, k)) || comp_chain_core_answers(c, k, nm);
}
static int mm_defines(Compiler *c, int id, int k, const char *nm) {
  if (call_answers(c, id, k, nm, 0, NULL) || mm_core_mixin_answers(c, k, nm)) return 1;
  const char *base = NULL;
  return (base = setter_base(nm)) != NULL && call_attr_target(c, id, k, base, CT_ATTR | CT_WRITER, NULL);
}
/* Does class k answer nm without method_missing: a method or an accessor of
   its chain, or a method every object has? roots_none: the caller found that
   the roots answer nm for k with nothing (cplan_root_answers). */
int mm_answers(Compiler *c, int id, int k, const char *nm, int roots_none) {
  MethodLookup ml = { .def_class = -1 };
  /* (a call on self or a send reaches a private method or a protected one, and a public_send only a public one) */
  int r = nt_ref(c->nt, id, "receiver"), pub = nt_vis_enforce(c->nt, id);
  int any_vis = !pub && (r < 0 || nt_kind(c->nt, r) == NK_SelfNode || nt_ignore_visibility(c->nt, id) || nt_send_blind(c->nt, id));
  /* (a protected method or writer is open to a caller whose self is of its owner, the self an instance_eval
     block rebinds included, as codegen reads it: method_vis_for_caller) */
  int vis = any_vis ? SP_VIS_PUBLIC : pub ? cplan_method_vis(c, id, k, nm, 0, NULL) : method_vis_for_caller(c, id, k, nm);
  /* (an undef the record finds in force on the chain where the call runs, the class's own, a superclass's or an
     included module's, takes the name away from the class, whatever the tables still hold: the call that would raise
     NoMethodError for it reaches method_missing, cplan_undef_before) */
  if (cplan_undef_before(c, id, k, nm)) return 0;
  int t = call_target(c, id, k, nm, 0, &ml);
  /* (nor one the run closes: the entry's arms call method_missing where the version is closed to the call) */
  if (t >= 0 || ml.kind == ML_ATTR) return vis == SP_VIS_PUBLIC || cplan_entry_may_open(c, t, k, nm);
  /* (a core module's method of a class that includes it, Comparable's >, or Enumerable's, public ahead of Kernel's
     private one of the name, select) */
  if (mm_core_mixin_answers(c, k, nm)) return !comp_mixin_call_refused(c, id, k, nm);
  /* (a writer of an attr_writer or attr_accessor on the chain, at the same visibility) */
  const char *base = NULL;
  if ((base = setter_base(nm)) != NULL && call_attr_target(c, id, k, base, CT_ATTR | CT_WRITER, NULL) &&
      vis == SP_VIS_PUBLIC) return 1;
  /* (a method of the builtin above its chain, String#length of a String subclass, initialize included,
     unless an undef_method of the name stands on the chain: then method_missing takes it) */
  if (mm_builtin_above_answers(c, k, nm, 0)) {
    /* (a builtin the class makes private or protected answers no public_send or call on another receiver: method_missing does) */
    if (((!pub && (r < 0 || nt_kind(c->nt, r) == NK_SelfNode)) || cplan_method_vis(c, id, k, nm, 0, NULL) == SP_VIS_PUBLIC) &&
        !(!any_vis && cplan_root_word_closed_x(c, id, 1))) return 1;
  }
  /* (an Object method the class makes private or protected, `private :to_s`, answers no public_send or call on
     another receiver: method_missing does) */
  if (vis != SP_VIS_PUBLIC) return 0;
  /* (nor one a `private :name` word of an Object or Kernel reopening closed to this call, cplan_root_word_closed) */
  if (!any_vis && cplan_root_word_closed_x(c, id, 1)) return 0;
  /* (a blank slate, a class under BasicObject, that has no Kernel answers only BasicObject's own methods; one
     that has Kernel answers Kernel's, and the roots, below, answer it nothing) */
  if (!cplan_self_reaches_object(c, k) && cplan_class_kernel(c, k) == KERN_LACKS) return basicobject_own_method(nm);
  int mi = -1, ra = !roots_none && cplan_root_answers(c, id, k, nm, &mi);
  if (!mm_object_answers_of(c, id, nm, ra, mi)) return 0;
  /* (nor does a method of the roots that is private to the call, or protected where the caller's self, which is an
     Object wherever its chain reaches Object, cannot call it) */
  int oc = comp_core_class(c, CORE_OBJECT);
  if (any_vis || oc < 0 || !ra) return 1;
  int rv = cplan_method_vis(c, id, oc, nm, CPV_ROOT, NULL);
  return rv == SP_VIS_PUBLIC || (rv == SP_VIS_PROTECTED && !pub && cplan_bare_reaches_object(c, id));
}
int mm_builtin_above_answers(Compiler *c, int k, const char *nm, int own) {
  int bp = k >= 0 ? mm_builtin_above(c, k) : -116;
  return bp != -116 && bp < 0 &&
         (is_initialize_name(nm) ||
          ((own ? builtin_id_below_object_answers(bp, nm) : builtin_id_has_instance_method(bp, nm)) && !cplan_undefined(c, k, 0, nm)));
}
/* `::A::B` for the qualified class name `A::B` */
int mm_path_node(NodeTable *nt, int like, const char *qn) {
  int path = -1;
  const char *p = qn;
  while (p && *p) {
    const char *e = strstr(p, "::");
    size_t len = e ? (size_t)(e - p) : strlen(p);
    char seg[256];
    if (len == 0 || len >= sizeof seg) return -1;
    memcpy(seg, p, len); seg[len] = 0;
    /* (made whole, it bumps no const_ver: a bump per split made every
       reader keyed on it, class_is_blank_slate's table and the class
       reference memo among them, rebuild per split. The readers:
       class_is_blank_slate and class_builtin_superclass read the classes'
       superclass nodes and constant writes, the path-write names the
       constant-path writes and targets, ekh_sites_ensure keys on the node
       count too, and the class reference memo holds no entry for a node
       made since; program_has_basic_object, and program_has_blank_slate
       through it, scans the constant reads by name, so a BasicObject
       segment keeps the bump) */
    int cp;
    if (is_basic_object_name(seg)) {
      cp = fwd_new_node_like(nt, like, "ConstantPathNode");
      nt_node_set_str(nt, cp, "name", seg);
      nt_node_set_ref(nt, cp, "parent", path);
    }
    else cp = nt_new_const_path(nt, like, seg, path);
    if (cp < 0) return -1;
    nt_pass_flag_set(nt, cp, NT_PF_CLASS_TEST);
    path = cp;
    p = e ? e + 2 : NULL;
  }
  return path;
}
static int mm_has_super(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_super_kind(k)) return 1;
  if (nt_is_class_mod_def_kind(k)) return 0;
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) if (mm_has_super(nt, nt_ref_at(nt, n, i))) return 1;
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) if (mm_has_super(nt, ids[j])) return 1;
  }
  return 0;
}
/* mm_has_super's answer for a method_missing scope, kept while the node
   table stands as it was asked: an edit may move a super into or out of
   the body, a new node be one. desugar_missing_method_calls asks it for
   every call site and every class the receiver can be, each round, and
   the walk over a framework's method_missing bodies was most of a large
   program's fixpoint. 0: not asked; 1: no super; 2: a super.
   Held (mm_super_hold) while desugar_missing_method_calls splits: a split
   copies and moves what its method holds and writes no super of its own, so
   a method has one after it where it had one before. Without the hold each
   split dropped the answers, and the asks after it walked the bodies again. */
static void mm_super_sync(Compiler *c) {
  AnDesugarCaches *ad = ad_caches(c);
  const NodeTable *nt = c->nt;
  if (!ad->mm_super.memo || ad->mm_super.n < c->nscopes ||
      (!ad->mm_super.held && (ad->mm_super.edits != nt->edits || ad->mm_super.version != nt->version))) {
    if (ad->mm_super.n < c->nscopes) {
      free(ad->mm_super.memo);
      ad->mm_super.n = c->nscopes;
      ad->mm_super.memo = sp_xmalloc((size_t)ad->mm_super.n);
    }
    memset(ad->mm_super.memo, 0, (size_t)ad->mm_super.n);
    ad->mm_super.edits = nt->edits; ad->mm_super.version = nt->version;
  }
}
static void mm_super_hold(Compiler *c, int on) {
  AnDesugarCaches *ad = ad_caches(c);
  ad->mm_super.held = 0;
  if (on) mm_super_sync(c);   /* (what is held is the table's as it stands now) */
  ad->mm_super.held = on;
}
static int mm_scope_has_super(Compiler *c, int mi) {
  mm_super_sync(c);
  AnDesugarCaches *ad = ad_caches(c);
  if (!ad->mm_super.memo[mi]) ad->mm_super.memo[mi] = mm_has_super(c->nt, c->scopes[mi].body) ? 2 : 1;
  return ad->mm_super.memo[mi] == 2;
}
/* The supers of method_missing def d (its own: not a nested def's or a
   class body's), with how many blocks stand between each and d */
static int mms_collect(const NodeTable *nt, int n, int depth, int *sup, int *dep, int max, int *ns) {
  if (n < 0) return 1;
  NodeKind k = nt_kind(nt, n);
  /* (a defined? operand is not run: `defined?(super)` asks for the method above) */
  if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_DefinedNode) return 1;
  if (nt_is_super_kind(k)) {
    if (*ns >= max) return 0;
    sup[*ns] = n; dep[(*ns)++] = depth;
    /* (super's own arguments and block are the method's too) */
  }
  int d = depth + (nt_is_block_kind(k));
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++)
    if (!mms_collect(nt, nt_ref_at(nt, n, i), d, sup, dep, max, ns)) return 0;
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) if (!mms_collect(nt, ids[j], d, sup, dep, max, ns)) return 0;
  }
  return 1;
}
/* The supers of method_missing scope mi (mms_collect's, in its order),
   kept while the node table stands as mm_scope_has_super's answer is: an
   edit may add, move or drop one. mm_chain asked for them for every call
   site and every class the receiver can be, each round and each hop of
   the chain, and the walk over a framework's method_missing bodies was a
   third of a large application program's fixpoint with mm_has_super's
   kept. ok is mms_collect's answer: 0 where the body holds more supers
   than mm_chain follows. */
static const MmSupers *mm_scope_supers(Compiler *c, int mi) {
  AnDesugarCaches *ad = ad_caches(c);
  const NodeTable *nt = c->nt;
  if (!ad->mm_supers.memo || ad->mm_supers.n < c->nscopes || ad->mm_supers.edits != nt->edits || ad->mm_supers.version != nt->version) {
    if (ad->mm_supers.n < c->nscopes) {
      MmSupers *m = sp_xrealloc(ad->mm_supers.memo,
                                sizeof *m * (size_t)c->nscopes);
      for (int i = ad->mm_supers.n; i < c->nscopes; i++) m[i] = (MmSupers){ 0 };
      ad->mm_supers.memo = m; ad->mm_supers.n = c->nscopes;
    }
    for (int i = 0; i < ad->mm_supers.n; i++) ad->mm_supers.memo[i].asked = 0;   /* (the buffers stay for the next ask) */
    ad->mm_supers.edits = nt->edits; ad->mm_supers.version = nt->version;
  }
  MmSupers *e = &ad->mm_supers.memo[mi];
  if (!e->asked) {
    int sup[64], dep[64], ns = 0;
    e->ok = (signed char)mms_collect(nt, c->scopes[mi].body, 0, sup, dep, 64, &ns);
    e->ns = ns;
    if (ns > 0) {
      int *v = sp_xrealloc(e->sup, sizeof(int) * (size_t)ns);
      memcpy(v, sup, sizeof(int) * (size_t)ns);
      e->sup = v;
    }
    e->asked = 1;
  }
  return e;
}
/* An argument a super may hand on as the error's: not a splat's keywords or a block */
static int mms_plain_arg(const NodeTable *nt, int a) {
  NodeKind k = nt_kind(nt, a);
  return k != NK_KeywordHashNode && k != NK_BlockArgumentNode && k != NK_ForwardingArgumentsNode;
}
/* `<obj>.class.to_s`, the name of the class obj is as an error's message
   writes it: Module's own to_s, as CRuby names the class without calling
   a method of the program's (a class's `def self.to_s`). Kernel#class
   with kc (mms_message) */
static int mms_class_text(NodeTable *nt, int obj, int kc) {
  int k = fwd_new_call(nt, obj, "class", -1);
  if (kc) nt_mark_builtin_call(nt, k);
  int t = fwd_new_call(nt, k, "to_s", -1);
  nt_mark_builtin_call(nt, t);
  return t;
}
/* `"#{<head>}#{<name>}<mid>#{self.class}"` (or `#{self}` for a class/module
   method), the message of BasicObject#method_missing's error, a literal head a
   part of its own (Kernel#class with kc, the class the object is: for a blank
   slate, which has none, or past a program's own `class`; not for a subclass of
   a builtin such as Hash, whose builtin `class` would name Hash), the class's
   name by Module's own to_s (mms_class_text or builtin self.to_s). */
/* Which of nil, true and false (1, 2, 3) class cls's one instance is, as CRuby's messages name it itself
   (NilClass, TrueClass, FalseClass); 0 for any other class */
static int mms_itself(Compiler *c, int cls) {
  int k = cls >= 0 && cls < c->nclasses ? c->classes[cls].core_slot : -1;
  return k == CORE_NILCLASS ? 1 : k == CORE_TRUECLASS ? 2 : k == CORE_FALSECLASS ? 3 : 0;
}
/* Object's hook can run on main, a class, an immediate or an ordinary
   instance. Only the runtime knows how to describe that receiver. */
/* An object with a singleton class (def obj.method_missing) is named as
   itself, `#<K:0x...>` (MMS_ITSELF). */
typedef struct {
  const char *mid;
  enum { MMS_INSTANCE, MMS_CLASS, MMS_DYNAMIC, MMS_IMMEDIATE, MMS_ITSELF } kind;
} MmsReceiver;
static MmsReceiver mms_receiver(Compiler *c, int cls, int sg, int called) {
  if (sg) {
    int mod = cls >= 0 && cls < c->nclasses && comp_class_is_module(c, &c->classes[cls]);
    return (MmsReceiver){ mod ? "' for module " : "' for class ", MMS_CLASS };
  }
  if (cls >= 0 && cls < c->nclasses && c->classes[cls].is_singleton_of)
    return (MmsReceiver){ called ? "' called for " : "' for ", MMS_ITSELF };
  if (cls >= 0 && cls == comp_core_class(c, CORE_OBJECT))
    return (MmsReceiver){ called ? "' called for " : "' for ", MMS_DYNAMIC };
  const char *const mid[2][4] = {
    { "' for an instance of ", "' for nil", "' for true", "' for false" },
    { "' called for an instance of ", "' called for nil", "' called for true", "' called for false" } };
  int itself = mms_itself(c, cls);
  return (MmsReceiver){ mid[called != 0][itself], itself ? MMS_IMMEDIATE : MMS_INSTANCE };
}
/* `raise TypeError, "no implicit conversion of #{self.class} into <class>"`, CRuby's error for the implied
   conversion cv that finds no method of its name on the object it runs on, class cls's instance (an entry's else
   arm, VK_UNMADE with NTM_RAISE): nil, true and false named themselves where cv's message does (immediates), and
   another object's class by its own name (real_name, Module's own to_s: mms_class_text) or as its to_s answers */
int disp_raise_no_conversion(Compiler *c, int cls, const NtConversion *cv) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *const names[4] = { NULL, "nil", "true", "false" };
  const char *itself = cv->immediates ? names[mms_itself(c, cls)] : NULL;
  char text[160];
  snprintf(text, sizeof text, " into %s", cv->target);
  int em = nt_new_node(nt, "InterpolatedStringNode"), es = nt_new_node(nt, "EmbeddedStatementsNode"), who;
  if (itself) who = nt_new_frozen_str_like(nt, -1, itself);
  else if (cv->real_name) who = mms_class_text(nt, nt_new_node(nt, "SelfNode"), 1);
  else {
    who = fwd_new_call(nt, nt_new_node(nt, "SelfNode"), "class", -1);
    nt_mark_builtin_call(nt, who);   /* (the class the object is, as disp_raise_no_method_self names it) */
  }
  nt_node_set_ref(nt, es, "statements", cdef_stmts(nt, who));
  int parts[3] = { nt_new_frozen_str_like(nt, -1, "no implicit conversion of "), es, nt_new_frozen_str_like(nt, -1, text) };
  nt_node_set_arr(nt, em, "parts", parts, 3);
  int shadowed = rsc_shadowed(c->rsc_names, c->n_rsc_names, "TypeError");
  int ec = nt_new_node(nt, shadowed ? "ConstantPathNode" : "ConstantReadNode");
  nt_node_set_str(nt, ec, "name", "TypeError");
  if (shadowed) nt_node_set_ref(nt, ec, "parent", -1);   /* ::TypeError, as disp_raise_parts_named spells NoMethodError */
  int ea[2] = { ec, em };
  int raise = fwd_new_call(nt, -1, "raise", -1);
  nt_node_set_ref(nt, raise, "arguments", ast_args(nt, ea, 2));
  nt_node_set_int(nt, raise, "kernel_recv", 1);   /* (Kernel's raise, as disp_raise_parts_named's) */
  return raise;
}
static int mms_message(NodeTable *nt, int like, int head, int name, MmsReceiver recv, int kc) {
  const char *mid = recv.mid;
  int em = fwd_new_node_like(nt, like, "InterpolatedStringNode");
  int e0 = head;
  if (nt_kind(nt, head) != NK_StringNode) {
    e0 = fwd_new_node_like(nt, like, "EmbeddedStatementsNode");
    nt_node_set_ref(nt, e0, "statements", cdef_stmts(nt, head));
  }
  int e1 = fwd_new_node_like(nt, like, "EmbeddedStatementsNode"), e2 = fwd_new_node_like(nt, like, "EmbeddedStatementsNode");
  int self_txt;
  if (recv.kind == MMS_DYNAMIC || recv.kind == MMS_ITSELF) {
    self_txt = fwd_new_call(nt, -1, recv.kind == MMS_ITSELF ? "__mm_obj_desc" : "__mm_recv_desc",
                            fwd_new_node_like(nt, like, "SelfNode"));
    nt_mark_builtin_call(nt, self_txt);
  } else if (recv.kind == MMS_CLASS) {
    self_txt = fwd_new_call(nt, fwd_new_node_like(nt, like, "SelfNode"), "to_s", -1);
    nt_mark_builtin_call(nt, self_txt);
  } else {
    self_txt = mms_class_text(nt, fwd_new_node_like(nt, like, "SelfNode"), kc);
  }
  nt_node_set_ref(nt, e1, "statements", cdef_stmts(nt, name));
  nt_node_set_ref(nt, e2, "statements", cdef_stmts(nt, self_txt));
  int parts[4] = { e0, e1, nt_new_frozen_str_like(nt, like, mid), e2 };
  nt_node_set_arr(nt, em, "parts", parts, recv.kind == MMS_IMMEDIATE ? 3 : 4);
  return em;
}
/* `__mms_<tag><site> = <value>` and its read, a local of the super's scope */
static int mms_hold(Compiler *c, NodeTable *nt, int sp, const char *tag, int value, int *read) {
  char held[32];
  snprintf(held, sizeof held, "__mms_%s%d", tag, sp);
  scope_local_intern(comp_scope_of(c, sp), held);
  int w = fwd_new_node_like(nt, sp, "LocalVariableWriteNode");
  nt_node_set_str(nt, w, "name", held);
  nt_node_set_int(nt, w, "depth", 0);
  nt_node_set_ref(nt, w, "value", value);
  *read = local_read_like_depth(nt, sp, nt_str(nt, w, "name"), 0);
  return w;
}
/* Whether a block or lambda under `id` writes the local `nm`. */
static int mms_proc_writes(Compiler *c, const NodeTable *nt, int id, const char *nm) {
  if (id < 0) return 0;
  if (nt_is_block_kind(nt_kind(nt, id))) return subtree_writes_var(c, id, nm, VW_LOCAL);
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) if (mms_proc_writes(c, nt, _ch, nm)) return 1; }
  return 0;
}
/* BasicObject#method_missing's message for a call that found no method (MM_WHY_NONE) of name `qname` (a read, copied
   for each use) on an instance of class cls, made over `plain` (the "undefined method" one): "private method '...'
   called" or "protected method ..." where the name is one of self's class's private or protected methods. The
   class's own query answers a name no private or protected def under a run-time condition makes; such a def's name
   (elab_hidden_names) is told by the run's version cells instead (cplan_mm_hidden_vis), as the query would answer
   as if the def ran. Where the cells cannot tell one, the plain message for every name. *sub: whether a subclass's
   line holds such a name too (elab_hidden_names) */
static int mms_vis_message_of(Compiler *c, NodeTable *nt, int like, int cls, int qname, int mname, int kc, int plain, int *sub) {
  const char **hidden;
  int nh = elab_hidden_names(c, cls, &hidden, sub);
  for (int h = 0; h < nh; h++)
    if (cplan_mm_hidden_vis(c, cls, hidden[h], -1, -1, -1) < 0) nh = -1;
  if (nh < 0) { free(hidden); return plain; }
  int vmsg[2];
  const char *vis[2][2] = { { "protected_method_defined?", "protected method '" }, { "private_method_defined?", "private method '" } };
  for (int v = 0; v < 2; v++)
    vmsg[v] = mms_message(nt, like, nt_new_frozen_str_like(nt, like, vis[v][1]), nt_clone_subtree(nt, mname),
                          mms_receiver(c, cls, 0, 1), kc);
  int *told = sp_xmalloc(sizeof *told * (size_t)(nh ? nh : 1));
  for (int h = 0; h < nh; h++) told[h] = cplan_mm_hidden_vis(c, cls, hidden[h], vmsg[1], vmsg[0], plain);
  int em = plain;
  for (int v = 0; v < 2; v++) {
    int k = fwd_new_call(nt, fwd_new_node_like(nt, like, "SelfNode"), "class", -1);
    if (kc) nt_mark_builtin_call(nt, k);
    int q = fwd_new_call(nt, k, vis[v][0], v ? qname : nt_clone_subtree(nt, qname));
    /* (Module's own query: a class's override of it does not run for the message) */
    nt_mark_builtin_call(nt, q);
    nt_node_set_int(nt, q, "mm_vis_query", 1);
    em = disp_choose(nt, q, vmsg[v], em);
  }
  for (int h = nh - 1; h >= 0; h--) {
    int sym = fwd_new_node_like(nt, like, "SymbolNode");
    nt_node_set_str(nt, sym, "value", hidden[h]);
    comp_sym_intern(c, hidden[h]);
    int is = fwd_new_call(nt, nt_clone_subtree(nt, qname), "==", sym);
    nt_mark_builtin_call(nt, is);
    em = disp_choose(nt, is, told[h], em);
  }
  free(told);
  free(hidden);
  return em;
}
/* ...for an object of cls or of a subclass: where a subclass's line holds more such names, or its own
   version of one (elab_hidden_name_replaced), the class of self chooses the message, `self.is_a?(K) ? <K's> : ...`, the deepest class first (a subclass no constant names keeps the plain
   message for every name) */
static int mms_vis_message(Compiler *c, NodeTable *nt, int like, int cls, int qname, int mname, int kc, int plain) {
  const char **own, **hidden;
  int sub, ns = 0, *ks = NULL, n0 = elab_hidden_names(c, cls, &own, &sub);
  for (int k = 0; (sub || n0) && k < c->nclasses; k++) {
    if (k == cls || !is_descendant(c, k, cls)) continue;
    int ksub, nk = sub ? elab_hidden_names(c, k, &hidden, &ksub) : 0;
    if (sub) free(hidden);
    if (nk <= n0 && !elab_hidden_name_replaced(c, cls, k, own, n0)) continue;
    ks = sp_xrealloc(ks, sizeof *ks * (size_t)(ns + 1));
    ks[ns++] = k;
  }
  free(own);
  for (int i = 0; i < ns; i++)   /* (ancestors first: the deepest is asked first, outermost) */
    for (int j = i + 1; j < ns; j++)
      if (is_descendant(c, ks[i], ks[j])) { int t = ks[i]; ks[i] = ks[j]; ks[j] = t; }
  int em = mms_vis_message_of(c, nt, like, cls, ns ? nt_clone_subtree(nt, qname) : qname, mname, kc,
                              ns ? nt_clone_subtree(nt, plain) : plain, &sub);
  for (int i = 0; i < ns; i++) {
    int kconst = sus_class_const(c, ks[i]), ksub;
    if (kconst < 0) { free(ks); return plain; }
    int test = fwd_new_call(nt, fwd_new_node_like(nt, like, "SelfNode"), "is_a?", kconst);
    nt_mark_builtin_call(nt, test);   /* (the compiler's test: a program's own is_a? is not asked) */
    em = disp_choose(nt, test, mms_vis_message_of(c, nt, like, ks[i], nt_clone_subtree(nt, qname), mname, kc,
                                                  nt_clone_subtree(nt, plain), &ksub), em);
  }
  free(ks);
  return em;
}
/* `__mm_why`, the reason the last call of a method_missing for a call that
   found no method set (sp_exc_mm_why) */
static int mms_why_read(NodeTable *nt) {
  int rd = fwd_new_call(nt, -1, "__mm_why", -1);
  nt_mark_builtin_call(nt, rd);
  return rd;
}
/* `<reason> == why ? <then> : <els>`, of the reason as read (mms_why_read)
   and held: reason, a read of the held local, is the test's own */
static int mms_why_is(NodeTable *nt, int like, int reason, int why, int then, int els) {
  int q = fwd_new_call(nt, reason, "==", nt_new_int(nt, why));
  nt_mark_builtin_call(nt, q);
  int ts = fwd_new_node_like(nt, like, "StatementsNode"), es = fwd_new_node_like(nt, like, "StatementsNode");
  int el = fwd_new_node_like(nt, like, "ElseNode"), ifn = fwd_new_node_like(nt, like, "IfNode");
  nt_node_set_arr(nt, ts, "body", &then, 1);
  nt_node_set_arr(nt, es, "body", &els, 1);
  nt_node_set_ref(nt, el, "statements", es);
  nt_node_set_ref(nt, ifn, "predicate", q);
  nt_node_set_ref(nt, ifn, "statements", ts);
  nt_node_set_ref(nt, ifn, "subsequent", el);
  return ifn;
}
/* `::Symbol === <name> ? <raise> : raise(::ArgumentError, "method name
   must be a Symbol but #{<name>.class} is given")`, BasicObject#method_missing's
   check of the name it is handed (a local read, read again) */
static int mms_symbol_guard(Compiler *c, NodeTable *nt, int like, int raise, int name, int depth) {
  (void)depth;
  int sym = fwd_new_node_like(nt, like, "ConstantPathNode");
  nt_node_set_str(nt, sym, "name", "Symbol");
  nt_node_set_ref(nt, sym, "parent", -1);
  int q = fwd_new_node_like(nt, like, "CallNode"), qa = fwd_new_node_like(nt, like, "ArgumentsNode");
  nt_node_set_arr(nt, qa, "arguments", &name, 1);
  nt_node_set_str(nt, q, "name", "===");
  nt_node_set_ref(nt, q, "receiver", sym);
  nt_node_set_ref(nt, q, "arguments", qa);
  int ae = fwd_new_node_like(nt, like, "ConstantPathNode");
  nt_node_set_str(nt, ae, "name", "ArgumentError");
  nt_node_set_ref(nt, ae, "parent", -1);
  int em = fwd_new_node_like(nt, like, "InterpolatedStringNode");
  int h1 = nt_new_frozen_str_like(nt, like, "method name must be a Symbol but ");
  int h2 = nt_new_frozen_str_like(nt, like, " is given");
  int e1 = fwd_new_node_like(nt, like, "EmbeddedStatementsNode");
  nt_node_set_ref(nt, e1, "statements", cdef_stmts(nt, mms_class_text(nt, nt_clone_subtree(nt, name), 1)));
  int parts[3] = { h1, e1, h2 };
  nt_node_set_arr(nt, em, "parts", parts, 3);
  int ra = fwd_new_node_like(nt, like, "ArgumentsNode"), rargs[2] = { ae, em };
  nt_node_set_arr(nt, ra, "arguments", rargs, 2);
  int bad = fwd_new_call(nt, -1, "raise", -1);
  nt_node_set_ref(nt, bad, "arguments", ra);
  nt_node_set_int(nt, bad, "kernel_recv", 1);
  int ts = fwd_new_node_like(nt, like, "StatementsNode"), es = fwd_new_node_like(nt, like, "StatementsNode");
  int els = fwd_new_node_like(nt, like, "ElseNode"), ifn = fwd_new_node_like(nt, like, "IfNode");
  nt_node_set_arr(nt, ts, "body", &raise, 1);
  nt_node_set_arr(nt, es, "body", &bad, 1);
  nt_node_set_ref(nt, els, "statements", es);
  nt_node_set_ref(nt, ifn, "predicate", q);
  nt_node_set_ref(nt, ifn, "statements", ts);
  nt_node_set_ref(nt, ifn, "subsequent", els);
  return ifn;
}
/* Does super node sp, the whole body of a method_missing (parameters pn), hand on what it was given
   unchanged: a bare `super`, or `super(n, *a)` for `(n, *a)` (with the block parameter's `&b` or none)? */
/* Can binding a hook's parameters have no effect and not fail, whatever it is called with: at most the name
   required, the rest of the arguments taken (`*a`, `*`, `...`), any optional's default a literal, no keyword to
   require or reject (`**kw` takes any)? A hook whose parameters run code or may raise is called for them. */
static int mms_binding_inert(const NodeTable *nt, int pn) {
  if (pn < 0) return 0;
  int rn = 0, on = 0, qn = 0, kn = 0;
  nt_arr(nt, pn, "requireds", &rn);
  const int *opt = nt_arr(nt, pn, "optionals", &on);
  nt_arr(nt, pn, "posts", &qn);
  nt_arr(nt, pn, "keywords", &kn);
  int rest = nt_ref(nt, pn, "rest"), kr = nt_ref(nt, pn, "keyword_rest");
  int fwd = kr >= 0 && nt_kind(nt, kr) == NK_ForwardingParameterNode;
  if (qn || kn || rn > 1 || (rest < 0 && !fwd)) return 0;
  if (kr >= 0 && !fwd && nt_kind(nt, kr) != NK_KeywordRestParameterNode) return 0;
  for (int i = 0; i < on; i++) {
    int d = nt_ref(nt, opt[i], "value");
    NodeKind dk = d >= 0 ? nt_kind(nt, d) : NK_NONE;
    if (dk != NK_IntegerNode && dk != NK_FloatNode && dk != NK_SymbolNode && dk != NK_StringNode && dk != NK_NilNode &&
        dk != NK_TrueNode && dk != NK_FalseNode) return 0;
  }
  return 1;
}
static int mms_super_passes_through(const NodeTable *nt, int sp, int pn) {
  if (!mms_binding_inert(nt, pn)) return 0;
  if (nt_kind(nt, sp) == NK_ForwardingSuperNode) return 1;
  int rn = 0, on = 0, qn = 0, kn = 0;
  const int *req = pn >= 0 ? nt_arr(nt, pn, "requireds", &rn) : NULL;
  if (pn >= 0) { nt_arr(nt, pn, "optionals", &on); nt_arr(nt, pn, "posts", &qn); nt_arr(nt, pn, "keywords", &kn); }
  int rest = pn >= 0 ? nt_ref(nt, pn, "rest") : -1, blkp = pn >= 0 ? nt_ref(nt, pn, "block") : -1;
  if (nt_kind(nt, sp) != NK_SuperNode || rn != 1 || on || qn || kn || rest < 0 || nt_ref(nt, pn, "keyword_rest") >= 0) return 0;
  const char *np = nt_str(nt, req[0], "name"), *rp = nt_str(nt, rest, "name");
  int a = nt_ref(nt, sp, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  if (an != 2 || !np || !rp || nt_kind(nt, av[0]) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, av[0], "name"), np)) return 0;
  int sx = nt_kind(nt, av[1]) == NK_SplatNode ? nt_ref(nt, av[1], "expression") : -1;
  if (sx < 0 || nt_kind(nt, sx) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, sx, "name"), rp)) return 0;
  int b = nt_ref(nt, sp, "block");
  if (b < 0) return 1;
  int be = nt_kind(nt, b) == NK_BlockArgumentNode ? nt_ref(nt, b, "expression") : -1;
  const char *bn = blkp >= 0 ? nt_str(nt, blkp, "name") : NULL;
  return be >= 0 && bn && nt_kind(nt, be) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, be, "name"), bn);
}
/* `super` in a method_missing of a class's instances that no method
   above it answers reaches BasicObject#method_missing, which raises the
   NoMethodError naming the call: `raise ::NoMethodError.new("undefined
   method '#{name}' for an instance of #{self.class}", name, [<rest>],
   receiver: self)`, with the name and the rest the super hands on (a bare
   super's are the parameters). The code generator had no method there
   ("super: no superclass method 'method_missing'"), so
   desugar_missing_method_calls left every call such a method_missing
   answers to NoMethodError (`def method_missing(n, *a) = n == :x ? 1 :
   super`). The scope's body is marked (mm_super_raise), a module's copy in
   a class each its own clone: the message is a method call's, so a
   variable-like call, whose error is NameError's, is not split to it. With dry, nothing is rewritten: whether it would be, the
   eligibility mm_chain takes ahead of the pass. */
/* Does the program define an instance method_missing on Class, Module, Object,
   Kernel, or BasicObject? Then `super` in a class/module method_missing reaches
   that user method rather than builtin BasicObject#method_missing. */
static int mms_cmethod_core_override(Compiler *c, int is_mod) {
  static const int owners[] = { CORE_CLASS, CORE_MODULE, CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT };
  for (int i = is_mod ? 1 : 0; i < 5; i++) {
    int k = comp_core_class(c, owners[i]);
    if (k >= 0 && call_target(c, -1, k, "method_missing", CT_REACH, NULL) >= 0) return 1;
  }
  return 0;
}
/* `raise(::ArgumentError, "no method name given")`, BasicObject#method_missing's answer to no argument at all */
static int mms_no_name_raise(NodeTable *nt, int like) {
  int ae = fwd_new_node_like(nt, like, "ConstantPathNode");
  nt_node_set_str(nt, ae, "name", "ArgumentError");
  nt_node_set_ref(nt, ae, "parent", -1);
  int ra = fwd_new_node_like(nt, like, "ArgumentsNode");
  int rargs[2] = { ae, nt_new_frozen_str_like(nt, like, "no method name given") };
  nt_node_set_arr(nt, ra, "arguments", rargs, 2);
  int no_id = fwd_new_call(nt, -1, "raise", -1);
  nt_node_set_ref(nt, no_id, "arguments", ra);
  nt_node_set_int(nt, no_id, "kernel_recv", 1);
  return no_id;
}
static int mms_rewrite(Compiler *c, Scope *s, int dry) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, def = s->def_node;
  /* (the supers are the scope's own body's: a module's copy in a class has one of its own, cloned for the class,
     whose super goes on along the class's chain; a copy that shares the module's body has none, and a version
     entry's body is the if-chain of its arms, ver_entry_targets) */
  if (def < 0 || s->body < 0 || s->entry != ENTRY_NONE || s->class_id < 0 || s->class_id >= c->nclasses ||
      (s->origin_module_ci && s->body == nt_ref(nt, def, "body")))
    return 0;
  ClassInfo *k = &c->classes[s->class_id];
  int is_mod = comp_class_is_module(c, k);
  /* A module's own body has no concrete receiver. BasicObject has no super. */
  if (!s->is_cmethod && (is_mod || !k->name || sp_streq(k->name, "BasicObject"))) return 0;
  if (s->is_cmethod && (!k->name || k->is_singleton_of || s->class_id == c->toplevel_class || mms_cmethod_core_override(c, is_mod))) return 0;
  int pn = nt_ref(nt, def, "parameters"), rn = 0, on = 0, qn = 0, kn = 0;
  const int *req = pn >= 0 ? nt_arr(nt, pn, "requireds", &rn) : NULL;
  const int *opt = pn >= 0 ? nt_arr(nt, pn, "optionals", &on) : NULL;
  const int *post = pn >= 0 ? nt_arr(nt, pn, "posts", &qn) : NULL;
  const int *kw = pn >= 0 ? nt_arr(nt, pn, "keywords", &kn) : NULL;
  int rest = pn >= 0 ? nt_ref(nt, pn, "rest") : -1, kwrest = pn >= 0 ? nt_ref(nt, pn, "keyword_rest") : -1;
  /* (a bare super hands on every parameter, which the error's list holds) */
  if (rn + on + qn + (rest >= 0) + (kwrest >= 0 || kn > 0) > 64 || kn > 64) return 0;
  /* (the keywords a bare super hands on as the list's last element, a Hash where it is not empty: a named `**k`,
     then each named keyword) */
  for (int j = 0; j < kn; j++) if (!nt_str(nt, kw[j], "name")) return 0;
  if (kwrest >= 0 && (nt_kind(nt, kwrest) != NK_KeywordRestParameterNode || !nt_str(nt, kwrest, "name"))) return 0;
  int sup[64], dep[64], ns = 0;
  if (dry) {
    /* (the supers mm_scope_supers keeps: mm_chain asks for every call site, the rewrite runs once) */
    const MmSupers *ms = mm_scope_supers(c, (int)(s - c->scopes));
    if (!ms->ok) return 0;
    ns = ms->ns;
    if (ns > 0) memcpy(sup, ms->sup, sizeof(int) * (size_t)ns);
  } else if (!mms_collect(nt, s->body, 0, sup, dep, 64, &ns)) return 0;
  if (ns == 0) return 0;
  /* every super is rewritten, or none */
  for (int i = 0; i < ns; i++) {
    /* (one no method of the program's answers: BasicObject's, a builtin's no other answers before it) */
    CallPlan pl = cplan_user(c, sup[i]);
    if (s->is_cmethod ? (pl.mi >= 0 || pl.bowner != NULL || pl.dispatch == CP_REFUSE)
                      : (pl.mi >= 0 || !pl.bowner || !sp_streq(pl.bowner, "BasicObject")))
      return 0;
    if (nt_kind(nt, sup[i]) == NK_ForwardingSuperNode) {
      /* (the parameters by name: the first of them, or of the rest, is the name) */
      if (rn + on + qn < 1 && rest < 0) return 0;
      for (int j = 0; j < rn; j++) if (nt_kind(nt, req[j]) != NK_RequiredParameterNode) return 0;
      for (int j = 0; j < qn; j++) if (nt_kind(nt, post[j]) != NK_RequiredParameterNode) return 0;
      if (rest >= 0 && (nt_kind(nt, rest) != NK_RestParameterNode || !nt_str(nt, rest, "name"))) return 0;
      continue;
    }
    int a = nt_ref(nt, sup[i], "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    /* (the name read twice, for the message and the error: a variable or a Symbol, another expression held in a
       local first) */
    if (an < 1 || an > 65) return 0;
    /* (keywords last, `super(n, *a, **k)`: the list's last element, as a bare super's) */
    for (int j = 0; j < an; j++)
      if (!mms_plain_arg(nt, av[j]) && !(j > 0 && j == an - 1 && nt_kind(nt, av[j]) == NK_KeywordHashNode)) return 0;
    /* (a super among the arguments: `super(:a, super(:b))`, whose inner raise comes first) */
    if (mm_has_super(nt, a)) return 0;
  }
  /* (a hook that is only its super: every name takes BasicObject's error, which a private top-level def's
     explicit call is told by its status, as the plan's closed raise tells it: cplan_mm_is_default) */
  int pure = 0;
  if (ns == 1) {
    int body = nt_ref(nt, def, "body"), bn = 0;
    const int *bv = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    pure = (body == sup[0] || (bv && bn == 1 && bv[0] == sup[0])) && mms_super_passes_through(nt, sup[0], pn);
  }
  /* (every super hands on the name it was called with: the raise below names it as the call did) */
  int names_kept = 1;
  for (int i = 0; i < ns && names_kept; i++) {
    int a = nt_kind(nt, sup[i]) == NK_SuperNode ? nt_ref(nt, sup[i], "arguments") : -1, an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    if (nt_kind(nt, sup[i]) == NK_SuperNode)
      names_kept = an > 0 && rn > 0 && nt_kind(nt, av[0]) == NK_LocalVariableReadNode &&
                   sp_streq(nt_str(nt, av[0], "name"), nt_str(nt, req[0], "name"));
  }
  if (rn < 1 && !pure) names_kept = 0;   /* (a rest's first element, which the body may change) */
  if (dry) return 1;
  int blank = 0, own_class = s->is_cmethod ? 0 : program_defines_name(nt, nt->count, "class");
  /* (a class whose superclass is written BasicObject, or under one) */
  for (int a = s->is_cmethod ? -1 : s->class_id, hops = 0; a >= 0 && a < c->nclasses && hops < 64 && !blank; a = c->classes[a].parent, hops++) {
    int cd = c->classes[a].def_node, sc = cd >= 0 && nt_kind(nt, cd) == NK_ClassNode ? nt_ref(nt, cd, "superclass") : -1;
    const char *sn = sc >= 0 && nt_is_const_ref_kind(nt_kind(nt, sc)) ? nt_str(nt, sc, "name") : NULL;
    blank = sn && is_basic_object_name(sn);
  }
  /* (the wording is the called name's, as received: CRuby's reason for the miss. A body that writes the first
     parameter has it read at entry into a local of its own) */
  const char *recv_nm = !s->is_cmethod && rn > 0 && nt_kind(nt, req[0]) == NK_RequiredParameterNode ? nt_str(nt, req[0], "name") : NULL;
  /* (...an optional first parameter's, or the first of the rest and what follows it) */
  if (!s->is_cmethod && rn == 0 && on > 0 && nt_kind(nt, opt[0]) == NK_OptionalParameterNode) recv_nm = nt_str(nt, opt[0], "name");
  int in_rest = !s->is_cmethod && rn + on == 0 && rest >= 0 && (qn == 0 || nt_kind(nt, post[0]) == NK_RequiredParameterNode) && nt_kind(nt, rest) == NK_RestParameterNode && nt_str(nt, rest, "name");
  if (in_rest) recv_nm = nt_str(nt, rest, "name");
  int body = s->body, entry = -1, entry_at = nt->count;
  char entry_nm[128] = "";
  if (recv_nm && (in_rest || subtree_writes_var(c, body, recv_nm, VW_LOCAL))) {
    int bn = 0; const int *bs = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    if (bn > 0 && bn < 4096) {
      snprintf(entry_nm, sizeof entry_nm, "__mms_n%s", comp_node_tag(c, def));
      scope_local_intern(s, entry_nm);
      entry = fwd_new_node_like(nt, bs[0], "LocalVariableWriteNode");
      nt_node_set_str(nt, entry, "name", entry_nm);
      nt_node_set_int(nt, entry, "depth", 0);
      int first = local_read_like_depth(nt, bs[0], recv_nm, 0);
      if (in_rest) {   /* `[*args, z, :""][0]`: the last where there is none */
        int all = fwd_new_node_like(nt, bs[0], "ArrayNode"), sn = fwd_new_node_like(nt, bs[0], "SplatNode"), ev[3] = { sn }, en = 1;
        nt_node_set_ref(nt, sn, "expression", first);
        if (qn > 0) ev[en++] = local_read_like_depth(nt, bs[0], nt_str(nt, post[0], "name"), 0);
        int none = fwd_new_node_like(nt, bs[0], "SymbolNode");
        nt_node_set_str(nt, none, "value", "");
        comp_sym_intern(c, "");
        ev[en++] = none;
        nt_node_set_arr(nt, all, "elements", ev, en);
        first = fwd_builtin_call(nt, all, "[]", nt_new_int(nt, 0));
      }
      nt_node_set_ref(nt, entry, "value", first);
    } else recv_nm = NULL;
  }
  int entry_end = nt->count;
  int mark = nt->count;
  int sp_par[64];
  {
    const int *parent = nt_parents_pin(nt);
    for (int i = 0; i < ns; i++) sp_par[i] = parent[sup[i]];
    nt_parents_unpin(nt);
  }
  for (int i = 0; i < ns; i++) {
    int sp = sup[i], name = -1, nmsg = -1, elems[65], ne = 0;
    int packed = rn < 1;   /* the name is the first of the list the arguments make: `super(*args)`, or a bare one of `(*args)` */
    if (nt_kind(nt, sp) == NK_ForwardingSuperNode) {
      const char *first = packed ? NULL : nt_str(nt, req[0], "name");
      if (!packed) {
        name = local_read_like_depth(nt, sp, first, dep[i]);
        nmsg = local_read_like_depth(nt, sp, first, dep[i]);
      }
      for (int j = 1; j < rn; j++) elems[ne++] = local_read_like_depth(nt, sp, nt_str(nt, req[j], "name"), dep[i]);
      for (int j = 0; j < on; j++) elems[ne++] = local_read_like_depth(nt, sp, nt_str(nt, opt[j], "name"), dep[i]);
      if (rest >= 0) {
        int sn = fwd_new_node_like(nt, sp, "SplatNode");
        nt_node_set_ref(nt, sn, "expression", local_read_like_depth(nt, sp, nt_str(nt, rest, "name"), dep[i]));
        elems[ne++] = sn;
      }
      for (int j = 0; j < qn; j++) elems[ne++] = local_read_like_depth(nt, sp, nt_str(nt, post[j], "name"), dep[i]);
      if (kn > 0 || kwrest >= 0) {
        /* (CRuby's order: the `**k` it was handed, then each named keyword) */
        int kh = fwd_new_node_like(nt, sp, "KeywordHashNode"), ke[65], nke = 0;
        if (kwrest >= 0) {
          int as = fwd_new_node_like(nt, sp, "AssocSplatNode");
          nt_node_set_ref(nt, as, "value", local_read_like_depth(nt, sp, nt_str(nt, kwrest, "name"), dep[i]));
          ke[nke++] = as;
        }
        for (int j = 0; j < kn; j++) {
          const char *kwn = nt_str(nt, kw[j], "name");
          int as = fwd_new_node_like(nt, sp, "AssocNode"), key = fwd_new_node_like(nt, sp, "SymbolNode");
          nt_node_set_str(nt, key, "value", kwn);
          comp_sym_intern(c, kwn);
          nt_node_set_ref(nt, as, "key", key);
          nt_node_set_ref(nt, as, "value", local_read_like_depth(nt, sp, kwn, dep[i]));
          ke[nke++] = as;
        }
        nt_node_set_arr(nt, kh, "elements", ke, nke);
        elems[ne++] = kh;
      }
    } else {
      int an = 0;
      const int *av = nt_call_args(nt, sp, &an);
      packed = nt_kind(nt, av[0]) == NK_SplatNode;
      if (!packed) name = av[0];
      for (int j = !packed; j < an; j++) elems[ne++] = av[j];
    }
    int list = fwd_new_node_like(nt, sp, "ArrayNode");
    nt_node_set_arr(nt, list, "elements", elems, ne);
    /* (the arguments are evaluated before the name is checked and the
       reason read, which they may set: an explicit super's are held in a
       local ahead of both, the name first where a later one writes its
       variable, `super(name, (name = :x))`, as the call reads it first) */
    int blk = nt_ref(nt, sp, "block");
    int block_expr = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode && !block_pass_is_callers(c, s, blk)
                   ? nt_ref(nt, blk, "expression") : -1;
    int hold[5], nh = 0, whole = -1;
    if (packed) {
      hold[nh++] = mms_hold(c, nt, sp, "l", list, &whole);
      hold[nh++] = mms_hold(c, nt, sp, "f", fwd_builtin_call(nt, nt_clone_subtree(nt, whole), "[]", nt_new_int(nt, 0)), &name);
      hold[nh++] = mms_hold(c, nt, sp, "a", fwd_builtin_call(nt, nt_clone_subtree(nt, whole), "drop", nt_new_int(nt, 1)), &list);
    }
    int guarded = nt_kind(nt, name) != NK_SymbolNode;
    /* (a name that is neither, `super([n, 1][0], 1)` or `super((x; n), ...)`: evaluated once, ahead of the rest) */
    if (!packed && nt_kind(nt, sp) == NK_SuperNode && guarded && (block_expr >= 0 || nt_kind(nt, name) != NK_LocalVariableReadNode))
      hold[nh++] = mms_hold(c, nt, sp, "f", name, &name);
    if (!packed && ne > 0 && nt_kind(nt, sp) == NK_SuperNode) {
      int rewrites = 0, runs = 0;
      for (int j = 0; j < ne && guarded && !nh && !rewrites; j++) {
        rewrites = subtree_writes_var(c, elems[j], nt_str(nt, name, "name"), VW_LOCAL);
        runs |= subtree_may_run_proc(c, elems[j]);
      }
      /* (...or runs a proc of the body's that writes it: `super(name, mutate.call)`) */
      if (!nh && !rewrites && runs) rewrites = mms_proc_writes(c, nt, body, nt_str(nt, name, "name"));
      if (rewrites) hold[nh++] = mms_hold(c, nt, sp, "f", name, &name);
      hold[nh++] = mms_hold(c, nt, sp, "a", list, &list);
    }
    /* An explicit & expression runs last and can reassign the name. */
    if (block_expr >= 0) {
      hold[nh++] = block_conversion_call(nt, block_expr);
      c->uses_blk_conv = 1;
    }
    if (nmsg < 0) nmsg = nt_clone_subtree(nt, name);
    /* the message as the reason the call that ran the hook left says (sp_exc_mm_why), held once: "undefined
       local variable or method '#{name}' for an instance of #{self.class}" for a variable-like call, whose
       NameError takes no arguments, "super: no superclass method '...'" for a super, and for another call
       "undefined method '...'", or "private method '#{name}' called for ..." when the name method_missing
       received is private or protected */
    /* (held before the message is made, which may run a method of the program's that runs a method_missing and
       sets the reason again: the message and the error read the reason one call left) */
    int kc = blank || own_class, why = -1, whold = mms_hold(c, nt, sp, "w", mms_why_read(nt), &why);
    int head = mms_why_is(nt, sp, nt_clone_subtree(nt, why), MM_WHY_VCALL, nt_new_frozen_str_like(nt, sp, "undefined local variable or method '"),
                          mms_why_is(nt, sp, nt_clone_subtree(nt, why), MM_WHY_SUPER, nt_new_frozen_str_like(nt, sp, "super: no superclass method '"),
                                     nt_new_frozen_str_like(nt, sp, "undefined method '")));
    MmsReceiver receiver = mms_receiver(c, s->class_id, s->is_cmethod, 0);
    int em = mms_message(nt, sp, head, nt_clone_subtree(nt, nmsg), receiver, kc);
    if (recv_nm) {
      /* (for another call only: a variable-like call or a super calls a private or protected method, so its
         miss is never one of those) */
      int plain = mms_message(nt, sp, nt_new_frozen_str_like(nt, sp, "undefined method '"), nt_clone_subtree(nt, nmsg), receiver, kc);
      int qname = local_read_like_depth(nt, sp, entry >= 0 ? entry_nm : recv_nm, dep[i]);
      em = mms_why_is(nt, sp, nt_clone_subtree(nt, why), MM_WHY_NONE, mms_vis_message(c, nt, sp, s->class_id, qname, nmsg, kc, plain), em);
    }
    int msg = -1, held[2] = { whold, mms_hold(c, nt, sp, "m", em, &msg) };
    int raise = disp_raise_parts_named(c, NULL, name, msg, -1, list, 0, 0);
    int var_raise = disp_raise_parts_named(c, NULL, nt_clone_subtree(nt, name), nt_clone_subtree(nt, msg), -1, -1, 0, 1);
    raise = disp_ahead(nt, held, 2, mms_why_is(nt, sp, nt_clone_subtree(nt, why), MM_WHY_VCALL, var_raise, raise));
    if (guarded) raise = mms_symbol_guard(c, nt, sp, raise, nt_clone_subtree(nt, name), dep[i]);
    if (packed) raise = disp_choose(nt, fwd_builtin_call(nt, whole, "empty?", -1), mms_no_name_raise(nt, sp), raise);
    if (nh) raise = disp_ahead(nt, hold, nh, raise);
    nt_pass_flag_set(nt, raise, NT_PF_MM_SUPER_RAISE);   /* (a hand-on to BasicObject's, as the super was: cplan_mm_answers) */
    int p = sp_par[i];
    if (p < 0) continue;
    an_replace_child(c, p, sp, raise);
    changed = 1;
  }
  if (!changed) return 0;
  nt_pass_flag_set(nt, body, NT_PF_MM_SUPER_RAISE);
  c->mm_why_read = 1;
  if (pure) nt_node_set_int(nt, body, "mm_pure_super", 1);
  if (names_kept) nt_node_set_int(nt, body, "mm_super_names", 1);
  comp_grow_node_arrays(c);
  for (int j = mark; j < nt->count; j++) {
    c->nscope[j] = c->nscope[sup[0]];
    if (c->node_cbody && j < c->node_cap && sup[0] < c->node_cap) c->node_cbody[j] = c->node_cbody[sup[0]];
  }
  if (entry >= 0) {
    int bn = 0; const int *bs = nt_arr(nt, body, "body", &bn);
    for (int j = entry_at; j < entry_end; j++) {
      c->nscope[j] = c->nscope[bs[0]];
      if (c->node_cbody && j < c->node_cap && bs[0] < c->node_cap) c->node_cbody[j] = c->node_cbody[bs[0]];
    }
    nt_arr_prepend(nt, body, "body", entry);
  }
  return 1;
}
/* A super in the program's own BasicObject#method_missing (a reopening's def): BasicObject has no method above it,
   so CRuby's super finds none and calls method_missing again with the same name, which runs the receiver's chain
   from its start: for a name no hook answers, again and again until SystemStackError. Nothing here lowers that
   recursion, and the raise the other hooks' supers take would answer where CRuby does not: refused, once per
   def, at its first super. */
static void mms_refuse_basic_object_super(Compiler *c, const Scope *s) {
  NodeTable *nt = (NodeTable *)c->nt;
  int bo = comp_core_class(c, CORE_BASIC_OBJECT);
  if (bo < 0 || s->is_cmethod || s->class_id != bo || s->origin_module_ci || s->entry != ENTRY_NONE) return;
  int sup[64], dep[64], ns = 0;
  mms_collect(nt, s->body, 0, sup, dep, 64, &ns);
  if (ns == 0 || nt_int(nt, s->def_node, "bo_mm_super_refused", 0)) return;
  nt_node_set_int(nt, s->def_node, "bo_mm_super_refused", 1);
  unsupported_feature_collect(c, sup[0], "a super in the program's own BasicObject#method_missing is not supported: no method "
                                         "stands above it, so CRuby calls method_missing again for the name and, where no "
                                         "hook answers it, recurses until SystemStackError");
}
int desugar_method_missing_super(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  for (int si = 0; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    int def = s->def_node;
    /* (a def with a receiver is an object's own, in its singleton class) */
    int obj_sg = s->class_id >= 0 && s->class_id < c->nclasses && c->classes[s->class_id].is_singleton_of;
    if (def < 0 || def >= n0 || s->body < 0 || nt_pass_flag(nt, s->body, NT_PF_MM_SUPER_RAISE) ||
        (!s->is_cmethod && nt_ref(nt, def, "receiver") >= 0 && !obj_sg)) continue;
    if (!is_method_missing_method(nt_str(nt, def, "name"))) continue;
    mms_refuse_basic_object_super(c, s);
    changed |= mms_rewrite(c, s, 0);
  }
  return changed;
}
static int bmm_local_write(NodeTable *nt, const char *name, int value) {
  int w = fwd_new_node_like(nt, -1, "LocalVariableWriteNode");
  nt_node_set_str(nt, w, "name", name);
  nt_node_set_int(nt, w, "depth", 0);
  nt_node_set_ref(nt, w, "value", value);
  return w;
}
int disp_basic_mm_raise(Compiler *c, int cls, int sg, int ar) {
  NodeTable *nt = (NodeTable *)c->nt;
  c->mm_why_read = 1;
  int blank = !sg && cls >= 0 && class_is_blank_slate(c, cls);
  int own_class = sg ? 0 : program_defines_name(nt, nt->count, "class");
  int kc = blank || own_class;
  const char *name_var = ar < 0 ? "__bmm_n" : "__cond0";
  int list;
  if (ar < 0) {
    int drop = fwd_new_call(nt, cdef_local(nt, "LocalVariableReadNode", "__condr"), "drop", nt_new_int(nt, 1));
    nt_mark_builtin_call(nt, drop);
    int aw = bmm_local_write(nt, "__bmm_a", drop);
    int kempty = fwd_new_call(nt, cdef_local(nt, "LocalVariableReadNode", "__condk"), "empty?", -1);
    nt_mark_builtin_call(nt, kempty);
    int apush = fwd_new_call(nt, cdef_local(nt, "LocalVariableReadNode", "__bmm_a"), "push",
                             cdef_local(nt, "LocalVariableReadNode", "__condk"));
    nt_mark_builtin_call(nt, apush);
    list = disp_ahead(nt, &aw, 1, disp_choose(nt, kempty, cdef_local(nt, "LocalVariableReadNode", "__bmm_a"), apush));
  } else {
    int n_el = ar > 1 ? ar - 1 : 0;
    int *elems = n_el > 0 ? sp_xmalloc(sizeof(int) * (size_t)n_el) : NULL;
    for (int j = 1; j < ar; j++) {
      char pn[32];
      snprintf(pn, sizeof pn, "__cond%d", j);
      elems[j - 1] = cdef_local(nt, "LocalVariableReadNode", pn);
    }
    list = fwd_new_node_like(nt, -1, "ArrayNode");
    nt_node_set_arr(nt, list, "elements", elems, n_el);
    free(elems);
  }
  int enter = fwd_new_call(nt, -1, "__mm_why_enter", -1);
  nt_mark_builtin_call(nt, enter);
  int why_w = bmm_local_write(nt, "__bmm_w", mms_why_read(nt));
  int head = mms_why_is(nt, -1, cdef_local(nt, "LocalVariableReadNode", "__bmm_w"), MM_WHY_VCALL, nt_new_frozen_str_like(nt, -1, "undefined local variable or method '"),
                        mms_why_is(nt, -1, cdef_local(nt, "LocalVariableReadNode", "__bmm_w"), MM_WHY_SUPER, nt_new_frozen_str_like(nt, -1, "super: no superclass method '"),
                                   nt_new_frozen_str_like(nt, -1, "undefined method '")));
  MmsReceiver receiver = mms_receiver(c, cls, sg, 0);
  int em = mms_message(nt, -1, head, cdef_local(nt, "LocalVariableReadNode", name_var), receiver, kc);
  if (!sg) {
    int plain = mms_message(nt, -1, nt_new_frozen_str_like(nt, -1, "undefined method '"),
                            cdef_local(nt, "LocalVariableReadNode", name_var), receiver, kc);
    int name = cdef_local(nt, "LocalVariableReadNode", name_var);
    em = mms_why_is(nt, -1, cdef_local(nt, "LocalVariableReadNode", "__bmm_w"), MM_WHY_NONE, mms_vis_message(c, nt, -1, cls, name, name, kc, plain), em);
  }
  int msg_w = bmm_local_write(nt, "__bmm_m", em);
  int held[3] = { enter, why_w, msg_w };
  int raise = disp_raise_parts_named(c, NULL, cdef_local(nt, "LocalVariableReadNode", name_var),
                                     cdef_local(nt, "LocalVariableReadNode", "__bmm_m"), -1, list, 0, 0);
  int var_raise = disp_raise_parts_named(c, NULL, cdef_local(nt, "LocalVariableReadNode", name_var),
                                         cdef_local(nt, "LocalVariableReadNode", "__bmm_m"), -1, -1, 0, 1);
  int body = disp_ahead(nt, held, 3, mms_why_is(nt, -1, cdef_local(nt, "LocalVariableReadNode", "__bmm_w"), MM_WHY_VCALL, var_raise, raise));
  body = mms_symbol_guard(c, nt, -1, body, cdef_local(nt, "LocalVariableReadNode", name_var), 0);
  if (ar < 0) {
    int r0 = fwd_new_call(nt, cdef_local(nt, "LocalVariableReadNode", "__condr"), "[]", nt_new_int(nt, 0));
    nt_mark_builtin_call(nt, r0);
    int nw = bmm_local_write(nt, "__bmm_n", r0);
    body = disp_ahead(nt, &nw, 1, body);
    int rlen = fwd_new_call(nt, cdef_local(nt, "LocalVariableReadNode", "__condr"), "length", -1);
    nt_mark_builtin_call(nt, rlen);
    int zq = fwd_new_call(nt, rlen, "==", nt_new_int(nt, 0));
    nt_mark_builtin_call(nt, zq);
    body = disp_choose(nt, zq, mms_no_name_raise(nt, -1), body);
  }
  return body;
}
/* See analyze_internal.h (mm_chain); hops: the supers followed so far */
static int mm_chain_at(Compiler *c, int mi, int hops) {
  int d = c->scopes[mi].def_node;
  if (d < 0 || nt_int(c->nt, d, "node_bi", 0)) return 0;
  int b = c->scopes[mi].body, own = (b >= 0 && nt_pass_flag(c->nt, b, NT_PF_MM_SUPER_RAISE)) || nt_int(c->nt, d, "vk_basic_mm", 0) ? 2 : 1;
  if (c->scopes[mi].entry != ENTRY_NONE) {
    if (hops >= 8) return 0;
    int to[VER_MAX_ARMS + 1], n = ver_entry_targets(c, mi, to, NULL);
    for (int i = 0; i < n; i++) {
      if (to[i] < 0 || to[i] == mi) continue;
      int r = mm_chain_at(c, to[i], hops + 1);
      if (!r) return 0;
      if (r > own) own = r;
    }
  }
  if (!mm_scope_has_super(c, mi)) return own;
  /* (supers desugar_method_missing_super rewrites, before it has) */
  if (mms_rewrite(c, &c->scopes[mi], 1)) return 2;
  if (hops >= 8) return 0;
  const MmSupers *s = mm_scope_supers(c, mi);
  if (!s->ok) return 0;
  for (int i = 0; i < s->ns; i++) {
    int t = cplan_user(c, s->sup[i]).mi;
    if (t < 0 || t >= c->nscopes || t == mi || !is_method_missing_method(c->scopes[t].name)) return 0;
    int r = mm_chain_at(c, t, hops + 1);
    if (!r) return 0;
    if (r > own) own = r;
  }
  return own;
}
int mm_chain(Compiler *c, int mi) {
  return mi >= 0 && mi < c->nscopes ? mm_chain_at(c, mi, 0) : 0;
}
/* May bare call id's self be an instance of class cls: the class of the method it is in (or of an instance_eval
   block's receiver, ie_receiverless_self_class_of) is cls or above it, a module, which any class may include, or
   unknown? */
static int mm_bare_self_may_be(Compiler *c, int id, int cls) {
  if (!nt_vcall(c->nt, id)) return 0;
  int base = ie_receiverless_self_class_of(c, id);
  const Scope *s = comp_scope_of(c, id);
  /* (in a method of the roots, cplan_root_scope, any object) */
  return base < 0 || base >= c->nclasses || base == cls || comp_class_is_module(c, &c->classes[base]) || is_descendant(c, cls, base) ||
         (s && ie_block_self_class_of(c, id) == -1 && cplan_root_scope(c, (int)(s - c->scopes)));
}
int mm_made_after_a_call(Compiler *c, const char *name, int own, int cls) {
  int def = c->scopes[own].def_node;
  if (def < 0) return 0;
  int framed = elab_plan_enter(c, def);
  int res = 0;
  if (elab_body_def(c, def) < 0 && !elab_point_may(c, def) && !elab_point_partial(c, def)) {
    LoadPoint d = elab_point_of(c, def);
    if (d.region >= 0 && elab_class_live_at(c, cls, 0, d)) {
      for (int id = an_calls_named_first(c, name); id >= 0; id = an_calls_named_next(id)) {
        ElabWindow w;
        if (!mm_bare_self_may_be(c, id, cls)) continue;
        int f2 = elab_plan_enter(c, id);
        int hit = elab_call_window(c, id, &w) == ELAB_YES && !w.never && elab_cmp(d, w.from) == PROG_AFTER;
        if (f2) elab_plan_leave(c);
        if (hit) { res = 1; break; }
      }
    }
  }
  if (framed) elab_plan_leave(c);
  return res;
}
/* The name a method_missing is told of call id, whose name is nm: the one the program wrote, where a lowering has renamed
   the call (detect to find, a to_h with a block to __to_h#blk) */
static const char *mm_told_name(const NodeTable *nt, int id, const char *nm) {
  const char *now = nt_str(nt, id, "name"), *was = nt_str(nt, id, "orig_name");
  if (!nm || !now || !sp_streq(now, nm)) return nm;
  return sp_streq(nm, "__to_h#blk") ? "to_h" : was ? was : nm;
}
/* `r.method_missing(:nm, <args>, &blk)` on a copy of r, with id's facts, for why (mm_why_mark) */
static int mm_call(Compiler *c, NodeTable *nt, int id, int r, const char *nm, int args, int blk, int why) {
  nm = mm_told_name(nt, id, nm);
  int call = fwd_new_node_like(nt, id, "CallNode"), na = fwd_new_node_like(nt, id, "ArgumentsNode");
  int sym = fwd_new_node_like(nt, id, "SymbolNode");
  nt_node_set_str(nt, sym, "value", nm);
  comp_sym_intern(c, nm);
  int an = 0;
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  int *nv = sp_xmalloc(sizeof(int) * (size_t)(an + 1));
  nv[0] = sym;
  for (int i = 0; i < an; i++) nv[i + 1] = av[i];
  nt_node_set_arr(nt, na, "arguments", nv, an + 1);
  free(nv);
  nt_node_set_str(nt, call, "name", "method_missing");
  /* (a nil receiver answers the name the program called, cplan_call_name: nil has no method_missing of its own) */
  nt_node_set_str(nt, call, "written_name", nm);
  nt_node_set_ref(nt, call, "receiver", r);
  nt_node_set_ref(nt, call, "arguments", na);
  nt_node_set_ref(nt, call, "block", blk);
  /* (CRuby's dispatch calls a private method_missing too) */
  nt_set_ignore_visibility(nt, call, 1);
  mm_why_mark(nt, call, why);
  /* (of a forwarding method_missing's arm: the name is the one that method was handed, cr_collect_node) */
  if (nt_int(nt, id, "dyn_fwd", 0)) nt_node_set_int(nt, call, "dyn_fwd", 1);
  return call;
}
static int mm_new_type_pred(NodeTable *nt, int id, int rr, const char *pred_name, const char *cls_name);
static int mm_or_pred(NodeTable *nt, int id, int acc, int q);
static int mm_bin_node(NodeTable *nt, int id, const char *kind, int l, int r);
/* The method_missing of the program's that answers instances of class k, or k itself (cm), at call id; -1 for none */
static int mm_side_user(Compiler *c, int id, int k, int cm) {
  return cm ? call_target(c, id, k, "method_missing", CT_CMETHOD, NULL) : mm_user(c, id, k);
}
/* The test that that method_missing's def has run, where it may run after call id; -1 for none */
static int mm_side_late_guard(Compiler *c, int id, int k, int cm) {
  return cm ? cplan_late_class_hook_guard(c, id, k) : cplan_late_hook_guard(c, id, k);
}
/* Does a class below k have a class method_missing other than k's own mi? */
static int mm_class_side_differs(Compiler *c, int sp, int k, int mi) {
  for (int j = 0; j < c->nclasses; j++)
    if (j != k && is_descendant(c, j, k) && mm_side_user(c, sp, j, 1) != mi) return 1;
  return 0;
}
/* The classes at k and below it whose chain has a method_missing, into at (16): how many, 0 for none or
   where the call may not be made: one made later has its versions. A class no constant names has no test, and is left
   out. cm: the class side. */
static int mm_below_classes(Compiler *c, int sp, int k, int cm, int *at) {
  int n = 0;
  for (int j = 0; j < c->nclasses; j++) {
    int mi = j == k || is_descendant(c, j, k) ? mm_side_user(c, sp, j, cm) : -1;
    if (mi < 0) continue;
    const char *cn = c->classes[j].name;
    if (c->classes[j].is_singleton_of || !cn || cn[0] < 'A' || cn[0] > 'Z') continue;   /* (an object's own singleton class: no test names it, the super answers as it did) */
    if (n >= 16 || c->scopes[mi].entry != ENTRY_NONE ||
        (!elab_def_before_call(c, sp, c->scopes[mi].def_node) && mm_side_late_guard(c, sp, j, cm) < 0)) return 0;
    at[n++] = j;
  }
  return n;
}
/* The super sp of a method of class k, kept for a self of a class with no method_missing, and `call`, its
   method_missing call, for one of the n classes `at` that have one: `self.instance_of?(S) || .. ? call : super`.
   A class method's (cm) is a call on each class, `self.equal?(S) ? S.method_missing(..) : ..`: a bare one has no
   answer on k. */
static int mm_below_pick(Compiler *c, int sp, int call, const int *at, int n, int cm) {
  NodeTable *nt = (NodeTable *)c->nt;
  int pick = sp, test = -1;
  nt_node_set_int(nt, sp, "mm_below", 1);
  for (int i = 0; i < n; i++) {
    const char *cn = c->classes[at[i]].name;
    int q = mm_new_type_pred(nt, sp, fwd_new_node_like(nt, sp, "SelfNode"), cm ? "equal?" : "instance_of?", cn);
    int ran = mm_side_late_guard(c, sp, at[i], cm);
    if (ran >= 0) q = mm_bin_node(nt, sp, "AndNode", q, ran);
    if (!cm) { test = mm_or_pred(nt, sp, test, q); continue; }
    int own = i ? nt_clone_subtree(nt, call) : call;
    int cr = mm_path_node(nt, sp, cn);
    nt_node_set_int(nt, cr, "made_class", 1);
    nt_node_set_ref(nt, own, "receiver", cr);
    pick = mm_if_call(nt, sp, q, own, pick, NULL);
  }
  /* (a method_missing below that yields is no arm of a call in a method of k: one on self boxed, as a value held in a
     variable is, hands it the block) */
  int yields = 0;
  for (int i = 0; i < n && !cm && !yields; i++) yields = c->scopes[mm_side_user(c, sp, at[i], 0)].yields;
  if (yields) {
    int self = fwd_new_node_like(nt, sp, "SelfNode");
    nt_node_set_int(nt, self, "box_self", 1);
    nt_node_set_ref(nt, call, "receiver", self);
  }
  if (!cm) pick = mm_if_call(nt, sp, test, call, sp, NULL);
  int at_node = fwd_new_node_like(nt, sp, "ParenthesesNode"), body = fwd_new_node_like(nt, sp, "StatementsNode");
  nt_node_set_arr(nt, body, "body", &pick, 1);
  nt_node_set_ref(nt, at_node, "body", body);
  return at_node;
}
/* The supers of method s (def's, named dn), in its own body: see desugar_super_method_missing */
static int super_mm_rewrite(Compiler *c, int def, const char *dn, Scope *s, int body) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  int sup[64], dep[64], ns = 0;
  if (!mms_collect(nt, body, 0, sup, dep, 64, &ns) || ns == 0) return 0;
  int pn = nt_ref(nt, def, "parameters"), rn = 0, on = 0, qn = 0, kn = 0;
  const int *req = pn >= 0 ? nt_arr(nt, pn, "requireds", &rn) : NULL;
  const int *opt = pn >= 0 ? nt_arr(nt, pn, "optionals", &on) : NULL;
  const int *post = pn >= 0 ? nt_arr(nt, pn, "posts", &qn) : NULL;
  const int *kws = pn >= 0 ? nt_arr(nt, pn, "keywords", &kn) : NULL;
  int rest = pn >= 0 ? nt_ref(nt, pn, "rest") : -1, kwrest = pn >= 0 ? nt_ref(nt, pn, "keyword_rest") : -1;
  for (int i = 0; i < ns; i++) {
    int sp = sup[i];
    CallPlan pl = cplan_user(c, sp);
    /* (a builtin arm, a native class's binding or constructor among them,
       answers it, or the plan refuses it) */
    if (pl.mi >= 0 || pl.bowner || pl.bsuper != BSUP_NONE || pl.dispatch == CP_REFUSE) continue;
    /* (self may be of a class below, whose method_missing answers where this class has none: those take the call,
       and the others keep the super) */
    int below[16], nbelow = 0, mark = nt->count, own_mi = mm_side_user(c, sp, s->class_id, s->is_cmethod);
    int own_mm = own_mi >= 0;
    /* (a name CRuby's Class or Object has, `def self.const_missing(n) = super`: the super reaches it) */
    if ((s->is_cmethod || !own_mm) && core_method_vis(s->is_cmethod ? "Class" : "Object", dn, 1, NULL) > 0) continue;
    /* (a bare call in a class method is its own class's, where one below may have another) */
    if (!own_mm || (s->is_cmethod && mm_class_side_differs(c, sp, s->class_id, own_mi))) {
      int sblk = nt_ref(nt, sp, "block");
      if (nt_int(nt, sp, "mm_below", 0) || (nbelow = mm_below_classes(c, sp, s->class_id, s->is_cmethod, below)) == 0 ||
          (s->is_cmethod && nbelow > 1 && sblk >= 0 && nt_kind(nt, sblk) == NK_BlockNode)) continue;
    }
    /* (a hook whose def may run after the call takes it once it has: the super stays the other arm, which raises) */
    int ran = -1;
    if (!nbelow) {
      int sblk = nt_ref(nt, sp, "block");
      if (nt_int(nt, sp, "mm_below", 0)) continue;
      if (sblk < 0 || nt_kind(nt, sblk) != NK_BlockNode)
        ran = mm_side_late_guard(c, sp, s->class_id, s->is_cmethod);
    }
    int copy = nbelow || ran >= 0;
    int fwd = nt_kind(nt, sp) == NK_ForwardingSuperNode, args[64], an = 0;
    if (fwd) {
      if (kn > 63 || rn + on + qn + (rest >= 0) > 62) continue;
      if (kwrest >= 0 && (nt_kind(nt, kwrest) != NK_KeywordRestParameterNode || !nt_str(nt, kwrest, "name"))) continue;
      if (rest >= 0 && (nt_kind(nt, rest) != NK_RestParameterNode || !nt_str(nt, rest, "name"))) continue;
      int ok = 1;
      for (int j = 0; j < rn; j++) ok &= nt_kind(nt, req[j]) == NK_RequiredParameterNode;
      for (int j = 0; j < qn; j++) ok &= nt_kind(nt, post[j]) == NK_RequiredParameterNode;
      if (!ok) continue;
      for (int j = 0; j < rn; j++) args[an++] = local_read_like_depth(nt, sp, nt_str(nt, req[j], "name"), dep[i]);
      for (int j = 0; j < on; j++) args[an++] = local_read_like_depth(nt, sp, nt_str(nt, opt[j], "name"), dep[i]);
      if (rest >= 0) {
        int sn = fwd_new_node_like(nt, sp, "SplatNode");
        nt_node_set_ref(nt, sn, "expression", local_read_like_depth(nt, sp, nt_str(nt, rest, "name"), dep[i]));
        args[an++] = sn;
      }
      for (int j = 0; j < qn; j++) args[an++] = local_read_like_depth(nt, sp, nt_str(nt, post[j], "name"), dep[i]);
      /* (the keywords as they stand, `**opts, k: k`: CRuby puts the rest's ahead) */
      if (kn > 0 || kwrest >= 0) {
        int el[64], en = 0;
        if (kwrest >= 0) {
          int ss = fwd_new_node_like(nt, sp, "AssocSplatNode");
          nt_node_set_ref(nt, ss, "value", local_read_like_depth(nt, sp, nt_str(nt, kwrest, "name"), dep[i]));
          el[en++] = ss;
        }
        for (int j = 0; j < kn; j++) {
          const char *k = nt_str(nt, kws[j], "name");
          int pair = fwd_new_node_like(nt, sp, "AssocNode"), key = fwd_new_node_like(nt, sp, "SymbolNode");
          nt_node_set_str(nt, key, "value", k);
          comp_sym_intern(c, k);
          nt_node_set_ref(nt, pair, "key", key);
          nt_node_set_ref(nt, pair, "value", local_read_like_depth(nt, sp, k, dep[i]));
          el[en++] = pair;
        }
        int kh = fwd_new_node_like(nt, sp, "KeywordHashNode");
        nt_node_set_arr(nt, kh, "elements", el, en);
        args[an++] = kh;
      }
    } else {
      int a = nt_ref(nt, sp, "arguments"), n = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &n) : NULL;
      if (n > 63) continue;
      for (int j = 0; j < n; j++) args[an++] = copy ? nt_clone_subtree(nt, av[j]) : av[j];
    }
    /* (a super passes the method's block when it names none, as CRuby's does) */
    int blk = nt_ref(nt, sp, "block");
    /* (a literal block goes with the call: the super left beside it only raises) */
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) { if (copy) nt_node_set_ref(nt, sp, "block", -1); }
    else if (blk >= 0 && copy) blk = nt_clone_subtree(nt, blk);
    if (blk < 0) {
      if (!s->blk_param) {
        s->blk_param = sp_xstrdup("__sblk__");
        LocalVar *sblk = scope_local_intern(s, s->blk_param);
        if (sblk) { lv_set_type(sblk, TY_PROC); sblk->is_param = 1; }
      }
      blk = fwd_new_node_like(nt, sp, "BlockArgumentNode");
      nt_node_set_ref(nt, blk, "expression", local_read_like_depth(nt, sp, s->blk_param, dep[i]));
    }
    int al = fwd_new_node_like(nt, sp, "ArgumentsNode");
    nt_node_set_arr(nt, al, "arguments", args, an);
    int call = mm_call(c, nt, sp, -1, dn, an ? al : -1, blk, MM_WHY_SUPER);
    const int *parent = nt_parents_pin(nt);
    int sp_p = parent[sp];
    nt_parents_unpin(nt);
    if (sp_p < 0) continue;
    if (ran >= 0) {
      nt_node_set_int(nt, sp, "mm_below", 1);
      int stmts = fwd_new_node_like(nt, sp, "StatementsNode"), pick = mm_if_call(nt, sp, ran, call, sp, NULL);
      nt_node_set_arr(nt, stmts, "body", &pick, 1);
      call = fwd_new_node_like(nt, sp, "ParenthesesNode");
      nt_node_set_ref(nt, call, "body", stmts);
    }
    an_replace_child(c, sp_p, sp, nbelow ? mm_below_pick(c, sp, call, below, nbelow, s->is_cmethod) : call);
    comp_grow_node_arrays(c);
    for (int j = mark; j < nt->count; j++) {
      c->nscope[j] = c->nscope[sp];
      if (c->node_cbody && j < c->node_cap && sp < c->node_cap) c->node_cbody[j] = c->node_cbody[sp];
    }
    changed = 1;
  }
  return changed;
}
/* A super that no method above answers, in a method of a class or a class method
   whose program method_missing answers: CRuby calls method_missing on the
   object with the method's name, the super's arguments (a bare super's are
   the parameters) and its block (Rack::Events' EventedBodyProxy#each over
   BodyProxy#method_missing). `method_missing(:name, <args>, &blk)` on self. */
int desugar_super_method_missing(Compiler *c) {
  const char *mm_name = "method_missing";
  int has_mm = an_scopes_named_first(c, mm_name) >= 0;
  for (int k = 0; !has_mm && k < c->nclasses; k++)
    for (int a = 0; a < c->classes[k].naliases; a++)
      if (c->classes[k].alias_new[a] && sp_streq(c->classes[k].alias_new[a], mm_name)) { has_mm = 1; break; }
  if (!has_mm) return 0;
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  int ndefs = 0;
  const int *dids = nt_nodes_of_kind(nt, NK_DefNode, &ndefs);
  int *defs = ndefs > 0 ? sp_xmalloc(sizeof(int) * (size_t)ndefs) : NULL;
  if (ndefs > 0) memcpy(defs, dids, sizeof(int) * (size_t)ndefs);
  for (int q = 0; q < ndefs; q++) {
    int def = defs[q];
    if (def >= n0) break;
    if (nt_kind(nt, def) != NK_DefNode) continue;
    int drv = nt_ref(nt, def, "receiver");
    if (drv >= 0 && nt_kind(nt, drv) != NK_SelfNode) continue;
    const char *dn = nt_str(nt, def, "name");
    if (!dn || sp_streq(dn, mm_name)) continue;
    int first = comp_def_oldest(c, def), body = nt_ref(nt, def, "body");
    for (int si = first; si >= 0; si = comp_def_newer(c, si)) {
      Scope *s = &c->scopes[si];
      /* (a module's method answers as the copy each class that includes or extends it has, whose body is its own) */
      if (si != first && (!s->origin_module_ci || s->body < 0 || s->body == body)) continue;
      if (s->class_id < 0 || comp_class_is_module(c, &c->classes[s->class_id]) ||
          c->classes[s->class_id].nsub_root > 0) continue;   /* (a native class's subclass: its super is the native binding's) */
      changed |= super_mm_rewrite(c, def, dn, s, si == first ? body : s->body);
    }
  }
  free(defs);
  return changed;
}
/* (a block argument, `[1].each(&make_block)`: CRuby runs it and its to_proc after the arguments, before it finds
   no method. The error's argument list carries it, `[args].itself(&expr)`, which runs it there and gives the list) */
static int mm_missing_raise(Compiler *c, int id, int recv, const char *what, const char *cls, const char *name, int args, int blk) {
  NodeTable *nt = (NodeTable *)c->nt;
  int list = fwd_new_node_like(nt, id, "ArrayNode"), n = 0;
  const int *items = args >= 0 ? nt_arr(nt, args, "arguments", &n) : NULL;
  nt_node_set_arr(nt, list, "elements", items, n);
  /* (a call there is written to a local of its own first, `[[args], (t = expr), [].itself(&t)].first`: a bare `&expr`
     may lose the expression, which a later pass moves ahead of the call that stands in the other arm of the
     split; the local keeps the value's type for the block argument's conversion, `&make_class` of a class with
     its own to_proc. A variable or the method's own block, `&blk`, reads what it holds and stays as written) */
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode && nt_ref(nt, blk, "expression") >= 0) {
    int ex = nt_ref(nt, blk, "expression");
    if (nt_kind(nt, ex) == NK_CallNode) {
      char tn[64];
      snprintf(tn, sizeof tn, "__mm_blk%s", comp_node_tag(c, id));
      scope_local_intern(comp_scope_of(c, id), tn);
      int w = fwd_new_node_like(nt, id, "LocalVariableWriteNode");
      nt_node_set_str(nt, w, "name", tn);
      nt_node_set_int(nt, w, "depth", 0);
      nt_node_set_ref(nt, w, "value", ex);
      nt_node_set_ref(nt, blk, "expression", local_read_like(nt, id, tn));
      int conv = fwd_new_call(nt, fwd_new_node_like(nt, id, "ArrayNode"), "itself", -1);
      nt_mark_builtin_call(nt, conv);   /* (Array#itself the builtin, not a def of the program's) */
      nt_node_set_ref(nt, conv, "block", blk);
      /* (in the order CRuby runs them: the arguments, the expression, then its conversion) */
      int three[3] = { list, w, conv }, outer = fwd_new_node_like(nt, id, "ArrayNode");
      nt_node_set_arr(nt, outer, "elements", three, 3);
      list = fwd_new_call(nt, outer, "first", -1);
      nt_mark_builtin_call(nt, list);   /* (Array#first the builtin, not a def of the program's) */
    } else {
      list = fwd_new_call(nt, list, "itself", -1);
      nt_mark_builtin_call(nt, list);   /* (Array#itself the builtin, not a def of the program's) */
      nt_node_set_ref(nt, list, "block", blk);
    }
  }
  int msg = fwd_new_node_like(nt, id, "StringNode");
  size_t len = strlen(name) + strlen(what) + strlen(cls) + 32;
  char *text = sp_xmalloc(len);
  snprintf(text, len, "undefined method '%s' for %s %s", name, what, cls);
  nt_node_set_str(nt, msg, "content", text);
  free(text);
  comp_sym_intern(c, name);
  return disp_raise_parts(c, name, msg, recv, list, 0, 0);
}
static int mm_builtin_raise(Compiler *c, int id, int recv, const char *cls, const char *name, int args, int blk) {
  return mm_missing_raise(c, id, recv, "an instance of", cls, name, args, blk);
}
int mm_if_call(NodeTable *nt, int id, int pred, int yes, int no, int *else_stmts) {
  int ts = fwd_new_node_like(nt, id, "StatementsNode"), es = fwd_new_node_like(nt, id, "StatementsNode");
  int els = fwd_new_node_like(nt, id, "ElseNode"), ifn = fwd_new_node_like(nt, id, "IfNode");
  nt_node_set_arr(nt, ts, "body", &yes, 1);
  nt_node_set_arr(nt, es, "body", &no, 1);
  nt_node_set_ref(nt, els, "statements", es);
  nt_node_set_ref(nt, ifn, "predicate", pred);
  nt_node_set_ref(nt, ifn, "statements", ts);
  nt_node_set_ref(nt, ifn, "subsequent", els);
  if (else_stmts) *else_stmts = es;
  return ifn;
}
/* A send the method_missing of class k makes, lowered before this call
   handed it nm (desugar_dynamic_send ran in an earlier round, over the
   names the program spelled then): lowered again, nm among its arms */
/* The calls of the send family desugar_missing_method_calls's splits may
   lower again, gathered once (and the nodes a split adds, as they come):
   a scan of the whole table at each split cleared nothing at most of them,
   in a large program the most of the pass's time after its questions. The
   list is a superset; mm_relower_sends tests each again. */
static void mm_sends_gather(Compiler *c, NodeTable *nt) {
  MmSends *s = &ad_caches(c)->mm_sends;
  if (s->nt != nt || s->scanned > nt->count) { s->nt = nt; s->len = 0; s->scanned = 0; }
  for (; s->scanned < nt->count; s->scanned++) {
    int n = s->scanned;
    if (nt_kind(nt, n) != NK_CallNode || !is_send_family(nt_str(nt, n, "name"))) continue;
    SP_VEC_ENSURE(s->n, s->cap, s->len + 1, 64);
    s->n[s->len++] = n;
  }
}
/* A call that puts its arguments by in a collection of its receiver's */
static int mm_keeping_call(const char *nm) {
  static const char *const K[] = { "<<", "push", "append", "unshift", "prepend", "insert", "add", "[]=", "store", NULL };
  return nm && str_in(nm, K);
}
/* Does subtree n put the local vn by: in an Array, a Hash or an instance variable, or with a call such as `<<` or `[]=`? */
static int mm_puts_by(const NodeTable *nt, int n, const char *vn) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_scope_owner_kind(k)) return 0;
  int keeps = k == NK_ArrayNode || k == NK_AssocNode || k == NK_InstanceVariableWriteNode;
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, n, "name");
    int an = 0;
    const int *av = mm_keeping_call(cn) ? nt_call_args(nt, n, &an) : NULL;
    for (int i = 0; i < an; i++)
      if (nt_kind(nt, av[i]) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, av[i], "name"), vn)) return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) {
    if (keeps && nt_kind(nt, ch) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, ch, "name"), vn)) return 1;
    if (mm_puts_by(nt, ch, vn)) return 1;
  }
  return 0;
}
/* Does the method_missing mi keep the name it is handed (`@calls << [name, args]`), for another method to send? */
static int mm_keeps_name(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  int def = c->scopes[mi].def_node, ps = def >= 0 ? nt_ref(nt, def, "parameters") : -1, nr = 0;
  const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", &nr) : NULL;
  const char *vn = nr > 0 && nt_kind(nt, req[0]) == NK_RequiredParameterNode ? nt_str(nt, req[0], "name") : NULL;
  return vn && mm_puts_by(nt, nt_ref(nt, def, "body"), vn);
}
static void mm_relower_sends(Compiler *c, NodeTable *nt, int mi, const char *nm, int blk) {
  if (mi < 0) return;
  dtb_mm_name(c, mi, nm);
  mm_sends_gather(c, nt);
  AnDesugarCaches *ad = ad_caches(c);
  int kept = -1, cls = c->scopes[mi].class_id;
  for (int s = 0; s < ad->mm_sends.len; s++) {
    int n = ad->mm_sends.n[s];
    if (n >= c->node_cap) continue;
    /* (the kind first: the scale test counts each send this visits, which the scope's array read is not) */
    if (nt_kind(nt, n) != NK_CallNode || !is_send_family(nt_str(nt, n, "name"))) continue;
    int si = c->nscope[n];
    if (si != mi) {
      /* (a send of another method of the class sends the names its method_missing put by) */
      if (cls < 0 || si < 0 || si >= c->nscopes || c->scopes[si].class_id != cls) continue;
      if (kept < 0) kept = mm_keeps_name(c, mi);
      if (!kept) continue;
    }
    if (nt_int(nt, n, "dyn_send_no_lit_relower", 0)) continue;
    int dn = 0; const int *arms = nt_arr(nt, n, "dyn_send_arms", &dn);
    int has = 0;
    for (int i = 0; i < dn && !has; i++) {
      const char *an = nt_str(nt, arms[i], "dyn_name");
      if (!an) an = nt_str(nt, arms[i], "name");
      has = an && sp_streq(an, nm) && !(blk && nt_int(nt, arms[i], "dsend_no_block", 0));
    }
    if (dn == 0 || has) continue;
    /* (the arms of the names it had are kept, and only the new name's made, desugar_dynamic_send: made again
       whole at each name a split hands on, the send's arms were most of the nodes a delegator's program grew by) */
    dsend_arms_again(nt, n, arms, dn, nm);
    if (ad->mm_relowered.v && si < ad->mm_relowered.n) ad->mm_relowered.v[si] = 1;
  }
}
/* An assignment's value held in __mm_v<id> where it is evaluated, and the
   call wrapped as `(call; __mm_v<id>)`, once the call is rewritten: a call
   left as it was would meet the pass again and be held again */
static void mm_hold_written_value(Compiler *c, NodeTable *nt, int id, int a, int *parent, int n0) {
  int an = 0; const int *av0 = nt_arr(nt, a, "arguments", &an);
  int *av = sp_xmalloc(sizeof(int) * (size_t)an);
  memcpy(av, av0, sizeof(int) * (size_t)an);
  char vh[128];
  snprintf(vh, sizeof vh, "__mm_v%s", comp_node_tag(c, id));
  scope_local_intern(comp_scope_of(c, id), vh);
  int vw = fwd_new_node_like(nt, id, "LocalVariableWriteNode");
  nt_node_set_str(nt, vw, "name", vh);
  nt_node_set_int(nt, vw, "depth", 0);
  int inner = av[an - 1];
  nt_node_set_ref(nt, vw, "value", inner);
  av[an - 1] = vw;
  /* (a writer nested in the value, `a.x = b.y = 7`, is now under the hold) */
  if (inner >= 0 && inner < n0) parent[inner] = vw;
  nt_node_set_arr(nt, a, "arguments", av, an);
  free(av);
  int st = fwd_new_node_like(nt, id, "StatementsNode"), par = fwd_new_node_like(nt, id, "ParenthesesNode");
  int body[2] = { id, local_read_like(nt, id, vh) };
  an_replace_child(c, parent[id], id, par);
  nt_node_set_arr(nt, st, "body", body, 2);
  nt_node_set_ref(nt, par, "body", st);
  parent[id] = st;
  /* (the hold's nodes run in the call's scope and class body) */
  comp_stamp_nodes_from(c, vw, id);
}

/* (self, r, at call id may be nil: nil-typed, or of no one type outside main's code, a top-level def's included, which
   runs on main here; a block that may run on another self, an instance_eval's, is not main's code) */
static int self_may_be_nil(Compiler *c, int id, int r) {
  TyKind st = infer_type(c, r);
  if (st == TY_NIL) return 1;
  if (!ty_is_untyped(st)) return 0;
  return cplan_block_self_call(c, id) >= 0 || ie_block_self_class_of(c, id) != -1 ||
         cplan_bare_self_at(c, id, -1, -1) != BARE_SELF_MAIN;
}
/* (the bare call id in `(self.nil? ? nil : id)`, where `self&.` held it: the compiler's nil test, fwd_nil_test, as
   `&.` tests self without a call, which a program's nil? does not answer) */
static void self_kfn_nil_guard(Compiler *c, NodeTable *nt, int id) {
  int up = nt_parents(nt)[id], base = nt->count;
  if (up < 0) return;
  int q = fwd_nil_test(nt, fwd_new_node_like(nt, id, "SelfNode")), niln = fwd_new_node_like(nt, id, "NilNode");
  int th = fwd_new_node_like(nt, id, "StatementsNode"), es = fwd_new_node_like(nt, id, "StatementsNode");
  int el = fwd_new_node_like(nt, id, "ElseNode"), ifn = fwd_new_node_like(nt, id, "IfNode");
  int st = fwd_new_node_like(nt, id, "StatementsNode"), par = fwd_new_node_like(nt, id, "ParenthesesNode");
  an_replace_child(c, up, id, par);
  nt_node_set_arr(nt, th, "body", &niln, 1);
  nt_node_set_arr(nt, es, "body", &id, 1);
  nt_node_set_ref(nt, el, "statements", es);
  nt_node_set_ref(nt, ifn, "predicate", q);
  nt_node_set_ref(nt, ifn, "statements", th);
  nt_node_set_ref(nt, ifn, "subsequent", el);
  nt_node_set_arr(nt, st, "body", &ifn, 1);
  nt_node_set_ref(nt, par, "body", st);
  comp_stamp_nodes_from(c, base, id);
}
/* self.kfn(a) -> kfn(a): one of Kernel's module functions (private, as
   Kernel makes them), or a top-level def of the program (Object's private method, which the bare-call owner
   answers as BA_TOP), called on `self.`. CRuby lets a private method be
   called on `self.`, and on any self that call runs the method the bare one
   does (it is no variable-like call, which the bare node is not marked
   either); the bare call is the form the Kernel arms render. A send's call
   of a Kernel function is one too (`self.send(:puts, a)`), as it is without
   the `self.`. A send's call of a top-level def keeps its form, as do a
   public_send's retargeted call, a function that reads the calling frame
   (the bare call's lowering reads the frame it is made in), and one where the bare-call owner does not answer with
   Kernel's row on every self the tree lists (a program def, a late one, or
   a builtin class above self's chain, an undef), or where it lists no
   selves and the program defines the name or an object of it may lack
   Kernel's function (cplan_self_may_lack_kernel). A `self&.` call where self
   may be nil (an instance_eval block on nil, a NilClass method, a self of
   several types: self_may_be_nil) keeps the guard its `&.` was:
   `(self.nil? ? nil : kfn(a))`, whose nil? is the compiler's own test
   (fwd_nil_test), as `&.` makes no call to test nil. */
/* (a top-level def the lookup holds only as the run may not have made it yet where the call runs: the bare form
   asks its version cell there, cplan_top_def_live, as `self.` would; no class's own method of the name, and
   no method_missing, which the hold may stand for) */
static int self_call_late_top(Compiler *c, int id, const char *nm, int self) {
  BareArm a = cplan_bare_arm(c, id, self);
  if (a.kind != BA_HELD || a.mi <= 0 || a.mi >= c->nscopes || c->scopes[a.mi].class_id >= 0 || c->scopes[a.mi].is_cmethod) return 0;
  for (int s = an_scopes_named_first(c, nm); s >= 0; s = an_scopes_named_next(c, nm, s))
    if (c->scopes[s].class_id >= 0 || c->scopes[s].is_cmethod) return 0;
  if (an_scopes_named_first(c, METHOD_MISSING_NAME) >= 0) return 0;
  CplanTopLive lv;
  return cplan_top_def_live(c, id, nm, &lv);
}
/* Is a bare Kernel function's call id of nm in a class method of class k one whose class's chain and the top level do
   not define nm while a subclass defines it as a class method of its own? */
static int bare_kernel_cmethod_split(Compiler *c, int id, int k, const char *nm) {
  MethodLookup ml; memset(&ml, 0, sizeof ml);
  if (call_target(c, id, -1, nm, CT_TOP, &ml) >= 0 || ml.unsure) return 0;
  memset(&ml, 0, sizeof ml);
  if (call_target(c, id, k, nm, CT_CMETHOD, &ml) >= 0 || ml.unsure) return 0;
  for (int d = 0; d < c->nclasses; d++) {
    if (d == k || !is_descendant(c, d, k)) continue;
    memset(&ml, 0, sizeof ml);
    if (call_target(c, id, d, nm, CT_CMETHOD | CT_OWN, &ml) >= 0 && !ml.unsure) return 1;
  }
  return 0;
}
/* Is call id the copy of a call of the program's in a class's own copy of a method, whose body is a clone of its def's (a
   module's method in a class that includes it)? It runs on that class and those below it, as one written there does. */
static int call_in_method_copy(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const Scope *sc = comp_scope_of(c, id);
  if (!sc || !sc->name || sc->def_node < 0 || sc->body < 0 || sc->body == nt_ref(nt, sc->def_node, "body")) return 0;
  int src = id;
  for (int d = 0; d < 8 && src >= c->parsed_nodes; d++) src = nt_clone_source(nt, src);
  return src >= 0 && src < c->parsed_nodes;
}
/* The class whose method makes Kernel function's call id where desugar_bare_kernel_split parts the selves of the call
   (or, in a class method, takes it for Kernel's function), once it has no receiver; -1 where the pass leaves it as it
   is */
static int bare_kernel_split_class(Compiler *c, int id, const char *nm) {
  const NodeTable *nt = c->nt;
  /* (a node made later is no call to split, but for the arms of desugar_kernel_name_ahead and a method's copy) */
  if (id >= c->parsed_nodes && !nt_int(nt, id, "kernel_ahead", 0) && !call_in_method_copy(c, id)) return -1;
  if (nt_int(nt, id, "kernel_recv", 0) || nt_pass_flag(nt, id, NT_PF_MM_SPLIT) || nt_int(nt, id, "defined_ask", 0) ||
      nt_int(nt, id, "dyn_arm", 0) || nt_int(nt, id, "main_split", 0) || nt_int(nt, id, "bare_kernel_split", 0)) return -1;
  const Scope *sc = comp_scope_of(c, id);
  int k = sc ? sc->class_id : -1, nd = 0, ieb = ie_block_self_class_of(c, id);
  /* (an instance_eval block runs on its receiver, of that class or one below, where the owner lists its selves) */
  if (ieb >= 0) {
    int sel[64];
    if (cplan_bare_selves(c, id, sel, 64) < 0) return -1;
    k = ieb;
  }
  if (!sc || (!sc->name && ieb < 0) || k < 0 || k >= c->nclasses || c->classes[k].core_slot >= 0 || c->classes[k].is_native_class)
    return -1;
  /* In a class method the body is the class's own: a subclass that defines the name as a class method runs a
     copy of the method of its own (specialize_cmethod_for), so here the call is Kernel's function, which the
     typing took for the subclasses' class methods (the C of a `format` typed by a subclass's Symbol did not
     build) */
  if (sc->is_cmethod && ieb < 0) return !comp_class_is_module(c, &c->classes[k]) && bare_kernel_cmethod_split(c, id, k, nm) ? k : -1;
  /* (a blank slate's Kernel is the cells', whose guarded row answers by the subclasses' methods already) */
  if (!cplan_self_reaches_object(c, k)) return -1;
  comp_descendants(c, k, &nd);
  return nd ? k : -1;
}
int desugar_self_kernel_call(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = 0, changed = 0, ng = 0;
  const int *ids = nt_nodes_of_kind(nt, NK_CallNode, &n);
  int *guard = NULL;
  for (int i = 0; i < n; i++) {
    int id = ids[i], r = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if (r < 0 || nt_kind(nt, r) != NK_SelfNode || !nm || is_frame_reading_function(nm) ||
        nt_self_receiver_made(nt, id) || nt_int(nt, id, "self_kfn", 0) || nt_int(nt, id, "bare_kernel_split", 0) || nt_vis_enforce(nt, id)) continue;
    /* (a Kernel function, or a top-level def of the program: Object's private methods, which a bare call and a
       `self.` call reach alike; not a setter or an operator, whose form is its own; only the written `self.`, which the parser marks to
       ignore visibility: `(self).m` is a call on another receiver) */
    int kfn = is_kernel_module_function(nm);
    int top = is_identifier_method_name(nm) && nt_ignore_visibility(nt, id) && !nt_send_blind(nt, id) &&
              call_target(c, id, -1, nm, CT_TOP, NULL) >= 0;
    if (!kfn && !top) continue;
    int sel[64], ns = cplan_bare_selves(c, id, sel, 64), keep = 0;
    if (top) {
      /* (the bare form renders every self the call lists, or the one self the code runs with: the owner's fact) */
      if (ns < 0) { sel[0] = cplan_bare_self_at(c, id, -1, -1); ns = sel[0] == BARE_SELF_ANY ? -1 : 1; }
      keep = ns < 0;
      for (int j = 0; j < ns && !keep; j++) keep = !cplan_bare_renders(c, id, sel[j]) && !self_call_late_top(c, id, nm, sel[j]);
    }
    if ((!top || keep) && kfn) {
      keep = 0;
      ns = cplan_bare_selves(c, id, sel, 64);
      if (ns < 0) keep = an_user_defines_method(c, nm) || cplan_self_may_lack_kernel(c, nm);
      /* (a self whose own class defines the name beside the ones Kernel's function answers: desugar_bare_kernel_split
         parts them) */
      int rows = 0;
      for (int j = 0; j < ns && !keep; j++) {
        int row = cplan_bare_arm(c, id, sel[j]).kind == BA_ROW;
        rows += row;
        keep = !row && !cplan_bare_renders(c, id, sel[j]);
      }
      /* (...where it takes the call) */
      if (ns > 0 && (!rows || (rows < ns && bare_kernel_split_class(c, id, nm) < 0))) keep = 1;
    }
    if (keep) continue;
    if (nt_safe_nav(nt, id)) {
      if (self_may_be_nil(c, id, r)) {
        guard = sp_xrealloc(guard, sizeof *guard * (size_t)(ng + 1));
        guard[ng++] = id;
      }
      nt_set_safe_nav(nt, id, 0);
    }
    /* (once: a desugar that gives the bare call its self again keeps it) */
    nt_node_set_ref(nt, id, "receiver", -1);
    nt_node_set_int(nt, id, "self_kfn", 1);
    changed = 1;
  }
  /* (the guards once the walk is done: they add nodes) */
  for (int i = 0; i < ng; i++) self_kfn_nil_guard(c, nt, guard[i]);
  free(guard);
  return changed;
}
/* m(a) -> (self.equal?(main) ? m(a) : m(a)): a bare call in an Object method, whose self may be main,
   where main's singleton method answers it on main and Object's chain, or the raise, on any other self
   (cplan_main_split). The first arm looks on main's chain, the other never meets main's singleton; the If joins
   their types. `main` is a SelfNode marked main_self, top-level self. */
static void bare_main_split(Compiler *c, NodeTable *nt, int id) {
  int base = nt->count;
  long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
  int on = nt_clone_subtree(nt, id), off = nt_clone_subtree(nt, id);
  nt_node_set_int(nt, on, "main_split", MSPLIT_MAIN);
  nt_node_set_int(nt, off, "main_split", MSPLIT_OTHER);
  c->has_main_split = 1;
  int mn = fwd_new_node_like(nt, id, "SelfNode");
  nt_node_set_int(nt, mn, "main_self", 1);
  int test = fwd_new_call(nt, fwd_new_node_like(nt, id, "SelfNode"), "equal?", mn);
  nt_mark_builtin_call(nt, test);   /* (the compiler's identity test: a program's own `equal?` does not answer it) */
  int ys = fwd_new_node_like(nt, id, "StatementsNode"), ns = fwd_new_node_like(nt, id, "StatementsNode");
  int el = fwd_new_node_like(nt, id, "ElseNode"), ifn = fwd_new_node_like(nt, id, "IfNode");
  int body = fwd_new_node_like(nt, id, "StatementsNode");
  nt_node_set_arr(nt, ys, "body", &on, 1);
  nt_node_set_arr(nt, ns, "body", &off, 1);
  nt_node_set_ref(nt, el, "statements", ns);
  nt_node_set_ref(nt, ifn, "predicate", test);
  nt_node_set_ref(nt, ifn, "statements", ys);
  nt_node_set_ref(nt, ifn, "subsequent", el);
  nt_node_set_arr(nt, body, "body", &ifn, 1);
  sd_reset_keeping_arm(nt, id, "ParenthesesNode", 0);
  nt_node_set_ref(nt, id, "body", body);
  nt_node_set_int(nt, id, "node_line", line);
  nt_node_set_int(nt, id, "node_file", file);
  comp_stamp_nodes_from(c, base, id);
  /* (each arm runs where the call stood, in its frame, once: node_in_place says so to the load record) */
  for (int j = base; j < nt->count; j++) nt_pass_flag_set(nt, j, NT_PF_NODE_IN_PLACE);
}
int desugar_bare_main_split(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* cplan_main_split only triggers for bare calls naming a main singleton
     method (`def self.m` at top level): collect those names once and skip
     the CallNode scan entirely when none exist. */
  const char *mnames[64];
  const char **mn = mnames;
  int nmn = 0, cmn = 64;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (sc->class_id >= 0 || !sc->is_cmethod || !sc->name) continue;
    int dup = 0;
    for (int j = 0; j < nmn; j++) if (sp_streq(mn[j], sc->name)) { dup = 1; break; }
    if (dup) continue;
    if (nmn >= cmn) {
      int nc = cmn * 2;
      const char **nl = sp_xmalloc(sizeof *nl * (size_t)nc);
      memcpy(nl, mn, sizeof *nl * (size_t)nmn);
      if (mn != mnames) free(mn);
      mn = nl; cmn = nc;
    }
    mn[nmn++] = sc->name;
  }
  if (!nmn) return 0;
  int ns = 0, csplit = 0;
  int *split = NULL;
  for (int i = 0; i < nmn; i++) {
    for (int id = an_calls_named_first(c, mn[i]); id >= 0; id = an_calls_named_next(id)) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      if (cplan_main_split(c, id) < 0) continue;
      SP_VEC_ENSURE(split, csplit, ns + 1, 8);
      split[ns++] = id;
    }
  }
  if (mn != mnames) free(mn);
  /* (once the walk is done: they add nodes) */
  for (int i = 0; i < ns; i++) bare_main_split(c, nt, split[i]);
  free(split);
  return ns > 0;
}
/* Does class k name nm by an instance alias of its own (`alias puts say`) that call id finds a method or an accessor
   of the program's behind? The class's table holds no method of the name then (CT_OWN finds none). One of a builtin
   (`alias puts p`) is none. */
static int class_alias_answers(Compiler *c, int id, int k, const char *nm) {
  const ClassInfo *ci = &c->classes[k];
  for (int i = 0; i < ci->naliases; i++) {
    if ((ci->alias_sg && ci->alias_sg[i]) || !sp_streq(ci->alias_new[i], nm)) continue;
    MethodLookup ml; memset(&ml, 0, sizeof ml);
    return call_target(c, id, k, nm, 0, &ml) >= 0 || ml.kind == ML_ATTR;
  }
  return 0;
}
/* The guard of a bare Kernel function's call id of nm in an instance method of class k whose chain and the top
   level do not define nm while subclasses do, or undefine it before an instance of theirs can run the call:
   `self.is_a?(D1) || ...` over those; -1 for none, or where an answer is for a body the fixpoint has not reached yet
   (the split is not undone) */
static int bare_kernel_guard(Compiler *c, NodeTable *nt, int id, int k, const char *nm) {
  MethodLookup ml; memset(&ml, 0, sizeof ml);
  if (call_target(c, id, -1, nm, CT_TOP, &ml) >= 0 || ml.unsure) return -1;
  memset(&ml, 0, sizeof ml);
  if (call_target(c, id, k, nm, 0, &ml) >= 0 || ml.unsure) return -1;
  int guard = -1;
  for (int d = 0; d < c->nclasses; d++) {
    if (d == k || !is_descendant(c, d, k)) continue;
    memset(&ml, 0, sizeof ml);
    int mi = call_target(c, id, d, nm, CT_OWN, &ml);
    if (ml.unsure) return -1;
    if (mi < 0 && !class_alias_answers(c, id, d, nm) && !cplan_undef_first(c, id, d, nm)) continue;
    const char *dn = c->classes[d].name;
    int kp = dn ? mm_path_node(nt, id, dn) : -1;
    int test = kp >= 0 ? fwd_new_call(nt, fwd_new_node_like(nt, id, "SelfNode"), "is_a?", kp) : -1;
    if (test < 0) return -1;
    nt_mark_builtin_call(nt, test);
    if (guard < 0) { guard = test; continue; }
    int or = fwd_new_node_like(nt, id, "OrNode");
    nt_node_set_ref(nt, or, "left", guard);
    nt_node_set_ref(nt, or, "right", test);
    guard = or;
  }
  return guard;
}
/* Does a class below k define nm, which call id in a method of k's then meets on its instances? */
static int bare_kernel_below(Compiler *c, int id, int k, const char *nm) {
  int nd = 0;
  const int *ds = comp_descendants(c, k, &nd);
  for (int i = 0; i < nd; i++)
    if (ds[i] != k && (call_target(c, id, ds[i], nm, CT_OWN, NULL) >= 0 || class_alias_answers(c, id, ds[i], nm))) return 1;
  return 0;
}
/* The bare call id made the call on self that the split's subclasses have. */
static void bare_kernel_on_self(NodeTable *nt, int id) {
  nt_node_set_ref(nt, id, "receiver", fwd_new_node_like(nt, id, "SelfNode"));
  nt_set_ignore_visibility(nt, id, 1);
  nt_set_vcall(nt, id, 0);   /* the call now has an explicit self */
  nt_node_set_int(nt, id, "bare_kernel_split", 1);
}
/* f(a) -> (self.is_a?(D) ? self.f(a) : f(a)): a bare call of a Kernel function (`format`, `puts`) in an
   instance method of a program class whose chain does not define it, while a subclass does. CRuby's lookup of
   self's class finds the subclass's def on its instances and Kernel's function on the others; the plan bound
   the bare call to Kernel's row for every self. The first arm is the call on self, dispatched over the
   subclasses' defs; the other is Kernel's function (kernel_recv). A class that undefines the name first has no
   other arm: the whole call is the first. */
int desugar_bare_kernel_split(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = 0, ns = 0;
  const int *ids = nt_nodes_of_kind(nt, NK_CallNode, &n);
  int *split = NULL, *ks = NULL, changed_cm = 0;
  for (int i = 0; i < n; i++) {
    int id = ids[i];
    if (nt_ref(nt, id, "receiver") >= 0) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!is_kernel_module_function(nm) && !kernel_private_method(nm))) continue;
    int k = bare_kernel_split_class(c, id, nm);
    if (k < 0) continue;
    if (comp_scope_of(c, id)->is_cmethod && ie_block_self_class_of(c, id) < 0) {
      nt_node_set_int(nt, id, "kernel_recv", 1);
      nt_node_set_int(nt, id, "bare_kernel_split", 1);
      nt_mark_builtin_call(nt, id);
      changed_cm = 1;
      continue;
    }
    split = sp_xrealloc(split, sizeof *split * (size_t)(ns + 1));
    ks = sp_xrealloc(ks, sizeof *ks * (size_t)(ns + 1));
    split[ns] = id; ks[ns++] = k;
  }
  int changed = changed_cm;
  /* (once the walk is done: they add nodes) */
  for (int i = 0; i < ns; i++) {
    int id = split[i], base = nt->count;
    const char *nm = nt_str(nt, id, "name");
    if (cplan_undef_first(c, id, ks[i], nm)) {
      /* (with no class below that has the name, the bare call finds no function, and raises) */
      if (!bare_kernel_below(c, id, ks[i], nm)) continue;
      bare_kernel_on_self(nt, id);
      comp_stamp_nodes_from(c, base, id);
      changed = 1;
      continue;
    }
    int guard = bare_kernel_guard(c, nt, id, ks[i], nm);
    if (guard < 0) continue;
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    int on = nt_clone_subtree(nt, id), off = nt_clone_subtree(nt, id);
    bare_kernel_on_self(nt, on);
    nt_node_set_int(nt, off, "kernel_recv", 1);
    nt_node_set_int(nt, off, "bare_kernel_split", 1);
    nt_mark_builtin_call(nt, off);
    int ys = fwd_new_node_like(nt, id, "StatementsNode"), no = fwd_new_node_like(nt, id, "StatementsNode");
    int el = fwd_new_node_like(nt, id, "ElseNode"), ifn = fwd_new_node_like(nt, id, "IfNode");
    int body = fwd_new_node_like(nt, id, "StatementsNode");
    nt_node_set_arr(nt, ys, "body", &on, 1);
    nt_node_set_arr(nt, no, "body", &off, 1);
    nt_node_set_ref(nt, el, "statements", no);
    nt_node_set_ref(nt, ifn, "predicate", guard);
    nt_node_set_ref(nt, ifn, "statements", ys);
    nt_node_set_ref(nt, ifn, "subsequent", el);
    nt_node_set_arr(nt, body, "body", &ifn, 1);
    sd_reset_keeping_arm(nt, id, "ParenthesesNode", 0);
    nt_node_set_ref(nt, id, "body", body);
    nt_node_set_int(nt, id, "node_line", line);
    nt_node_set_int(nt, id, "node_file", file);
    comp_stamp_nodes_from(c, base, id);
    for (int j = base; j < nt->count; j++) nt_pass_flag_set(nt, j, NT_PF_NODE_IN_PLACE);
    changed = 1;
  }
  free(split); free(ks);
  /* (a splatted printf waited for its arms: Kernel's is spread now, and so is one that is not parted) */
  changed |= an_spread_waiting_printf(c, 1);
  return changed;
}
/* Does every object call id can run on reach Object (cplan_self_reaches_object): a bare call's selves
   (cplan_bare_reaches_object), else each class its receiver can be, where the facts bound them */
static int mm_site_reaches_object(Compiler *c, int id) {
  int r = nt_ref(c->nt, id, "receiver");
  if (r < 0 || nt_kind(c->nt, r) == NK_SelfNode) return cplan_bare_reaches_object(c, id);
  const ClsSet *set = cls_fact_node(c, r);
  /* (a set with no bound, every class of the program by construction, is no evidence of a blank slate, as
     mm_split_declines has it of a computed receiver with none: a blank slate that arrives there takes the
     codegen's guard (emit_boxed_blank_slate_guard), or Object's arm where it has a method_missing, as every
     value from anywhere did before #13335; a bounded set that holds one keeps the split below. A method that the
     program gives Object itself is the exception: its def would run on a blank slate, whose method_missing takes it) */
  if (!set || set->all || cls_fact_unbounded(c, r)) {
    const char *nm = nt_str(c->nt, id, "name");
    if (!nm || mm_object_builtin_answers(nm) || cplan_root_method(c, id, "Object", nm, NULL) < 0) return 1;
    for (int k = 0; k < c->nclasses; k++)
      if ((c->classes[k].instantiated || c->classes[k].ctor_reachable) && class_is_blank_slate(c, k) && !comp_class_is_module(c, &c->classes[k]) &&
          mm_user(c, id, k) >= 0) return 0;
    return 1;
  }
  for (int k = cls_set_next(set, -1); k >= 0; k = cls_set_next(set, k))
    if (!cplan_self_reaches_object(c, k)) return 0;
  return 1;
}
/* Does method_missing scope mi raise BasicObject's error for a super that names another method than the call's
   (mms_rewrite's names_kept)? Its raise would not be the private-method error the closed call has. */
static int mm_super_renames(Compiler *c, int mi) {
  int d = mi >= 0 && mi < c->nscopes ? c->scopes[mi].body : -1;
  return d >= 0 && nt_pass_flag(c->nt, d, NT_PF_MM_SUPER_RAISE) && !nt_int(c->nt, d, "mm_super_names", 0);
}
/* The node each node of a split's copies copies, from the split's first new node (mm_copy.mark) on: a copy of the
   call's arguments or literal block for an arm, and a copy of its receiver. Each copy takes what its original holds
   (cls_fact_same) once the split is made, so a call in the method_missing arm's copy of the block is split by the
   classes its receiver can be, as the call it copies is; with no fact it was left as a builtin's call */
void mm_copy_start(Compiler *c, int mark) {
  AnDesugarCaches *ad = ad_caches(c);
  for (int k = 0; k < ad->mm_copy.hi; k++) ad->mm_copy.of[k] = -1;
  ad->mm_copy.hi = 0;
  ad->mm_copy.mark = mark;
}
void mm_copy_note(Compiler *c, const NodeTable *nt, int o, int n, int deep) {
  AnDesugarCaches *ad = ad_caches(c);
  /* (a receiver copy may be a read of the held receiver: of another kind, and no tree walked) */
  if (o < 0 || n < ad->mm_copy.mark || (deep && nt_kind(nt, o) != nt_kind(nt, n))) return;
  int k = n - ad->mm_copy.mark;
  if (k >= ad->mm_copy.cap) {
    int cap = ad->mm_copy.cap ? ad->mm_copy.cap : 256;
    while (cap <= k) cap *= 2;
    ad->mm_copy.of = sp_xrealloc(ad->mm_copy.of, sizeof(int) * (size_t)cap);
    for (int i = ad->mm_copy.cap; i < cap; i++) ad->mm_copy.of[i] = -1;
    ad->mm_copy.cap = cap;
  }
  ad->mm_copy.of[k] = o;
  if (k >= ad->mm_copy.hi) ad->mm_copy.hi = k + 1;
  if (!deep) return;
  NtChildIter io = nt_children(nt, o), in = nt_children(nt, n);
  int co, cn;
  while (nt_child_next(nt, &io, &co) && nt_child_next(nt, &in, &cn)) mm_copy_note(c, nt, co, cn, 1);
}
int mm_copy(Compiler *c, NodeTable *nt, int o) {
  int n = o >= 0 ? nt_clone_subtree(nt, o) : -1;
  mm_copy_note(c, nt, o, n, 1);
  return n;
}
/* The facts of the split's copies, in the order of their nodes, as cls_fact_same extends the facts */
void mm_copy_facts(Compiler *c, int count) {
  AnDesugarCaches *ad = ad_caches(c);
  for (int k = 0; k < ad->mm_copy.hi && ad->mm_copy.mark + k < count; k++)
    if (ad->mm_copy.of[k] >= 0) cls_fact_same(c, ad->mm_copy.mark + k, ad->mm_copy.of[k]);
}
/* Does the split of call id decline it, leaving the call as written: an unbounded computed receiver, a call
   outside a statement, a held receiver outside a scope, or a missing class with no name? */
/* Is call id in a block literal whose self is read at run time (ie_rself_literal marks its body)? A node an
   earlier split made may be a parent past the map (pmax): the map is made again, as the climb below does */
static int mm_in_rself_literal(const NodeTable *nt, int id, int **parentp, int *pmaxp) {
  if (!*parentp || id >= *pmaxp) {
    free(*parentp);
    *parentp = an_parent_map(nt);
    if (!*parentp) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    *pmaxp = nt->count;
  }
  for (int d = (*parentp)[id], n = 0; d >= 0 && n < 100000; n++) {
    if (d >= *pmaxp) {
      free(*parentp);
      *parentp = an_parent_map(nt);
      if (!*parentp) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
      *pmaxp = nt->count;
      d = (*parentp)[id];
      continue;
    }
    NodeKind k = nt_kind(nt, d);
    if (k == NK_BlockNode || k == NK_LambdaNode) {
      int body = nt_ref(nt, d, "body");
      return body >= 0 && nt_int(nt, body, "ie_rself_lit", 0);
    }
    if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode) return 0;
    d = (*parentp)[d];
  }
  return 0;
}
static int mm_split_declines(Compiler *c, int id, int r, int blk, int reread, int str_arm, int guard,
                             int typed_builtin, int top_only_nil,
                             const int *parent, const int *miss, int nmiss) {
  const NodeTable *nt = c->nt;
  /* (an unbounded computed receiver gives no class evidence for a split,
     but an assignment left unsplit loses its value on a missing class) */
  /* (a receiver typed as one class of the program's is evidence: the
     call is planned on that class, which misses nm; so is a class that
     misses nm in the receiver's facts, which an unbounded set names as
     one the value may be: `id(w).size` where a method_missing forwarding
     with a rest splat may hand id anything) */
  if (!reread && !str_arm && !typed_builtin && !nt_int(nt, id, "attr_write", 0) && cls_fact_unbounded(c, r) &&
      !ty_is_object(infer_type(c, r)) && nmiss == 0) return 1;
  /* (a literal block goes to both calls, the method_missing arm's a copy;
     when only nil can reach the else arm, the block belongs solely to the
     method_missing arm) */
  (void)blk; (void)top_only_nil;
  if (!parent || parent[id] < 0) return 1;
  if ((!reread || guard) && !comp_scope_of(c, id)) return 1;
  for (int i = 0; i < nmiss; i++) if (!c->classes[miss[i]].name) return 1;
  return 0;
}
/* Does a builtin class in set's bk part miss nm and reach a method_missing of the program's, its own or a
   module's (`class String; def method_missing`)? A literal's call then goes to that hook, as a whole rename has it. */
static int mm_bk_has_hook(Compiler *c, int id, const ClsSet *set, const char *nm) {
  int other = cls_bk_has(set, CLS_BK_OTHER);
  for (int k = 0; k < CORE_N; k++) {
    if (!other && !cls_bk_has(set, k)) continue;
    int ci = comp_core_class(c, k);
    if (ci >= 0 && ci < c->nclasses && mm_user(c, id, ci) >= 0 && !mm_answers(c, id, ci, nm, 0)) return 1;
  }
  return 0;
}
/* Does class k answer call id's nm only by Kernel's function, which is closed to the call (cplan_kernel_fn_closed):
   no method of its chain or of the builtin above it has the name? Then method_missing takes the call. */
static int mm_kernel_closed(Compiler *c, int id, int k, const char *nm) {
  return cplan_kernel_fn_closed(c, id, k, nm) && !mm_defines(c, id, k, nm) && !mm_builtin_above_answers(c, k, nm, 0);
}
static int mm_user_cached(Compiler *c, int id, int k, const int *mm_cls_cache) {
  if (k < 0 || k >= c->nclasses) return -1;
  int v = mm_cls_cache[k];
  v = v == -2 ? mm_user(c, id, k) : v;
  /* (an undef_method :method_missing in force at the call takes the hook away: the call raises for its own name) */
  if (v >= 0 && id >= 0 && cplan_undef_before(c, id, k, METHOD_MISSING_NAME)) return -1;
  return v;
}
static int mm_set_intersects_bits(const ClsSet *s, const unsigned long long *bits, int nwords) {
  for (int p = 0; p < s->nw; p++) {
    int wi = s->wi[p];
    if (wi < nwords && (s->w[p] & bits[wi])) return 1;
  }
  return 0;
}
/* Does class k's class side answer nm by an accessor rather than a def (`class << self; attr_reader :token`,
   or its writer for a name's base), on k or a class above it? An accessor is no def scope, which
   comp_cmethod_in_chain alone would miss. */
static int cmethod_chain_has_accessor(Compiler *c, int k, const char *nm) {
  const char *wbase = setter_base(nm);
  int is_wr = wbase != NULL;
  for (int cid = k; cid >= 0 && cid < c->nclasses; cid = c->classes[cid].parent) {
    ClassInfo *ci = &c->classes[cid];
    /* (a reader or a writer declared, not the class ivar's storage mark, which a writer alone sets) */
    if (comp_is_sg_reader(ci, nm) || (is_wr && comp_is_sg_writer(ci, wbase))) return 1;
  }
  return 0;
}
/* ...and whether a Struct or Data class up k's chain generates nm for its
   singleton (new, [], members, inspect, a Struct's keyword_init?): the
   record's, not the hook's, as in CRuby */
static int cmethod_chain_has_record_cmethod(Compiler *c, int k, const char *nm) {
  for (int cid = k; cid >= 0 && cid < c->nclasses; cid = c->classes[cid].parent) {
    ClassInfo *ci = &c->classes[cid];
    if ((ci->is_struct || ci->is_data) && is_record_class_cmethod(nm, ci->is_data)) return 1;
  }
  return 0;
}
/* Both a constant receiver and a computed class value may end up
   calling the hook. A pinned target belongs to the original name. */
static void mm_retarget_class_call(Compiler *c, NodeTable *nt, int id, int args, int mark) {
  const char *nm = mm_told_name(nt, id, nt_str(nt, id, "name"));
  /* (a hook's super names a bare call as CRuby does: "undefined local variable or method") */
  int vcall = args < 0 && nt_ref(nt, id, "receiver") < 0 && nt_int(nt, id, "vcall", 0);
  int sym = fwd_new_node_like(nt, id, "SymbolNode");
  nt_node_set_str(nt, sym, "value", nm);
  comp_sym_intern(c, nm);
  if (args < 0) nt_node_set_ref(nt, id, "arguments", args = fwd_new_node_like(nt, id, "ArgumentsNode"));
  nt_arr_prepend(nt, args, "arguments", sym);
  cplan_ver_unpin(c, id);
  nt_node_set_str(nt, id, "written_name", nm);
  nt_node_set_str(nt, id, "name", "method_missing");
  nt_set_ignore_visibility(nt, id, 1);
  mm_why_mark(nt, id, vcall ? MM_WHY_VCALL : MM_WHY_NONE);
  nt_pass_flag_set(nt, id, NT_PF_MM_SPLIT);
  comp_stamp_nodes_from(c, mark, id);
}

/* A receiver with a hook still answers its builtin and user methods. */
/* May the program take a method_missing away: an undef, remove_method or undef_method that can name it? With sends,
   also a send of one of those, or a send or call whose name it does not write out */
static int mm_hook_may_go(const NodeTable *nt, int sends) {
  int n = 0;
  NT_FOREACH_KIND(nt, NK_UndefNode, u) {
    const int *av = nt_arr(nt, u, "names", &n);
    for (int i = 0; i < n; i++) {
      const char *s = nt_str(nt, av[i], "value");
      if (!s || sp_streq(s, "method_missing")) return 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn && sends) return 1;
    const int *av = cn ? nt_call_args(nt, id, &n) : NULL;
    /* (with sends: a send of undef_method or remove_method, or of a name it does not write out, too) */
    if (cn && sends && is_send_family(cn) && n > 0) {
      NodeKind k = nt_kind(nt, av[0]);
      const char *v = k == NK_SymbolNode ? nt_str(nt, av[0], "value") : k == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
      if (!v) return 1;
      cn = v; av++; n--;
    }
    if (!cn || (!sp_streq(cn, "remove_method") && !sp_streq(cn, "undef_method"))) continue;
    for (int i = 0; i < n; i++) {
      NodeKind k = nt_kind(nt, av[i]);
      const char *s = k == NK_SymbolNode ? nt_str(nt, av[i], "value") : k == NK_StringNode ? nt_str(nt, av[i], "content") : NULL;
      if (!s || sp_streq(s, "method_missing")) return 1;
    }
  }
  return 0;
}
/* Has the def node d run by the time id does: d stands higher up in a statement list id is in, or in a class or
   module body there, with no branch between? */
static int mm_def_ran_before(const NodeTable *nt, const int *parent, int d, int id) {
  for (int dc = d; parent[dc] >= 0; dc = parent[dc]) {
    int list = parent[dc];
    if (nt_kind(nt, list) == NK_StatementsNode) {
      int ic = id;
      while (ic >= 0 && parent[ic] != list) ic = parent[ic];
      if (ic >= 0) {
        int n = 0;
        const int *st = nt_arr(nt, list, "body", &n);
        for (int i = 0; i < n && st[i] != ic; i++)
          if (st[i] == dc) return 1;
        return 0;
      }
    }
    NodeKind k = nt_kind(nt, list);
    if (k != NK_StatementsNode && k != NK_ClassNode && k != NK_ModuleNode && k != NK_SingletonClassNode) return 0;
  }
  return 0;
}
/* Is the hook's def d in a module k extends only after id, or one no `extend` written ahead of id names? */
static int mm_extend_behind(Compiler *c, const int *parent, int d, int id, int k) {
  const NodeTable *nt = c->nt;
  int p = parent[d];
  while (p >= 0 && nt_kind(nt, p) != NK_ModuleNode && nt_kind(nt, p) != NK_ClassNode) p = parent[p];
  if (p < 0 || nt_kind(nt, p) != NK_ModuleNode) return 0;
  int m = const_node_class_index(c, nt_ref(nt, p, "constant_path"));
  if (m == k) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, x) {
    const char *cn = nt_str(nt, x, "name");
    if (!cn || !sp_streq(cn, "extend") || nt_ref(nt, x, "receiver") >= 0) continue;
    int n = 0;
    const int *av = nt_call_args(nt, x, &n);
    for (int i = 0; i < n; i++)
      if (nt_is_const_ref_kind(nt_kind(nt, av[i])) && const_node_class_index(c, av[i]) == m &&
          mm_def_ran_before(nt, parent, x, id))
        return 0;
  }
  return 1;
}
/* Is id, in the body of class k, a call k's method_missing takes: a name no method of Object's, Kernel's or
   Module's has, and a hook without `super` that is defined by then? */
static int mm_body_hook_call(Compiler *c, int id, int k, const char *nm, const int *parent) {
  const NodeTable *nt = c->nt;
  Scope *s = comp_scope_of(c, id);
  if (!s || s != &c->scopes[0] || k == c->toplevel_class) return 0;
  /* (nor a call of the compiler's own, __mm_why_set's among them) */
  if (bop_kernel_internal(nm) || is_codegen_intrinsic_name(nm) || strncmp(nm, "__enum_", 7) == 0) return 0;
  const char *own = NULL;
  if (call_target(c, id, -1, nm, CT_TOP, NULL) >= 0 || builtin_object_method_known(nm) || is_kernel_module_function(nm) ||
      core_method_vis(comp_class_is_module(c, &c->classes[k]) ? "Module" : "Class", nm, 1, &own))
    return 0;
  int mi = call_target(c, id, k, "method_missing", CT_CMETHOD, NULL);
  int d = mi >= 0 ? c->scopes[mi].def_node : -1;
  return d >= 0 && nt_kind(nt, d) == NK_DefNode && !mm_scope_has_super(c, mi) &&
         !nt_pass_flag(nt, c->scopes[mi].body, NT_PF_MM_SUPER_RAISE) && mm_def_ran_before(nt, parent, d, id) &&
         !mm_extend_behind(c, parent, d, id, k) && !mm_hook_may_go(nt, 0);
}
/* Is k's class-side method_missing there, as the one def it is at the load's end, from every point where a call
   that can reach Object's method nm can first run: each call of the name and each send whose name it does not
   write out, wherever it stands (a method body's from the def that makes that method, elab_point_from)? Object's
   entry for nm is one function that all of them reach with self K, so its arm for K must hold for each. */
static int mm_cside_hook_sure(Compiler *c, int k, const char *nm) {
  const NodeTable *nt = c->nt;
  LoadPoint end = { -1, -1, -1 };
  const LrDef *last = NULL;
  if (mm_hook_may_go(nt, 1) || elab_method_at(c, k, "method_missing", 1, end, &last) != ELAB_YES || !last) return 0;
  /* (a name the program writes as a Symbol or a String, `:foo.to_proc`, `K.method(:foo)`, `alias_method
     :method_missing, :x`, reaches the entry or the hook by a way no call of the name shows) */
  static const NodeKind lits[] = { NK_SymbolNode, NK_StringNode };
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, lits[q], y) {
      const char *v = nt_str(nt, y, q ? "content" : "value");
      if (v && (sp_streq(v, nm) || is_method_missing_method(v))) return 0;
    }
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, al) { (void)al; return 0; }
  NT_FOREACH_KIND(nt, NK_CallNode, cl) {
    const char *cn = nt_str(nt, cl, "name");
    if (!cn) return 0;
    if (!sp_streq(cn, nm)) {
      if (!is_send_family(cn) && !sp_streq(cn, "method") && !sp_streq(cn, "public_method") && !sp_streq(cn, "instance_method")) continue;
      int an = 0;
      const int *av = nt_call_args(nt, cl, &an);
      NodeKind ak = an ? nt_kind(nt, av[0]) : NK_NilNode;
      const char *v = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
      if (v && !sp_streq(v, nm)) continue;
    }
    LoadPoint pf = elab_point_from(c, cl);
    const LrDef *d = NULL;
    if (pf.region < 0 || elab_method_at(c, k, "method_missing", 1, pf, &d) != ELAB_YES || d != last) return 0;
  }
  return 1;
}
/* Does the hook's def d stand in the same class body as the def of the method that id is in, with nothing but defs
   between the two? No call can come between them, so it is as good as defined first. */
static int mm_defs_side_by_side(const NodeTable *nt, const int *parent, int def, int d) {
  int list = def >= 0 ? parent[def] : -1, n = 0, in = 0;
  if (list < 0 || parent[d] != list || nt_kind(nt, list) != NK_StatementsNode) return 0;
  const int *st = nt_arr(nt, list, "body", &n);
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, st[i]) != NK_DefNode) { if (in) return 0; continue; }
    if (st[i] == def || st[i] == d) { if (in) return 1; in = 1; }
  }
  return 0;
}
/* Is id, a call on self in a class method of class k, one that k's method_missing takes: a name no method of Object's,
   Kernel's or Module's has, nor a class method of a class below k (self may be that class), and a hook that is there
   from the first time the method can run? */
static int mm_cmethod_hook_call(Compiler *c, int id, int k, const char *nm, const int *parent) {
  const NodeTable *nt = c->nt;
  const Scope *cm = NULL;
  if (k == c->toplevel_class || cplan_site_self_class(c, id, &cm) != k || !cm || !cm->is_cmethod) return 0;
  /* (a class method k has answers it: mm_class_call_missing's own test, made here ahead of the walk for the hook's def,
     which most calls on self would pay for nothing) */
  MethodLookup own_ml; memset(&own_ml, 0, sizeof own_ml);
  int own_mi = call_target(c, id, k, nm, CT_CMETHOD, &own_ml);
  if ((own_mi >= 0 || own_ml.unsure || cmethod_chain_has_accessor(c, k, nm) || cmethod_chain_has_record_cmethod(c, k, nm)) &&
      !cplan_cmethod_undef_at(c, id, k, nm)) return 0;
  /* (a block an instance_eval or instance_exec may run has another self: self_class_body's test) */
  if (!c->ie_map.cls || id >= c->ie_map.cap || ie_class_of(c, id) != -1 || ie_rebound_node(c, id) || ie_nonobj_node(c, id) ||
      ie_pending_node(c, id)) return 0;
  /* (nor a call of the compiler's own) */
  if (bop_kernel_internal(nm) || is_codegen_intrinsic_name(nm) || (id >= c->parsed_nodes && strncmp(nm, "__", 2) == 0)) return 0;
  const char *own = NULL;
  if (call_target(c, id, -1, nm, CT_TOP, NULL) >= 0 || builtin_object_method_known(nm) || is_kernel_module_function(nm) ||
      core_method_vis(comp_class_is_module(c, &c->classes[k]) ? "Module" : "Class", nm, 1, &own))
    return 0;
  int nd = 0;
  const int *ds = comp_descendants(c, k, &nd);
  for (int i = 0; i < nd; i++)
    if (ds[i] != k && (call_target(c, id, ds[i], nm, CT_CMETHOD, NULL) >= 0 || cmethod_chain_has_accessor(c, ds[i], nm))) return 0;
  int mi = call_target(c, id, k, "method_missing", CT_CMETHOD, NULL);
  int d = mi >= 0 ? c->scopes[mi].def_node : -1;
  if (d < 0 || nt_kind(nt, d) != NK_DefNode || mm_hook_may_go(nt, 0)) return 0;
  /* (a subclass's copy of the method, too: a hook that is there where the method was written answers until the
     subclass's own replaces it, as any override does) */
  LoadPoint from = elab_point_from(c, cm->def_node);
  for (int q = k, hops = 0; q >= 0 && q < c->nclasses && hops < 64; q = c->classes[q].parent, hops++) {
    int qi = call_target(c, id, q, "method_missing", CT_CMETHOD, NULL);
    int qd = qi >= 0 ? c->scopes[qi].def_node : -1;
    if (qd < 0) return 0;
    if (mm_defs_side_by_side(nt, parent, cm->def_node, qd)) return 1;
    if (from.region >= 0 && elab_method_at(c, q, "method_missing", 1, from, NULL) == ELAB_YES) return 1;
  }
  return 0;
}
/* Does an `extend` place module m on class or module k's class-object lookup path where call point p runs: an extend
   of k, or for a class of a superclass, Object and BasicObject among them (a class's singleton class descends from
   each superclass's): 1 where the record shows it has run at p, 2 where it may have (`extend Q if ...`), 0 where it
   has not or there is none. A module's singleton class descends from Module, so only its own extends count there. */
/* (a call with no point of its own, in a method body, a lambda or a block run later, may run at any time from the
   point of the statement that makes it, elab_point_from: an extend that ran there has run at every call, and one that
   runs only later may or may not have) */
/* (an extend of a class body under a condition, `class Object; extend Q if c; end`, is a branch the program may never
   take: where every extend that mixes m into u is so, each raises NotImplementedError where it runs, mm_ext_raise, and
   none counts for the call) */
static const int *mm_cur_parent;
static int mm_saw_soft, mm_saw_hard;
/* (the call mm_class_call_missing asks for: one that reads an extend marked below as not run is guarded, mm_cond_guard) */
static int mm_cur_call = -1;
/* (pairs of a node and a module m: an extend that mixes m in, which a mark `$__spinel_mmc<m> = true` comes ahead of,
   and a call that read those extends as not run, which raises where that mark is set; done once placed) */
typedef struct { int node, m, done; } MmGuard;
static MmGuard *mm_gext, *mm_gcall;
static int mm_ngext, mm_ngcall, mm_capgext, mm_capgcall;
static void mm_guard_add(MmGuard **v, int *n, int *cap, int node, int m) {
  for (int i = 0; i < *n; i++) if ((*v)[i].node == node && (*v)[i].m == m) return;
  if (*n == *cap) { *cap = *cap ? *cap * 2 : 16; *v = sp_xrealloc(*v, sizeof **v * (size_t)*cap); }
  (*v)[(*n)++] = (MmGuard){ node, m, 0 };
}
static void mm_guard_name(char *g, size_t sz, int m) { snprintf(g, sz, "$__spinel_mmc%d", m); }
/* (a rescue around the extend could catch the raise and run on as if the extend had not been made: one in its class
   body, or one around the class body, `begin; class Object; extend Q if c; end; rescue NotImplementedError; end`. An
   extend in a file another file requires may have such a rescue around the require, so only the main file's count) */
static int mm_extend_rescued(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  const int *par = mm_cur_parent;
  if (!par || n < 0) return 1;
  int top = n;
  for (int x = par[n], d = 0; x >= 0 && d < 1 << 20; x = par[x], d++) {
    int k = nt_kind(nt, x);
    if (k == NK_RescueModifierNode || (k == NK_BeginNode && nt_ref(nt, x, "rescue_clause") >= 0) || k == NK_DefNode ||
        nt_is_block_kind(k) || k == NK_LambdaNode) return 1;
    top = x;
  }
  return top != nt_root(nt, 0);
}
/* 0 where some extend that mixes m into u is not one of a class body under a condition with no rescue around it; 2
   where each such extend is marked to raise (mm_ext_raise) or raises already (mm_ext_done); else 1, and with mark set,
   each is marked */
static int mm_extend_cond_only(Compiler *c, int u, int m, int mark) {
  const NodeTable *nt = c->nt;
  int nmx = 0, any = 0, open = 0;
  const LrMixin *mx = elab_class_mixins(c, u, &nmx);
  for (int i = 0; i < nmx; i++) {
    if (mx[i].kind != LR_EXTEND) continue;
    int mod = elab_mixin_module(c, &mx[i]);
    if (mod < 0 || mod >= c->nclasses || !comp_mixes_in(c, mod, m, 1)) {
      if (mod < 0) return 0;
      continue;
    }
    int n = mx[i].node, recv = n >= 0 ? nt_ref(nt, n, "receiver") : -2;
    if (n >= 0 && (nt_int(nt, n, "mm_ext_done", 0) || nt_int(nt, n, "mm_ext_raise", 0))) { any = 1; continue; }
    if (!mx[i].cond || mx[i].body > 0 || mx[i].unplaced || mx[i].may || n < 0 || nt_kind(nt, n) != NK_CallNode ||
        !nt_name_is(nt, n, SYM_EXTEND) || (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) ||
        elab_mixin_block_run(c, &mx[i]) != ELAB_MIXBLK_NONE || mm_extend_rescued(c, n))
      return 0;
    any = open = 1;
  }
  if (!any) return 0;
  if (!open) return 2;
  for (int i = 0; mark && i < nmx; i++) {
    if (mx[i].kind != LR_EXTEND) continue;
    int mod = elab_mixin_module(c, &mx[i]);
    if (mod >= 0 && comp_mixes_in(c, mod, m, 1) && !nt_int(nt, mx[i].node, "mm_ext_raise", 0) && !nt_int(nt, mx[i].node, "mm_ext_done", 0))
      nt_node_set_int((NodeTable *)nt, mx[i].node, "mm_ext_raise", mod + 1);
  }
  return 1;
}
static int mm_extend_at_1(Compiler *c, int u, int m, LoadPoint p, LoadPoint from);
static int mm_extend_at(Compiler *c, int u, int m, LoadPoint p, LoadPoint from) {
  const ClassInfo *ui = &c->classes[u];
  /* (an extend that a refusal below made raise counts for no call; one that may yet be made so counts as one that may
     have run, mm_saw_soft) */
  int co = mm_extend_cond_only(c, u, m, 0);
  int r = mm_extend_at_1(c, u, m, p, from);
  /* (the call reads the marked extend as one not run: it raises where the extend has begun, mm_cond_guard) */
  if (co == 2) {
    if (r && mm_cur_call >= 0) {
      int nmx = 0;
      const LrMixin *mx = elab_class_mixins(c, u, &nmx);
      for (int i = 0; i < nmx; i++) {
        if (mx[i].kind != LR_EXTEND || mx[i].node < 0) continue;
        int mod = elab_mixin_module(c, &mx[i]);
        if (mod >= 0 && mod < c->nclasses && comp_mixes_in(c, mod, m, 1))
          mm_guard_add(&mm_gext, &mm_ngext, &mm_capgext, mx[i].node, m);
      }
      mm_guard_add(&mm_gcall, &mm_ngcall, &mm_capgcall, mm_cur_call, m);
    }
    return 0;
  }
  if (r == 2) { if (co == 1) mm_saw_soft = 1; else mm_saw_hard = 1; }
  return r;
}
static int mm_extend_at_1(Compiler *c, int u, int m, LoadPoint p, LoadPoint from) {
  const ClassInfo *ui = &c->classes[u];
  for (int e = 0; e < ui->nextended_mods; e++)
    if (comp_mixes_in(c, ui->extended_mods[e], m, 1)) {
      if (p.region < 0) {
        if (from.region >= 0 && elab_mixed_at(c, u, 1, m, from) == ELAB_YES) return 1;
        return elab_mixed_at(c, u, 1, m, p) == ELAB_NO ? 0 : 2;
      }
      int at = elab_mixed_at(c, u, 1, m, p);
      return at == ELAB_YES ? 1 : at == ELAB_NO ? 0 : 2;
    }
  return 0;
}
/* (a holder's history, and that of each module it mixes in, a prepended one too, whose method it may answer with) */
static int mm_changes_after(Compiler *c, int m, const char *nm, LoadPoint from) {
  if (elab_own_changes_after(c, m, nm, from)) return 1;
  for (int u = 0; u < c->nclasses; u++)
    if (u != m && comp_class_is_module(c, &c->classes[u]) && comp_mixes_in(c, m, u, 1) &&
        elab_own_changes_after(c, u, nm, from)) return 1;
  return 0;
}
/* (the builtins on every class object's lookup path, which a class's extend comes ahead of) */
static const int mm_cores[] = { CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT, CORE_MODULE, CORE_CLASS };
static int mm_core_mixes_in(Compiler *c, int m) {
  for (int i = 0; i < 5; i++) {
    int u = comp_core_class(c, mm_cores[i]);
    if (u >= 0 && u < c->nclasses && u != m && comp_mixes_in(c, u, m, 1)) return 1;
  }
  return 0;
}
/* (whether a builtin on every class object's path may hold m through any include or prepend, under a condition, in a
   method body or through a module that may itself mix m in: the modules that may mix m in, grown to a fixed point) */
static int mm_core_maybe_mixes(Compiler *c, int m) {
  int n = c->nclasses;
  if (m < 0 || m >= n) return 1;
  char *in = sp_xmalloc((size_t)n);
  memset(in, 0, (size_t)n);
  in[m] = 1;
  for (int grew = 1, pass = 0; grew && pass < n; pass++) {
    grew = 0;
    for (int u = 0; u < n; u++) {
      if (in[u] || !comp_class_is_module(c, &c->classes[u])) continue;
      int nmx = 0;
      const LrMixin *mx = elab_class_mixins(c, u, &nmx);
      for (int j = 0; j < nmx && !in[u]; j++) {
        if (mx[j].kind == LR_EXTEND || elab_mix_on_singleton(mx[j].kind)) continue;
        int mod = elab_mixin_module(c, &mx[j]);
        if (mod < 0 || mod >= n || in[mod]) { in[u] = 1; grew = 1; }
      }
    }
  }
  int r = 0;
  for (int i = 0; i < 5 && !r; i++) {
    int u = comp_core_class(c, mm_cores[i]), nmx = 0;
    if (u < 0 || u >= n) continue;
    const LrMixin *mx = elab_class_mixins(c, u, &nmx);
    for (int j = 0; j < nmx && !r; j++) {
      if (mx[j].kind == LR_EXTEND || elab_mix_on_singleton(mx[j].kind)) continue;
      int mod = elab_mixin_module(c, &mx[j]);
      if (mod < 0 || mod >= n || in[mod]) r = 1;
    }
  }
  free(in);
  return r;
}
/* (a mixin into a builtin on every class object's path, under a condition too, of a module that may mix m in: where it
   ran, a later extend of m changes no lookup) */
static int mm_core_may_mix_in(Compiler *c, int m) {
  return mm_core_mixes_in(c, m) || mm_core_maybe_mixes(c, m);
}
static int mm_extend_on_class_path(Compiler *c, int k, int m, int module_recv, LoadPoint p, LoadPoint from) {
  if (k < 0 || k >= c->nclasses) return 0;
  int oc = comp_core_class(c, CORE_OBJECT), bc = comp_core_class(c, CORE_BASIC_OBJECT), seen_o = 0, seen_b = 0, r = 0;
  for (int u = k, d = 0; u >= 0 && u < c->nclasses && d < c->nclasses && r != 1; u = c->classes[u].parent, d++) {
    int a = mm_extend_at(c, u, m, p, from);
    if (a > r || a == 1) r = a;
    seen_o |= u == oc; seen_b |= u == bc;
    if (module_recv || u == c->classes[u].parent) break;
  }
  if (module_recv || r == 1) return r;
  /* (a chain with no written root reaches Object and BasicObject; one that reaches BasicObject itself, `class K <
     BasicObject`, passes Object by) */
  for (int i = 0; i < 2 && r != 1; i++) {
    int u = i ? bc : oc;
    if ((i ? seen_b : seen_o || seen_b || class_is_blank_slate(c, k) == 1) || u < 0 || u >= c->nclasses) continue;
    int a = mm_extend_at(c, u, m, p, from);
    if (a == 1 || a > r) r = a;
  }
  return r;
}
/* Mark to raise each extend under a condition that puts module m on class or module k's class-object path
   (mm_extend_cond_only): 1 where one was marked */
/* (the classes as mm_extend_on_class_path reads them: Object stands on no path of a `class K < BasicObject`) */
static int mm_mark_cond_extends(Compiler *c, int k, int m, int module_recv) {
  int oc = comp_core_class(c, CORE_OBJECT), bc = comp_core_class(c, CORE_BASIC_OBJECT), any = 0, seen_o = 0, seen_b = 0;
  for (int u = k, d = 0; u >= 0 && u < c->nclasses && d < c->nclasses; u = c->classes[u].parent, d++) {
    any |= mm_extend_cond_only(c, u, m, 1) == 1;
    seen_o |= u == oc; seen_b |= u == bc;
    if (module_recv || u == c->classes[u].parent) break;
  }
  if (!module_recv)
    for (int i = 0; i < 2; i++) {
      int u = i ? bc : oc;
      if ((i ? seen_b : seen_o || seen_b || class_is_blank_slate(c, k) == 1) || u < 0 || u >= c->nclasses) continue;
      any |= mm_extend_cond_only(c, u, m, 1) == 1;
    }
  return any;
}
/* (the classes whose extends place a module on class or module k's class-object path, as mm_extend_on_class_path
   reads them, Object and BasicObject added for a class: up to cap, their number) */
static int mm_path_classes(Compiler *c, int k, int module_recv, int *path, int cap) {
  int np = 0;
  for (int u = k, d = 0; u >= 0 && u < c->nclasses && d < c->nclasses && np < cap - 2; u = c->classes[u].parent, d++) {
    path[np++] = u;
    if (module_recv || u == c->classes[u].parent) break;
  }
  if (!module_recv) {
    int oc = comp_core_class(c, CORE_OBJECT), bc = comp_core_class(c, CORE_BASIC_OBJECT);
    for (int i = 0; i < 2; i++) {
      int u = i ? bc : oc, dup = u < 0 || u >= c->nclasses;
      for (int j = 0; j < np && !dup; j++) dup = path[j] == u;
      if (!dup) path[np++] = u;
    }
  }
  return np;
}
/* Is every extend that places module m on class or module k's class-object path one of Object's or BasicObject's, made
   where Object, Kernel, BasicObject or Module (Class too, for a class) surely mixes m in already: CRuby's extend then adds no copy of m, and
   m stands behind them on the path (`class Object; include Q; end` and then `class Object; extend Q; end`)? */
static int mm_extend_noop(Compiler *c, int k, int m, int module_recv) {
  int path[64], any = 0, np = mm_path_classes(c, k, module_recv, path, 64);
  int oc = comp_core_class(c, CORE_OBJECT), bc = comp_core_class(c, CORE_BASIC_OBJECT);
  for (int i = 0; i < np; i++) {
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, path[i], &nmx);
    for (int j = 0; j < nmx; j++) {
      if (mx[j].kind != LR_EXTEND) continue;
      int mod = elab_mixin_module(c, &mx[j]);
      if (mod < 0 || mod >= c->nclasses) return 0;
      if (!comp_mixes_in(c, mod, m, 1)) continue;
      /* (only Object's and BasicObject's: the call plan reads a class's own extend of such a module as a copy ahead) */
      if (path[i] != oc && path[i] != bc) return 0;
      LoadPoint p = mx[j].node >= 0 ? elab_point_of(c, mx[j].node) : (LoadPoint){ -1, -1, -1 };
      if (p.region < 0 || mx[j].unplaced || mx[j].body > 0) return 0;
      int held = 0;
      for (int q = 0; q < 5 && !held; q++) {
        int cu = comp_core_class(c, mm_cores[q]);
        if (cu < 0 || cu >= c->nclasses || (module_recv && mm_cores[q] == CORE_CLASS)) continue;
        held = elab_mixed_at(c, cu, 0, m, p) == ELAB_YES;
      }
      if (!held) return 0;
      any = 1;
    }
  }
  return any;
}
/* (the statement of a class or module body, or of the main file's top level, that holds node n, where n stands alone
   there or as the argument of a visibility word, and each body around it is a class's or a module's, under no
   condition: -1 for another. With cond, an if or unless around it in the body counts too: the mark after it runs
   only where n did, `class Object; extend Q if c; end`) */
static int mm_plain_statement(Compiler *c, int n, int cond) {
  const NodeTable *nt = c->nt;
  const int *par = mm_cur_parent;
  if (!par || n < 0 || (!cond && elab_point_may(c, n)) || elab_point_partial(c, n)) return -1;
  int x = n;
  while (par[x] >= 0 && nt_kind(nt, par[x]) != NK_StatementsNode) {
    int p = par[x], k = nt_kind(nt, p);
    const char *w = k == NK_CallNode ? nt_str(nt, p, "name") : NULL;
    if (k == NK_ArgumentsNode ||
        (w && nt_ref(nt, p, "receiver") < 0 && nt_ref(nt, p, "block") < 0 &&
         (sp_streq(w, "private") || sp_streq(w, "public") || sp_streq(w, "protected") || sp_streq(w, "module_function")))) {
      x = p;
      continue;
    }
    return -1;
  }
  if (par[x] < 0) return -1;
  int top = x;
  for (int y = par[x]; y >= 0; y = par[y]) {
    int k = nt_kind(nt, y);
    if (k != NK_StatementsNode && k != NK_ClassNode && k != NK_ModuleNode && k != NK_ProgramNode &&
        !(cond && (k == NK_IfNode || k == NK_UnlessNode || k == NK_ElseNode))) return -1;
    top = y;
  }
  return top == nt_root(nt, 0) ? x : -1;
}
/* (the call's arguments run no code: a literal, a local or self read, a constant; an argument that calls could pause
   the call, `Fiber.yield`, after the switch is read and before the call runs, across the change) */
static int mm_switch_args_inert(const NodeTable *nt, int id) {
  int an = 0, args = nt_ref(nt, id, "arguments"), blk = nt_ref(nt, id, "block");
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  for (int i = 0; i <= an; i++) {
    int a = i < an ? av[i] : blk;
    if (a < 0) continue;
    NodeKind k = nt_kind(nt, a);
    if (i == an) {
      if (k == NK_BlockNode) continue;
      if (k != NK_BlockArgumentNode) return 0;
      a = nt_ref(nt, a, "expression");
      if (a < 0) continue;
      k = nt_kind(nt, a);
    }
    if (k == NK_IntegerNode || k == NK_FloatNode || k == NK_StringNode || k == NK_SymbolNode || k == NK_NilNode ||
        k == NK_TrueNode || k == NK_FalseNode || k == NK_LocalVariableReadNode || k == NK_SelfNode ||
        k == NK_ConstantReadNode)
      continue;
    return 0;
  }
  return 1;
}
/* May the program give some object a hook that runs inside a change's statement (method_added, extended, ...)? A def
   of such a name, the name as a Symbol or String anywhere (`define_singleton_method(:method_added)`, `alias`), or a
   call that may define a method by a name made at run time or run code from a String: 1 for any of them */
/* Is every hook a call on class k may reach there at point p: each class-side method_missing of k or a class above
   it defined before p by a def that surely runs, and no module's method_missing, which a later `extend` may place on
   k's path (`module H; def method_missing ...; end` and `class K; extend H; end`)? 0 where the record cannot say */
static int mm_hooks_ready(Compiler *c, int k, LoadPoint p) {
  if (p.region < 0) return 0;
  for (int s = an_scopes_named_first(c, "method_missing"); s >= 0; s = an_scopes_named_next(c, "method_missing", s)) {
    int d = c->scopes[s].def_node, cl = c->scopes[s].class_id, above = 0;
    if (!c->scopes[s].is_cmethod) {
      if (cl >= 0 && cl < c->nclasses && comp_class_is_module(c, &c->classes[cl])) return 0;
      continue;
    }
    for (int u = k, n = 0; u >= 0 && u < c->nclasses && n < c->nclasses && !above; u = c->classes[u].parent, n++) {
      above = u == cl;
      if (u == c->classes[u].parent) break;
    }
    if (!above && cl >= 0) continue;
    if (d < 0 || elab_point_may(c, d) || elab_cmp(elab_point_of(c, d), p) != PROG_BEFORE) return 0;
  }
  return 1;
}
/* pum_in is declared in analyze_desugar_mm.h */
/* May a visibility word name a method the source does not spell, `public(n)`, `public(*names)` or
   `send(:public, n)`? The record then cannot tell any name's visibility from the words it holds. */
static int mm_vis_word_unread(Compiler *c) {
  static const char *const words[] = { "private", "public", "protected", "module_function", "private_class_method",
                                       "public_class_method", NULL };
  static const char *const senders[] = { "send", "__send__", "public_send", NULL };
  const NodeTable *nt = c->nt;
  int n = 0;
  for (int w = 0; words[w]; w++)
    for (int id = an_calls_named_first(c, words[w]); id >= 0; id = an_calls_named_next(id)) {
      const int *av = nt_call_args(nt, id, &n);
      for (int i = 0; i < n; i++)
        if (!vis_arg_name(nt, av[i]) && nt_kind(nt, av[i]) != NK_DefNode) return 1;
    }
  for (int w = 0; senders[w]; w++)
    for (int id = an_calls_named_first(c, senders[w]); id >= 0; id = an_calls_named_next(id)) {
      const int *av = nt_call_args(nt, id, &n);
      if (n < 1) continue;
      const char *verb = vis_arg_name(nt, av[0]);
      /* (a verb the source does not spell may be a visibility word too) */
      if (!verb) return 1;
      int is_word = 0;
      for (int k = 0; words[k]; k++) if (!strcmp(verb, words[k])) is_word = 1;
      if (!is_word) continue;
      for (int i = 1; i < n; i++)
        if (!vis_arg_name(nt, av[i]) && nt_kind(nt, av[i]) != NK_DefNode) return 1;
    }
  return 0;
}
static int mm_switch_hook_may_be(const NodeTable *nt) {
  static const char *const HOOKS[] = { "method_added", "singleton_method_added", "extended", "extend_object",
    "included", "append_features", "prepended", "prepend_features", "method_removed", "method_undefined",
    "singleton_method_removed", "singleton_method_undefined", NULL };
  static const char *const DEFINERS[] = { "define_method", "define_singleton_method", "instance_eval", "class_eval",
    "module_eval", "class_exec", "module_exec", "instance_exec", "eval", "alias_method", NULL };
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (pum_in(nt_str(nt, d, "name"), HOOKS)) return 1;
  NT_FOREACH_KIND(nt, NK_SymbolNode, y) if (pum_in(nt_str(nt, y, "value"), HOOKS)) return 1;
  NT_FOREACH_KIND(nt, NK_StringNode, y) if (pum_in(nt_str(nt, y, "content"), HOOKS)) return 1;
  NT_FOREACH_KIND(nt, NK_CallNode, x) {
    const char *w = nt_str(nt, x, "name");
    if (!pum_in(w, DEFINERS)) continue;
    int an = 0;
    const int *av = nt_call_args(nt, x, &an);
    /* (an eval of a block: its defs are DefNodes, read above) */
    if (an == 0 && nt_ref(nt, x, "block") >= 0 && nt_kind(nt, nt_ref(nt, x, "block")) == NK_BlockNode &&
        strcmp(w, "define_method") && strcmp(w, "define_singleton_method") && strcmp(w, "alias_method")) continue;
    /* (a define_method or alias_method whose new name the source spells and is no hook's) */
    if (an >= 1 && (!strcmp(w, "define_method") || !strcmp(w, "define_singleton_method") || !strcmp(w, "alias_method"))) {
      NodeKind ak = nt_kind(nt, av[0]);
      const char *nm = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
      if (nm && !pum_in(nm, HOOKS)) continue;
    }
    return 1;
  }
  return 0;
}
/* A call in a body (no point of its own) that may run before or after one change, the sole one after the point that
   makes the body, which takes the call from Object's public method to the hook: the module's one extend onto the
   path, or the module's one entry of the name (`module Q; private def blorp = 1; end`). The statement of that change,
   where a mark after it tells the call at run time which side it runs on (mm_switch_rewrite); -1 where the call has
   no such change. Object, Kernel, BasicObject, Module and Class keep the name as they hold it at that point. */
static int mm_late_switch(Compiler *c, int k, int m, const char *nm, LoadPoint from, int module_recv) {
  if (from.region < 0 || mm_core_may_mix_in(c, m) || mm_hook_may_go(c->nt, 1) || !mm_hooks_ready(c, k, from)) return -1;
  /* (a hook the program defines may run inside the change's statement, between the def and its word, `private def`,
     or before the extend is done: the mark after the statement would be late for a call it makes) */
  if (mm_switch_hook_may_be(c->nt)) return -1;
  /* (each class-side method_missing of k or a class above it is defined before the point: the call has the hook on
     either side) */
  for (int s = an_scopes_named_first(c, "method_missing"); s >= 0; s = an_scopes_named_next(c, "method_missing", s)) {
    int d = c->scopes[s].def_node, above = 0;
    if (!c->scopes[s].is_cmethod) continue;
    for (int u = k, n = 0; u >= 0 && u < c->nclasses && n < c->nclasses && !above; u = c->classes[u].parent, n++) {
      above = u == c->scopes[s].class_id;
      if (u == c->classes[u].parent) break;
    }
    if (!above && c->scopes[s].class_id >= 0) continue;
    if (d < 0 || elab_point_may(c, d) || elab_cmp(elab_point_of(c, d), from) != PROG_BEFORE) return -1;
  }
  for (int q = 0; q < 5; q++) {
    int u = comp_core_class(c, mm_cores[q]);
    if (u >= 0 && u < c->nclasses && elab_own_changes_after(c, u, nm, from)) return -1;
  }
  int oc = comp_core_class(c, CORE_OBJECT);
  if (oc < 0 || oc >= c->nclasses || elab_method_at(c, oc, nm, 0, from, NULL) != ELAB_YES) return -1;
  /* (a module m mixes in holds no entry of the name) */
  for (int u = 0; u < c->nclasses; u++) {
    int l = -1;
    if (u != m && comp_class_is_module(c, &c->classes[u]) && comp_mixes_in(c, m, u, 1) &&
        elab_own_entries(c, u, nm, from, &l) != 0) return -1;
  }
  int late_def = -1, ne = elab_own_entries(c, m, nm, from, &late_def);
  if (ne < 0) return -1;
  int path[64], next = 0, late_ext = -1, late_cond = 0, np = mm_path_classes(c, k, module_recv, path, 64);
  /* (no class on the path has a class-side entry of the name, a word among them, `K.public_class_method :blorp`) */
  for (int i = 0; i < np; i++)
    if (elab_own_has(c, path[i], nm, 1)) return -1;
  for (int i = 0; i < np; i++) {
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, path[i], &nmx);
    for (int j = 0; j < nmx; j++) {
      if (mx[j].kind != LR_EXTEND) continue;
      int mod = elab_mixin_module(c, &mx[j]);
      if (mod < 0 || mod >= c->nclasses) return -1;
      if (!comp_mixes_in(c, mod, m, 1)) continue;
      if (mod != m || mx[j].body > 0 || mx[j].unplaced || mx[j].may || mx[j].node < 0 ||
          elab_mixin_block_run(c, &mx[j]) != ELAB_MIXBLK_NONE) return -1;
      int at = elab_cmp(elab_point_of(c, mx[j].node), from);
      if (at == PROG_UNKNOWN || at == PROG_SAME) return -1;
      next++;
      /* (an extend under a condition, ahead of the point too: the mark after it tells whether it ran) */
      if (at == PROG_AFTER || mx[j].cond) { late_ext = mx[j].node; late_cond = mx[j].cond; }
    }
  }
  /* (the one extend after the point, the module's history all ahead of it; or the extends all ahead of it and the
     module's one entry after it: before the change, Object's public method answers) */
  if (late_ext >= 0 && next == 1 && late_def < 0) return mm_plain_statement(c, late_ext, late_cond);
  if (late_ext < 0 && late_def >= 0 && ne == 1 && next >= 1) return mm_plain_statement(c, late_def, 0);
  return -1;
}
/* (does a class on k's class object path have an extend: the module it places may hold the name) */
static int mm_path_has_extend(Compiler *c, int k) {
  if (k < 0 || k >= c->nclasses) return 1;
  int path[64], np = mm_path_classes(c, k, comp_class_is_module(c, &c->classes[k]), path, 64);
  if (np >= 64) return 1;
  for (int i = 0; i < np; i++) {
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, path[i], &nmx);
    for (int j = 0; j < nmx; j++) if (mx[j].kind == LR_EXTEND) return 1;
  }
  return 0;
}
static int mm_class_call_missing(Compiler *c, int id, int r, int k, const char *nm, const int *parent) {
  const NodeTable *nt = c->nt;
  mm_cur_parent = parent;
  mm_cur_call = id;
  /* (a call under defined? is asked, not made: where an extend on the class object's path is in question, the
     rewrite would answer "method" or "expression" for it, so the call keeps the plain call's answer. With no extend
     there, the rewrite stays as on master, `defined?(K.foo.size)` with a `respond_to_missing?`) */
  int under_defined = 0;
  for (int u = parent[id], n = 0; u >= 0 && n < nt->count && !under_defined; u = parent[u], n++)
    under_defined = nt_kind(nt, u) == NK_DefinedNode;
  if (under_defined && mm_path_has_extend(c, k)) return 0;
  int pubsend = nt_vis_enforce(nt, id);
  int outside = (r >= 0 && nt_kind(nt, r) != NK_SelfNode) || pubsend;
  if (r >= 0 && nt_kind(nt, r) == NK_SelfNode && !pubsend) {
    if (!mm_body_hook_call(c, id, k, nm, parent) && !mm_cmethod_hook_call(c, id, k, nm, parent)) return 0;
  }
  else if (!outside && !cplan_cmethod_undef_at(c, id, k, nm) && !mm_body_hook_call(c, id, k, nm, parent) &&
           !mm_cmethod_hook_call(c, id, k, nm, parent)) return 0;
  /* a public name the receiver's own kind answers, down its builtin chain, is the builtin's: Module's for a
     module, Class's for a class (`K.new`, `M.name`, `K.__id__`); a module has no `new`, so `M.new` reaches
     the hook, as in CRuby, and so does a private one (Kernel's `K.puts`, `K.printf`, `K.sleep`): a private
     method called on a receiver is missing to its caller, and CRuby's dispatch hands it to method_missing;
     a send or __send__ the lowering retargeted (send_blind) reaches the private one too (`K.send(:format, ..)`),
     unless an undef on the class side takes the name away (class_side_undef) */
  const char *own = NULL;
  int vis = core_method_vis(comp_class_is_module(c, &c->classes[k]) ? "Module" : "Class", nm, 1, &own);
  { int bclosed = vis == 1 && (cplan_cmethod_undef_at(c, id, k, nm) ||
                               (outside && cplan_cmethod_statically_closed(c, id, k, nm, -1, NULL)));
    if ((vis == 1 && !bclosed) || (vis > 1 && nt_send_blind(nt, id) && class_side_undef(c, id, k, nm) != 1)) return 0; }
  /* (the call's own ask of the plan, as the call would make it: the class side's chain at the call's point,
     not the tables' last definition; an answer for a body the fixpoint has not reached yet is no proof the
     name is missing, and the rewrite is not undone, so the call waits for a later round) */
  MethodLookup ml; memset(&ml, 0, sizeof ml);
  /* (an undef in force where the call runs takes the name away, whatever copy the tables keep for the calls
     before it: cplan_cmethod_undef_at; a statically closed explicit-receiver class method also dispatches to
     class-side method_missing in CRuby) */
  int mi = call_target(c, id, k, nm, CT_CMETHOD, &ml);
  int closed = outside && mi >= 0 && cplan_cmethod_statically_closed(c, id, k, nm, mi, &ml);
  if (!cplan_cmethod_undef_at(c, id, k, nm) && !closed &&
      (mi >= 0 || ml.unsure || cmethod_chain_has_accessor(c, k, nm) ||
       cmethod_chain_has_record_cmethod(c, k, nm))) return 0;
  /* (a class object is an Object too: a public method the program gives Object, Kernel or a module included in
     them answers the call ahead of the hook, as CRuby's lookup has it, under the instance side's
     rules: an undef or a private word in force at the call takes it away, mm_answers. A private or protected
     method the lookup meets first, the class's own singleton one (closed, or a private_class_method word on an
     inherited name) or Class's and Module's builtin one, ends the lookup there, and the call goes to the hook.
     A method that only BasicObject has is left to the hook's own rules: Object's chain stands in front of it) */
  int ahead = closed || (vis > 0 && own && (sp_streq(own, "Class") || sp_streq(own, "Module"))) ||
              (outside && mi < 0 && cplan_cmethod_statically_closed(c, id, k, nm, -1, NULL));
  if (!ahead && !cplan_cmethod_undef_at(c, id, k, nm) && an_user_defines_method(c, nm)) {
    /* (the instance side's pair: mm_answers, and mm_kernel_closed keeps a private Kernel builtin, `K.sleep`,
       missing to the caller. An undef_method in a Kernel reopening takes Kernel's method away from every
       object, a class too) */
    int oc = comp_core_class(c, CORE_OBJECT), kc = comp_core_class(c, CORE_KERNEL);
    LoadPoint cp = elab_point_of(c, id);
    /* (Object's own def, one the record proves ran, comes ahead of the modules Object includes: only Class,
       Module and Object's prepends stand in front of it. The record folds a reopened Kernel's defs into Object's
       own, so a name Kernel's reopening defines too is no proof, and an undef_method there still keeps the call
       at the hook) */
    int ownd = oc >= 0 && oc < c->nclasses && elab_object_own_version_at(c, nm, cp) == ELAB_YES;
    for (int s = an_scopes_named_first(c, nm); ownd && s >= 0; s = an_scopes_named_next(c, nm, s))
      if (c->scopes[s].def_node >= 0 && nt_int(nt, c->scopes[s].def_node, "kernel_def", 0)) ownd = 0;
    int stop = kc >= 0 && kc < c->nclasses && cplan_undef_before(c, id, kc, nm);
    /* (an undef_method in a Class or Module reopening stops the lookup there, ahead of Object; a module is no
       instance of Class, so only Module's stands on its path) */
    int first = comp_class_is_module(c, &c->classes[k]) ? 1 : 0;
    for (int s = first; s < 2 && !stop; s++) {
      int mc = comp_core_class(c, s ? CORE_MODULE : CORE_CLASS);
      if (mc >= 0 && mc < c->nclasses && cplan_undef_before(c, id, mc, nm)) stop = 1;
    }
    /* (a private or protected method of a module on the class object's lookup path, one that Class, Module,
       Object or Kernel mixes in, hides a public one behind it, Kernel's, so the call stays missing: where such a
       module holds the name so, the hook keeps the call, as before. A module only another builtin mixes in,
       String's, stands on no class object's path) */
    int maybe = -1, maybe_ext = 0, ext_first = -1;
    /* (a module an `extend` puts on the class object's own singleton path, ahead of Class, Module and Object, an
       extend of the class or of a class above it, `class Object; extend Q; end` for every class, holds the name
       first: a private or protected method, or an undef, there sends an explicit call to the hook. A public one
       answers the call itself, and so does a private one for a send, which ignores visibility: this rewrite lowers
       neither, so the call is refused (ext_first). An extend the record shows has not run at the call does not count;
       one that may have run makes the call refused below (maybe)) */
    int blind = nt_send_blind(nt, id), ext_hides = 0, ext_first_maybe = 0, ext_first_soft = 0, maybe_soft = 0;
    int nmaybe = 0, other_on = 0;
    LoadPoint cfrom = cp.region < 0 ? elab_point_from(c, id) : cp;
    for (int m = 0; m < c->nclasses && !stop; m++) {
      if (!comp_class_is_module(c, &c->classes[m])) continue;
      int mv = elab_method_vis_at(c, m, nm, 0, cp);
      /* (an undef in force where the call runs, not one a later reopening of the module writes) */
      int undef = cplan_undef_before(c, id, m, nm);
      /* (a module with an entry of the name whose visibility the record does not know at the call, a word under a
         condition, `private :x if c`, may hold it either way: refused, if an extend places it on the path) */
      if (mv < 0 && !undef) {
        if (elab_own_has(c, m, nm, 0) && elab_no_version_before(c, m, nm, 0, cp) != 1 &&
            mm_extend_on_class_path(c, k, m, first, cp, cfrom) && ext_first < 0) {
          ext_first = m; ext_first_maybe = 1; ext_first_soft = 0;
        }
        continue;
      }
      mm_saw_soft = mm_saw_hard = 0;
      int ext = mm_extend_on_class_path(c, k, m, first, cp, cfrom);
      int soft = ext == 2 && mm_saw_soft && !mm_saw_hard;
      /* (a call in a body asks the holder as of the load's end: where the module held the name otherwise at the point
         that makes the body, a later def, word, undef or include of the module, the call may run on either side) */
      if (ext == 1 && cp.region < 0 && (undef || cfrom.region < 0 || elab_method_vis_at(c, m, nm, 0, cfrom) != mv ||
                                        mm_changes_after(c, m, nm, cfrom))) ext = 2;
      /* (a module that Object, Kernel, BasicObject, Module or Class already mixes in stands behind them on the class
         object's path, and CRuby's extend of it is then a no-op: so where the record shows each extend made after
         such a mixin, mm_extend_noop, the extend places nothing; else the record does not say which came first) */
      if (ext && mm_core_mixes_in(c, m) && mm_extend_noop(c, k, m, first)) ext = 0;
      /* (a builtin that may hold the module, through an include under a condition or a module that may include it,
         `module R; include Q if c; end` with `class Object; include R; end`: the extend may place nothing, which the
         record does not tell, so the call is refused) */
      if (ext && ext_first < 0 && !mm_core_mixes_in(c, m) && mm_core_maybe_mixes(c, m)) {
        ext_first = m; ext_first_maybe = 1; ext_first_soft = 0;
      }
      /* (a program's own `extend` or `extend_object`, `class Module; def extend_object(o) = nil; end`, may make the
         extend place nothing: the record does not tell, so the call is refused) */
      if (ext && ext_first < 0 && (an_user_defines_method(c, "extend") || an_user_defines_method(c, "extend_object"))) {
        ext_first = m; ext_first_maybe = 1; ext_first_soft = 0;
      }
      /* (a module with no entry of its own of the name holds it through a module it mixes in, which the loop reads
         itself, extend and no-op alike: `module R; include Q; end` and `class Object; include Q; extend R; end`) */
      if (ext && !undef && !elab_own_has(c, m, nm, 0)) ext = 0;
      if (ext == 1 && mm_core_mixes_in(c, m)) ext = 2;
      /* (a module the holder mixes in that holds the name too, and that a core class mixes in already: CRuby's extend
         skips it as a repeat, so the holder's own entry, not the module's, decides, and the record's state of the
         holder reads the two as one, `module R; prepend Q; def x; end` with `class Object; include Q; extend R; end`:
         refused) */
      if (ext) {
        for (int p = 0; p < c->nclasses; p++) {
          if (p == m || !comp_class_is_module(c, &c->classes[p]) || !comp_mixes_in(c, m, p, 1)) continue;
          if (!elab_own_has(c, p, nm, 0) || !mm_core_mixes_in(c, p)) continue;
          if (ext_first < 0) { ext_first = m; ext_first_maybe = 1; ext_first_soft = 0; }
        }
      }
      /* (a protected holder answers a caller whose self is kind of the module, which this rewrite cannot read) */
      int prot = !undef && mv == SP_VIS_PROTECTED;
      if (prot && ext >= 1 && ext_first < 0) { ext_first = m; ext_first_maybe = 2; }
      if (ext == 2) nmaybe++;
      if (ext == 2 && maybe < 0) { maybe = m; maybe_ext = 1; maybe_soft = soft; }
      /* (a public holder an extend under a condition places ahead may answer first on the runs where it ran) */
      if (ext == 2 && !undef && (mv == SP_VIS_PUBLIC || blind) && ext_first < 0) { ext_first = m; ext_first_maybe = 1; ext_first_soft = soft; }
      if (ext != 1) continue;
      if (!undef && (mv == SP_VIS_PUBLIC || blind)) { if (ext_first < 0) ext_first = m; }
      else ext_hides = 1;
    }
    /* (a private holder, or one an extend under a condition may place, decides the call only where every word of the
       name is one the record reads: a word whose name the source does not spell, `n = :x; public(n) if c`, in the
       module or on a class of the path, may make it public: refused) */
    if (ext_first < 0 && (ext_hides || maybe_ext) && mm_vis_word_unread(c)) {
      char msg[320];
      snprintf(msg, sizeof msg, "a class-side call of `%s` with a class-side method_missing, where an extended module "
               "holds `%s` and a visibility word names a method the source does not spell", nm, nm);
      unsupported_feature_collect(c, id, msg);
      return 1;
    }
    /* (every module is read before a private one decides: the record's order of the extends is not asked, so a
       public module that may come first, `extend Q; extend R` with a public R, is refused whatever its place. So is
       one that a private module ahead of it hides, `module Q; include Z; private def blorp; end`: a refusal, not a
       wrong result) */
    /* (a class-side entry of the name on a class of the path, a word among them, `K.public_class_method :x`, sets the
       method's visibility on the class object over the extended module's: refused) */
    if (ext_first < 0 && ext_hides) {
      int path[64], np = mm_path_classes(c, k, first, path, 64);
      for (int i = 0; i < np && ext_first < 0; i++)
        if (elab_own_has(c, path[i], nm, 1)) {
          char msg[320];
          snprintf(msg, sizeof msg, "a class-side call of `%s` with a class-side method_missing, where an extended "
                   "module's private `%s` meets a class-side entry of the name on %s", nm, nm,
                   c->classes[path[i]].name ? c->classes[path[i]].name : "a class of the path");
          unsupported_feature_collect(c, id, msg);
          return 1;
        }
    }
    /* (a module an extend may place, or whose method may change at the call, may answer before a private one: the
       record does not read the order of the two extends, so the private one cannot decide the call alone. `extend R;
       extend Q` with a private R and a Q whose `x` turns public for a while: refused) */
    if (ext_first < 0 && ext_hides && nmaybe) {
      char msg[320];
      snprintf(msg, sizeof msg, "a class-side call of `%s` with a class-side method_missing, where an extended module's "
               "private `%s` meets another extended module whose `%s` the record cannot tell at the call", nm, nm, nm);
      unsupported_feature_collect(c, id, msg);
      return 1;
    }
    if (ext_first < 0 && ext_hides) {
      stop = 1;
      /* (the extend's module sends the call to the hook: the hook must be there at the call, else CRuby raises
         NoMethodError there, or a hook a later extend places answers) */
      if (!mm_hooks_ready(c, k, cfrom)) {
        char msg[320];
        snprintf(msg, sizeof msg, "a class-side call of `%s` that an extended module's private `%s` sends to a "
                 "class-side method_missing the record cannot show is defined at the call", nm, nm);
        unsupported_feature_collect(c, id, msg);
        return 1;
      }
    }
    /* (an extend under a condition the call would be refused for, `class Object; extend Q if c; end`, is a branch the
       program may never take: it raises NotImplementedError where it runs instead, and the call is asked again) */
    if (ext_first >= 0 && ext_first_maybe == 1 && ext_first_soft && mm_mark_cond_extends(c, k, ext_first, first))
      return mm_class_call_missing(c, id, r, k, nm, parent);
    if (ext_first >= 0) {
      char msg[320];
      snprintf(msg, sizeof msg, "a class-side call of `%s` with a class-side method_missing, where the %s`%s` of module %s, "
               "which an extend%s places on the class object's lookup path, %s first", nm,
               ext_first_maybe == 2 ? "protected " : "", nm,
               c->classes[ext_first].name ? c->classes[ext_first].name : "?",
               ext_first_maybe == 1 ? ", where the record cannot tell its order or the method's state at the call," : "",
               ext_first_maybe ? "may answer" : "answers");
      unsupported_feature_collect(c, id, msg);
      return 1;
    }
    for (int m = 0; m < c->nclasses && !stop; m++) {
      if (!comp_class_is_module(c, &c->classes[m])) continue;
      /* (the path is not asked first: it reads every class of the program for each module, and few modules hold a
         name privately) */
      int mv = elab_method_vis_at(c, m, nm, 0, cp);
      if (mv != SP_VIS_PRIVATE && mv != SP_VIS_PROTECTED) continue;
      int on = module_on_class_object_path(c, m, ownd, first);
      if (on && m != maybe) other_on = 1;
      if (on == 1) stop = 1;
      else if (on && maybe < 0) maybe = m;
    }
    /* (a def that the record proves is made, as a method body's call sees it, answers first. Such a call may still
       run before the def: Object's entry then has an arm for no version made yet that hands a class object to its
       own class-side hook (ver_end_cside_mm_arms), where the record proves that hook, its last def, is there from
       where any call of the name can first run, nothing in the program may take a method_missing away
       (mm_cside_hook_sure, cplan_cside_mm_note), and the hook is one an arm can call (cplan_cside_mm_hook_ok). A def
       that may not run, one under an `if`, leaves the call missing: the rewritten call has no class-side hook to
       fall back to) */
    const LrDef *answer = NULL;
    int om = !stop && oc >= 0 && oc < c->nclasses &&
             mm_answers(c, id, oc, nm, 0) && !mm_kernel_closed(c, id, oc, nm)
             ? elab_method_at(c, oc, nm, 0, cp, &answer) : ELAB_NO;
    /* A prepend can answer ahead of Object's guarded entry of the same name. */
    if (om == ELAB_YES && answer && !root_guard_admits_def(c, answer->node, NULL)) om = ELAB_NO;
    if (om == ELAB_YES && cp.region < 0 && cplan_cside_mm_hook_ok(c, k) && mm_cside_hook_sure(c, k, nm))
      cplan_cside_mm_note(c, k, nm);
    if (om == ELAB_YES) {
      /* (a private module that only a mixin into Class under a condition places on the path, `class Class; include
         Q if ...; end`, or a module of the name an extend under a condition places there, `class Object; extend Q if
         ...; end`, hides the public method on the runs where the mixin ran and not on the others: the rewrite
         cannot follow both, so the call is refused) */
      /* (a call that one change takes to the hook, the only module in question, a later one for a call in a body or
         an extend under a condition: it asks at run time whether that change has run, mm_late_switch) */
      if (maybe >= 0 && maybe_ext && nmaybe == 1 && !other_on && (cp.region < 0 || maybe_soft) && r >= 0 &&
          nt_is_const_ref_kind(nt_kind(nt, r)) && !nt_int(nt, id, "attr_write", 0) && !blind && mm_switch_args_inert(nt, id)) {
        int st = mm_late_switch(c, k, maybe, nm, cfrom, first);
        if (st >= 0) { nt_node_set_int((NodeTable *)nt, id, "mm_switch", st + 1); return 1; }
      }
      if (maybe >= 0 && maybe_ext && maybe_soft && mm_mark_cond_extends(c, k, maybe, first))
        return mm_class_call_missing(c, id, r, k, nm, parent);
      if (maybe >= 0) {
        char msg[320];
        snprintf(msg, sizeof msg, "a class-side call of `%s` with a class-side method_missing, where %s `%s` of "
                 "module %s, %s, may hide the public method", nm, maybe_ext ? "the" : "a private", nm,
                 c->classes[maybe].name ? c->classes[maybe].name : "?", maybe_ext ? "which an extend places on the class object's lookup path where the record cannot tell its order or the method's state at the call" : "mixed into Class under a condition");
        unsupported_feature_collect(c, id, msg);
        return 1;
      }
      return 0;
    }
  }
  return 1;
}

/* The classes whose instance methods every class object has */
static const int mm_class_roots[] = { CORE_CLASS, CORE_CLASS_REOPEN, CORE_MODULE, CORE_OBJECT, CORE_KERNEL };
static int mm_class_root(Compiler *c, int k) {
  for (size_t i = 0; i < sizeof mm_class_roots / sizeof *mm_class_roots; i++)
    if (k >= 0 && comp_core_class(c, mm_class_roots[i]) == k) return 1;
  return 0;
}
/* The classes a class-side method_missing may answer for, ascending, *n of them (the caller's to free): those whose
   class chain has one, or holds a version of one. Every class where a class object's own chain, Class's, Module's,
   Object's or Kernel's, has a hook, which answers for each. A survey of every class, with no call behind it: its reads
   stand in a bracket */
static int *mm_class_hook_classes(Compiler *c, int *n) {
  int *out = sp_xmalloc(sizeof *out * (size_t)(c->nclasses + 1)), nr = -1, all = 0;
  mtab_enter(c);
  const int *resp = comp_name_responders_nodep(c, METHOD_MISSING_NAME, 1, &nr);
  int ver = ct_version_named(c, METHOD_MISSING_NAME);
  ElabVersion vs[VER_MAX_ARMS];
  for (size_t i = 0; i < sizeof mm_class_roots / sizeof *mm_class_roots && !all; i++) {
    int k = comp_core_class(c, mm_class_roots[i]);
    all = k >= 0 && k < c->nclasses &&
          (comp_method_in_chain(c, k, METHOD_MISSING_NAME, NULL) >= 0 || elab_chain_versions(c, k, 0, METHOD_MISSING_NAME, vs, VER_MAX_ARMS) != 0);
  }
  all |= nr < 0 || comp_method_index(c, METHOD_MISSING_NAME) >= 0;
  *n = 0;
  for (int k = 0, i = 0; k < c->nclasses; k++) {
    while (i < nr && resp[2 * i] < k) i++;
    if (all || (i < nr && resp[2 * i] == k) || (ver && elab_chain_versions(c, k, 1, METHOD_MISSING_NAME, vs, VER_MAX_ARMS) != 0))
      out[(*n)++] = k;
  }
  mtab_leave(c);
  return out;
}
/* A call that reads an extend under a condition as one not run, rewritten: it raises NotImplementedError where the
   extend has begun (`$__spinel_mmc<m>`, set ahead of each extend that mixes m in) */
static int mm_cond_guard_rewrite(Compiler *c, NodeTable *nt, int id, int cur, int p, const char *g) {
  int mark = nt->count;
  comp_gvar_intern(c, g + 1);
  char msg[320];
  snprintf(msg, sizeof msg, "spinel: a class-side call of `%s` after an extend under a condition, with a class-side "
           "method_missing that the call may reach, is not supported", nt_str(nt, id, "name"));
  int ea[2] = { ast_const_read(nt, "NotImplementedError"), ast_str(nt, msg) };
  int rz = fwd_new_node_like(nt, id, "CallNode");
  nt_node_set_str(nt, rz, "name", "raise");
  nt_node_set_ref(nt, rz, "arguments", ast_args(nt, ea, 2));
  nt_set_kernel_fn_call(nt, rz);
  int q = fwd_new_node_like(nt, id, "CallNode"), qa = fwd_new_node_like(nt, id, "ArgumentsNode"), t = nt_new_node(nt, "TrueNode");
  nt_node_set_arr(nt, qa, "arguments", &t, 1);
  nt_node_set_str(nt, q, "name", "equal?");
  nt_node_set_ref(nt, q, "receiver", ast_gvar_read(nt, g));
  nt_node_set_ref(nt, q, "arguments", qa);
  nt_mark_builtin_call(nt, q);
  int ifn = mm_if_call(nt, id, q, rz, cur, NULL);
  nt_replace_child(nt, p, cur, ifn);
  comp_grow_node_arrays(c);
  comp_stamp_scope_from(c, mark, id);
  return ifn;
}
/* ...rewritten: `$__spinel_mmswN ? K.method_missing(:blorp) : K.blorp`, where `$__spinel_mmswN = true` follows the
   statement of the change (mm_late_switch) */
static int mm_switch_rewrite(Compiler *c, NodeTable *nt, int id, const int *parent) {
  int st = nt_int(nt, id, "mm_switch", 0) - 1, r = nt_ref(nt, id, "receiver"), mark = nt->count;
  nt_node_set_int(nt, id, "mm_switch", 0);
  if (st < 0 || !parent || parent[id] < 0 || parent[st] < 0 || nt_kind(nt, parent[st]) != NK_StatementsNode) return 0;
  char g[48];
  snprintf(g, sizeof g, "$__spinel_mmsw%d", st);
  comp_gvar_intern(c, g + 1);   /* (the globals were gathered before this pass, register_globals_consts) */
  if (!nt_int(nt, st, "mm_sw_mark", 0)) {
    int list = parent[st], bn = 0, m = 0;
    const int *b = nt_arr(nt, list, "body", &bn);
    int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
    for (int q = 0; q < bn; q++) {
      nb[m++] = b[q];
      if (b[q] == st) nb[m++] = ast_gvar_write(nt, g, nt_new_node(nt, "TrueNode"));
    }
    nt_node_set_arr(nt, list, "body", nb, m);
    free(nb);
    nt_node_set_int(nt, st, "mm_sw_mark", 1);
  }
  int mr = nt_clone_subtree(nt, r);
  cls_fact_same(c, mr, r);
  int mm = mm_call(c, nt, id, mr, nt_str(nt, id, "name"), mm_copy(c, nt, nt_ref(nt, id, "arguments")),
                   mm_copy(c, nt, nt_ref(nt, id, "block")), MM_WHY_NONE);
  nt_pass_flag_set(nt, mm, NT_PF_MM_SPLIT);
  int p = parent[id];
  /* (the mark is nil until the change runs: `$__spinel_mmswN.equal?(true)`, a bool) */
  int q = fwd_new_node_like(nt, id, "CallNode"), qa = fwd_new_node_like(nt, id, "ArgumentsNode"), t = nt_new_node(nt, "TrueNode");
  nt_node_set_arr(nt, qa, "arguments", &t, 1);
  nt_node_set_str(nt, q, "name", "equal?");
  nt_node_set_ref(nt, q, "receiver", ast_gvar_read(nt, g));
  nt_node_set_ref(nt, q, "arguments", qa);
  nt_mark_builtin_call(nt, q);
  int ifn = mm_if_call(nt, id, q, mm, id, NULL);
  nt_replace_child(nt, p, id, ifn);
  nt_pass_flag_set(nt, id, NT_PF_MM_SPLIT);
  comp_grow_node_arrays(c);
  comp_stamp_scope_from(c, mark, id);
  return 1;
}
/* May the class object k have a public or private method nm of the program's as an Object, a Module or a Class: one that a
   core class on its lookup path defines, or a module mixed into one or extending k? An instance method of k itself, or of
   any other class, is none of its. */
static int mm_class_object_may_answer(Compiler *c, int id, int k, const char *nm) {
  if (!an_user_defines_method(c, nm)) return 0;
  if (call_target(c, id, -1, nm, CT_TOP, NULL) >= 0) return 1;
  int is_mod = comp_class_is_module(c, &c->classes[k]);
  LoadPoint cp = elab_point_of(c, id), from = cp.region < 0 ? elab_point_from(c, id) : cp;
  for (int m = 0; m < c->nclasses; m++) {
    if (!elab_own_has(c, m, nm, 0)) continue;
    int slot = c->classes[m].core_slot;
    if (slot == CORE_OBJECT || slot == CORE_BASIC_OBJECT || slot == CORE_KERNEL || slot == CORE_MODULE || slot == CORE_CLASS ||
        m == comp_core_class(c, CORE_CLASS_REOPEN)) return 1;
    if (comp_class_is_module(c, &c->classes[m]) &&
        (module_on_class_object_path(c, m, 0, is_mod) || mm_extend_on_class_path(c, k, m, is_mod, cp, from))) return 1;
  }
  return 0;
}
/* `A.zork(1)`, a miss that class k's own method_missing answers, where its def may run after the call: `<its version
   cell tells it has run> ? A.method_missing(:zork, 1) : raise(NoMethodError, ...)`; the call as written stays the
   other arm where a class has a method of the name, one the call may not make. 0 where the hook is there at each, or
   the call is not one to copy. */
static int mm_late_class_rewrite(Compiler *c, NodeTable *nt, int id, int k, const int *parent) {
  int r = nt_ref(nt, id, "receiver"), mark = nt->count, p = parent ? parent[id] : -1;
  if (p < 0 || r < 0 || !nt_is_const_ref_kind(nt_kind(nt, r)) || nt_int(nt, id, "attr_write", 0) || nt_safe_nav(nt, id) ||
      nt_int(nt, id, "dyn_arm", 0)) return 0;
  int q = cplan_late_class_hook_guard(c, id, k);
  if (q < 0) return 0;
  int mr = nt_clone_subtree(nt, r);
  cls_fact_same(c, mr, r);
  int mm = mm_call(c, nt, id, mr, nt_str(nt, id, "name"), mm_copy(c, nt, nt_ref(nt, id, "arguments")),
                   mm_copy(c, nt, nt_ref(nt, id, "block")), MM_WHY_NONE);
  nt_pass_flag_set(nt, mm, NT_PF_MM_SPLIT);
  int no = id, ncc = 0;
  comp_cmethod_candidates(c, nt_str(nt, id, "name"), &ncc);
  if (!ncc && !mm_class_object_may_answer(c, id, k, nt_str(nt, id, "name")))
    no = mm_missing_raise(c, id, r, comp_class_is_module(c, &c->classes[k]) ? "module" : "class", class_ruby_name(c, k),
                          nt_str(nt, id, "name"), nt_ref(nt, id, "arguments"), nt_ref(nt, id, "block"));
  nt_replace_child(nt, p, id, mm_if_call(nt, id, q, mm, no, NULL));
  nt_pass_flag_set(nt, id, NT_PF_MM_SPLIT);
  comp_grow_node_arrays(c);
  comp_stamp_scope_from(c, mark, id);
  return 1;
}
/* A call on a local holding class values (`def call(k) = k.saved(3)`, k A or Other), of a name some of those
   classes lack but answer by a class-side method_missing of their own: the classes that miss into miss[], their
   number (up to cap). The call's other classes keep the call as it is. */
static int mm_class_value_misses(Compiler *c, int id, int r, const char *nm, const int *hooks, int nhooks, int *miss, int cap, const int **parentp) {
  /* (a local typed as no class value, the Proc of a `&func`, holds none whatever its facts allow: its arm would
     call method_missing on the Proc, which the emitter refuses) */
  TyKind rt = infer_type(c, r);
  if (rt != TY_CLASS && !ty_is_untyped(rt)) return 0;
  const ClsSet *rs = cls_fact_node(c, r);
  if (!rs || rs->all) return 0;
  /* (the hooks are not asked for first: the split needs a class with a class method of the name, `own` below, and most
     names have none, while a local may hold any of an app's classes. Not so for a name an instance method has:
     mm_class_call_missing may refuse the call there, split or not) */
  int nown = -1;
  comp_name_responders_nodep(c, nm, 1, &nown);
  if (nown == 0 && !ct_version_named(c, nm) && !an_user_defines_method(c, nm)) return 0;
  int n = 0, ncls = c->cls_fact_ncls;
  for (int h = 0; h < nhooks && hooks[h] < ncls; h++) {
    int k = hooks[h];
    if (!cls_set_has(rs, k + ncls)) continue;
    const ClassInfo *ki = &c->classes[k];
    if (!ki->name || ki->is_singleton_of || ki->is_native_class || ki->core_slot >= 0 || ki->is_builtin_const) continue;
    if (call_target(c, id, k, "method_missing", CT_CMETHOD, NULL) < 0) continue;
    if (cplan_inherited_new_access(c, id, r, k, 1) == SP_VIS_PUBLIC) continue;
    if (!*parentp) *parentp = nt_parents_pin(c->nt);
    if (!mm_class_call_missing(c, id, r, k, nm, *parentp)) continue;
    if (n == cap) return 0;
    miss[n++] = k;
  }
  /* (only beside a class that has a class method of the name: where none has, the class-value dispatch reaches
     each class's hook itself) */
  int own = 0;
  for (int k = 0; n && !own && k < ncls && k < c->nclasses; k++) {
    if (!cls_set_has(rs, k + ncls)) continue;
    int m = 0;
    for (int i = 0; i < n && !m; i++) m = miss[i] == k;
    own = !m && call_target(c, id, k, nm, CT_CMETHOD, NULL) >= 0;
  }
  return own ? n : 0;
}
/* ...rewritten: `k.equal?(Other) ? k.method_missing(:saved, 3) : k.saved(3)`, the receiver a local read; any other
   receiver is run once, by the first test, into a local the rest reads (`(h = pick(1)).equal?(Other) ? ...`) */
static int mm_class_value_split(Compiler *c, NodeTable *nt, int id, const int *miss, int nmiss) {
  int r = nt_ref(nt, id, "receiver"), mark = nt->count, pred = -1;
  const int *par = nt_parents_pin(nt);
  int p = par[id];
  nt_parents_unpin(nt);
  if (p < 0) return 0;
  int held = -1;
  for (int i = 0; i < nmiss; i++) {
    int kp = mm_path_node(nt, id, c->classes[miss[i]].name);
    if (kp < 0) return 0;
    if (i == 0 && nt_kind(nt, r) != NK_LocalVariableReadNode) {
      int rd;
      held = mms_hold(c, nt, id, "k", r, &rd);
      cls_fact_same(c, held, r);
      cls_fact_same(c, rd, r);
      nt_node_set_ref(nt, id, "receiver", rd);
      r = rd;
    }
    int q = fwd_new_node_like(nt, id, "CallNode"), qa = fwd_new_node_like(nt, id, "ArgumentsNode");
    int rr = i == 0 && held >= 0 ? held : nt_clone_subtree(nt, r);
    nt_node_set_arr(nt, qa, "arguments", &kp, 1);
    nt_node_set_str(nt, q, "name", "equal?");
    nt_node_set_ref(nt, q, "receiver", rr);
    nt_node_set_ref(nt, q, "arguments", qa);
    nt_mark_builtin_call(nt, q);
    cls_fact_same(c, rr, r);
    if (pred < 0) { pred = q; continue; }
    int o = fwd_new_node_like(nt, id, "OrNode");
    nt_node_set_ref(nt, o, "left", pred);
    nt_node_set_ref(nt, o, "right", q);
    pred = o;
  }
  int mr = nt_clone_subtree(nt, r);
  cls_fact_same(c, mr, r);
  int mm = mm_call(c, nt, id, mr, nt_str(nt, id, "name"), mm_copy(c, nt, nt_ref(nt, id, "arguments")),
                   mm_copy(c, nt, nt_ref(nt, id, "block")), MM_WHY_NONE);
  nt_pass_flag_set(nt, mm, NT_PF_MM_SPLIT);
  int ifn = mm_if_call(nt, id, pred, mm, id, NULL);
  an_replace_child(c, p, id, ifn);
  nt_pass_flag_set(nt, id, NT_PF_MM_SPLIT);
  comp_grow_node_arrays(c);
  comp_stamp_scope_from(c, mark, id);
  return 1;
}
/* A call with a block on a boxed receiver that may be a class with a class method of the name, `t.map { |x| x }` with t
   an Array or Q: where a builtin class has the name, its walk is written in place of the call, which left out Q's own.
     t.equal?(Q) ? Q.map { |x| x } : t.map { |x| x }
   Where an instance method of the program has the name too, the boxed dispatch serves both. */
#define CVI_CLASSES 8
/* The names whose boxed dispatch has the class's arm already. */
static int cvi_served(const NodeTable *nt, int id, const char *nm) {
  static const char *const names[] = { "each", "each_with_index", "each_with_object", "flat_map", "filter_map", "find",
    "group_by", "partition", "take_while", "drop_while", "min_by", "max_by", "minmax", "minmax_by", "find_index", "tally_by",
    "cycle", NULL };
  /* (these but for some arguments: a splat, which is split by the builtin's counts, or a value ahead of the block) */
  static const char *const bare[] = { "any?", "all?", "none?", "one?", "count", "inject", "reduce", NULL };
  int argc = 0;
  nt_call_args(nt, id, &argc);
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  for (int i = 0; !argc && bare[i]; i++) if (sp_streq(nm, bare[i])) return 1;
  return 0;
}
/* *all: every class value that answers the name is in own */
static int cvi_classes(Compiler *c, int id, int r, const char *nm, int *own, int *all) {
  const ClsSet *rs = cls_fact_node(c, r);
  int n = 0, ncls = c->cls_fact_ncls, resp = -1;
  *all = 1;
  comp_name_responders_nodep(c, nm, 1, &resp);
  if (resp == 0) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ki = &c->classes[k];
    if (!ki->name || ki->is_singleton_of || ki->is_native_class || ki->core_slot >= 0 || ki->is_builtin_const) continue;
    int mi = call_target(c, id, k, nm, CT_CMETHOD, NULL);
    if (mi < 0 || !comp_class_may_be_value(c, k)) continue;
    /* (a method builtins/ gives a class, Gem::Specification's map, has no body for a call made this late) */
    int dk = c->scopes[mi].class_id, dn = dk >= 0 ? c->classes[dk].def_node : -1;
    if (dn >= 0 && nt_int(c->nt, dn, "node_bi", 0)) { *all = 0; continue; }
    if (rs && !rs->all && k < ncls && !cls_set_has(rs, k + ncls)) continue;
    if (n == CVI_CLASSES) return 0;
    own[n++] = k;
  }
  return n;
}
int desugar_class_value_iters(Compiler *c) {
  if (g_infer_optimistic) return 0;
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int r = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), own[CVI_CLASSES];
    const char *nm = nt_str(nt, id, "name");
    if (r < 0 || blk < 0 || !nm) continue;
    if (!builtin_name_below_object(nm) || cvi_served(nt, id, nm) || nt_safe_nav(nt, id) || nt_int(nt, id, "cvi_split", 0) ||
        nt_int(nt, id, "cext_struct_alloc", 0)) continue;
    if (infer_type(c, r) != TY_POLY || an_user_recv_defines_method(c, nm)) continue;
    int all, n = cvi_classes(c, id, r, nm, own, &all);
    if (!n) continue;
    int mark = nt->count;
    const int *par = nt_parents_pin(nt);
    int p = par[id];
    nt_parents_unpin(nt);
    if (p < 0) continue;
    int first = -1;
    if (nt_kind(nt, r) != NK_LocalVariableReadNode) {
      int rd;
      first = mms_hold(c, nt, id, "k", r, &rd);
      cls_fact_same(c, first, r);
      cls_fact_same(c, rd, r);
      nt_node_set_ref(nt, id, "receiver", rd);
      r = rd;
    }
    int top = id;
    mm_copy_start(c, mark);
    for (int i = n - 1; i >= 0; i--) {
      int kp = mm_path_node(nt, id, c->classes[own[i]].name), kr = mm_path_node(nt, id, c->classes[own[i]].name);
      int rr = i == 0 && first >= 0 ? first : nt_clone_subtree(nt, r);
      cls_fact_same(c, rr, r);
      int q = ast_call(nt, rr, "equal?", ast_args(nt, &kp, 1));
      nt_mark_builtin_call(nt, q);
      int call = fwd_new_node_like(nt, id, "CallNode"), args = nt_ref(nt, id, "arguments");
      nt_node_set_str(nt, call, "name", nm);
      nt_node_set_ref(nt, call, "receiver", kr);
      if (args >= 0) nt_node_set_ref(nt, call, "arguments", mm_copy(c, nt, args));
      nt_node_set_ref(nt, call, "block", mm_copy(c, nt, blk));
      /* (a public_send's arm reaches a public method alone, and a send's a private one too) */
      if (nt_vis_enforce(nt, id)) nt_set_vis_enforce(nt, call, 1);
      if (nt_send_blind(nt, id)) nt_set_send_blind(nt, call, 1);
      if (nt_ignore_visibility(nt, id)) nt_set_ignore_visibility(nt, call, 1);
      /* (before the next receiver's copy takes its facts: they are held in the order of the nodes) */
      mm_copy_facts(c, nt->count);
      top = mm_if_call(nt, id, q, call, top, NULL);
    }
    an_replace_child(c, p, id, top);
    nt_node_set_int(nt, id, "cvi_split", 1);
    /* (an arm of a send by a run-time name is found by its dyn_name: a split without it left the send no arm of the
       name, and a method_missing handed the name had the send make the arm again each round, up to the cap) */
    if (nt_str(nt, id, "dyn_name")) {
      const char *below = nt_str(nt, id, "dyn_arm_below");
      nt_node_set_int(nt, top, "dyn_arm", nt_int(nt, id, "dyn_arm", 0));
      nt_node_set_str(nt, top, "dyn_name", nt_str(nt, id, "dyn_name"));
      if (nt_int(nt, id, "dyn_fwd", 0)) nt_node_set_int(nt, top, "dyn_fwd", nt_int(nt, id, "dyn_fwd", 0));
      if (below) nt_node_set_str(nt, top, "dyn_arm_below", below);
    }
    /* (what is left is a builtin's: `t.first { }` is `t.first`, a block that is never called) */
    if (all && nt_kind(nt, blk) == NK_BlockNode && builtin_ignores_block_at(c, id, nm) && call_block_reaches_no_method_missing(c, id))
      nt_node_set_ref(nt, id, "block", -1);
    comp_grow_node_arrays(c);
    comp_stamp_scope_from(c, mark, id);
    changed = 1;
  }
  return changed;
}
/* Can evaluating x run no code of the program's: a literal, ARGV or ENV, or a call on one (`ARGV.empty?`) of a name
   the program defines nowhere? */
static int mm_runs_no_def(Compiler *c, int x) {
  const NodeTable *nt = c->nt;
  if (x < 0) return 0;
  const char *nm = nt_str(nt, x, "name");
  switch (nt_kind(nt, x)) {
    case NK_TrueNode: case NK_FalseNode: case NK_NilNode: case NK_IntegerNode: case NK_StringNode: case NK_SymbolNode: return 1;
    case NK_ConstantReadNode: return nm && (sp_streq(nm, "ARGV") || sp_streq(nm, "ENV"));
    case NK_AndNode: case NK_OrNode: return mm_runs_no_def(c, nt_ref(nt, x, "left")) && mm_runs_no_def(c, nt_ref(nt, x, "right"));
    case NK_CallNode: {
      if (!nm || nt_ref(nt, x, "block") >= 0 || !mm_runs_no_def(c, nt_ref(nt, x, "receiver")) || program_defines_method_named(c, nm)) return 0;
      int n = 0;
      const int *av = nt_call_args(nt, x, &n);
      for (int i = 0; i < n; i++) if (!mm_runs_no_def(c, av[i])) return 0;
      return 1;
    }
    default: return 0;
  }
}
/* Does the statement list define a class-side method_missing with nothing before it that could call one: `def
   self.method_missing`, or an if whose branches each do so? */
static int mm_list_opens_with_hook(Compiler *c, int list) {
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *st = list >= 0 && nt_kind(nt, list) == NK_StatementsNode ? nt_arr(nt, list, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, st[i]);
    if (k == NK_DefNode) {
      /* (the def of one branch has a name of its own by now, its written one in cond_base, and the dispatcher made for
         the branches is no proof that one of them ran) */
      int dr = nt_ref(nt, st[i], "receiver"), arm = nt_pass_flag(nt, st[i], NT_PF_COND_ARM);
      const char *dn = nt_str(nt, st[i], "name"), *base = nt_str(nt, st[i], "cond_base");
      if (dr >= 0 && nt_kind(nt, dr) == NK_SelfNode && dn && !nt_pass_flag(nt, st[i], NT_PF_COND_DISPATCH) &&
          is_method_missing_method(arm && base ? base : dn)) return 1;
      continue;
    }
    if (k == NK_GlobalVariableWriteNode && strncmp(nt_str(nt, st[i], "name") ? nt_str(nt, st[i], "name") : "", "$__", 3) == 0 &&
        mm_runs_no_def(c, nt_ref(nt, st[i], "value"))) continue;
    int els = k == NK_IfNode ? nt_ref(nt, st[i], "subsequent") : -1;
    return els >= 0 && nt_kind(nt, els) == NK_ElseNode && mm_runs_no_def(c, nt_ref(nt, st[i], "predicate")) &&
           mm_list_opens_with_hook(c, nt_ref(nt, st[i], "statements")) &&
           mm_list_opens_with_hook(c, nt_ref(nt, els, "statements"));
  }
  return 0;
}
/* Has class k, or a class above it, a hook from the start: its one class or module body opens with it, so no call can
   have k for self before? */
static int mm_hook_from_birth(Compiler *c, int k) {
  const NodeTable *nt = c->nt;
  if (mm_hook_may_go(nt, 1)) return 0;
  for (int q = k, hops = 0; q >= 0 && q < c->nclasses && hops < 64; q = c->classes[q].parent, hops++) {
    int bodies = 0, opens = 0;
    static const NodeKind kinds[] = { NK_ClassNode, NK_ModuleNode };
    for (int i = 0; i < 2; i++)
      NT_FOREACH_KIND(nt, kinds[i], x) {
        if (const_node_class_index(c, nt_ref(nt, x, "constant_path")) != q) continue;
        bodies++;
        opens = mm_list_opens_with_hook(c, nt_ref(nt, x, "body"));
      }
    if (bodies == 1 && opens) return 1;
  }
  return 0;
}
/* A call on self in a method of Object's or Kernel's (`class Object; def h = zzz; end`), of a name neither has: self
   may be a class with a class-side method_missing of its own (`K.h`), which takes the call where no class method of
   that class has the name. Those classes into miss[], their number (0 where there are more than cap). */
static int mm_object_self_misses(Compiler *c, int id, int r, const char *nm, const int *hooks, int nhooks, int *miss, int cap) {
  const NodeTable *nt = c->nt;
  const Scope *s = comp_scope_of(c, id);
  if (!s || s == &c->scopes[0] || s->is_cmethod || s->class_id < 0 ||
      (s->class_id != comp_core_class(c, CORE_OBJECT) && s->class_id != comp_core_class(c, CORE_KERNEL))) return 0;
  /* (a block an instance_eval or instance_exec may run has another self) */
  if (!c->ie_map.cls || id >= c->ie_map.cap || ie_class_of(c, id) != -1 || ie_rebound_node(c, id) || ie_nonobj_node(c, id) ||
      ie_pending_node(c, id)) return 0;
  /* (nor a call of the compiler's own, those of an entry over a method's versions among them: ver_end_cside_mm_arms
     gives that one its arms) */
  if (s->def_node < 0 || nt_pass_flag(nt, s->def_node, NT_PF_DISP_MADE) || bop_kernel_internal(nm) ||
      is_codegen_intrinsic_name(nm) || (id >= c->parsed_nodes && strncmp(nm, "__", 2) == 0)) return 0;
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return 0;
  if (call_target(c, id, -1, nm, CT_TOP, NULL) >= 0 || builtin_object_method_known(nm) || is_kernel_module_function(nm) ||
      mm_object_answers(c, id, nm, BARE_SELF_ANY, 0)) return 0;
  int n = 0;
  for (int h = 0; h < nhooks; h++) {
    int k = hooks[h];
    const ClassInfo *ki = &c->classes[k];
    const char *own = NULL;
    if (!ki->name || ki->is_singleton_of || ki->is_native_class || ki->core_slot >= 0 || ki->is_builtin_const || k == c->toplevel_class) continue;
    if (core_method_vis(comp_class_is_module(c, ki) ? "Module" : "Class", nm, 1, &own)) continue;
    MethodLookup ml = { .def_class = -1 };
    if (call_target(c, id, k, nm, CT_CMETHOD, &ml) >= 0 || ml.unsure || cmethod_chain_has_accessor(c, k, nm) ||
        cmethod_chain_has_record_cmethod(c, k, nm)) continue;
    if (call_target(c, id, k, "method_missing", CT_CMETHOD, NULL) < 0) continue;
    /* (a call that may run before the hook is made keeps CRuby's NameError) */
    if (!mm_hook_from_birth(c, k) && !(s->name && mm_cside_hook_sure(c, k, s->name))) continue;
    if (n == cap) return 0;
    miss[n++] = k;
  }
  return n;
}
/* ...rewritten: `self.equal?(K) ? K.method_missing(:zzz) : zzz`, an arm for each class */
static int mm_object_self_split(Compiler *c, NodeTable *nt, int id, const int *miss, int nmiss) {
  int mark = nt->count, els = id;
  const int *par = nt_parents_pin(nt);
  int p = par[id];
  nt_parents_unpin(nt);
  if (p < 0) return 0;
  /* (a bare call that was given its self is still one: a hook's super words its error so) */
  int vcall = nt_ref(nt, id, "arguments") < 0 && (nt_ref(nt, id, "receiver") < 0 || nt_self_receiver_made(nt, id)) && nt_vcall(nt, id);
  for (int i = nmiss - 1; i >= 0; i--) {
    int kp = mm_path_node(nt, id, c->classes[miss[i]].name), kr = mm_path_node(nt, id, c->classes[miss[i]].name);
    if (kp < 0 || kr < 0) return 0;
    int q = fwd_new_node_like(nt, id, "CallNode"), qa = fwd_new_node_like(nt, id, "ArgumentsNode");
    int sf = fwd_new_node_like(nt, id, "SelfNode");
    nt_node_set_arr(nt, qa, "arguments", &kp, 1);
    nt_node_set_str(nt, q, "name", "equal?");
    nt_node_set_ref(nt, q, "receiver", sf);
    nt_node_set_ref(nt, q, "arguments", qa);
    nt_mark_builtin_call(nt, q);
    int mm = mm_call(c, nt, id, kr, nt_str(nt, id, "name"), mm_copy(c, nt, nt_ref(nt, id, "arguments")),
                     mm_copy(c, nt, nt_ref(nt, id, "block")), vcall ? MM_WHY_VCALL : MM_WHY_NONE);
    nt_pass_flag_set(nt, mm, NT_PF_MM_SPLIT);
    els = mm_if_call(nt, id, q, mm, els, NULL);
  }
  an_replace_child(c, p, id, els);
  nt_node_set_int(nt, id, "mm_cside_split", 1);
  comp_grow_node_arrays(c);
  comp_stamp_scope_from(c, mark, id);
  return 1;
}
/* `K.m(a)` on a class or module K of the program whose class-method chain
   has no m but a method_missing of its own: `K.method_missing(:m, a)`, as
   CRuby's dispatch has it (its super, in the hook, raises the NoMethodError
   naming the class: desugar_method_missing_super). The call is rewritten in
   place, as mm_call builds one: its name, the written name the message
   reads, a Symbol in front of its arguments, visibility ignored (CRuby calls
   a private method_missing too) and the reason mark. Only a receiver written
   as a constant: a Class value an expression computes keeps its candidates
   (comp_cmethod_candidates). A name Object or Module answers (`K.name`,
   `K.send`) is theirs, as before. */
int desugar_missing_cmethod_calls(Compiler *c) {
  const char *mm_name = "method_missing";
  int has_mm = an_scopes_named_first(c, mm_name) >= 0;
  for (int k = 0; !has_mm && k < c->nclasses; k++)
    for (int a = 0; a < c->classes[k].naliases; a++)
      if (c->classes[k].alias_new[a] && sp_streq(c->classes[k].alias_new[a], mm_name)) { has_mm = 1; break; }
  if (!has_mm) return 0;
  NodeTable *nt = (NodeTable *)c->nt;
  int n_cm_mm = -1;
  comp_name_responders_nodep(c, "method_missing", 1, &n_cm_mm);
  if (n_cm_mm == 0 && !ct_version_named(c, "method_missing")) return 0;
  int n = 0, changed = 0, nhit = 0, *hit = NULL, *hitk = NULL, n0 = nt->count;
  const int *parent = NULL;
  int vhit[64], vmiss[64][8], vnmiss[64], nvhit = 0, ohit[64], omiss[64][8], onmiss[64], nohit = 0, *hooks = NULL, nhooks = 0;
  /* (the rewrites stand where the calls they replace stood, and move no statement: the record is held as the
     first ask made it, as desugar_class_value_builtin_cmethod holds it, instead of being rebuilt after each) */
  elab_hold(c, 1);
  const int *ids = nt_nodes_of_kind(nt, NK_CallNode, &n);
  for (int i = 0; i < n; i++) {
    int id = ids[i], r = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    /* (a receiver that holds class values, some of which miss the name into a hook of their own: split, below) */
    if (nm && r >= 0 && nt_kind(nt, r) != NK_SelfNode && !nt_is_const_ref_kind(nt_kind(nt, r)) && !is_method_missing_method(nm) &&
        !nt_pass_flag(nt, id, NT_PF_MM_SPLIT) && !nt_int(nt, id, "defined_ask", 0) && !nt_int(nt, id, "dyn_arm", 0) &&
        !nt_safe_nav(nt, id) && !nt_int(nt, id, "attr_write", 0) && !nt_send_blind(nt, id) && nvhit < 64) {
      if (!hooks) hooks = mm_class_hook_classes(c, &nhooks);
      int nmiss = mm_class_value_misses(c, id, r, nm, hooks, nhooks, vmiss[nvhit], 8, &parent);
      if (nmiss > 0) { vnmiss[nvhit] = nmiss; vhit[nvhit++] = id; }
      continue;
    }
    /* (a call on self in a method of Object's, where self may be a class with a hook: split, below) */
    if (nm && (r < 0 || nt_kind(nt, r) == NK_SelfNode) && !is_method_missing_method(nm) && !nt_int(nt, id, "mm_cside_split", 0) &&
        !nt_pass_flag(nt, id, NT_PF_MM_SPLIT) && !nt_int(nt, id, "defined_ask", 0) && !nt_int(nt, id, "dyn_arm", 0) &&
        !nt_safe_nav(nt, id) && !nt_int(nt, id, "attr_write", 0) && !nt_send_blind(nt, id) && !nt_vis_enforce(nt, id) && nohit < 64) {
      const Scope *os = comp_scope_of(c, id);
      if (os && os->class_id >= 0 && !os->is_cmethod) {
        if (!hooks) hooks = mm_class_hook_classes(c, &nhooks);
        /* (a defined? operand is not run) */
        if (nhooks && !parent) parent = nt_parents_pin(nt);
        int dq = nhooks ? parent[id] : -1;
        while (dq >= 0 && (nt_kind(nt, dq) == NK_StatementsNode || nt_kind(nt, dq) == NK_ParenthesesNode)) dq = parent[dq];
        int nmiss = dq >= 0 && nt_kind(nt, dq) == NK_DefinedNode ? 0 : mm_object_self_misses(c, id, r, nm, hooks, nhooks, omiss[nohit], 8);
        if (nmiss > 0) { onmiss[nohit] = nmiss; ohit[nohit++] = id; continue; }
      }
    }
    /* (a bare call in a class body, whose self is the class, comes too where an undef takes the name away on the
       class side: cplan_cmethod_undef_at, below) */
    /* (in a class or module body, or a Class builder's block, `S = Struct.new do ... end`, self is that class, and
       `self.m` asks what a bare `m` there asks; a `class << self` body's self is the singleton class) */
    int side_cls = -1;
    int body = comp_scope_of(c, id) == &c->scopes[0] && ie_class_of(c, id) < 0 &&
               holder_ivar_side(c, id, &side_cls) == IVS_CLASS && side_cls != c->toplevel_class;
    if (body) {
      if (!parent) parent = nt_parents_pin(nt);
      for (int p = parent[id]; p >= 0 && body; p = parent[p])
        if (nt_kind(nt, p) == NK_SingletonClassNode) body = 0;
    }
    if (!body) side_cls = -1;
    int self_cls = body && r >= 0 && nt_kind(nt, r) == NK_SelfNode;
    /* (and a public_send's on self, `public_send(:m)` in a class method, vis_enforce: a call from outside, which a
       method the class closes misses) */
    int pub_self = r >= 0 && nt_kind(nt, r) == NK_SelfNode && nt_vis_enforce(nt, id);
    /* (and a call on self in a class method: mm_cmethod_hook_call) */
    const Scope *in = comp_scope_of(c, id);
    int cm_self = in && in->is_cmethod && (r < 0 || nt_kind(nt, r) == NK_SelfNode) && !nt_vis_enforce(nt, id);
    if (!nm || (r >= 0 && !self_cls && !pub_self && !cm_self && !nt_is_const_ref_kind(nt_kind(nt, r)))) continue;
    if (nt_pass_flag(nt, id, NT_PF_MM_SPLIT) || nt_int(nt, id, "defined_ask", 0) || nt_int(nt, id, "dyn_arm", 0) ||
        nt_safe_nav(nt, id)) continue;
    /* (an assignment `K.x = v` answers v, not the hook: its value is held where it is evaluated and read
       after the call, as the instance pass holds one (mm_hold_written_value); one with no statement
       around it, no scope, or a splat as its value is left as it was. A send's writer answers what the
       hook answers, and is not held) */
    if (nt_int(nt, id, "attr_write", 0) && !nt_send_blind(nt, id)) {
      if (!parent) parent = nt_parents_pin(nt);
      int a = nt_ref(nt, id, "arguments"), an = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      if (parent[id] < 0 || !comp_scope_of(c, id) || an < 1 || nt_kind(nt, av[an - 1]) == NK_SplatNode) continue;
    }
    if (is_method_missing_method(nm)) continue;
    int k = r >= 0 && nt_kind(nt, r) != NK_SelfNode ? const_node_class_index(c, r) : cplan_self_class(c, id);
    /* (a block of a Class builder call the plan places no self for: the class the block writes its ivars to) */
    if (k < 0 && (self_cls || r < 0) && side_cls >= 0) k = side_cls;
    const Scope *cms = NULL;
    if (k < 0 && cm_self) k = cplan_site_self_class(c, id, &cms);
    /* (a public_send's in a class method: the class the method runs for, cplan_site_self_class) */
    if (k < 0 && nt_vis_enforce(nt, id) && (r < 0 || nt_kind(nt, r) == NK_SelfNode)) {
      const Scope *cm = NULL;
      int sk = cplan_site_self_class(c, id, &cm);
      if (cm && cm->is_cmethod) k = sk;
      /* (self may be a class below it that opens the method it inherits, `public_class_method :m` there: a class
         with a def of its own is that def's, which the call's dispatch takes; the call's own ask on that class
         tells: the def its plan answers is declared there) */
      int nd = 0;
      const int *ds = k >= 0 ? comp_descendants(c, k, &nd) : NULL;
      for (int d = 0; d < nd && k >= 0; d++) {
        if (ds[d] == k) continue;
        int dm = call_target(c, id, ds[d], nm, CT_CMETHOD, NULL);
        if (!(dm >= 0 && c->scopes[dm].class_id == ds[d]) &&
            cplan_method_vis(c, id, ds[d], nm, CPV_CMETHOD, NULL) == SP_VIS_PUBLIC) k = -1;
      }
    }
    if (k < 0 || k >= c->nclasses) continue;
    /* Even a builtin class can supply its own hook when its inherited
       Class#new is inaccessible. An admitted constructor keeps its plan. */
    int access = cplan_inherited_new_access(c, id, self_cls ? -1 : r, k, 1);
    if (access == SP_VIS_PUBLIC) continue;
    if (access < 0 && (c->classes[k].is_native_class || c->classes[k].core_slot >= 0)) continue;
    if (call_target(c, id, k, "method_missing", CT_CMETHOD, NULL) < 0) continue;
    if (access < 0) {
      if (!parent) parent = nt_parents_pin(nt);
      if (!mm_class_call_missing(c, id, r, k, nm, parent)) continue;
    }
    else if (self_cls) continue;
    hit = sp_xrealloc(hit, sizeof *hit * (size_t)(nhit + 1));
    hitk = sp_xrealloc(hitk, sizeof *hitk * (size_t)(nhit + 1));
    hitk[nhit] = k;
    hit[nhit++] = id;
  }
  free(hooks);
  /* (an extend under a condition that a call above read as one never made, mm_extend_cond_only: it raises where it
     runs) */
  NT_FOREACH_KIND(nt, NK_CallNode, x) {
    int mod = nt_int(nt, x, "mm_ext_raise", 0) - 1;
    if (mod < 0 || !nt_name_is(nt, x, SYM_EXTEND)) continue;
    /* (an extend that is a statement of its branch: a mark ahead of it, `$__spinel_mmc<m> = true; extend Q`, tells each
       call that read it as not run that it may have run, and that call raises there, mm_cond_guard_rewrite) */
    if (parent && parent[x] >= 0 && nt_kind(nt, parent[x]) == NK_StatementsNode) {
      nt_node_set_int(nt, x, "mm_ext_raise", 0);
      nt_node_set_int(nt, x, "mm_ext_done", 1);
      changed = 1;
      continue;
    }
    char msg[320];
    snprintf(msg, sizeof msg, "spinel: extend %s under a condition, with a class-side method_missing that a call of its "
             "methods may reach, is not supported", c->classes[mod].name ? c->classes[mod].name : "of the module");
    int ea[2] = { ast_const_read(nt, "NotImplementedError"), ast_str(nt, msg) };
    nt_node_set_str(nt, x, "name", "raise");
    nt_node_set_ref(nt, x, "arguments", ast_args(nt, ea, 2));
    nt_node_set_ref(nt, x, "block", -1);
    /* (Kernel's own raise: a program's `def Kernel.raise` that returns must not let the extend run on) */
    nt_set_kernel_fn_call(nt, x);
    nt_node_set_int(nt, x, "mm_ext_raise", 0);
    nt_node_set_int(nt, x, "mm_ext_done", 1);
    changed = 1;
  }
  /* (the rewrites once the walk is done: they add nodes) */
  int *wparent = NULL;
  for (int i = 0; i < nhit; i++) {
    int id = hit[i], mark = nt->count;
    if (nt_int(nt, id, "mm_switch", 0)) { changed |= mm_switch_rewrite(c, nt, id, parent); continue; }
    if (mm_late_class_rewrite(c, nt, id, hitk[i], parent)) { changed = 1; continue; }
    int args = nt_ref(nt, id, "arguments");
    /* (the assignment's value first: the hold wraps the call and replaces its last argument) */
    if (nt_int(nt, id, "attr_write", 0) && !nt_send_blind(nt, id)) {
      if (!wparent && !(wparent = an_parent_map(nt))) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
      mm_hold_written_value(c, nt, id, args, wparent, n0);
    }
    mm_retarget_class_call(c, nt, id, args, mark);
    changed = 1;
  }
  free(wparent); free(hitk);
  /* (the map stays pinned through the rewrites, which read it: a nested parent walk must not free it) */
  if (parent) nt_parents_unpin(nt);
  /* (a call that read a marked extend as not run: `$__spinel_mmc<m>.equal?(true) ? raise(NotImplementedError, ...) :
     K.blorp`, on the tree as the rewrites above left it) */
  int *gparent = NULL;
  for (int i = 0; i < mm_ngext; i++) {
    MmGuard *ge = &mm_gext[i];
    if (ge->done || ge->node < 0 || ge->node >= nt->count) continue;
    ge->done = 1;
    int x = ge->node;
    /* (an extend lowered to a raise needs no mark) */
    if (nt_kind(nt, x) != NK_CallNode || !nt_name_is(nt, x, SYM_EXTEND)) continue;
    if (!gparent && !(gparent = an_parent_map(nt))) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    int xl = gparent[x];
    if (xl < 0 || nt_kind(nt, xl) != NK_StatementsNode) continue;
    char g[48];
    mm_guard_name(g, sizeof g, ge->m);
    comp_gvar_intern(c, g + 1);
    int bn = 0, m2 = 0;
    const int *b = nt_arr(nt, xl, "body", &bn);
    int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
    for (int q = 0; q < bn; q++) {
      if (b[q] == x) nb[m2++] = ast_gvar_write(nt, g, nt_new_node(nt, "TrueNode"));
      nb[m2++] = b[q];
    }
    nt_node_set_arr(nt, xl, "body", nb, m2);
    free(nb);
    changed = 1;
  }
  free(gparent);
  gparent = NULL;
  for (int i = 0; i < mm_ngcall; i++) {
    MmGuard *gc = &mm_gcall[i];
    if (gc->done || gc->node < 0 || gc->node >= nt->count) continue;
    gc->done = 1;
    if (!gparent && !(gparent = an_parent_map(nt))) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    /* (a call guarded already for another module: the new guard wraps the outermost one) */
    int cur = gc->node;
    while (gparent[cur] >= 0 && nt_int(nt, gparent[cur], "mm_cond_wrap", 0) == gc->node + 1) cur = gparent[cur];
    if (gparent[cur] < 0) continue;
    char g[48];
    mm_guard_name(g, sizeof g, gc->m);
    int ifn = mm_cond_guard_rewrite(c, nt, gc->node, cur, gparent[cur], g);
    nt_node_set_int(nt, ifn, "mm_cond_wrap", gc->node + 1);
    free(gparent);
    gparent = NULL;
    changed = 1;
  }
  free(gparent);
  for (int i = 0; i < nvhit; i++) changed |= mm_class_value_split(c, nt, vhit[i], vmiss[i], vnmiss[i]);
  for (int i = 0; i < nohit; i++) changed |= mm_object_self_split(c, nt, ohit[i], omiss[i], onmiss[i]);
  free(hit);
  elab_hold(c, 0);
  return changed;
}
/* the next member of s after k that is also in bits (nwords long), -1 past the last */
static int mm_set_next_bit(const ClsSet *s, const unsigned long long *bits, int nwords, int k) {
  int from = k + 1;
  for (int p = cls_set_word_from(s, from >> 6); p < s->nw; p++) {
    int wi = s->wi[p];
    if (wi >= nwords) return -1;
    unsigned long long w = s->w[p] & bits[wi];
    if (from > wi * 64) w &= ~0ULL << (from - wi * 64);
    if (w) return wi * 64 + __builtin_ctzll(w);
  }
  return -1;
}
/* May the value of node n be nil, by what the code says ahead of the nil
   facts (an_nil_facts, which run after the fixpoint): a nil written out, a
   conditional or sequence with a nil position, an element read of an Array
   or a Hash, a local some write of its scope gives such a value, or a call
   of a method of the program's whose body answers one. */

/* The class whose class method call n runs, for a receiver written as a constant or `self.class`, or self in a class method
   (*self 1: a subclass's own may run there); -1 for another receiver. */
static int mm_class_method_owner(Compiler *c, int n, int r, int *self) {
  *self = r < 0 || nt_kind(c->nt, r) == NK_SelfNode;
  const Scope *s = comp_scope_of(c, n);
  if (!*self) return nt_is_const_ref_kind(nt_kind(c->nt, r)) ? const_node_class_index(c, r) : s && s->is_cmethod ? -1 : self_class_static_ci(c, r);
  return s && s->is_cmethod ? s->class_id : -1;
}
/* May def `def` answer nil: by its last value, or by a `return` ahead of it? */
static int mm_def_may_answer_nil(VoWalk *w, const NodeTable *nt, int def, int depth) {
  int body = nt_ref(nt, def, "body"), *rs = NULL;
  if (body < 0 || vo_walk_node(w, body, depth + 1)) return 1;
  int n = def_returns(nt, def, &rs), nil = 0;
  for (int i = 0; i < n && !nil; i++) {
    int an = 0;
    const int *av = nt_call_args(nt, rs[i], &an);
    nil = an == 0 || (an == 1 && vo_walk_node(w, av[0], depth + 1));
  }
  free(rs);
  return nil;
}
static VoAction mm_value_may_be_nil_node(VoWalk *w, int n, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_NilNode || loop_answers_nil(c, n)) return VO_STOP_1;
  if (k == NK_LocalVariableAndWriteNode) {
    const char *vn = nt_str(nt, n, "name");
    Scope *sc = vn ? comp_scope_of(c, n) : NULL;
    if (sc && vo_walk_local(w, sc, vn, depth + 1)) return VO_STOP_1;
    return vo_walk_node(w, nt_ref(nt, n, "value"), depth) ? VO_STOP_1 : VO_STOP_0;
  }
  if (nt_is_and_write_kind(k)) return VO_STOP_1;
  if (nt_is_write_kind(k) && !nt_is_op_write_kind(k) && k != NK_MatchWriteNode)
    return vo_walk_node(w, nt_ref(nt, n, "value"), depth) ? VO_STOP_1 : VO_STOP_0;
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, n, "name");
    int r = nt_ref(nt, n, "receiver");
    if (!cn) return VO_STOP_0;
    TyKind rt = r >= 0 ? infer_type(c, r) : TY_UNKNOWN;
    if ((ty_is_array(rt) || ty_is_hash(rt)) &&
        (sp_streq(cn, "[]") || sp_streq(cn, "first") || sp_streq(cn, "last") || sp_streq(cn, "dig") ||
         sp_streq(cn, "min") || sp_streq(cn, "max") || sp_streq(cn, "find") || sp_streq(cn, "detect") ||
         sp_streq(cn, "sample") || sp_streq(cn, "pop") || sp_streq(cn, "shift") || sp_streq(cn, "delete")))
      return VO_STOP_1;
    /* (a class method: each def of the name the call may run, one made after it too) */
    int self, k = mm_class_method_owner(c, n, r, &self);
    if (k >= 0) {
      int def = 0;
      for (int si = an_scopes_named_first(c, cn); si >= 0; si = an_scopes_named_next(c, cn, si)) {
        const Scope *m = &c->scopes[si];
        if (!m->is_cmethod || m->def_node < 0 || m->class_id < 0 ||
            (m->class_id != k && !is_descendant(c, k, m->class_id) && !(self && is_descendant(c, m->class_id, k)))) continue;
        def = 1;
        if (mm_def_may_answer_nil(w, nt, m->def_node, depth)) return VO_STOP_1;
      }
      if (def || r >= 0) return VO_STOP_0;
    }
    int cls = r < 0 || nt_kind(nt, r) == NK_SelfNode ? -1 : ty_is_object(rt) ? ty_object_class(rt) : -2;
    if (cls == -2) return VO_STOP_0;
    int mi = cls < 0 ? call_target(c, n, -1, cn, CT_TOP, NULL) : call_target(c, n, cls, cn, 0, NULL);
    if (mi < 0 || mi >= c->nscopes || c->scopes[mi].def_node < 0) return VO_STOP_0;
    int body = nt_ref(nt, c->scopes[mi].def_node, "body");
    if (body < 0) return VO_STOP_1; /* empty method body returns nil */
    return vo_walk_node(w, body, depth + 1) ? VO_STOP_1 : VO_STOP_0;
  }
  return VO_CONT;
}

/* The singleton classes in sg[0..n) of objects of class k (an object's own `def o.m`, `extend`, `class << o`):
   written on the method_missing split's `instance_of?(K)` test q as "iof_skip", the cls ids the test leaves out
   (emit_object_call), as an object whose singleton class answers the name is no miss though instance_of?(K)
   holds for it */
static void mm_iof_skip_mark(Compiler *c, NodeTable *nt, int q, int k, const int *sg, int n) {
  char buf[64 * 12 + 1];   /* (ansg holds up to 64: a rebound literal's split) */
  size_t len = 0;
  buf[0] = 0;
  for (int i = 0; i < n; i++)
    if (c->classes[sg[i]].is_singleton_of - 1 == k && len + 12 < sizeof buf)
      len += (size_t)snprintf(buf + len, sizeof buf - len, ",%d", sg[i]);
  if (len) nt_node_set_str(nt, q, "iof_skip", sp_xstrdup(buf));
}

static int mm_value_may_be_nil(Compiler *c, int n) {
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_FOLLOW_RETURN | VO_FOLLOW_LOCALS | VO_LOCAL_PLAIN_ONLY,
    .max_depth = 12,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = mm_value_may_be_nil_node,
    .on_vp_special = vo_special_nil
  };
  return vo_walk_run(c, &cfg, n, c);
}
/* mm_value_may_be_nil_node, with each method a call may run (an override of a subclass too) asked by its `return`s as
   well as its last value */
static VoAction mm_answer_may_be_nil_node(VoWalk *w, int n, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  const char *cn = nt_kind(nt, n) == NK_CallNode ? nt_str(nt, n, "name") : NULL;
  int r = cn ? nt_ref(nt, n, "receiver") : -1, k = -1, mi = -1;
  if (cn && (r < 0 || nt_kind(nt, r) == NK_SelfNode)) {
    const Scope *s = comp_scope_of(c, n);
    mi = comp_self_call_mi(c, n, cn);
    k = s && !s->is_cmethod ? s->class_id : -1;
  }
  else if (cn && ty_is_object(infer_type(c, r))) {
    k = ty_object_class(infer_type(c, r));
    mi = call_target(c, n, k, cn, 0, NULL);
  }
  if (mi < 0 || c->scopes[mi].def_node < 0) return mm_value_may_be_nil_node(w, n, depth, ud);
  if (mm_def_may_answer_nil(w, nt, c->scopes[mi].def_node, depth)) return VO_STOP_1;
  int nd = 0;
  const int *ds = k >= 0 ? comp_descendants(c, k, &nd) : NULL;
  for (int i = 0; i < nd; i++) {
    int kmi = call_target(c, n, ds[i], cn, 0, NULL);
    if (kmi >= 0 && kmi != mi && c->scopes[kmi].def_node >= 0 &&
        mm_def_may_answer_nil(w, nt, c->scopes[kmi].def_node, depth)) return VO_STOP_1;
  }
  return VO_STOP_0;
}
/* May call v answer nil, by what the methods it runs say? Asked while the types settle, ahead of the nil marks. */
int call_answer_may_be_nil(Compiler *c, int v) {
  if (v < 0 || nt_kind(c->nt, v) != NK_CallNode) return 0;
  IMEMO_DEP_GLOBAL();
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_FOLLOW_RETURN | VO_FOLLOW_LOCALS | VO_LOCAL_PLAIN_ONLY,
    .max_depth = 12,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = mm_answer_may_be_nil_node,
    .on_vp_special = vo_special_nil
  };
  return vo_walk_run(c, &cfg, v, c);
}
/* A method NilClass has, called on a value typed as one class of the
   program's that may also be nil (mm_value_may_be_nil): nil's answer is
   NilClass's own, whatever the class's method of the name answers and
   whatever type it has, so the call splits on the receiver:
     (__r = recv; nil == __r ? nil.m(args) : __r.m(args))
   Left as it was where the emission already puts nil's answer beside the
   call (a class method of the name with nil's type: emit_nil_answer_call),
   and where Object's method takes a nil receiver as nil itself. */
/* (Object's or no method of the class: the typed emission reads the object) */
static const char *const nil_split_always_names[] = {
  "frozen?", "object_id", "__id__", "methods", "public_methods", "instance_variables", "instance_variable_get",
  "instance_variable_set", "instance_variable_defined?", "to_a", "to_h", "to_i", "to_f", "to_r", "to_c",
  "rationalize", "=~", "!~", "<=>", "equal?", "eql?", "&", "|", "^", NULL };
/* (a method of the class's own: it would run for nil) */
static const char *const nil_split_own_names[] = {
  "nil?", "to_s", "inspect", "==", "!=", "!", "===", "class", "is_a?", "kind_of?", "instance_of?",
  "respond_to?", "freeze", "hash", "dup", "clone", "itself", "send", "public_send", "__send__", "tap", "then",
  "yield_self", "display", NULL };
/* does the emission serve nil's answer for the class's own method of the
   name, by the call's type (cplan_nil_answer_served)? */
static int nil_split_served(Compiler *c, int id, const char *nm, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  TyKind t = infer_type(c, id);
  /* (a conversion's nil arm is emitted only for a nil the program writes: not for an ivar left unset) */
  int conv = argc == 0 && (is_to_s_name(nm) || is_inspect_name(nm) || is_to_i_name(nm) || is_hash_name(nm) ||
                           is_to_f_name(nm) || sp_streq(nm, "to_a") || sp_streq(nm, "to_h"));
  if (conv && !mm_value_may_be_nil(c, nt_ref(nt, id, "receiver"))) return 0;
  if ((is_to_s_name(nm) || is_inspect_name(nm)) && argc == 0) return t == TY_STRING;
  if ((is_to_i_name(nm) || is_hash_name(nm)) && argc == 0) return t == TY_INT;
  if (is_to_f_name(nm) && argc == 0) return t == TY_FLOAT;
  if (sp_streq(nm, "to_a") && argc == 0) return t == TY_POLY_ARRAY || ty_is_array(t);
  if (sp_streq(nm, "to_h") && argc == 0 && nt_ref(nt, id, "block") < 0) return ty_is_hash(t);
  if (t != TY_BOOL) return 0;
  if ((sp_streq(nm, "nil?") || sp_streq(nm, "!") || sp_streq(nm, "frozen?")) && argc == 0) return 1;
  if (is_kind_query(nm) && argc == 1) return nt_kind(nt, argv[0]) == NK_ConstantReadNode;
  return is_eq_or_eqq_name(nm) && argc == 1;
}
/* May the receiver be nil by what the code says (mm_value_may_be_nil), or
   as a parameter some call hands nil or whose default is nil, or as an ivar
   (read directly or through its reader) some write of its class gives such
   a value? */
static int nil_split_same_hierarchy(Compiler *c, int a, int b) {
  if (a == b) return 1;
  if (a < 0 || b < 0 || a >= c->nclasses || b >= c->nclasses) return 0;
  for (int p = c->classes[a].parent, d = 0; p >= 0 && p < c->nclasses && d < c->nclasses; p = c->classes[p].parent, d++)
    if (p == b) return 1;
  for (int p = c->classes[b].parent, d = 0; p >= 0 && p < c->nclasses && d < c->nclasses; p = c->classes[p].parent, d++)
    if (p == a) return 1;
  return 0;
}
/* (a name neither list holds: a NilClass method of the program's of it splits an Integer or a Float that may be nil) */
int nil_split_onum_name(const char *nm) {
  return nm && !str_in(nm, nil_split_always_names) && !str_in(nm, nil_split_own_names);
}
static int nil_split_non_object_lit(NodeKind k) {
  switch (k) {
  case NK_SelfNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
  case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_InterpolatedStringNode:
  case NK_SymbolNode: case NK_ArrayNode: case NK_HashNode: case NK_RangeNode:
  case NK_RegularExpressionNode: case NK_LambdaNode:
    return 1;
  default:
    return 0;
  }
}
static int nil_split_body_stmt(const NodeTable *nt, int body, int w) {
  if (body == w) return 1;
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
  int n = 0; const int *st = nt_arr(nt, body, "body", &n);
  for (int i = 0; i < n; i++) if (st[i] == w) return 1;
  return 0;
}
static int nil_split_ivar_may_nil(Compiler *c, int cid, const char *ivn, int depth) {
  const NodeTable *nt = c->nt;
  if (cid < 0 || !ivn || depth > 2) return 0;
  /* Snapshot matching write nodes before recursing into nil_split_may_nil,
     whose infer_type calls may mutate nt->version and rebuild ivw_shared_ix. */
  int wstk[16], *ws_ids = wstk, wn_cnt = 0, wn_cap = 16;
  int in_init = 0;
  for (int r = ivw_shared_first(c, ivn); r >= 0; r = ivw_shared_next(r)) {
    int w = ivw_shared_node(r);
    if (nt_kind(nt, w) != NK_InstanceVariableWriteNode) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, ivn)) continue;
    Scope *ws = comp_scope_of(c, w);
    if (!ws || !nil_split_same_hierarchy(c, ws->class_id, cid)) continue;
    if (wn_cnt >= wn_cap) {
      int ncap = wn_cap * 2;
      int *nb = (int *)sp_xmalloc(sizeof(int) * (size_t)ncap);
      memcpy(nb, ws_ids, sizeof(int) * (size_t)wn_cnt);
      if (ws_ids != wstk) free(ws_ids);
      ws_ids = nb; wn_cap = ncap;
    }
    ws_ids[wn_cnt++] = w;
    /* (a write initialize runs on each path: a statement of its body, not one under an `if`) */
    in_init |= ws->name && sp_streq(ws->name, "initialize") && nil_split_body_stmt(nt, ws->body, w);
  }
  int may = 0;
  for (int i = 0; i < wn_cnt && !may; i++)
    if (nil_split_may_nil(c, nt_ref(nt, ws_ids[i], "value"), depth + 1)) may = 1;
  if (ws_ids != wstk) free(ws_ids);
  if (may) return 1;
  /* (no initialize writes it: nil until a setter or another method has run) */
  return !in_init;
}
static int nil_split_call_arg(const NodeTable *nt, int id, const Scope *s, int k) {
  int argc = 0; const int *argv = nt_call_args(nt, id, &argc);
  int arg = -1, plain = 1;
  for (int i = 0; i < argc && i <= k; i++) {
    NodeKind ak = nt_kind(nt, argv[i]);
    plain &= ak != NK_SplatNode && ak != NK_KeywordHashNode && ak != NK_BlockArgumentNode;
  }
  if (plain && k < argc) arg = argv[k];
  else if (argc > 0 && nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode && s->pnames[k]) {
    /* a keyword parameter: the pair written with its name */
    int en = 0; const int *ev = nt_arr(nt, argv[argc - 1], "elements", &en);
    for (int i = 0; i < en && arg < 0; i++) {
      if (nt_kind(nt, ev[i]) != NK_AssocNode) continue;
      int key = nt_ref(nt, ev[i], "key");
      const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
      if (kn && sp_streq(kn, s->pnames[k])) arg = nt_ref(nt, ev[i], "value");
    }
  }
  return arg;
}
/* Lazy per-class index of `new` calls with arguments whose inferred type is a
   program object class, so nil_split_param_handed_nil on initialize visits only
   `new` sites in s->class_id's hierarchy instead of every `new` in the program. */
static void nil_split_new_index_ensure(Compiler *c) {
  AnDesugarCaches *ad = ad_caches(c);
  const NodeTable *nt = c->nt;
  if (ad_nt_fresh(&ad->ns_new.stamp, nt) &&
      ad->ns_new.nclasses == c->nclasses && ad->ns_new.ty_edits == comp_ty_edits)
    return;
  int nc = c->nclasses > 0 ? c->nclasses : 1;
  if (nc > ad->ns_new.head_cap) {
    free(ad->ns_new.head);
    ad->ns_new.head = (int *)sp_xmalloc(sizeof(int) * (size_t)nc);
    ad->ns_new.head_cap = nc;
  }
  for (int i = 0; i < nc; i++) ad->ns_new.head[i] = -1;
  ad->ns_new.n = 0;
  for (int id = an_calls_named_first(c, "new"); id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int r = nt_ref(nt, id, "receiver");
    if (r < 0 || nt_ref(nt, id, "arguments") < 0) continue;
    TyKind nt_ = infer_type(c, id);
    int kc = ty_is_object(nt_) ? ty_object_class(nt_) : -1;
    if (kc < 0 || kc >= c->nclasses) continue;
    if (ad->ns_new.n >= ad->ns_new.cap) {
      int ncap = ad->ns_new.cap ? ad->ns_new.cap * 2 : 32;
      ad->ns_new.node = (int *)sp_xrealloc(ad->ns_new.node, sizeof(int) * (size_t)ncap);
      ad->ns_new.next = (int *)sp_xrealloc(ad->ns_new.next, sizeof(int) * (size_t)ncap);
      ad->ns_new.cap = ncap;
    }
    int slot = ad->ns_new.n++;
    ad->ns_new.node[slot] = id;
    ad->ns_new.next[slot] = ad->ns_new.head[kc];
    ad->ns_new.head[kc] = slot;
  }
  ad_nt_set(&ad->ns_new.stamp, nt);
  ad->ns_new.nclasses = c->nclasses;
  ad->ns_new.ty_edits = comp_ty_edits;
}
static void nil_split_collect_new_bucket(const AnDesugarCaches *ad, int kc, int **ids, int *n, int *cap, int *stk) {
  for (int slot = ad->ns_new.head[kc]; slot >= 0; slot = ad->ns_new.next[slot]) {
    if (*n >= *cap) {
      int ncap = *cap * 2;
      int *nb = (int *)sp_xmalloc(sizeof(int) * (size_t)ncap);
      memcpy(nb, *ids, sizeof(int) * (size_t)(*n));
      if (*ids != stk) free(*ids);
      *ids = nb; *cap = ncap;
    }
    (*ids)[(*n)++] = ad->ns_new.node[slot];
  }
}
/* Does a call of method s hand its k-th parameter a value that may be nil
   (the parameters' own marks come after the fixpoint: mark_nullable_params_of_call)?
   A plain positional argument list only; `K.new(a)` for an initialize. */
static int nil_split_param_handed_nil(Compiler *c, Scope *s, int k, int depth) {
  const NodeTable *nt = c->nt;
  if (!s->name || s->def_node < 0 || depth > 2) return 0;
  if (sp_streq(s->name, "initialize")) {
    int cid = s->class_id;
    if (cid < 0 || cid >= c->nclasses) return 0;
    nil_split_new_index_ensure(c);
    AnDesugarCaches *ad = ad_caches(c);
    /* Snapshot matching `new` call IDs before recursing into nil_split_may_nil,
       which may mutate nt/ty_edits and rebuild ad->ns_new in place. */
    int nstk[16], *nids = nstk, nn = 0, ncap = 16;
    nil_split_collect_new_bucket(ad, cid, &nids, &nn, &ncap, nstk);
    for (int p = c->classes[cid].parent, d = 0; p >= 0 && p < c->nclasses && p != cid && d < c->nclasses; p = c->classes[p].parent, d++)
      nil_split_collect_new_bucket(ad, p, &nids, &nn, &ncap, nstk);
    int nd = 0; const int *ds = comp_descendants(c, cid, &nd);
    for (int di = 0; di < nd; di++) {
      int kc = ds[di];
      if (kc >= 0 && kc < c->nclasses) nil_split_collect_new_bucket(ad, kc, &nids, &nn, &ncap, nstk);
    }
    int may = 0;
    for (int i = 0; i < nn && !may; i++) {
      int arg = nil_split_call_arg(nt, nids[i], s, k);
      if (arg >= 0 && nil_split_may_nil(c, arg, depth + 1)) may = 1;
    }
    if (nids != nstk) free(nids);
    return may;
  }
  for (int id = an_calls_named_first(c, s->name); id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int arg = nil_split_call_arg(nt, id, s, k);
    if (arg < 0) continue;
    int r = nt_ref(nt, id, "receiver");
    TyKind rt = r >= 0 && nt_kind(nt, r) != NK_SelfNode ? infer_type(c, r) : TY_UNKNOWN;
    int cls = r < 0 || nt_kind(nt, r) == NK_SelfNode ? -1 : ty_is_object(rt) ? ty_object_class(rt) : -2;
    int mi = cls == -2 ? -1 : cls < 0 ? call_target(c, id, -1, s->name, CT_TOP, NULL) : call_target(c, id, cls, s->name, 0, NULL);
    if (mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node != s->def_node) continue;
    if (mi < 0 && cls != -2) {
      /* (a self call inside a class: the class's own method) */
      Scope *cs = comp_scope_of(c, id);
      if (!cs || !nil_split_same_hierarchy(c, cs->class_id, s->class_id)) continue;
    }
    if (nil_split_may_nil(c, arg, depth + 1)) return 1;
  }
  return 0;
}
int nil_split_may_nil(Compiler *c, int n, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_NilNode) return 1;
  if (k == NK_LocalVariableReadNode) {
    Scope *s = comp_scope_of(c, n);
    const char *vn = nt_str(nt, n, "name");
    LocalVar *lv = s && vn ? scope_local(s, vn) : NULL;
    if (lv && lv->is_param) {
      if (lv->obj_nilable) return 1;
      for (int i = 0; i < s->nparams; i++) {
        if (!s->pnames[i] || !sp_streq(s->pnames[i], vn)) continue;
        if (s->pdefault && s->pdefault[i] >= 0 && nt_kind(nt, s->pdefault[i]) == NK_NilNode) return 1;
        if (nil_split_param_handed_nil(c, s, i, depth)) return 1;
      }
    }
    /* (a local some write of its scope gives a value that may be nil: a copy of such a parameter) */
    int callv[8], ncallv = 0;
    for (int w = lv && depth <= 2 ? comp_lvw_first_sc(c, (int)(s - c->scopes), vn) : -1; w >= 0; w = comp_lvw_next_sc(c, w)) {
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != s) continue;
      int wv = nt_ref(nt, w, "value");
      /* (a reader's call, `w = h.wr`, is looked at once the walk is over: its type is inferred, which can
         rebuild the write index under the walk) */
      if (wv >= 0 && nt_kind(nt, wv) == NK_CallNode) { if (ncallv < 8) callv[ncallv++] = wv; continue; }
      if (wv >= 0 && nil_split_may_nil(c, wv, depth + 1)) return 1;
    }
    for (int i = 0; i < ncallv; i++) {
      int cn = 0;
      (void)nt_call_args(nt, callv[i], &cn);
      if (cn == 0 && nt_ref(nt, callv[i], "block") < 0 && nil_split_may_nil(c, callv[i], depth + 1)) return 1;
    }
  }
  if (k == NK_InstanceVariableReadNode) {
    Scope *s = comp_scope_of(c, n);
    if (s && nil_split_ivar_may_nil(c, s->class_id, nt_str(nt, n, "name"), depth)) return 1;
  }
  int cargc = 0;
  if (k == NK_CallNode) (void)nt_call_args(nt, n, &cargc);
  if (k == NK_CallNode && cargc == 0 && nt_ref(nt, n, "block") < 0) {
    /* an attr_reader's call: its ivar */
    const char *cn = nt_str(nt, n, "name");
    int r = nt_ref(nt, n, "receiver");
    Scope *s = comp_scope_of(c, n);
    TyKind rt = r >= 0 && nt_kind(nt, r) != NK_SelfNode ? infer_type(c, r) : TY_UNKNOWN;
    int cls = r < 0 || nt_kind(nt, r) == NK_SelfNode ? (s ? s->class_id : -1) : ty_is_object(rt) ? ty_object_class(rt) : -1;
    MethodLookup ml = { .def_class = -1 };
    if (cn && cls >= 0 && call_attr_target(c, n, cls, cn, 0, &ml)) {
      const char *ivn = NULL;
      ivn = ivar_name_of(cn);
      if (nil_split_ivar_may_nil(c, cls, ivn, depth)) return 1;
    }
    /* a reader the program writes out, `def wr = @wr`, of the class or of a subclass that overrides it
       (`def wr = nil`): the last statement of its body */
    int seen[8], nseen = 0;
    /* (a boxed receiver: the reader of each class that has one) */
    int boxed = cls < 0 && rt == TY_POLY;
    for (int k = 0; cn && boxed && k < c->nclasses; k++) {
      int up = c->classes[k].parent;
      if (!comp_is_reader(&c->classes[k], cn) || (up >= 0 && up < c->nclasses && comp_is_reader(&c->classes[up], cn))) continue;
      if (nil_split_ivar_may_nil(c, k, ivar_name_of(cn), depth)) return 1;
    }
    for (int k = 0; cn && (cls >= 0 || boxed) && depth <= 2 && k < c->nclasses; k++) {
      if (boxed ? comp_class_is_module(c, &c->classes[k]) : (k != cls && !is_descendant(c, k, cls))) continue;
      int mi = call_target(c, n, k, cn, 0, NULL);
      if (mi < 0 || mi >= c->nscopes || c->scopes[mi].def_node < 0 || c->scopes[mi].nparams != 0) continue;
      int dup = 0;
      for (int i = 0; i < nseen; i++) dup |= seen[i] == mi;
      if (dup || nseen >= 8) continue;
      seen[nseen++] = mi;
      int body = c->scopes[mi].body, last = body;
      if (body >= 0 && nt_kind(nt, body) == NK_StatementsNode) {
        int bn = 0; const int *bs = nt_arr(nt, body, "body", &bn);
        last = bn > 0 ? bs[bn - 1] : -1;
      }
      if (last < 0) return 1;
      NodeKind lk = nt_kind(nt, last);
      if (lk == NK_NilNode) return 1;
      if (lk == NK_InstanceVariableReadNode && nil_split_may_nil(c, last, depth + 1)) return 1;
    }
  }
  return mm_value_may_be_nil(c, n);
}
/* (a method the program defines in NilClass itself: `class NilClass; def write_piece = nil; end`) */
int nil_split_prog_name(Compiler *c, int id, const char *nm) {
  int nk = comp_core_class(c, CORE_NILCLASS);
  MethodLookup ml = { .def_class = -1 };
  int mi = nk >= 0 ? call_target(c, id, nk, nm, 0, &ml) : -1;
  return mi >= 0 && ml.def_class == nk && c->scopes[mi].def_node >= 0;
}
/* Does call id of a name the builtin type rt has (no method of the program's
   for rt) take the split too: NilClass's method of the name answers another
   type than the builtin, whose slot does not hold nil's answer? */
static int nil_split_builtin_differs(Compiler *c, int id, TyKind rt, const char *nm, unsigned char **given) {
  int core = rt == TY_STRING ? CORE_STRING : rt == TY_INT ? CORE_INTEGER : rt == TY_FLOAT ? CORE_FLOAT
           : ty_is_array(rt) ? CORE_ARRAY : ty_is_hash(rt) ? CORE_HASH : -1;
  int obj = ty_is_object(rt), k = obj ? ty_object_class(rt) : core >= 0 ? comp_core_class(c, core) : -1;
  int mi = call_target(c, id, comp_core_class(c, CORE_NILCLASS), nm, 0, NULL);
  /* (a method that may change its arguments has them typed by its callers, which the nil side's call would narrow) */
  if (mi >= 0 && !nil_method_reads_params(c, mi, given)) return 0;
  /* (an object of a class with no <=> has Object's, which NilClass's answers ahead of) */
  if (obj && (call_target(c, id, k, nm, 0, NULL) >= 0 || call_attr_target(c, id, k, nm, 0, NULL))) return 0;
  if (obj && sp_streq(nm, "<=>")) return 1;
  /* (an operator but [] keeps its own emission, which tests the nil) */
  if ((core < 0 && !obj) || !(nm[0] == '_' || isalpha((unsigned char)nm[0]) || sp_streq(nm, "[]"))) return 0;
  if (mi < 0 || (k >= 0 && call_target(c, id, k, nm, 0, NULL) >= 0) || !builtin_instance_name_known(nm)) return 0;
  TyKind bt = infer_type(c, id), nr = (TyKind)c->scopes[mi].ret;
  return !ty_is_untyped(bt) && !ty_is_unknown_or_void(bt) && nr != TY_UNKNOWN && nr != bt;
}
static int cmp_nil_split_cand(const void *a, const void *b) {
  return ((const NilSplitCand *)a)->id - ((const NilSplitCand *)b)->id;
}
int desugar_nilable_object_nil_methods(Compiler *c) {
  unsigned long long work = nt_work_now();
  NodeTable *nt = (NodeTable *)c->nt;
  if (g_infer_optimistic) { nt_work_step("desugar_nilable_object_nil_methods", work); return 0; }
  int n0 = nt->count;
  AnDesugarCaches *ad = ad_caches(c);
  if (!ad_nt_fresh(&ad->ns.stamp, nt)) {
    ad->ns.n = 0;
    const char *const *lists[2] = { nil_split_always_names, nil_split_own_names };
    for (int li = 0; li < 2; li++) {
      unsigned char always = (unsigned char)(li == 0);
      for (int ni = 0; lists[li][ni]; ni++) {
        const char *target = lists[li][ni];
        for (int id = an_calls_named_first(c, target); id >= 0; id = an_calls_named_next(id)) {
          if (id >= n0 || nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) continue;
          const char *nm = nt_str(nt, id, "name");
          if (!nm || !sp_streq(nm, target)) continue;
          int recv = nt_ref(nt, id, "receiver");
          if (recv < 0 || nt_pass_flag(nt, id, NT_PF_NIL_SPLIT_KEPT)) continue;
          if (nil_split_non_object_lit(nt_kind(nt, recv))) continue;
          SP_VEC_ENSURE(ad->ns.items, ad->ns.cap, ad->ns.n + 1, 32);
          ad->ns.items[ad->ns.n++] = (NilSplitCand){ id, target, always };
        }
      }
    }
    int nk = comp_core_class(c, CORE_NILCLASS);
    for (int mi = 1; nk >= 0 && mi < c->nscopes; mi++) {
      const Scope *ms = &c->scopes[mi];
      if (ms->class_id != nk || ms->is_cmethod || ms->def_node < 0 || !ms->name) continue;
      if (str_in(ms->name, nil_split_always_names) || str_in(ms->name, nil_split_own_names)) continue;
      int dup = 0;
      for (int q = 1; q < mi && !dup; q++)
        dup = c->scopes[q].class_id == nk && !c->scopes[q].is_cmethod && c->scopes[q].def_node >= 0 &&
              c->scopes[q].name && sp_streq(c->scopes[q].name, ms->name);
      if (dup) continue;
      for (int id = an_calls_named_first(c, ms->name); id >= 0; id = an_calls_named_next(id)) {
        if (id >= n0 || nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) continue;
        const char *nm = nt_str(nt, id, "name");
        if (!nm || !sp_streq(nm, ms->name)) continue;
        int recv = nt_ref(nt, id, "receiver");
        if (recv < 0 || nt_pass_flag(nt, id, NT_PF_NIL_SPLIT_KEPT)) continue;
        if (nil_split_non_object_lit(nt_kind(nt, recv))) continue;
        SP_VEC_ENSURE(ad->ns.items, ad->ns.cap, ad->ns.n + 1, 32);
        ad->ns.items[ad->ns.n++] = (NilSplitCand){ id, ms->name, 2 };
      }
    }
    if (ad->ns.n > 1) qsort(ad->ns.items, (size_t)ad->ns.n, sizeof ad->ns.items[0], cmp_nil_split_cand);
    ad_nt_set(&ad->ns.stamp, nt);
  }
  int changed = 0, *picks = NULL, npicks = 0, cpicks = 0;
  unsigned char *given = NULL;
  for (int ci = 0; ci < ad->ns.n; ci++) {
    int id = ad->ns.items[ci].id;
    int always = ad->ns.items[ci].always;
    if (id >= n0 || nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) continue;
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    if (!nm || recv < 0 || nt_pass_flag(nt, id, NT_PF_NIL_SPLIT_KEPT)) continue;
    /* (an aliased call renamed in place: nil's arm keeps the name written, where the program gives nil a method of
       it) */
    const char *nilnm = nt_str(nt, id, "nil_name");
    if (nilnm && (sp_streq(nilnm, nm) || !nil_split_prog_name(c, id, nilnm))) nilnm = NULL;
    if (!sp_streq(nm, ad->ns.items[ci].name)) {
      /* An earlier infer_type in this round may have renamed an aliased call in place. */
      always = str_in(nm, nil_split_always_names);
      if (!always && !nilnm && !str_in(nm, nil_split_own_names)) continue;
    }
    if (always == 2 && !nil_split_prog_name(c, id, nm)) continue;
    if (nil_split_non_object_lit(nt_kind(nt, recv))) continue;
    /* (the call defined? asks of is not run: it stays a call, whose method
       desugar_defined_method_call looks up) */
    {
      const int *par = comp_parent_map(c);
      int up = par[id];
      while (up >= 0 && (nt_kind(nt, up) == NK_ParenthesesNode || nt_kind(nt, up) == NK_StatementsNode)) up = par[up];
      if (up >= 0 && nt_kind(nt, up) == NK_DefinedNode) continue;
    }
    TyKind rt = infer_type(c, recv);
    /* (and a String's call of a method a reopening of String defines: its answer for a String, nil's for nil) */
    int sk = rt == TY_STRING ? comp_core_class(c, CORE_STRING) : -1;
    int differs = nil_split_prog_name(c, id, nm) && nil_split_builtin_differs(c, id, rt, nm, &given);
    if (sk >= 0 && call_target(c, id, sk, nm, 0, NULL) < 0 && !differs) continue;
    /* (a Bignum is held by its pointer too, whose NULL is the nil: the call of Integer's method would take it;
       an Integer or a Float that may be nil takes the split for a NilClass method of the program's, whose
       answer need not fit the number's method's slot) */
    int onum = (rt == TY_INT || rt == TY_FLOAT) && always == 2;
    if (!ty_is_object(rt) && rt != TY_BIGINT && !onum && sk < 0 && !differs) continue;
    int k = sk >= 0 ? sk : rt == TY_BIGINT || rt == TY_INT ? comp_core_class(c, CORE_INTEGER)
          : rt == TY_FLOAT ? comp_core_class(c, CORE_FLOAT) : ty_object_class(rt);
    int argc = 0; const int *argv = nt_call_args(nt, id, &argc);
    /* (where the program gives nil an == through Object, Kernel, BasicObject or NilClass that is live at this call, a
       nullable variable of a class whose own or core == answers ahead of it runs nil's == when it holds nil) */
    int nil_eq_mi = ty_is_object(rt) && k >= 0 && k < c->nclasses && argc == 1 && is_eq_or_eqq_name(nm) &&
                    !cplan_builtin_call(c, id) && cplan_nil_eq_reopened(c) ? cplan_nil_eq_live(c, id) : -1;
    int nil_eq_split = nil_eq_mi >= 0 &&
                       (cplan_core_eq_runs(c, k) || cplan_undefined(c, k, 0, "==") ||
                        is_case_eq(nm) ||
                        call_target(c, id, k, "==", 0, NULL) != nil_eq_mi);
    static const NodeKind blk_k[] = { NK_BlockNode, NK_LambdaNode, NK_DefNode,
                                      NK_ClassNode, NK_ModuleNode, NK_SingletonClassNode };
    if (nil_eq_split) {
      Scope *cs = comp_scope_of(c, id);
      if ((cs && cs->entry != ENTRY_NONE) || nt_ref(nt, id, "block") >= 0) nil_eq_split = 0;
      else if (nt_subtree_has_any_kind(nt, argv[0], blk_k, 6) &&
               (nt_kind(nt, argv[0]) == NK_KeywordHashNode || nt_kind(nt, argv[0]) == NK_ForwardingArgumentsNode))
        nil_eq_split = 0;
    }
    if (!differs && !nil_eq_split && (k < 0 || k >= c->nclasses || class_is_exc_subclass(c, k))) continue;
    int splat = 0;
    for (int i = 0; i < argc; i++) {
      NodeKind ak = nt_kind(nt, argv[i]);
      splat |= ak == NK_BlockArgumentNode;
      /* (one of a method the program gives NilClass is told by its own dispatch, whose refusal reads the arguments) */
      splat |= ak == NK_SplatNode && (always == 2 || nilnm || nil_eq_split || nil_split_prog_name(c, id, nm));
    }
    if (splat) continue;
    if (differs || nil_eq_split) { /* (a builtin's method, or an == where nil's differs from the class's) */ }
    else if (nilnm) { }
    else if (always == 2) {
      /* (the class's own method ran with a NULL self where CRuby runs NilClass's) */
      if (call_target(c, id, k, nm, 0, NULL) < 0 && call_attr_target(c, id, k, nm, 0, NULL) == 0) continue;
    } else if (!always) {
      if (nil_split_served(c, id, nm, argc, argv)) continue;
      int own = call_target(c, id, k, nm, 0, NULL) >= 0 || call_attr_target(c, id, k, nm, 0, NULL) != 0;
      if (!own) continue;
    } else {
      int own = call_target(c, id, k, nm, 0, NULL) >= 0 || call_attr_target(c, id, k, nm, 0, NULL) != 0;
      if (own && nil_split_served(c, id, nm, argc, argv)) continue;
    }
    /* (a builtin's answer that may be nil, `s[7, 1].empty?`, is told by its representation) */
    if (!nil_split_may_nil(c, recv, 0) &&
        !(nil_eq_split && (call_answer_may_be_nil(c, recv) || nt_kind(nt, recv) == NK_GlobalVariableReadNode)) &&
        !(differs && (rt == TY_STRING || ty_is_int_or_float(rt)) && cplan_nil_scalar_value(c, recv, rt))) continue;
    SP_VEC_ENSURE(picks, cpicks, npicks + 1, 16);
    picks[npicks++] = id;
  }
  /* (rewritten once the types are read: an edit between two reads would have the load order built again for each) */
  unsigned char *done = npicks ? sp_xcalloc((size_t)n0, 1) : NULL;
  for (int pi = 0; pi < npicks; pi++) {
    int id = picks[pi];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int recv = nt_ref(nt, id, "receiver");
    /* (a receiver split here has another type now: the call waits for the next round) */
    int up = recv;
    while (up >= 0 && up < n0 && !done[up] && nt_kind(nt, up) == NK_CallNode) up = nt_ref(nt, up, "receiver");
    if (up >= 0 && up < n0 && done[up]) continue;
    Scope *es = comp_scope_of(c, id);
    if (!es) continue;
    char rn[64], an[64];
    snprintf(rn, sizeof rn, "__nilr_%s", comp_node_tag(c, id));
    scope_local_intern(es, rn);
    if (!scope_local(es, rn)) continue;
    /* (a scoped argument — block, lambda, def, class/module — cannot be cloned across both arms: hoist it once
       after the receiver, preserving evaluation order and keeping its scope intact) */
    static const NodeKind hoist_k[] = { NK_BlockNode, NK_LambdaNode, NK_DefNode,
                                        NK_ClassNode, NK_ModuleNode, NK_SingletonClassNode };
    int args_nd = nt_ref(nt, id, "arguments"), argc_i = 0, arg0 = -1;
    const int *argv_i = nt_call_args(nt, id, &argc_i);
    if (argc_i == 1 && args_nd >= 0 && nt_kind(nt, args_nd) == NK_ArgumentsNode &&
        nt_kind(nt, argv_i[0]) != NK_KeywordHashNode && nt_kind(nt, argv_i[0]) != NK_ForwardingArgumentsNode &&
        nt_kind(nt, argv_i[0]) != NK_SplatNode && nt_kind(nt, argv_i[0]) != NK_BlockArgumentNode &&
        nt_subtree_has_any_kind(nt, argv_i[0], hoist_k, 6)) {
      arg0 = argv_i[0];
      snprintf(an, sizeof an, "__nila_%s", comp_node_tag(c, id));
      scope_local_intern(es, an);
      if (!scope_local(es, an)) continue;
    }
    int base = nt->count;
    /* (cloned without the receiver, which each arm replaces: a copy of it left outside the tree is a read no
       write runs ahead of, and its local read as one that may be unset) */
    nt_node_set_ref(nt, id, "receiver", -1);
    if (arg0 >= 0) nt_node_set_ref(nt, id, "arguments", -1);
    int nilc = nt_clone_subtree(nt, id);
    int keep = nt_clone_subtree(nt, id);
    if (nilc < 0 || keep < 0) {
      nt_node_set_ref(nt, id, "receiver", recv);
      if (arg0 >= 0) nt_node_set_ref(nt, id, "arguments", args_nd);
      continue;
    }
    int wr = ast_lvar_write(nt, rn, recv);
    int wa = -1;
    if (arg0 >= 0) {
      nt_node_set_arr(nt, args_nd, "arguments", NULL, 0);
      nt_subtree_blank(nt, args_nd);
      wa = ast_lvar_write(nt, an, arg0);
      int na1 = ast_lvar_read(nt, an), ka1 = ast_lvar_read(nt, an);
      nt_node_set_ref(nt, nilc, "arguments", ast_args(nt, &na1, 1));
      nt_node_set_ref(nt, keep, "arguments", ast_args(nt, &ka1, 1));
    }
    const char *nilnm = nt_str(nt, nilc, "nil_name");
    if (nilnm && !sp_streq(nilnm, nt_str(nt, nilc, "name")) && nil_split_prog_name(c, id, nilnm)) {
      nt_node_set_str(nt, nilc, "name", nilnm);
      nt_clear_builtin_call(nt, nilc);
    }
    nt_node_set_ref(nt, nilc, "receiver", nt_new_node(nt, "NilNode"));
    nt_node_set_ref(nt, keep, "receiver", ast_lvar_read(nt, rn));
    nt_pass_flag_set(nt, keep, NT_PF_NIL_SPLIT_KEPT);
    int rd = ast_lvar_read(nt, rn);
    int pa = ast_args(nt, &rd, 1);
    int pred = ast_call(nt, nt_new_node(nt, "NilNode"), "equal?", pa);
    nt_node_set_ref(nt, pred, "block", -1);
    nt_mark_builtin_call(nt, pred);   /* (the program's NilClass#== is no nil test) */
    nt_set_ignore_visibility(nt, pred, 1);   /* (nor is a private one's refusal) */
    /* (by identity where the program gives nil an == of its own: emit_nil_split_test) */
    int eqk = comp_core_class(c, CORE_NILCLASS);
    if (eqk >= 0 && call_target(c, id, eqk, "==", 0, NULL) >= 0) nt_node_set_int(nt, pred, "nil_split_test", 1);
    int tst = ast_stmts(nt, &nilc, 1);
    int kst = ast_stmts(nt, &keep, 1);
    int kel = nt_new_node(nt, "ElseNode"); nt_node_set_ref(nt, kel, "statements", kst);
    int ifn = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, ifn, "predicate", pred);
    nt_node_set_ref(nt, ifn, "statements", tst);
    nt_node_set_ref(nt, ifn, "subsequent", kel);
    int all[3], nall = 0;
    all[nall++] = wr;
    if (wa >= 0) all[nall++] = wa;
    all[nall++] = ifn;
    int ost = ast_stmts(nt, all, nall);
    /* (a computed send's arm keeps the marks the dispatch finds it by) */
    sd_reset_keeping_arm(nt, id, "ParenthesesNode", 1);
    nt_node_set_ref(nt, id, "body", ost);
    /* (a computed send finds its arm by these marks, as the method_missing split leaves them) */
    if (nt_int(nt, keep, "dyn_arm", 0)) nt_node_set_int(nt, id, "dyn_arm", nt_int(nt, keep, "dyn_arm", 0));
    if (nt_int(nt, keep, "dyn_fwd", 0)) nt_node_set_int(nt, id, "dyn_fwd", nt_int(nt, keep, "dyn_fwd", 0));
    if (nt_str(nt, keep, "dyn_name")) nt_node_set_str(nt, id, "dyn_name", nt_str(nt, keep, "dyn_name"));
    if (nt_str(nt, keep, "dyn_arm_below")) nt_node_set_str(nt, id, "dyn_arm_below", nt_str(nt, keep, "dyn_arm_below"));
    comp_stamp_scope_from(c, base, id);
    /* (nil's own method takes a splat by its count, `nil.to_h(*a)`, and the pass that spreads it ran before) */
    int nac; const int *nav = nt_call_args(nt, nilc, &nac);
    if (nt_argv_has_splat(nt, nav, nac)) expand_static_splat_args(c, nilc, nilc + 1);
    done[id] = 1;
    changed = 1;
  }
  free(done); free(picks); free(given);
  nt_work_step("desugar_nilable_object_nil_methods", work);
  return changed;
}
/* mm_value_may_be_nil for a count: a method's parameter is what its
   callers pass (and its default), and an instance or a global variable may
   hold nil. */
static VoAction nil_count_node(VoWalk *w, int n, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_InstanceVariableReadNode || k == NK_GlobalVariableReadNode || k == NK_ClassVariableReadNode) return VO_STOP_1;
  if (k == NK_LocalVariableReadNode) {
    Scope *sc = comp_scope_of(c, n);
    const char *vn = nt_str(nt, n, "name");
    LocalVar *lv = sc && vn ? scope_local(sc, vn) : NULL;
    if (!lv) return VO_STOP_1;
    if (!lv->is_param) return VO_CONT;
    int si = (int)(sc - c->scopes), pi = -1;
    if (lv->is_block_param || si == 0 || !sc->name) return VO_STOP_0;
    for (int q = 0; q < sc->nparams; q++)
      if (sc->pnames[q] && sp_streq(sc->pnames[q], vn)) { pi = q; break; }
    if (pi < 0 || (sc->rest_idx >= 0 && pi >= sc->rest_idx) || (sc->kwrest_idx >= 0 && pi >= sc->kwrest_idx)) return VO_STOP_0;
    if (comp_lvw_first_valued(c, si, vn) >= 0 && vo_walk_local(w, sc, vn, depth)) return VO_STOP_1;
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_param(si, pi), depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr ? VO_STOP_1 : VO_STOP_0;
    int res = 0;
    if (sc->pdefault && sc->pdefault[pi] >= 0) res = vo_walk_node(w, sc->pdefault[pi], depth + 1);
    const char *cnames[2] = { sc->name, sp_streq(sc->name, "initialize") ? "new" : NULL };
    for (int ci = 0; ci < 2 && cnames[ci] && !res; ci++)
      for (int id = an_calls_named_first(c, cnames[ci]); id >= 0 && !res; id = an_calls_named_next(id)) {
        if (nt_kind(nt, id) != NK_CallNode) continue;
        int an = 0; const int *av = nt_call_args(nt, id, &an);
        if (pi >= an || nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING)) continue;
        res = vo_walk_node(w, av[pi], depth + 1);
      }
    return vo_pred_leave(vo_walk_memo(w), &fr, res) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_CallNode) {
    /* (an attribute's reader answers its instance variable) */
    int r = nt_ref(nt, n, "receiver");
    const char *cn = nt_str(nt, n, "name");
    TyKind rt = r >= 0 ? infer_type(c, r) : TY_UNKNOWN;
    if (cn && ty_is_object(rt)) {
      int mi = call_target(c, n, ty_object_class(rt), cn, 0, NULL);
      if (mi < 0 || mi >= c->nscopes || c->scopes[mi].def_node < 0) return VO_STOP_1;
    }
    /* (a call on a receiver known only at run time, whose answer no def
       says: an attribute of an object read out of a mixed Array) */
    if (cn && rt == TY_POLY) return VO_STOP_1;
  }
  return mm_value_may_be_nil_node(w, n, depth, ud);
}
static int nil_count_may_be_nil(Compiler *c, int n) {
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_FOLLOW_RETURN | VO_FOLLOW_LOCALS | VO_LOCAL_PLAIN_ONLY,
    .max_depth = 12,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = nil_count_node,
    .on_vp_special = vo_special_nil
  };
  return vo_walk_run(c, &cfg, n, c);
}
/* `a.flatten(n)`, `a.max(n)`, `a.min(n)`, `a.permutation(n)` and
   `a.cycle(n)` on an Array (max, min and cycle on a Hash too, cycle on a Range) where n is nil: CRuby
   reads a nil there as the argument left out. A nil written out, or a
   variable that only holds nil, is dropped. An Integer the code may give a
   nil (nil_count_may_be_nil), or a value of no settled class, is asked
   first: the call becomes `(r = recv; n = arg; n.nil? ? r.m : r.m(n))`, a
   variable read in place and anything else through a local of its own.
   An Integer count nothing gives a nil keeps the call as written, typed
   as its count form is. (A Range's max(nil) and a Hash's flatten(nil)
   raise TypeError in CRuby as well.) */
int desugar_nil_count_arg(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  if (g_infer_optimistic) return 0;
  static const char *const calls_of[] = { "flatten", "max", "min", "permutation", "cycle", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, nt->count, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    if (!nm || recv < 0 || nt_int(nt, id, "nil_count_kept", 0)) continue;
    int minmax = sp_streq(nm, "max") || sp_streq(nm, "min"), cyc = sp_streq(nm, "cycle");
    if (nt_ref(nt, id, "block") >= 0 && !cyc) continue;
    int argc; const int *argv = nt_call_args(nt, id, &argc);
    if (argc != 1 || nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING)) continue;
    int arg = argv[0];
    NodeKind ak = nt_kind(nt, arg);
    TyKind at = ak == NK_NilNode ? TY_NIL : infer_type(c, arg);
    int asked = 0;
    if (at != TY_NIL) {
      /* (a value of no type yet the code may give a nil, as an attribute
         nothing writes: `a.max(cfg.n)`, asked as an Integer that may be one) */
      if (at == TY_INT || at == TY_UNKNOWN ? !nil_count_may_be_nil(c, arg) : at != TY_POLY) continue;
      asked = 1;
    }
    else if (ak != NK_NilNode && ak != NK_LocalVariableReadNode) asked = 1;
    TyKind rt = infer_type(c, recv);
    /* (a receiver of more than one type, given a nil written out: its max
       or min reads it as no count too, but for a Range's, which raises, and
       a method of the program's of the name) */
    int boxed = minmax && !asked && ty_is_untyped(rt) && rt != TY_UNKNOWN && !value_may_be_range(c, recv) &&
                !an_user_defines_method(c, nm);
    if (!boxed && !(ty_is_array(rt) || ((minmax || cyc) && ty_is_hash(rt)) || (cyc && rt == TY_RANGE))) continue;
    if (cplan_user(c, id).mi >= 0 || comp_builtin_kind_reopen_mi(c, id, rt, nm) >= 0) continue;
    if (!asked) {
      nt_node_set_ref(nt, id, "arguments", -1);
      if (cyc) nt_node_set_int(nt, id, "nil_count", 1);   /* (its Enumerator's inspect shows the nil) */
      changed = 1;
      continue;
    }
    if (nt_safe_nav(nt, id)) continue;
    int base = nt->count;
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    /* (a cycle over a program object keeps the hop beside it in each arm, and holds the object) */
    int obj = nt_ref(nt, id, "block") < 0 && sp_streq(nm, "cycle") ? comp_cycle_object(c, recv) : -1;
    if (obj >= 0) recv = obj;
    NodeKind rk = nt_kind(nt, recv);
    int rheld = !nt_is_lvar_or_ivar_read_kind(rk) && rk != NK_SelfNode && rk != NK_ConstantReadNode;
    int aheld = ak != NK_LocalVariableReadNode;
    /* (a variable read is the receiver before a count that assigns it: `h.cycle((h = x; nil))`) */
    if (!rheld && aheld && rk != NK_SelfNode && rk != NK_ConstantReadNode)
      rheld = rk != NK_LocalVariableReadNode || fwd_subtree_writes(nt, arg, nt_str(nt, recv, "name"), 0, 0);
    char rn[128], an[128];
    snprintf(rn, sizeof rn, "__nilcnt_recv_%s", comp_node_tag(c, id));
    snprintf(an, sizeof an, "__nilcnt_arg_%s", comp_node_tag(c, id));
    int with = nt_clone_subtree(nt, id), without = nt_clone_subtree(nt, id);
    if (with < 0 || without < 0) break;
    nt_node_set_int(nt, with, "nil_count_kept", 1);
    nt_node_set_ref(nt, without, "arguments", -1);
    if (cyc) nt_node_set_int(nt, without, "nil_count", 1);
    int body[3], nb = 0;
    if (rheld) {
      int w = ast_lvar_write(nt, rn, recv); nt_node_set_int(nt, w, "depth", 0);
      body[nb++] = w;
      int r1 = ast_lvar_read(nt, rn), r2 = ast_lvar_read(nt, rn);
      nt_node_set_int(nt, r1, "depth", 0); nt_node_set_int(nt, r2, "depth", 0);
      nt_node_set_ref(nt, obj >= 0 ? nt_ref(nt, with, "receiver") : with, "receiver", r1);
      nt_node_set_ref(nt, obj >= 0 ? nt_ref(nt, without, "receiver") : without, "receiver", r2);
    }
    int test_of;
    if (aheld) {
      int w = ast_lvar_write(nt, an, arg); nt_node_set_int(nt, w, "depth", 0);
      body[nb++] = w;
      int a1 = ast_lvar_read(nt, an); nt_node_set_int(nt, a1, "depth", 0);
      int wa = ast_args(nt, &a1, 1);
      nt_node_set_ref(nt, with, "arguments", wa);
      test_of = ast_lvar_read(nt, an); nt_node_set_int(nt, test_of, "depth", 0);
    }
    else test_of = nt_clone_subtree(nt, arg);
    int test = ast_call(nt, test_of, "nil?", -1);
    nt_mark_builtin_call(nt, test);
    int ifn = disp_choose(nt, test, without, with);
    body[nb++] = ifn;
    int stmts = nt_new_node(nt, "StatementsNode");
    nt_node_set_arr(nt, stmts, "body", body, nb);
    int sc = c->nscope[id];
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", stmts);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = sc;
      if (!nt_int(nt, j, "node_line", 0)) nt_node_set_int(nt, j, "node_line", line);
      if (!nt_int(nt, j, "node_file", 0)) nt_node_set_int(nt, j, "node_file", file);
    }
    if (rheld) scope_local_intern(comp_scope_of(c, id), rn);
    if (aheld) scope_local_intern(comp_scope_of(c, id), an);
    changed = 1;
  }
  free(calls);
  return changed;
}
/* Has a split's list of the classes that miss a name no room for one more? 16 of the program's; the builtin classes
   it reopens (all the value classes, where the hook is Object's: desugar_object_hook_builtins) take none of those. */
static int mm_miss_full(const Compiler *c, const int *miss, int n) {
  int own = 0;
  for (int i = 0; i < n; i++) own += c->classes[miss[i]].core_slot < 0;
  return own >= 16 || n >= 48;
}
/* The classes a rebound self (ie_rself) that answers no name nm takes to its method_missing: every class of
   the program whose own or inherited hook a run may reach, as no fact tells which object the run binds. Into
   miss from nmiss; -1 when the split reaches its limit. */
static int mm_rself_misses(Compiler *c, int id, const char *nm, const int *mm_cls_cache, int *miss, int nmiss,
                           int *ansg, int *nansg) {
  for (int k = 0; k < c->nclasses && nmiss >= 0; k++) {
    if (c->classes[k].is_singleton_of) {
      if (mm_answers(c, id, k, nm, 0) && !mm_kernel_closed(c, id, k, nm)) {
        if (*nansg >= 16) return -1;
        ansg[(*nansg)++] = k;
      }
      continue;
    }
    if (comp_class_is_module(c, &c->classes[k]) || comp_class_anonymous(c, k)) continue;
    if (mm_user_cached(c, id, k, mm_cls_cache) < 0) continue;
    if (mm_answers(c, id, k, nm, 0) && !mm_kernel_closed(c, id, k, nm)) continue;
    if (mm_miss_full(c, miss, nmiss)) return -1;
    miss[nmiss++] = k;
  }
  return nmiss;
}
const char *const dsend_miss_names_key[DSEND_MISS_MAX] = {
  "dsend_miss_names0", "dsend_miss_names1", "dsend_miss_names2", "dsend_miss_names3" };
const char *const dsend_miss_test_key[DSEND_MISS_MAX] = {
  "dsend_miss_test0", "dsend_miss_test1", "dsend_miss_test2", "dsend_miss_test3" };
static const char *const dsend_miss_cls_key[DSEND_MISS_MAX] = {
  "dsend_miss_cls0", "dsend_miss_cls1", "dsend_miss_cls2", "dsend_miss_cls3" };

static int exc_missing_class(Compiler *c, int k) { return class_is_exc_reopen(c, k) || class_is_exc_subclass(c, k); }
static int exc_missing_universal(const char *kn) {
  return !kn || sp_streq(kn, "Exception") || sp_streq(kn, "Object") || sp_streq(kn, "Kernel") || sp_streq(kn, "BasicObject");
}
/* Does the hook of scope sc keep the raise? */
static int exc_missing_raises(Compiler *c, const Scope *sc) {
  const NodeTable *nt = c->nt;
  return comp_class_is_module(c, &c->classes[sc->class_id]) ||
         /* (a super already lowered to its raise, desugar_method_missing_super, marks the body) */
         (sc->body >= 0 && nt_pass_flag(nt, sc->body, NT_PF_MM_SUPER_RAISE)) ||
         nt_subtree_has_kind(nt, sc->def_node, NK_SuperNode) || nt_subtree_has_kind(nt, sc->def_node, NK_ForwardingSuperNode);
}
/* See compiler.h. */
unsigned char *exc_hooked_classes(Compiler *c, int *other, int *yields) {
  enum { HOOK = 1, RAISE = 2, UNDEF = 4 };   /* the class's own method_missing; one a module brings or with a super, which keeps the raise; an undef of it */
  size_t nk = (size_t)c->nclasses;
  unsigned char *own = sp_xcalloc(nk + 1, 1), *raise = sp_xcalloc((size_t)c->nscopes + 1, 1), *on = NULL;
  int any = 0, nraise = 0, universal = 0;
  *yields = 0;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (sc->def_node < 0 || sc->is_cmethod || !sc->name || !sp_streq(comp_scope_user_name(sc), "method_missing")) continue;
    int k = sc->class_id;
    if (k >= 0 && exc_missing_raises(c, sc)) {
      raise[s] = 1; nraise++;
      if (comp_class_is_module(c, &c->classes[k])) continue;
    }
    if (exc_missing_universal(k >= 0 ? c->classes[k].name : NULL)) universal = 1;
    else if (!exc_missing_class(c, k)) continue;
    /* (a hook that yields is inlined at a call site, which the exception dispatch has no arm for) */
    if (sc->yields && k >= 0 && exc_missing_class(c, k)) *yields = 1;
    if (k >= 0) own[k] |= HOOK;
    any = 1;
  }
  /* (an undef, which may run at any point, leaves the class and those below it to the raise, also one with a method_missing
     of its own: a call on a value rescued as the class above meets the undef) */
  int undefs = any && elab_name_has_undef(c, "method_missing");
  unsigned char *asked = undefs ? sp_xcalloc(nk + 1, 1) : NULL;
  for (int k = 0; undefs && k < c->nclasses; k++)
    if (exc_missing_class(c, k) && elab_class_undefs(c, k, "method_missing", asked)) own[k] |= UNDEF;
  free(asked);
  int all = any;
  for (int k = 0; all && nraise && k < c->nclasses; k++) {
    int exc = exc_missing_class(c, k), top = exc_missing_universal(c->classes[k].name);
    if (!exc && !top) continue;
    int mi = call_target(c, -1, k, "method_missing", 0, NULL);
    if (mi < 0 || !raise[mi]) continue;
    if (top) all = 0;   /* (each exception runs it) */
    own[k] |= RAISE;
  }
  if (all) {
    on = sp_xcalloc(nk + 1, 1);
    *other = universal;
    for (int k = 0; k < c->nclasses; k++) {
      if (!exc_missing_class(c, k)) continue;
      /* the nearest class with one, up the program's classes and then the builtin ones */
      int hit = own[k];
      for (int a = c->classes[k].parent, g = 0; (!hit || undefs) && a >= 0 && g <= c->nclasses; a = c->classes[a].parent, g++) hit |= hit ? own[a] & UNDEF : own[a];
      const char *root = hit && !undefs ? NULL : class_is_exc_reopen(c, k) ? c->classes[k].name : comp_super_builtin_root(c, k, NULL), *an;
      for (int i = 0; (!hit || undefs) && root && (an = builtin_ancestor_at(root, i)); i++) {
        int a = comp_builtin_class_named(c, an);
        if (a >= 0) hit |= hit ? own[a] & UNDEF : own[a];
      }
      on[k] = hit ? hit == HOOK : universal;
    }
  }
  free(own); free(raise);
  return on;
}

static int excmm_read(NodeTable *nt, const char *rn) {
  int r = ast_lvar_read(nt, rn);
  nt_node_set_int(nt, r, "depth", 0);
  return r;
}

/* An attribute or element write, whose value is the one written whatever the method gives. */
static int exc_missing_is_write(const char *name) {
  size_t n = strlen(name);
  if (n < 2 || name[n - 1] != '=') return 0;
  return sp_streq(name, "[]=") || isalnum((unsigned char)name[n - 2]) || name[n - 2] == '_';
}

/* Turn call `id` of `name` into method_missing(:name, ...), which reaches a private one too. */
static int exc_missing_rewrite(Compiler *c, int id, const char *name) {
  NodeTable *nt = (NodeTable *)c->nt;
  int sym = nt_new_node(nt, "SymbolNode");
  int args = nt_ref(nt, id, "arguments"), n = 0;
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &n) : NULL;
  if (sym < 0) return 0;
  int *mv = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
  mv[0] = sym;
  if (n) memcpy(mv + 1, av, sizeof(int) * (size_t)n);
  int na = nt_new_node(nt, "ArgumentsNode");
  if (na >= 0) {
    nt_node_set_str(nt, sym, "value", name);
    nt_node_set_arr(nt, na, "arguments", mv, n + 1);
    nt_node_set_str(nt, id, "name", "method_missing");
    nt_node_set_ref(nt, id, "arguments", na);
    nt_set_ignore_visibility(nt, id, 1);
    comp_grow_node_arrays(c);
    c->nscope[sym] = c->nscope[na] = c->nscope[id];
  }
  free(mv);
  return na >= 0;
}

/* Is v a value that no code between its evaluation and the call can change? */
static int excmm_fixed(const NodeTable *nt, int v) {
  NodeKind k = nt_kind(nt, v);
  if (k == NK_AssocNode) return excmm_fixed(nt, nt_ref(nt, v, "key")) && excmm_fixed(nt, nt_ref(nt, v, "value"));
  if (k != NK_ArrayNode && k != NK_HashNode) return k == NK_SelfNode || (nt_kind_traits(k) & NTK_LITERAL) != 0;
  int n = 0;
  const int *el = nt_arr(nt, v, "elements", &n);
  for (int i = 0; i < n; i++) if (!excmm_fixed(nt, el[i])) return 0;
  return 1;
}
/* Is v a read, or an array or a hash of reads and literals: one whose evaluation runs no code of the program's? */
static int excmm_plain(const NodeTable *nt, int v) {
  NodeKind k = nt_kind(nt, v);
  if (nt_kind_traits(k) & NTK_READ) return 1;
  if (k == NK_AssocNode) return excmm_plain(nt, nt_ref(nt, v, "key")) && excmm_plain(nt, nt_ref(nt, v, "value"));
  if (k != NK_ArrayNode && k != NK_HashNode) return excmm_fixed(nt, v);
  int n = 0;
  const int *el = nt_arr(nt, v, "elements", &n);
  for (int i = 0; i < n; i++) if (!excmm_plain(nt, el[i])) return 0;
  return 1;
}
/* One value of a call's arguments: slot `field` of node `at`, or element `el` of its list */
typedef struct { int at, el, v; const char *field; } ExcmmArg;
typedef struct { ExcmmArg *v; int n, cap; } ExcmmArgs;
static void excmm_arg(ExcmmArgs *as, int at, int el, const char *field, int v) {
  if (v < 0) return;   /* (an anonymous splat's) */
  SP_VEC_ENSURE(as->v, as->cap, as->n + 1, 8);
  as->v[as->n++] = (ExcmmArg){ at, el, v, field };
}
/* The values of argument list `a`, in the order they are evaluated */
static void excmm_args_of(const NodeTable *nt, int a, ExcmmArgs *as) {
  int n = 0;
  const int *el = nt_arr(nt, a, nt_kind(nt, a) == NK_ArgumentsNode ? "arguments" : "elements", &n);
  for (int i = 0; i < n; i++) {
    int at = el[i];
    NodeKind k = nt_kind(nt, at);
    if (k == NK_KeywordHashNode) excmm_args_of(nt, at, as);
    else if (k == NK_SplatNode) excmm_arg(as, at, -1, "expression", nt_ref(nt, at, "expression"));
    else if (k == NK_AssocSplatNode) excmm_arg(as, at, -1, "value", nt_ref(nt, at, "value"));
    else if (k == NK_AssocNode) {
      excmm_arg(as, at, -1, "key", nt_ref(nt, at, "key"));
      excmm_arg(as, at, -1, "value", nt_ref(nt, at, "value"));
    }
    else if (k != NK_BlockArgumentNode && k != NK_ForwardingArgumentsNode) excmm_arg(as, a, i, NULL, at);
  }
}
/* Moves the arguments of call `id` to locals written ahead of it (returned, *nw of them), as both arms take a copy of
   the arguments: up to the last one that runs code, each but a literal, so that they run once and in their order. */
static int *exc_missing_args(Compiler *c, int id, int *nw) {
  NodeTable *nt = (NodeTable *)c->nt;
  ExcmmArgs as = {0};
  int last = -1, args = nt_ref(nt, id, "arguments");
  *nw = 0;
  if (args >= 0) excmm_args_of(nt, args, &as);
  for (int i = 0; i < as.n; i++) if (!excmm_plain(nt, as.v[i].v)) last = i;
  int *w = last >= 0 ? sp_xmalloc(sizeof(int) * (size_t)(last + 1)) : NULL;
  for (int i = 0; i <= last; i++) {
    const ExcmmArg *x = &as.v[i];
    if (excmm_fixed(nt, x->v)) continue;
    char an[128]; snprintf(an, sizeof an, "__excmma%d_%s", *nw, comp_node_tag(c, id));
    int v = nt_kind(nt, x->v) == NK_ImplicitNode ? nt_ref(nt, x->v, "value") : x->v;
    /* (a splat copies what it spreads, which a later argument may change) */
    NodeKind sk = x->field ? nt_kind(nt, x->at) : NK_NONE;
    if (sk == NK_SplatNode || sk == NK_AssocSplatNode) {
      int sp = nt_new_node(nt, sk == NK_SplatNode ? "SplatNode" : "AssocSplatNode"), all = nt_new_node(nt, sk == NK_SplatNode ? "ArrayNode" : "HashNode");
      nt_node_set_ref(nt, sp, x->field, v);
      nt_node_set_arr(nt, all, "elements", &sp, 1);
      v = all;
    }
    int wr = ast_lvar_write(nt, an, v), rd = excmm_read(nt, an);
    nt_node_set_int(nt, wr, "depth", 0);
    if (x->field) nt_node_set_ref(nt, x->at, x->field, rd);
    else {
      const char *list = nt_kind(nt, x->at) == NK_ArgumentsNode ? "arguments" : "elements";
      nt_arr_replace(nt, x->at, list, x->el, rd);
    }
    w[(*nw)++] = wr;
  }
  free(as.v);
  return w;
}

/* Call `id` of `name` on an exception whose class may lack the method: it becomes
     (t = e; hooked(t) ? t.method_missing(:name, ...) : t.name(...))
   hooked is a function of the generated program (exc_hooked_classes), which for a
   name that some exception class reads itself (reader) asks the run time for that too. The call as written raises for an object without the hook (nil among them), with its
   own name and arguments. */
static int exc_missing_split(Compiler *c, int id, const char *name, int reader) {
  NodeTable *nt = (NodeTable *)c->nt;
  int recv = nt_ref(nt, id, "receiver");
  int base = nt->count, sc = c->nscope[id];
  long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
  int naw, *aw = exc_missing_args(c, id, &naw);
  int held = naw || !nt_is_lvar_or_ivar_read_kind(nt_kind(nt, recv));   /* (an argument may write the receiver's variable) */
  char rn[128]; snprintf(rn, sizeof rn, "__excmm_%s", comp_node_tag(c, id));
  int has = nt_clone_subtree(nt, id), miss = nt_clone_subtree(nt, id);
  if (has < 0 || miss < 0) { free(aw); return 0; }
  nt_node_set_int(nt, has, "exc_probe", 1);
  nt_node_set_int(nt, miss, "exc_missed", 1);
  if (reader) nt_node_set_ref(nt, has, "block", -1);   /* (a reader takes no block; a hook's copy keeps it) */
  int *body = sp_xmalloc(sizeof(int) * (size_t)(naw + 2)), nb = 0, w = -1;
  if (held) {
    w = ast_lvar_write(nt, rn, recv); nt_node_set_int(nt, w, "depth", 0);
    body[nb++] = w;
  }
  for (int i = 0; i < naw; i++) body[nb++] = aw[i];
#define EXCMM_RECV() (held ? excmm_read(nt, rn) : nt_clone_subtree(nt, recv))
  if (held) {
    nt_node_set_ref(nt, has, "receiver", excmm_read(nt, rn));
    nt_node_set_ref(nt, miss, "receiver", excmm_read(nt, rn));
  }
  int cond = ast_call(nt, EXCMM_RECV(), EXC_HOOKED_CALL, -1);
  nt_mark_builtin_call(nt, cond);
  nt_node_set_int(nt, cond, "exc_probe", 1);
  if (reader && !elab_name_has_undef(c, name)) nt_node_set_str(nt, cond, "exc_reader", name);
  else if (reader) {   /* (the run time does not know of an undef) */
    int sym = nt_new_node(nt, "SymbolNode");
    nt_node_set_str(nt, sym, "value", name);
    int test = ast_call(nt, EXCMM_RECV(), "respond_to?", ast_args(nt, &sym, 1));
    nt_mark_builtin_call(nt, test);
    int no = ast_call(nt, test, "!", -1);
    nt_mark_builtin_call(nt, no);
    int a = nt_new_node(nt, "AndNode"); nt_node_set_ref(nt, a, "left", cond); nt_node_set_ref(nt, a, "right", no); cond = a;
  }
#undef EXCMM_RECV
  int ys = nt_new_node(nt, "StatementsNode"), ns = nt_new_node(nt, "StatementsNode");
  int el = nt_new_node(nt, "ElseNode"), ifn = nt_new_node(nt, "IfNode");
  nt_node_set_arr(nt, ys, "body", &miss, 1);
  nt_node_set_arr(nt, ns, "body", &has, 1);
  nt_node_set_ref(nt, el, "statements", ns);
  nt_node_set_ref(nt, ifn, "predicate", cond);
  nt_node_set_ref(nt, ifn, "statements", ys);
  nt_node_set_ref(nt, ifn, "subsequent", el);
  body[nb++] = ifn;
  int stmts = nt_new_node(nt, "StatementsNode");
  nt_node_set_arr(nt, stmts, "body", body, nb);
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", stmts);
  comp_grow_node_arrays(c);
  for (int j = base; j < nt->count; j++) {
    c->nscope[j] = sc;
    if (!nt_int(nt, j, "node_line", 0)) nt_node_set_int(nt, j, "node_line", line);
    if (!nt_int(nt, j, "node_file", 0)) nt_node_set_int(nt, j, "node_file", file);
  }
  if (held) scope_local_intern(comp_scope_of(c, id), rn);
  for (int i = 0; i < naw; i++) scope_local_intern(comp_scope_of(c, id), nt_str(nt, aw[i], "name"));
  exc_missing_rewrite(c, miss, name);
  c->uses_exc_hooked = 1;
  free(body); free(aw);
  return 1;
}

/* A call on a rescued value of a name no exception answers: the
   method_missing of the exception classes takes it. */
int desugar_exc_missing_calls(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  if (!cplan_exc_reopened(c, "method_missing", -1) && !exc_subclass_defines(c, "method_missing")) return 0;
  int other, yields;
  unsigned char *hooked = exc_hooked_classes(c, &other, &yields);
  int on = hooked && !yields;
  free(hooked);
  for (int id = n0 - 1; on && id >= 0; id--) {   /* (a call in the arguments of another first: each local has a type by the time it is read) */
    if (nt_kind(nt, id) != NK_CallNode || nt_pass_flag(nt, id, NT_PF_MM_SPLIT) || nt_int(nt, id, "defined_ask", 0) || nt_pass_flag(nt, id, NT_PF_RT_PROBE) ||
        nt_int(nt, id, "exc_probe", 0)) continue;
    int recv = nt_ref(nt, id, "receiver");
    const char *name = nt_str(nt, id, "name");
    if (recv < 0 || !name || nt_kind(nt, recv) == NK_SelfNode || nt_safe_nav(nt, id) ||
        comp_ntype(c, recv) != TY_EXCEPTION || exc_missing_is_write(name) || !cplan_exc_missing_name(c, name)) continue;
    int reader = (exc_gated_acc_fn(name) || sp_streq(name, "local_variables")) && nt_ref(nt, id, "arguments") < 0 &&
                 (nt_ref(nt, id, "block") < 0 || nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode);
    if (!reader && exc_gated_acc_fn(name)) continue;
    changed |= exc_missing_split(c, id, name, reader);
  }
  return changed;
}

/* A dynamic send's arm `id` (under send p) whose name the classes miss[] do not answer: the send's own default
   (dsend_mm) calls their method_missing with the name, so the arm needs no copy of that call. The classes' test is
   made once for the send and the name listed under it, and the switch hands a value of those classes from the arm's
   case to the default (emit_dynamic_send). The lists are the send's, not the arm's: a later pass may rewrite the
   arm. 0, and the arm is split as another call is, where the default does not take each of the classes, or one of
   them is no plain class of the program's whose chain never held the name. */
/* The send whose arm holds call id, a dynamic send's arm or a call the splat's lowering staged in one
   (`x.itself((t = ...; if t.size == 1 then recv.m(t[0]) ...))`): the nearest node that keeps the arm's name, *arm,
   and its parent in the pass's map. -2 for an arm no send holds: one a relowering replaced, in an earlier round (no
   parent: the map reaches arms through their send) or in this run (mm_relowered). Its call runs nowhere, and
   splitting it made nodes every round. -1 where the call is in no arm. */
static int dsend_arm_owner(Compiler *c, const int *parent, int pmax, int id, int *arm) {
  NodeTable *nt = (NodeTable *)c->nt;
  int x = id;
  while (x >= 0 && x < pmax && !nt_str(nt, x, "dyn_name")) x = parent[x];
  if (x < 0 || x >= pmax) return -1;
  *arm = x;
  int sc = c->nscope[id];
  AnDesugarCaches *ad = c->an_desugar;
  if (ad && ad->mm_relowered.v && sc >= 0 && sc < ad->mm_relowered.n && ad->mm_relowered.v[sc]) return -2;
  int p = parent[x];
  if (p < 0) return -2;
  return nt_kind(nt, p) == NK_CallNode && is_send_family(nt_str(nt, p, "name")) ? p : -1;
}
static int dsend_miss_defer(Compiler *c, const int *parent, int pmax, int id, int r, const char *nm, const int *mm_cls_cache,
                            const int *miss, int nmiss) {
  NodeTable *nt = (NodeTable *)c->nt;
  int arm = id, p = dsend_arm_owner(c, parent, pmax, id, &arm);
  const char *dn = p >= 0 ? nt_str(nt, arm, "dyn_name") : NULL;
  /* (a staged arm: its staging reads leaves only, which the default reads again; a split by the splat's length,
     dyn_arm_below, is the arm's own) */
  if (arm != id && (nt_str(nt, arm, "dyn_arm_below") || nt_ref(nt, arm, "dsend_kernel_guard") >= 0 ||
                    nt_int(nt, arm, "dsend_kernel_priv", 0) || nt_int(nt, arm, "kernel_recv", 0))) return 0;
  if (p < 0 || !dn || !sp_streq(dn, nm) || nt_kind(nt, p) != NK_CallNode || !is_send_family(nt_str(nt, p, "name"))) return 0;
  NodeKind rk = nt_kind(nt, r);
  if (!nt_is_lvar_or_ivar_read_kind(rk)) return 0;
  if (nt_int(nt, id, "attr_write", 0) || nt_safe_nav(nt, id) || nt_int(nt, id, "kernel_recv", 0) ||
      nt_int(nt, id, "dsend_kernel_priv", 0) || nt_ref(nt, id, "dsend_kernel_guard") >= 0 ||
      nt_str(nt, id, "dyn_arm_below")) return 0;
  /* (a literal block runs in the site's frame, which the default's proc of it does not: its `return` is the method's) */
  int sb = nt_ref(nt, p, "block"), ab = nt_ref(nt, id, "block");
  if ((sb >= 0 && nt_kind(nt, sb) != NK_BlockArgumentNode) || (ab >= 0 && nt_kind(nt, ab) != NK_BlockArgumentNode)) return 0;
  int na = 0, own = 0;
  const int *arms = nt_arr(nt, p, "dyn_send_arms", &na);
  for (int i = 0; i < na && !own; i++) own = arms[i] == arm;
  int mm = own ? arms[na - 1] : -1;
  if (mm < 0 || !nt_pass_flag(nt, mm, NT_PF_DSEND_MM)) return 0;
  int an = 0;
  const int *av = nt_call_args(nt, mm, &an);
  const char *taken = an > 0 ? nt_str(nt, av[0], "dsend_mm_classes") : NULL;
  if (!taken) return 0;
  char cls[16 * 12] = "";
  size_t len = 0;
  for (int i = 0; i < nmiss; i++) {
    int k = miss[i], held = 0;
    for (const char *q = taken; q && *q && !held; q = strchr(q, ',') ? strchr(q, ',') + 1 : "") held = atoi(q) == k;
    int hook = mm_user_cached(c, id, k, mm_cls_cache);
    if (!held || hook < 0 || mm_user_cached(c, mm, k, mm_cls_cache) != hook || c->classes[k].is_singleton_of || c->classes[k].core_slot >= 0 ||
        !c->classes[k].name || mm_defines(c, id, k, nm) || cplan_undef_before(c, id, k, nm) ||
        len + 12 >= sizeof cls) return 0;
    len += (size_t)snprintf(cls + len, sizeof cls - len, "%s%d", i ? "," : "", k);
  }
  int g = 0;
  for (; g < DSEND_MISS_MAX; g++) {
    const char *have = nt_str(nt, p, dsend_miss_cls_key[g]);
    if (!have || sp_streq(have, cls)) break;
  }
  if (g == DSEND_MISS_MAX) return 0;
  if (!nt_str(nt, p, dsend_miss_cls_key[g])) {
    int mark = nt->count, pred = -1;
    for (int i = 0; i < nmiss; i++) {
      int kp = mm_path_node(nt, id, c->classes[miss[i]].name);
      if (kp < 0) return 0;
      int q = fwd_new_node_like(nt, id, "CallNode"), qa = fwd_new_node_like(nt, id, "ArgumentsNode");
      int rr = nt_clone_subtree(nt, r);
      nt_node_set_arr(nt, qa, "arguments", &kp, 1);
      nt_node_set_str(nt, q, "name", "instance_of?");
      nt_node_set_ref(nt, q, "receiver", rr);
      nt_node_set_ref(nt, q, "arguments", qa);
      nt_mark_builtin_call(nt, q);
      cls_fact_same(c, rr, r);
      if (pred < 0) { pred = q; continue; }
      int o = fwd_new_node_like(nt, id, "OrNode");
      nt_node_set_ref(nt, o, "left", pred);
      nt_node_set_ref(nt, o, "right", q);
      pred = o;
    }
    nt_node_set_ref(nt, p, dsend_miss_test_key[g], pred);
    nt_node_set_str(nt, p, dsend_miss_cls_key[g], cls);
    comp_grow_node_arrays(c);
    comp_stamp_scope_from(c, mark, id);
  }
  const char *was = nt_str(nt, p, dsend_miss_names_key[g]);
  size_t wl = was ? strlen(was) : 0, nl = strlen(nm);
  char *all = sp_xmalloc(wl + nl + 2);
  if (wl) memcpy(all, was, wl);
  memcpy(all + wl, nm, nl);
  memcpy(all + wl + nl, "\n", 2);
  nt_node_set_str(nt, p, dsend_miss_names_key[g], all);
  free(all);
  /* (the default hands its method_missing the block: the arm kept it for those classes alone, dsend_writer_drops_block) */
  if (ab >= 0 && dsend_writer_takes_no_block(c, id, ab, nm) && !dsend_writer_has_class_mm(c, id, r))
    nt_node_set_ref(nt, id, "block", -1);
  nt_pass_flag_set(nt, id, NT_PF_MM_SPLIT);
  return 1;
}
/* A call split for the classes its receiver could be then (mm_split_cls, the class ids, -1 for nil) is asked again
   once the receiver's type moves (mm_split_rt): a type the early rounds guess (a String Array's element, before a
   method's return widened it to the general Array) left a class that came later with no method_missing arm, and the
   call raised NoMethodError for it. Its new arms are for the classes not taken before. */
static int mm_split_revisit(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  long long was = nt_int(nt, id, "mm_split_rt", 0);
  int r = nt_ref(nt, id, "receiver");
  if (!was || r < 0 || nt_int(nt, id, "dyn_arm", 0)) return 0;
  return (long long)infer_type(c, r) + 1 != was;
}
static int mm_split_covered(const char *list, int k) {
  for (const char *q = list; q && *q; q = strchr(q, ',') ? strchr(q, ',') + 1 : "")
    if (atoi(q) == k) return 1;
  return 0;
}
/* Does a Class or Module value answer nm by a method every one has (Object's, Kernel's, a reopened Class's or
   Module's) or by one a builtin class's reopening adds, or reach a class-side hook of a builtin's reopening? */
/* Is hook h one that every class object has, a def of Class's, Module's or Object's own that has run wherever call id runs? */
static int mm_class_root_hook(Compiler *c, int id, int h) {
  int def = c->scopes[h].def_node, res = 0;
  if (def < 0 || !mm_class_root(c, c->scopes[h].class_id) || elab_body_def(c, def) >= 0) return 0;
  int framed = elab_plan_enter(c, id);
  ElabWindow w;
  LoadPoint d = elab_point_of(c, def);
  res = d.region >= 0 && !elab_point_may(c, def) && !elab_point_partial(c, def) && elab_call_window(c, id, &w) == ELAB_YES &&
        (w.never || elab_cmp(d, w.from) == PROG_BEFORE);
  if (framed) elab_plan_leave(c);
  return res;
}
/* Does Kernel answer nm for call id on a value? A private function of it (`v.select { }`) does so only where the call
   reaches a private method. */
static int mm_kernel_answers(Compiler *c, int id, const char *nm) {
  const NodeTable *nt = c->nt;
  if (!builtin_method_known("Kernel", nm) && !is_kernel_module_function(nm)) return 0;
  int r = nt_ref(nt, id, "receiver");
  return !kernel_private_method(nm) || r < 0 || nt_kind(nt, r) == NK_SelfNode || nt_ignore_visibility(nt, id) || nt_send_blind(nt, id);
}
/* Does cls, Class or Module, answer nm for call id: a method of its own or an ancestor's, Kernel's as above? */
static int mm_class_builtin_answers(Compiler *c, int id, const char *cls, const char *nm) {
  return builtin_method_answers(cls, nm, 0) &&
         (!kernel_private_method(nm) || builtin_method_known(cls, nm) || builtin_method_known("Module", nm) || mm_kernel_answers(c, id, nm));
}
/* May a builtin class's own class method nm (IO.select) answer for a class value of set: a builtin's Class object, or a
   class of the program's below a builtin? */
static int mm_set_builtin_cmethod(Compiler *c, const ClsSet *set, const char *nm) {
  if (!builtin_cmethod_name_any(nm)) return 0;
  if (set->bc) return 1;
  for (int m = cls_set_next(set, c->cls_fact_ncls - 1); m >= 0; m = cls_set_next(set, m)) {
    int k = m - c->cls_fact_ncls;
    if (k < 0 || k >= c->nclasses || class_builtin_parent(c, k) != -116) return 1;
  }
  return 0;
}
static int mm_class_value_answers(Compiler *c, int id, const char *nm) {
  if (builtin_object_method_known(nm) || mm_kernel_answers(c, id, nm) ||
      (!root_guard_marked(c, nm) && cplan_object_method_named(c, nm))) return 1;
  for (int k = 0; k < c->nclasses; k++) {
    const char *kn = c->classes[k].name;
    if (kn && (sp_streq(kn, "Class") || sp_streq(kn, "Module")) && call_target(c, id, k, nm, 0, NULL) >= 0) return 1;
    if (!c->classes[k].is_builtin_const && c->classes[k].core_slot < 0) continue;
    if (call_target(c, id, k, nm, CT_CMETHOD, NULL) >= 0) return 1;
    /* (a hook of Class's, Module's or Object's own answers for every class value alike, where no call runs ahead of it:
       or its version cell tells whether it has run) */
    int h = call_target(c, id, k, "method_missing", CT_CMETHOD, NULL);
    char cell[32];
    if (h >= 0 && !mm_class_root_hook(c, id, h) && !cplan_late_class_hook_cell(c, id, k, cell)) return 1;
  }
  return 0;
}
typedef struct {
  int *mm_cls_cache, mm_nwords, mm_any, mm_any_builtin, any_blank_slate, vis_rt;
  int str_class0, str_missing, n0, pmax, *parent, *rsel, rcap;
  unsigned long long *mm_bits;
  int mm_any_class;   /* some class-side method_missing */
  int *cm_hooks, ncm_hooks, cm_nscopes, cm_ncls;   /* (mm_pass_class_hooks) */
  unsigned long cm_gen, cm_shape;
} MmPass;

/* The classes of a receiver's set whose class-side method_missing may be defined after call id (k, n of them), and
   whether one test tells it for every class of the set that has one. root: one of them whose hook is Class's, Module's
   or Object's own, which each class value without a hook of its own has, one the set does not name too (a builtin
   class); -1 for none. own: then the classes of the set with a hook of their own */
typedef struct { int k[16], n, one, root, own[16], nown; } MmLateClasses;
typedef struct {
  int id, r, a, blk, had_block, mark, revisit, dyn, rself, ie_self, vcall_site, why;
  int object_answers, top_closed, top_told, vsite, others, reread, str_mi, bk_only;
  int own_vis, typed_builtin, non_nil_lit, root_split, nil_arm, nil_own, cls_arm;
  int cls_each;   /* (with cls_arm: only for the classes of late.own, each by name) */
  int str_arm, str_guard, hook_guard, str_class, ucore, top_only_nil, hold_value;
  int no_class_test;   /* (mm_late_split) */
  int miss[64], nmiss, vmiss[16], nvmiss, ansg[64], nansg;
  MmLateClasses late;   /* (with cls_arm) */
  const char *nm, *covered;
  char covered_buf[256];
} MmSite;

/* MmLateClasses of call id, whose receiver's set is set; 0 where there are too many of them */
static int mm_late_classes(Compiler *c, int id, const ClsSet *set, MmLateClasses *l) {
  char first[32] = "", cell[32];
  int val0 = 0, nc = c->cls_fact_ncls, late0 = -1, ran0 = -1;
  l->n = l->nown = 0;
  l->one = 1;
  l->root = -1;
  for (int m = cls_set_next(set, nc - 1); m >= 0; m = cls_set_next(set, m)) {
    int k = m - nc;
    if (k >= c->nclasses || !cplan_has_method_missing(c, id, k, 1)) continue;
    int val = cplan_late_class_hook_cell(c, id, k, cell), h = cplan_mm_owner(c, id, k, 1).hook;
    /* (a class holds Class's as a copy of its own) */
    if (h >= 0 && c->scopes[h].is_cmethod_copy) h = comp_def_oldest(c, c->scopes[h].def_node);
    int root = h >= 0 && mm_class_root(c, c->scopes[h].class_id);
    if (!root) {
      if (l->nown == (int)(sizeof l->own / sizeof *l->own)) return 0;
      l->own[l->nown++] = k;
    }
    else if (val && l->root < 0) l->root = k;
    if (!val && h >= 0 && (ran0 < 0 || h == ran0) && cplan_class_hook_ran(c, id, k)) { ran0 = h; continue; }
    if (!val || !c->classes[k].name) { l->one = 0; continue; }
    if (l->n == (int)(sizeof l->k / sizeof *l->k)) return 0;
    if (!l->n) { val0 = val; late0 = h; memcpy(first, cell, sizeof first); }
    else if (val != val0 || !sp_streq(first, cell)) l->one = 0;
    l->k[l->n++] = k;
  }
  /* (a class whose hook is there at the call passes the others' test where they fall to that one: a subclass made
     after its superclass's def, beside the superclass. One def makes several, a cell each, in a body run for each) */
  if (ran0 >= 0 && ran0 != late0) l->one = 0;
  return 1;
}

/* The classes to ask for a class-side method_missing at call id, *n of them: mm_class_hook_classes', listed again where
   the methods or the classes moved since. NULL where any class may answer: a hook of main's own singleton, or a call
   an entry's arm pinned to its method. */
static const int *mm_pass_class_hooks(Compiler *c, MmPass *mp, int id, int *n) {
  mtab_enter(c);
  int on_main = comp_main_method(c, METHOD_MISSING_NAME) >= 0;
  mtab_leave(c);
  if (on_main || cplan_pinned(c, id)) return NULL;
  if (!mp->cm_hooks || mp->cm_gen != comp_table_gen || mp->cm_shape != comp_class_shape_gen() ||
      mp->cm_nscopes != c->nscopes || mp->cm_ncls != c->nclasses) {
    free(mp->cm_hooks);
    mp->cm_hooks = mm_class_hook_classes(c, &mp->ncm_hooks);
    mp->cm_gen = comp_table_gen;
    mp->cm_shape = comp_class_shape_gen();
    mp->cm_nscopes = c->nscopes;
    mp->cm_ncls = c->nclasses;
  }
  *n = mp->ncm_hooks;
  return mp->cm_hooks;
}
static int mm_class_answers(Compiler *c, int id, int k, const char *nm) {
  return mm_answers(c, id, k, nm, 0) && !mm_kernel_closed(c, id, k, nm);
}
static int mm_class_built(const Compiler *c, int k) {
  return c->classes[k].instantiated || c->classes[k].ctor_reachable;
}
static int mm_top_default_hook(Compiler *c, const MmSite *s, int mu) {
  return s->top_told && (cplan_mm_is_default(c, mu) || mm_super_renames(c, mu));
}
static int mm_bin_node(NodeTable *nt, int id, const char *kind, int l, int r) {
  int n = fwd_new_node_like(nt, id, kind);
  nt_node_set_ref(nt, n, "left", l);
  nt_node_set_ref(nt, n, "right", r);
  return n;
}

/* Populate per-pass method_missing bitsets and builtin-undef flags; returns 0 if nothing can miss. */
static int mm_pass_init(Compiler *c, MmPass *mp) {
  NodeTable *nt = (NodeTable *)c->nt;
  int nc = c->nclasses;
  int mm_ver = ct_version_named(c, METHOD_MISSING_NAME);
  memset(mp, 0, sizeof *mp);
  mp->str_class0 = comp_core_class(c, CORE_STRING);
  mp->str_missing = mp->str_class0 >= 0;
  mp->mm_cls_cache = sp_xmalloc(sizeof(int) * (size_t)(nc > 0 ? nc : 1));
  mp->mm_nwords = (nc + 63) / 64;
  mp->mm_bits = sp_xcalloc((size_t)(mp->mm_nwords > 0 ? mp->mm_nwords : 1), sizeof(unsigned long long));
  for (int k = 0; k < nc; k++) {
    /* (a class whose hook the split may call is asked again at each call, -2: whether the hook has run there is the
       call's, MmOwner.run) */
    ElabVersion vs[VER_MAX_ARMS];
    int mu = (mm_ver && elab_chain_versions(c, k, 0, METHOD_MISSING_NAME, vs, VER_MAX_ARMS) > 0) || mm_user(c, -1, k) >= 0 ? -2 : -1;
    mp->mm_cls_cache[k] = mu;
    if (mu != -1) {
      mp->mm_any = 1;
      mp->mm_bits[k >> 6] |= 1ULL << (k & 63);
      int cs = c->classes[k].core_slot;
      if (cs >= 0 && cs != CORE_OBJECT && cs != CORE_BASIC_OBJECT) mp->mm_any_builtin = 1;
    }
    if (!mp->any_blank_slate && !cplan_self_reaches_object(c, k)) mp->any_blank_slate = 1;
    /* (a reopened builtin value class, which an undef may take a name from) */
    if (c->classes[k].core_slot >= 0 && c->classes[k].core_slot != CORE_OBJECT && c->classes[k].core_slot != CORE_BASIC_OBJECT &&
        !c->classes[k].is_singleton_of) mp->str_missing = 1;
  }
  int ncm = -1;
  comp_name_responders_nodep(c, METHOD_MISSING_NAME, 1, &ncm);
  mp->mm_any_class = ncm != 0;
  if (!mp->mm_any && !mp->str_missing && !mp->mm_any_class) {
    free(mp->mm_cls_cache);
    free(mp->mm_bits);
    return 0;
  }
  mp->n0 = mp->pmax = nt->count;   /* pmax: the nodes the parent map holds (an earlier split makes more) */
  /* (a visibility edit by a name the run gives may close any method to a call from outside, which a class's
     method_missing then takes: dedit_vis_any) */
  mp->vis_rt = mp->mm_any && dedit_vis_any(c);
  c->an.ivn_entries_hold = 1;
  c->an.vsite_hold = 1;
  c->an.vsite_hold_ready = 0;
  /* (and the load record: a split adds nodes but moves no statement, so
     each point answers as it did at the pass's start; a new node takes its
     parent's, lr_par. Without the hold the first question after each
     split rebuilt the map, #12542) */
  elab_hold(c, 1);
  mm_super_hold(c, 1);
  AnDesugarCaches *ad = ad_caches(c);
  ad->mm_relowered.n = c->nscopes;
  ad->mm_relowered.v = sp_xcalloc((size_t)(c->nscopes > 0 ? c->nscopes : 1), 1);
  return 1;
}

static void mm_pass_fini(Compiler *c, MmPass *mp) {
  AnDesugarCaches *ad = ad_caches(c);
  free(ad->mm_relowered.v); ad->mm_relowered.v = NULL; ad->mm_relowered.n = 0;
  c->an.ivn_entries_hold = 0;
  c->an.vsite_hold = 0;
  c->an.vsite_hold_ready = 0;
  elab_hold(c, 0);
  mm_super_hold(c, 0);
  free(ad->mm_sends.n);
  ad->mm_sends = (MmSends){ 0 };
  free(mp->parent);
  free(mp->rsel);
  free(mp->mm_cls_cache);
  free(mp->mm_bits);
  free(mp->cm_hooks);
}

static void mm_relower_all_misses(Compiler *c, NodeTable *nt, const MmSite *s, int use_str_mi) {
  for (int i = 0; i < s->nmiss; i++) {
    int mi = use_str_mi && s->str_arm && s->miss[i] == s->str_class ? s->str_mi : mm_user(c, s->id, s->miss[i]);
    mm_relower_sends(c, nt, mi, s->nm, s->had_block);
  }
}

static void mm_update_moved_parents(NodeTable *nt, int *parent, int n0, int j) {
  for (int q = 0, nr = nt_num_refs(nt, j); q < nr; q++) {
    int child = nt_ref_at(nt, j, q);
    if (child >= 0 && child < n0) parent[child] = j;
  }
  for (int q = 0, na = nt_num_arrs(nt, j); q < na; q++) {
    int ne = 0;
    const int *items = nt_arr_at(nt, j, q, &ne);
    for (int e = 0; e < ne; e++)
      if (items[e] >= 0 && items[e] < n0) parent[items[e]] = j;
  }
}

/* Clone or read the receiver for a split arm and record it in clones[]. */
static int mm_recv_clone(NodeTable *nt, int id, int r, int hold, const char *held, int *clones, int *ncl) {
  int rr = hold >= 0 ? local_read_like(nt, id, held)
         : r >= 0 ? nt_clone_subtree(nt, r) : fwd_new_node_like(nt, id, "SelfNode");
  if (r >= 0) clones[(*ncl)++] = rr;
  return rr;
}

/* Build `rr.<pred_name>(<cls_name>)` marked as a builtin call. */
static int mm_new_type_pred(NodeTable *nt, int id, int rr, const char *pred_name, const char *cls_name) {
  int q = fwd_new_node_like(nt, id, "CallNode"), qa = fwd_new_node_like(nt, id, "ArgumentsNode");
  int kp = mm_path_node(nt, id, cls_name);
  nt_node_set_arr(nt, qa, "arguments", &kp, 1);
  nt_node_set_str(nt, q, "name", pred_name);
  nt_node_set_ref(nt, q, "receiver", rr);
  nt_node_set_ref(nt, q, "arguments", qa);
  nt_mark_builtin_call(nt, q);
  return q;
}

static int mm_or_pred(NodeTable *nt, int id, int acc, int q) {
  return acc < 0 ? q : mm_bin_node(nt, id, "OrNode", acc, q);
}

/* Check one builtin core class bk for method_missing candidacy; returns 0 on miss[] overflow. */
static int mm_try_add_builtin_miss(Compiler *c, MmSite *s, int *mm_cls_cache, int bk, int set_others) {
  if (s->str_arm && bk == s->str_class) return 1;
  if (nt_safe_nav(c->nt, s->id) && bk == comp_core_class(c, CORE_NILCLASS)) {
    if (set_others) s->others = 1;
    return 1;
  }
  int mu = mm_user_cached(c, s->id, bk, mm_cls_cache);
  if ((!s->top_closed && mu < 0) || mm_answers(c, s->id, bk, s->nm, 0)) { if (set_others) s->others = 1; return 1; }
  if (s->top_closed) {
    int e = cplan_class_name_entry(c, s->id, bk, s->nm);
    if (e != -1) {
      if (e == SP_VIS_PUBLIC) { if (set_others) s->others = 1; return 1; }
      s->own_vis = 1;
    }
  }
  if (mu < 0 || mm_top_default_hook(c, s, mu)) { if (set_others) s->others = 1; return 1; }
  if (mm_miss_full(c, s->miss, s->nmiss)) { s->nmiss = -1; return 0; }
  s->miss[s->nmiss++] = bk;
  return 1;
}

/* Collect missing classes for a receiverless or instance_eval-self call; returns 0 to skip call. */
static int mm_collect_bare_misses(Compiler *c, MmPass *mp, MmSite *s, int nroot, int nmm) {
  NodeTable *nt = (NodeTable *)c->nt;
  int id = s->id;
  const char *nm = s->nm;
  if (s->object_answers) return 0;
  /* a receiverless call: self is the method's class or a subclass, or
     an instance_eval block's receiver (ie_receiverless_self_class) */
  if (s->vcall_site) {
    Scope *sc = comp_scope_of(c, id);
    int is_local = 0;
    for (int i = 0; sc && i < sc->nlocals; i++) if (sc->locals[i].name && sp_streq(sc->locals[i].name, nm)) is_local = 1;
    if (is_local) return 0;
  }
  /* (self is an object: not a class body's or a class method's Class) */
  Scope *ss = comp_scope_of(c, id);
  int ieb = ie_block_self_class_of(c, id);
  if (!ss || (ieb < 0 && (ss->is_cmethod || !ss->name))) return 0;
  int base = ieb >= 0 ? ieb : ie_receiverless_self_class_of(c, id);
  if (base < 0 || base >= c->nclasses) return 0;
  /* (in a method of the roots every object has, self is any program class's instance, main or a builtin's value:
     the owner's arm for the instances of each class with a method_missing says where it answers, BA_MM, and the
     call stays for the rest) */
  if (nroot >= 0) {
    s->others = 1; s->root_split = 1;
    for (int i = 0; i < nmm && s->nmiss >= 0; i++) {
      int k = mp->rsel[i];
      int mu = mm_user_cached(c, id, k, mp->mm_cls_cache);
      /* (a root's own method_missing, which every object reaches, the call's own dispatch takes) */
      if (mu >= 0 && cplan_root_scope(c, mu)) mu = -1;
      if (mu < 0 || mm_class_answers(c, id, k, nm)) continue;
      if (s->vcall_site && mm_made_after_a_call(c, nm, mu, k)) continue;
      if (mm_miss_full(c, s->miss, s->nmiss)) { s->nmiss = -1; break; }
      s->miss[s->nmiss++] = k;
    }
    return 1;
  }
  int nd = 0, any_built = 0;
  const int *ds = comp_descendants(c, base, &nd);
  for (int di = -1; di < nd && !any_built; di++) {
    int k = di < 0 ? base : ds[di];
    if (!comp_class_is_module(c, &c->classes[k])) any_built = mm_class_built(c, k);
  }
  for (int di = -1; di < nd && s->nmiss >= 0; di++) {
    int k = di < 0 ? base : ds[di];
    if (comp_class_is_module(c, &c->classes[k])) continue;
    if (any_built && !mm_class_built(c, k)) continue;
    int mu = mm_user_cached(c, id, k, mp->mm_cls_cache);
    if (mu < 0) { s->others = 1; continue; }
    if (mm_class_answers(c, id, k, nm)) {
      if (c->classes[k].is_singleton_of) { if (s->nansg >= 16) { s->nmiss = -1; break; } s->ansg[s->nansg++] = k; }
      s->others = 1;
      continue;
    }
    if (s->vcall_site && mm_made_after_a_call(c, nm, mu, k)) { s->others = 1; continue; }
    if (mm_miss_full(c, s->miss, s->nmiss)) { s->nmiss = -1; break; }
    s->miss[s->nmiss++] = k;
  }
  /* (in a literal whose self is the one its runner binds at run time, ie_rself_literal, self may be an
     instance of any class an instance_eval runs it on, not only the class it is written in) */
  if (s->nmiss >= 0 && mm_in_rself_literal(nt, id, &mp->parent, &mp->pmax)) {
    int keep = s->nmiss, keep_sg = s->nansg, sg_full = 0, added = 0;
    for (int k = 0; k < c->nclasses && !sg_full; k++) {
      if (c->classes[k].is_singleton_of) {
        if (mm_class_answers(c, id, k, nm)) {
          if (s->nansg >= 64) sg_full = 1;
          else s->ansg[s->nansg++] = k;
        }
        continue;
      }
      if (s->nmiss >= 64 || comp_class_is_module(c, &c->classes[k]) || !mm_class_built(c, k)) continue;
      int dup = 0;
      for (int i = 0; i < s->nmiss && !dup; i++) dup = s->miss[i] == k;
      if (dup || mm_user_cached(c, id, k, mp->mm_cls_cache) < 0 || mm_class_answers(c, id, k, nm)) continue;
      s->miss[s->nmiss++] = k;
      added = 1;
    }
    if (sg_full) { s->nmiss = keep; s->nansg = keep_sg; }
    else if (added) s->others = 1;
  }
  return 1;
}

/* Collect missing classes from a finite ClsSet for an explicit receiver; returns 0 to skip call. */
static int mm_collect_set_misses(Compiler *c, MmPass *mp, MmSite *s, const ClsSet *set, int fr) {
  int id = s->id;
  const char *nm = s->nm;
  /* fast path: if no class in set (and no builtin class) has method_missing, nothing can land in miss[] */
  if (!s->str_arm && !mp->mm_any_builtin && !mm_set_intersects_bits(set, mp->mm_bits, mp->mm_nwords) &&
      !(mp->mm_any_class && cls_set_next(set, c->cls_fact_ncls - 1) >= 0)) return 0;
  /* (a class of no method_missing, mu -1, lands in no arm: it only tells others and, under top_closed, own_vis.
     Asked class by class, a receiver of every class made this loop most of the pass; others is read off the
     set's words, and own_vis asked below only where the call is rewritten) */
  int rest = 0;
  for (int p = 0; p < set->nw && !rest; p++) {
    int wi = set->wi[p];
    unsigned long long w = set->w[p];
    if (wi < mp->mm_nwords) w &= ~mp->mm_bits[wi];
    if (s->str_arm && s->str_class >= 0 && (s->str_class >> 6) == wi) w &= ~(1ULL << (s->str_class & 63));
    rest = w != 0;
  }
  if (rest) s->others = 1;
  /* (a Class object of a class with a class-side method_missing, where no class or module answers the name as a
     class method: no instance_of? tells it, so a Module test sends every class value to the hook's dispatch,
     whose default raises for a class without one, cls_arm) */
  int m = cls_set_next(set, c->cls_fact_ncls - 1), nh = 0;
  const int *hooks = m >= 0 ? mm_pass_class_hooks(c, mp, id, &nh) : NULL;
  for (int i = 0; hooks && i < nh && !s->cls_arm; i++)
    s->cls_arm = hooks[i] < c->cls_fact_ncls && cls_set_has(set, hooks[i] + c->cls_fact_ncls) &&
                 cplan_has_method_missing(c, id, hooks[i], 1);
  for (; !hooks && m >= 0 && !s->cls_arm; m = cls_set_next(set, m)) {
    int k = m - c->cls_fact_ncls;
    s->cls_arm = k >= 0 && k < c->nclasses && cplan_has_method_missing(c, id, k, 1);
  }
  if (s->cls_arm) {
    int ncm = 0;
    (void)comp_cmethod_candidates(c, nm, &ncm);
    if (ncm > 0 || mm_class_builtin_answers(c, id, "Module", nm) || mm_class_builtin_answers(c, id, "Class", nm) ||
        mm_class_value_answers(c, id, nm) || !mm_late_classes(c, id, set, &s->late)) s->cls_arm = 0;
    /* (a builtin class may answer the name, IO.select: the classes with a hook are told apart one by one) */
    else if (mm_set_builtin_cmethod(c, set, nm)) {
      s->cls_each = s->late.root < 0 && !s->late.n && s->late.nown > 0;
      for (int i = 0; i < s->late.nown && s->cls_each; i++)
        s->cls_each = c->classes[s->late.own[i]].name && class_builtin_parent(c, s->late.own[i]) == -116;
      s->cls_arm = s->cls_each;
    }
  }
  int nk = nt_safe_nav(c->nt, id) ? comp_core_class(c, CORE_NILCLASS) : -1;
  for (int k = mm_set_next_bit(set, mp->mm_bits, mp->mm_nwords, -1); k >= 0; k = mm_set_next_bit(set, mp->mm_bits, mp->mm_nwords, k)) {
    if (s->str_arm && k == s->str_class) continue;
    if (k == nk) { s->others = 1; continue; }
    if (k >= c->nclasses) { s->others = 1; continue; }
    int mu = mm_user_cached(c, id, k, mp->mm_cls_cache);
    if (!s->top_closed && mu < 0) { s->others = 1; continue; }
    if (mm_class_answers(c, id, k, nm)) {
      if (s->vsite && mu >= 0 && s->nvmiss < 16 && !c->classes[k].is_singleton_of && !comp_class_anonymous(c, k))
        s->vmiss[s->nvmiss++] = k;
      if (c->classes[k].is_singleton_of) { if (s->nansg >= 16) { s->nmiss = -1; break; } s->ansg[s->nansg++] = k; }
      s->others = 1;
      continue;
    }
    if (s->top_closed) {
      int e = cplan_class_name_entry(c, id, k, nm);
      if (e != -1) {
        if (e == SP_VIS_PUBLIC) { s->others = 1; continue; }
        s->own_vis = 1;
      }
    }
    if (mu < 0 || mm_top_default_hook(c, s, mu)) { s->others = 1; continue; }
    if (s->vsite && mm_defines(c, id, k, nm) && !c->classes[k].is_singleton_of && !comp_class_anonymous(c, k)) {
      if (s->nvmiss >= 16) { s->nmiss = -1; break; }
      s->vmiss[s->nvmiss++] = k;
      s->others = 1;
      continue;
    }
    if (mm_miss_full(c, s->miss, s->nmiss)) { s->nmiss = -1; break; }
    s->miss[s->nmiss++] = k;
  }
  int bk_hook = mp->mm_any_builtin && cls_bk_any(set) && mm_bk_has_hook(c, id, set, nm);
  if (set->bv || bk_hook) {
    if (set->bv || cls_bk_has(set, CLS_BK_OTHER)) s->others = 1;
    else {
      for (int cs = 0; cs < CORE_N && !s->others; cs++) {
        if (!cls_bk_has(set, cs)) continue;
        if (cs == CORE_NILCLASS && nt_safe_nav(c->nt, id)) { s->others = 1; break; }
        int bk = comp_core_class(c, cs);
        int mu = mm_user_cached(c, id, bk, mp->mm_cls_cache);
        if (bk < 0 || bk >= c->nclasses || mu < 0 || mm_answers(c, id, bk, nm, 0) ||
            (s->top_closed && cplan_class_name_entry(c, id, bk, nm) == SP_VIS_PUBLIC) || mm_top_default_hook(c, s, mu))
          s->others = 1;
      }
    }
    if (mp->mm_any_builtin) {
      for (int cs = 0; cs < CORE_N && s->nmiss >= 0; cs++) {
        if (cs == CORE_OBJECT || cs == CORE_BASIC_OBJECT) continue;
        int k = comp_core_class(c, cs);
        if (k < 0 || k >= c->nclasses || (s->str_arm && k == s->str_class) || cls_set_has(set, k)) continue;
        if (!cls_fact_may_hold_builtin(c, fr, cs)) continue;
        if (!mm_try_add_builtin_miss(c, s, mp->mm_cls_cache, k, 0)) break;
      }
    }
  }
  else if (!s->others && cls_bk_any(set) && !bk_hook) s->others = s->bk_only = 1;
  if (rest && s->top_closed && !s->own_vis && s->nmiss >= 0 && (s->nmiss > 0 || s->str_arm))
    for (int k = cls_set_next(set, -1); k >= 0 && k < c->nclasses && !s->own_vis; k = cls_set_next(set, k)) {
      if ((s->str_arm && k == s->str_class) || (mp->mm_bits[k >> 6] >> (k & 63) & 1) || mm_class_answers(c, id, k, nm)) continue;
      int e = cplan_class_name_entry(c, id, k, nm);
      if (e != -1 && e != SP_VIS_PUBLIC) s->own_vis = 1;
    }
  return 1;
}

/* Collect missing classes for an explicit-receiver call; returns 0 to skip call. */
static int mm_collect_recv_misses(Compiler *c, MmPass *mp, MmSite *s) {
  NodeTable *nt = (NodeTable *)c->nt;
  int id = s->id, r = s->r, blk = s->blk;
  const char *nm = s->nm;
  NodeKind rk = nt_kind(nt, r);
  /* (`self.m` in a class method's own body: self is a Class, the class
     the method runs for or one below it, never an object an instance
     method_missing answers, as for a bare call there above. A reopened
     runtime class's self is any value to the facts, cf_open_self) */
  if (rk == NK_SelfNode && ie_block_self_class_of(c, id) < 0) {
    Scope *ss = comp_scope_of(c, id);
    /* (only a class method's own self is asked: an instance method's call is no class value, and takes no climb) */
    if (ss && ss->is_cmethod && ss->def_node >= 0) {
      int in_blk = 0;
      for (int d = mp->parent[id]; d >= 0 && !in_blk; d = mp->parent[d]) {
        /* (a node an earlier split made is not in the map yet: the map is made again from the tree as it stands, and
           the climb goes on from the call) */
        if (d >= mp->pmax) {
          free(mp->parent);
          mp->parent = an_parent_map(nt);
          if (!mp->parent) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
          mp->pmax = nt->count;
          d = mp->parent[id];
          if (d < 0) break;
        }
        NodeKind dk = nt_kind(nt, d);
        if (dk == NK_DefNode) break;
        in_blk = dk == NK_BlockNode || dk == NK_LambdaNode;
      }
      if (!in_blk) return 0;
    }
  }
  s->reread = rk == NK_SelfNode || rk == NK_LocalVariableReadNode || rk == NK_InstanceVariableReadNode;
  /* (an object of the program's, or a box that may hold one) */
  TyKind rt = infer_type(c, r);
  int fr = nt_int(nt, r, "fact_like", 0) ? (int)nt_int(nt, r, "fact_like", 0) - 1 : r;
  const ClsSet *set = cls_fact_node(c, fr);
  /* A send arm can first see a String while the receiver's class set
     already includes a user class with its own method_missing. */
  if (s->dyn && rt == TY_STRING && set && !set->all) {
    for (int k = mm_set_next_bit(set, mp->mm_bits, mp->mm_nwords, -1); k >= 0; k = mm_set_next_bit(set, mp->mm_bits, mp->mm_nwords, k))
      if (k < c->nclasses && c->classes[k].core_slot < 0) { rt = TY_POLY; break; }
  }
  if (rt != TY_STRING && rt != TY_POLY && !ty_is_object(rt) && rt != TY_NIL && rt != TY_BOOL &&
      builtin_class_of_type(rt) && core_of_type(rt) >= 0 && comp_core_class(c, core_of_type(rt)) >= 0) {
    s->ucore = core_of_type(rt);
    s->str_class = comp_core_class(c, s->ucore);
  }
  if ((rt == TY_STRING || rt == TY_POLY || s->ucore != CORE_STRING) && cls_fact_may_hold_builtin(c, r, s->ucore) &&
      mp->parent && mp->parent[id] >= 0 &&
      (cplan_builtin_may_undef(c, s->ucore, nm) || cplan_builtin_removed(c, id, comp_core_class(c, s->ucore), nm))) {
    int undef;
    if (cplan_builtin_missing(c, id, s->ucore, nm, &s->str_mi, &undef)) {
      /* (a block literal stays with the call the builtin answers: only a hook's copy of the call needs it) */
      if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && s->str_mi >= 0) undef = 0;
      else if (undef < 0) s->str_guard = cplan_builtin_undef_guard(c, id, s->ucore, nm);
      /* (a proved undef with no hook raises the call's NoMethodError: a typed receiver has no other arm that does) */
      s->str_arm = undef < 0 ? s->str_guard >= 0 : undef > 0 && (s->str_mi >= 0 || rt != TY_POLY);
      /* (another builtin's hook is the typed-builtin arms' below) */
      if (s->ucore != CORE_STRING && s->str_mi >= 0) s->str_arm = 0;
      if (s->str_arm && s->str_mi >= 0) s->hook_guard = cplan_string_hook_guard(c, id, s->str_mi);
    }
  }
  if (s->object_answers && !s->str_arm) return 0;
  int bcores[2] = { -1, -1 };
  if (!ty_is_object(rt) && rt != TY_POLY) {
    if (rk == NK_TrueNode) bcores[0] = CORE_TRUECLASS;
    else if (rk == NK_FalseNode) bcores[0] = CORE_FALSECLASS;
    else if (rt == TY_BOOL) { bcores[0] = CORE_TRUECLASS; bcores[1] = CORE_FALSECLASS; }
    else if (builtin_class_of_type(rt)) bcores[0] = core_of_type(rt);
    s->typed_builtin = bcores[0] >= 0;
    s->non_nil_lit = rk == NK_IntegerNode || rk == NK_FloatNode || rk == NK_StringNode ||
                     rk == NK_SymbolNode || rk == NK_ArrayNode || rk == NK_HashNode ||
                     rk == NK_RangeNode || rk == NK_TrueNode || rk == NK_FalseNode || rk == NK_NilNode;
  }
  if (!ty_is_object(rt) && rt != TY_POLY && !s->str_arm && !s->typed_builtin) return 0;
  if (s->typed_builtin && !s->object_answers) {
    for (int bi = 0; bi < 2 && bcores[bi] >= 0; bi++) {
      int bk = comp_core_class(c, bcores[bi]);
      if (bk < 0) { s->others = 1; continue; }
      if (!mm_try_add_builtin_miss(c, s, mp->mm_cls_cache, bk, 1)) break;
    }
    if (bcores[0] != CORE_NILCLASS && !s->non_nil_lit) s->others = 1;
  }
  else if (!s->object_answers && set && !set->all) {
    if (!mm_collect_set_misses(c, mp, s, set, fr)) return 0;
  } else if (s->rself && !set && !s->object_answers && !s->str_arm) {
    /* (a rebound self, of no fact: any object, an arm for each class whose hook takes the name) */
    s->others = 1;
    s->nmiss = mm_rself_misses(c, id, nm, mp->mm_cls_cache, s->miss, s->nmiss, s->ansg, &s->nansg);
  } else if (!s->str_arm) return 0;
  if (s->str_arm && s->nmiss >= 0 && !mm_miss_full(c, s->miss, s->nmiss)) {
    s->miss[s->nmiss++] = s->str_class;
    s->others = 1;
    s->bk_only = 0;
  }
  else s->str_arm = 0;
  /* a receiver typed as one class that may also be nil (an Integer Array's element, a Hash's String value, a
     local holding nil or an object): nil's own hook, a NilClass method_missing of the program's, takes the call
     where nil answers no method of the name, an arm of its own on nil itself (nil_arm); the class's part keeps
     its own dispatch */
  int nk = comp_core_class(c, CORE_NILCLASS);
  if (!s->object_answers && !nt_safe_nav(nt, id) && rt != TY_POLY && rt != TY_NIL && !s->non_nil_lit && s->nmiss >= 0 && !mm_miss_full(c, s->miss, s->nmiss) &&
      nk >= 0 && nk < c->nclasses && !s->str_arm &&
      ((rt == TY_INT || rt == TY_FLOAT) ? nullable_int_value(c, r)
       : ty_is_object(rt) ? nil_split_may_nil(c, r, 0) : mm_value_may_be_nil(c, r))) {
    int dup = 0;
    for (int i = 0; i < s->nmiss; i++) dup |= s->miss[i] == nk;
    int mu = dup ? -1 : mm_user_cached(c, id, nk, mp->mm_cls_cache);
    if (mu >= 0 && !mm_answers(c, id, nk, nm, 0) &&
        !(s->top_closed && cplan_class_name_entry(c, id, nk, nm) != -1) &&
        !mm_top_default_hook(c, s, mu)) {
      s->nil_arm = s->others = 1;
      s->bk_only = 0;
    }
  }
  /* (a name every object answers and the class undefines, `==`, `to_s`: nil has its own) */
  if (!s->object_answers && !s->others && !s->dyn && s->nmiss > 0 && ty_is_object(rt) && !sp_streq(nm, "nil?") && mm_object_builtin_answers(nm) &&
      (nk < 0 || mm_answers(c, id, nk, nm, 0)) && nil_split_may_nil(c, r, 0))
    s->nil_arm = s->nil_own = s->others = 1;
  return 1;
}

/* Rewrite a call whole into method_missing when every receiver class misses; returns 1 if changed. */
static int mm_rewrite_whole(Compiler *c, MmPass *mp, MmSite *s) {
  NodeTable *nt = (NodeTable *)c->nt;
  int id = s->id, a = s->a;
  if (s->hold_value) mm_hold_written_value(c, nt, id, a, mp->parent, mp->n0);
  /* (a public_send's call is replaced: its vis_enforce would hold the method_missing call to a public one) */
  if (nt_vis_enforce(nt, id) && mp->parent[id] >= 0) {
    int mm = mm_call(c, nt, id, s->r, s->nm, a, s->blk, s->why);
    if (nt_safe_nav(nt, id)) nt_set_safe_nav(nt, mm, 1);
    /* (an arm of a send by a run-time name stays the arm of its name: without the mark the send was found to have
       none for it, and was lowered again each round) */
    if (nt_int(nt, id, "dyn_arm", 0) && nt_str(nt, id, "dyn_name")) {
      nt_node_set_int(nt, mm, "dyn_arm", 1);
      nt_node_set_str(nt, mm, "dyn_name", s->nm);
      if (nt_int(nt, id, "dsend_no_block", 0)) nt_node_set_int(nt, mm, "dsend_no_block", 1);
    }
    an_replace_child(c, mp->parent[id], id, mm);
    mm_relower_all_misses(c, nt, s, 0);
    comp_grow_node_arrays(c);
    /* (the moved receiver, arguments and block now stand under the new nodes) */
    for (int j = s->mark; j < nt->count; j++) {
      c->nscope[j] = c->nscope[id];
      mm_update_moved_parents(nt, mp->parent, mp->n0, j);
    }
    return 1;
  }
  /* every class the value can be misses nm: the call is method_missing's */
  const char *told = mm_told_name(nt, id, s->nm);
  int sym = fwd_new_node_like(nt, id, "SymbolNode");
  nt_node_set_str(nt, sym, "value", told);
  comp_sym_intern(c, told);
  if (a < 0) { a = fwd_new_node_like(nt, id, "ArgumentsNode"); nt_node_set_ref(nt, id, "arguments", a); }
  nt_arr_prepend(nt, a, "arguments", sym);
  nt_node_set_str(nt, id, "name", "method_missing");
  /* (as mm_call's: a nil receiver answers the name the program called) */
  if (!nt_str(nt, id, "written_name")) nt_node_set_str(nt, id, "written_name", told);
  nt_set_ignore_visibility(nt, id, 1);
  mm_why_mark(nt, id, s->why);
  mm_relower_all_misses(c, nt, s, 0);
  comp_stamp_scope_from(c, s->mark, id);
  return 1;
}

/* A call every class of the receiver misses, where a hook of theirs may be defined after it: split, its arm asking
   whether the hook's def has run. One class needs no test of the value's class; of several, each needs one, which a
   singleton class or one with no name has not: the call stays method_missing's then. */
static void mm_late_split(Compiler *c, MmSite *s) {
  int late = 0;
  for (int i = 0; i < s->nmiss; i++) {
    const ClassInfo *k = &c->classes[s->miss[i]];
    if (s->nmiss > 1 && (k->is_singleton_of || !k->name || comp_class_anonymous(c, s->miss[i]))) return;
    late |= cplan_hook_may_be_late(c, s->id, s->miss[i]);
  }
  s->others = late;
  s->no_class_test = late && s->nmiss == 1;
}
/* Build the nested if-chain for a split method_missing dispatch and stamp split metadata. */
static int mm_build_split_expr(Compiler *c, MmPass *mp, MmSite *s, int hold, const char *held,
                               int *pre, int npre, int *clones, int *ncl, int *es_out) {
  NodeTable *nt = (NodeTable *)c->nt;
  int id = s->id, r = s->r, a = s->a, blk = s->blk;
  const char *nm = s->nm;
  int pred = -1, str_pred = -1;
  for (int i = 0; i < s->nmiss; i++) {
    /* (the call as written, which finds no method, where the hook's def has not run yet) */
    int ran = r >= 0 && !s->top_only_nil && !(s->str_arm && s->miss[i] == s->str_class) ? cplan_late_hook_guard(c, id, s->miss[i]) : -1;
    if (ran >= 0 && s->no_class_test) { pred = ran; continue; }
    /* (`instance_of?`, not `===`: a subclass that answers the name is no miss) */
    int rr = mm_recv_clone(nt, id, r, hold, held, clones, ncl);
    /* (Kernel's, not a class's own `instance_of?`) */
    int q = mm_new_type_pred(nt, id, rr, "instance_of?", c->classes[s->miss[i]].name);
    mm_iof_skip_mark(c, nt, q, s->miss[i], s->ansg, s->nansg);
    if (s->rself) nt_node_set_int(nt, q, "iof_rebound", s->miss[i] + 1);
    if (s->str_arm && s->miss[i] == s->str_class) {
      if (s->str_guard >= 0) q = mm_bin_node(nt, id, "AndNode", q, s->str_guard);
      str_pred = q;
      continue;
    }
    if (ran >= 0) q = mm_bin_node(nt, id, "AndNode", q, ran);
    pred = mm_or_pred(nt, id, pred, q);
  }
  /* (a class whose method a run-time visibility edit may close: `r.instance_of?(K) &&
     !r.class.public_method_defined?(:nm)`, which reads the run's edit log (emit_dedit_observer) and, unlike
     respond_to?, no respond_to_missing?) */
  int vpred = -1;
  for (int i = 0; i < s->nvmiss; i++) {
    int rr = mm_recv_clone(nt, id, r, hold, held, clones, ncl);
    vpred = mm_or_pred(nt, id, vpred, mm_new_type_pred(nt, id, rr, "instance_of?", c->classes[s->vmiss[i]].name));
  }
  if (vpred >= 0) {
    int rq = fwd_new_node_like(nt, id, "CallNode"), ra = fwd_new_node_like(nt, id, "ArgumentsNode");
    int rr = mm_recv_clone(nt, id, r, hold, held, clones, ncl);
    int sym = fwd_new_node_like(nt, id, "SymbolNode");
    nt_node_set_str(nt, sym, "value", nm);
    comp_sym_intern(c, nm);
    nt_node_set_arr(nt, ra, "arguments", &sym, 1);
    int kc = fwd_new_node_like(nt, id, "CallNode");
    nt_node_set_str(nt, kc, "name", "class");
    nt_node_set_ref(nt, kc, "receiver", rr);
    nt_mark_builtin_call(nt, kc);
    nt_node_set_str(nt, rq, "name", "public_method_defined?");
    nt_node_set_ref(nt, rq, "receiver", kc);
    nt_node_set_ref(nt, rq, "arguments", ra);
    nt_mark_builtin_call(nt, rq);
    int no = fwd_new_node_like(nt, id, "CallNode");
    nt_node_set_str(nt, no, "name", "!");
    nt_node_set_ref(nt, no, "receiver", rq);
    vpred = mm_bin_node(nt, id, "AndNode", vpred, no);
  }
  int es = -1, replacement = id;
  if (vpred >= 0) {
    int mr = mm_recv_clone(nt, id, r, hold, held, clones, ncl);
    int mm = mm_call(c, nt, id, mr, nm, mm_copy(c, nt, a), mm_copy(c, nt, blk), s->why);
    replacement = mm_if_call(nt, id, vpred, mm, replacement, &es);
  }
  if (pred >= 0) {
    int mr = mm_recv_clone(nt, id, r, hold, held, clones, ncl);
    int mm_blk = s->top_only_nil ? blk : mm_copy(c, nt, blk);
    int mm = mm_call(c, nt, id, mr, nm, mm_copy(c, nt, a), mm_blk, s->why);
    if (s->top_only_nil && blk >= 0) {
      nt_node_set_ref(nt, id, "block", -1);
      if (blk < mp->n0) mp->parent[blk] = mm;
    }
    replacement = mm_if_call(nt, id, pred, mm, replacement, es < 0 ? &es : NULL);
    /* (typed boxed where its arms only raise: infer_if_unless; so is a root method's, whose copy for a module
       Object includes has a self of the module's, which neither arm answers) */
    if (s->top_closed || s->root_split) nt_node_set_int(nt, replacement, "mm_if", 1);
  }
  if (s->cls_arm) {
    int q = -1;
    if (!s->cls_each) q = mm_new_type_pred(nt, id, mm_recv_clone(nt, id, r, hold, held, clones, ncl), "is_a?", "Module");
    else for (int i = 0; i < s->late.nown; i++)
      q = mm_or_pred(nt, id, q, mm_new_type_pred(nt, id, mm_recv_clone(nt, id, r, hold, held, clones, ncl), "equal?",
                                                 c->classes[s->late.own[i]].name));
    /* (a class whose hook's def has not run raises for the call as written too) */
    if (s->late.root >= 0 && !s->late.one) {
      int ran = cplan_late_class_hook_guard(c, id, s->late.root);
      for (int i = 0; i < s->late.nown; i++) {
        int k = s->late.own[i], own = cplan_late_class_hook_guard(c, id, k);
        int is = mm_new_type_pred(nt, id, mm_recv_clone(nt, id, r, hold, held, clones, ncl), "equal?", c->classes[k].name);
        ran = mm_or_pred(nt, id, ran, own >= 0 ? mm_bin_node(nt, id, "AndNode", is, own) : is);
      }
      q = mm_bin_node(nt, id, "AndNode", q, ran);
    }
    else for (int i = 0; i < (s->late.one && s->late.n ? 1 : s->late.n); i++) {
      int ran = cplan_late_class_hook_guard(c, id, s->late.k[i]);
      if (ran < 0) continue;
      if (!s->late.one) {
        int no = fwd_new_node_like(nt, id, "CallNode");
        nt_node_set_str(nt, no, "name", "!");
        nt_node_set_ref(nt, no, "receiver", mm_new_type_pred(nt, id, mm_recv_clone(nt, id, r, hold, held, clones, ncl), "equal?",
                                                             c->classes[s->late.k[i]].name));
        nt_mark_builtin_call(nt, no);
        ran = mm_bin_node(nt, id, "OrNode", no, ran);
      }
      q = mm_bin_node(nt, id, "AndNode", q, ran);
    }
    int mr = mm_recv_clone(nt, id, r, hold, held, clones, ncl);
    int mm = mm_call(c, nt, id, mr, nm, mm_copy(c, nt, a), mm_copy(c, nt, blk), s->why);
    /* (a class with no hook raises for the call as written, cls_value_raise_name, as mm_retarget_class_call's) */
    nt_pass_flag_set(nt, mm, NT_PF_MM_SPLIT);
    replacement = mm_if_call(nt, id, q, mm, replacement, es < 0 ? &es : NULL);
  }
  if (str_pred >= 0) {
    int dispatch = -1;
    if (s->str_mi >= 0) {
      int mr = mm_recv_clone(nt, id, r, hold, held, clones, ncl);
      dispatch = mm_call(c, nt, id, mr, nm, mm_copy(c, nt, a), mm_copy(c, nt, blk), MM_WHY_NONE);
    }
    if (dispatch < 0 || s->hook_guard >= 0) {
      int er = mm_recv_clone(nt, id, r, hold, held, clones, ncl);
      int missing = mm_builtin_raise(c, id, er, c->classes[s->str_class].name, nm, mm_copy(c, nt, a), mm_copy(c, nt, blk));
      dispatch = dispatch < 0 ? missing : mm_if_call(nt, id, s->hook_guard, dispatch, missing, NULL);
    }
    replacement = mm_if_call(nt, id, str_pred, dispatch, replacement, es < 0 ? &es : NULL);
    if (s->str_guard >= 0) {
      nt_node_set_int(nt, id, "string_live_builtin", 1);
      /* (the class whose undef the cell guard tests: in this arm the run has told that it has not run, so a boxed
         receiver's class test does not raise for it, cplan_boxed_word_classes) */
      nt_node_set_int(nt, id, "string_live_class", s->str_class);
    }
  }
  if (s->nil_arm) {
    int tr = mm_recv_clone(nt, id, r, hold, held, clones, ncl);
    int nil = fwd_new_node_like(nt, id, "NilNode"), mm;
    if (s->nil_own) {
      mm = fwd_new_node_like(nt, id, "CallNode");
      nt_node_set_str(nt, mm, "name", nm);
      nt_node_set_ref(nt, mm, "receiver", nil);
      nt_node_set_ref(nt, mm, "arguments", mm_copy(c, nt, a));
      nt_node_set_ref(nt, mm, "block", mm_copy(c, nt, blk));
    }
    else mm = mm_call(c, nt, id, nil, nm, mm_copy(c, nt, a), mm_copy(c, nt, blk), s->why);
    replacement = mm_if_call(nt, id, fwd_nil_test(nt, tr), mm, replacement, es < 0 ? &es : NULL);
  }
  nt_pass_flag_set(nt, id, NT_PF_MM_SPLIT);
  if (r >= 0 && !s->dyn) {
    Buf cl = {0};
    if (s->covered && *s->covered) buf_puts(&cl, s->covered);
    for (int i = 0; i < s->nmiss; i++) { char b[16]; snprintf(b, sizeof b, "%d,", s->miss[i]); buf_puts(&cl, b); }
    if (s->nil_arm) buf_puts(&cl, "-1,");
    if (s->cls_arm) buf_puts(&cl, "-2,");
    nt_node_set_str(nt, id, "mm_split_cls", cl.p ? cl.p : "");
    nt_node_set_int(nt, id, "mm_split_rt", (long long)infer_type(c, r) + 1);
    free(cl.p);
  }
  if (hold >= 0) {
    int saved = local_read_like(nt, id, held);
    clones[(*ncl)++] = saved;
    nt_node_set_ref(nt, id, "receiver", saved);
    if (npre > 0) replacement = disp_ahead(nt, pre, npre, replacement);
  }
  if (nt_safe_nav(nt, id) && r >= 0) {
    int nr = mm_recv_clone(nt, id, r, hold, held, clones, ncl);
    int nil = fwd_nil_test(nt, nr);
    replacement = mm_if_call(nt, id, nil, fwd_new_node_like(nt, id, "NilNode"), replacement, NULL);
  }
  if (hold >= 0) replacement = disp_ahead(nt, &hold, 1, replacement);
  /* (a dynamic send's arm is found by its marks: the split that replaces it carries them) */
  if (s->dyn && replacement != id) {
    nt_node_set_int(nt, replacement, "dyn_arm", s->dyn);
    if (nt_int(nt, id, "dyn_fwd", 0)) nt_node_set_int(nt, replacement, "dyn_fwd", nt_int(nt, id, "dyn_fwd", 0));
    if (nt_str(nt, id, "dyn_name")) nt_node_set_str(nt, replacement, "dyn_name", nt_str(nt, id, "dyn_name"));
    if (nt_str(nt, id, "dyn_arm_below")) nt_node_set_str(nt, replacement, "dyn_arm_below", nt_str(nt, id, "dyn_arm_below"));
  }
  *es_out = es;
  return replacement;
}

/* Split a call into method_missing arm(s) + fallback call; returns 1 if rewritten. */
static int mm_emit_split(Compiler *c, MmPass *mp, MmSite *s) {
  NodeTable *nt = (NodeTable *)c->nt;
  int id = s->id, r = s->r;
  if (!mp->parent) mp->parent = an_parent_map(nt);
  int guard = s->str_arm && (s->str_guard >= 0 || s->hook_guard >= 0);
  { int all[80], nall = 0;
    for (int i = 0; i < s->nmiss; i++) all[nall++] = s->miss[i];
    for (int i = 0; i < s->nvmiss; i++) all[nall++] = s->vmiss[i];
    if (mm_split_declines(c, id, r, s->blk, s->reread, s->str_arm, guard, s->typed_builtin, s->top_only_nil, mp->parent, all, nall))
      return 0; }
  int p = mp->parent[id];
  /* (a dynamic send's name, which its method_missing arm's `to_sym` shares (dsend_send): the map may name that
     to_sym its parent, and a split there left the send's argument the call, its receiver a held local nothing
     writes. The split goes in the send's argument, which runs first; the to_sym, which runs only past every named
     arm, keeps the call, whose receiver is then the local the argument wrote) */
  if (p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id && nt_int(nt, p, "dsend_send", 0) > 0) {
    int snd = (int)nt_int(nt, p, "dsend_send", 0) - 1, sa = snd < nt->count ? nt_ref(nt, snd, "arguments") : -1;
    int sn = 0; const int *sv = sa >= 0 ? nt_arr(nt, sa, "arguments", &sn) : NULL;
    if (sn > 0 && sv[0] == id) p = sa;
    else return 0;
  }
  /* (a missing builtin's NoMethodError names the receiver as it was before the arguments ran: held) */
  if (s->str_arm) s->reread = 0;
  Scope *sc = !s->reread || guard ? comp_scope_of(c, id) : NULL;
  /* (no check below declines a writer: sd_hold_call_operands fails only for `...`) */
  if (s->hold_value) { mm_hold_written_value(c, nt, id, s->a, mp->parent, mp->n0); p = mp->parent[id]; }
  int *pre = NULL, npre = 0;
  if (guard) {
    npre = sd_hold_call_operands(c, id, &pre, SD_HOLD_TAIL);
    if (npre < 0) { free(pre); return 0; }
    s->reread = 0;
  }
  char held[128];
  int hold = -1;
  if (!s->reread) {
    snprintf(held, sizeof held, "__mm_r%s", comp_node_tag(c, id));
    scope_local_intern(sc, held);
    hold = fwd_new_node_like(nt, id, "LocalVariableWriteNode");
    nt_node_set_str(nt, hold, "name", held);
    nt_node_set_int(nt, hold, "depth", 0);
    nt_node_set_ref(nt, hold, "value", r);
    if (r < mp->n0) mp->parent[r] = hold;
  }
  int clones[sizeof s->miss / sizeof s->miss[0] + sizeof s->vmiss / sizeof s->vmiss[0] +
             sizeof s->late.k / sizeof s->late.k[0] + sizeof s->late.own / sizeof s->late.own[0] + 10], ncl = 0, es = -1;
  int replacement = mm_build_split_expr(c, mp, s, hold, held, pre, npre, clones, &ncl, &es);
  an_replace_child(c, p, id, replacement);
  free(pre);
  mp->parent[id] = es;
  /* the new nodes stand in id's scope, and each copy of the receiver holds what it holds */
  comp_grow_node_arrays(c);
  for (int j = s->mark; j < nt->count; j++) {
    c->nscope[j] = c->nscope[id];
    if (c->node_cbody && j < c->node_cap && id < c->node_cap) c->node_cbody[j] = c->node_cbody[id];
    if (npre > 0) mm_update_moved_parents(nt, mp->parent, mp->n0, j);
  }
  for (int i = 0; i < ncl; i++) mm_copy_note(c, nt, r, clones[i], 0);
  if (replacement != id) mm_copy_note(c, nt, id, replacement, 0);
  mm_copy_facts(c, nt->count);
  /* (a dynamic send runs its receiver and arguments once ahead of its arms: a copy in an arm is read as what it
     copies is, dsend_bind_copies) */
  { AnDesugarCaches *ad = ad_caches(c);
    for (int k = 0; s->dyn && k < ad->mm_copy.hi && ad->mm_copy.mark + k < nt->count; k++)
      if (ad->mm_copy.of[k] >= 0 && ad->mm_copy.mark + k != replacement) nt_node_set_int(nt, ad->mm_copy.mark + k, "dsend_copy_of", ad->mm_copy.of[k] + 1); }
  mm_relower_all_misses(c, nt, s, 1);
  return 1;
}

static int mm_program_written_node(const Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id >= 0 && nt_pass_flag(nt, id, NT_PF_BUILTIN_ONLY)) return 0;
  for (int hop = 0; id >= 0 && hop < 64; hop++) {
    if (id < c->parsed_nodes || nt_int(nt, id, "node_eval", 0)) return 1;
    int src = nt_clone_source(nt, id);
    if (src < 0 || src == id) break;
    id = src;
  }
  return 0;
}

/* Is call id, on a self read at run time, in a block that only stands in one an instance_eval runs, and is kept to be
   run later (`guard { add(1) }` in a proxy's)? The class the outer one gives it is not the class of every self it runs
   on: it is asked class by class, as a receiver written out is. */
static int mm_in_kept_block(Compiler *c, const int *parent, int pmax, int id) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, id, "receiver");
  if (r < 0 || !parent || nt_kind(nt, r) != NK_SelfNode || !nt_int(nt, r, "ie_rself", 0) || ie_class_of(c, id) < 0) return 0;
  for (int n = id; n >= 0 && n < pmax; n = parent[n])
    if (nt_kind(nt, n) == NK_BlockNode || nt_kind(nt, n) == NK_LambdaNode) {
      int body = nt_ref(nt, n, "body");
      if (body < 0 || ie_own_class_of(c, body) >= 0) return 0;
      if (nt_int(nt, body, "ie_rself_lit", 0)) return 1;
    }
  return 0;
}
int desugar_missing_method_calls(Compiler *c) {
  int renamed = enum_name_alias_checks(c);   /* (method_missing is given the name the program called) */
  NodeTable *nt = (NodeTable *)c->nt;
  if (!c->cls_fact) return renamed;
  MmPass mp;
  if (!mm_pass_init(c, &mp)) return renamed;
  unsigned long long work = nt_work_now();
  int changed = 0;
  for (int id = 0; id < mp.n0; id++) {
    /* (a dynamic send's arm is split as the call it stands for is: a class the receiver may be that misses
       the name, `size` another class answers, or whose method a public_send cannot reach, takes it to
       method_missing, as CRuby's dispatch does whatever spelled the name) */
    if (nt_kind(nt, id) != NK_CallNode || (nt_pass_flag(nt, id, NT_PF_MM_SPLIT) && !mm_split_revisit(c, id)) ||
        cplan_builtin_call(c, id) || nt_int(nt, id, "defined_ask", 0) || nt_is_hash_brackets(nt, id) ||
        nt_int(nt, id, "kernel_recv", 0)) continue;
    MmSite s = { .id = id, .str_mi = -1, .str_guard = -1, .hook_guard = -1,
                 .str_class = mp.str_class0, .ucore = CORE_STRING };
    /* (the classes an earlier split of the call took, copied: the table may move its strings) */
    s.revisit = nt_pass_flag(nt, id, NT_PF_MM_SPLIT);
    if (s.revisit && nt_str(nt, id, "mm_split_cls")) {
      snprintf(s.covered_buf, sizeof s.covered_buf, "%s", nt_str(nt, id, "mm_split_cls"));
      s.covered = s.covered_buf;
    }
    if (s.revisit) nt_node_set_int(nt, id, "mm_split_rt", (long long)infer_type(c, nt_ref(nt, id, "receiver")) + 1);
    s.nm = nt_str(nt, id, "name");
    s.r = nt_ref(nt, id, "receiver");
    /* (a call of the compiler's own, __mm_why_set's among them, is never missing: a desugared
       `k.exception` in a class with a method_missing became `method_missing(:__exc_class, k)`) */
    if (!s.nm || is_method_missing_method(s.nm) || (s.r < 0 && (bop_kernel_internal(s.nm) || is_codegen_intrinsic_name(s.nm)))) continue;
    /* (nor is a Ruby-defined builtin's copy, `__enum_minmax__0(x)` for `x.minmax`: a private helper at the top
       level, which a bare call in a blank slate's method does not reach by Object's chain, so a class below
       BasicObject took it to its method_missing) */
    if (s.r < 0 && strncmp(s.nm, "__enum_", 7) == 0) continue;
    /* (nor is an arm's call pinned to its version: the arm runs that method, also a top-level one, which no lookup on
       the class's chain finds, whatever the class undefines or hands to method_missing later) */
    if (cplan_pin_scope(c, id) >= 0 && !nt_int(nt, id, "bam_cls_pins", 0)) continue;
    /* (nor a helper such a copy calls on its self, take_while's `__take_while_enum`) */
    if (strncmp(s.nm, "__", 2) == 0 && nt_int(nt, id, "enum_in_copy", -1) >= 0 && builtin_enum_name_index(s.nm) >= 0) continue;
    /* (no method_missing of the program's: only a String call that an undef
       may make miss is split, and every other call keeps its plan, as the
       pass's early return had it before String's misses were planned; and a call on what may be a class value, where
       only a class side has one) */
    const ClsSet *vals = mp.mm_any_class && !mp.mm_any && s.r >= 0 ? cls_fact_node(c, s.r) : NULL;
    if (!mp.mm_any && !(vals && !vals->all && cls_set_next(vals, c->cls_fact_ncls - 1) >= 0) && !cplan_string_may_undef(c, s.nm) && !elab_name_has_undef(c, s.nm) && !cplan_builtin_may_remove(c, s.nm)) continue;
    /* (a defined? operand is not run: it answers for the name as written) */
    if (!mp.parent) mp.parent = an_parent_map(nt);
    { int d = mp.parent ? mp.parent[id] : -1;
      while (d >= 0 && d < mp.n0 && (nt_kind(nt, d) == NK_StatementsNode || nt_kind(nt, d) == NK_ParenthesesNode)) d = mp.parent[d];
      if (d >= 0 && d < mp.n0 && nt_kind(nt, d) == NK_DefinedNode) continue; }
    { int arm0; if (nt_int(nt, id, "dyn_arm", 0) && mp.parent && dsend_arm_owner(c, mp.parent, mp.pmax, id, &arm0) == -2) continue; }
    /* (an arm of a const_get or const_defined? of a run-time name: that call is split, and its default finds the arm by
       the arm's own argument) */
    if (nt_int(nt, id, "dyn_arm", 0) && !nt_str(nt, id, "dyn_name") &&
        (sp_streq(s.nm, "const_defined?") || sp_streq(s.nm, "const_get"))) continue;
    /* a name every object answers: no class the receiver can be misses it,
       so there is nothing to split. Asked once here: asked of each class in
       turn below (mm_answers), after that class's own lookup, it was a fifth
       of a large application's fixpoint in call_target. */
    int reaches_obj = mp.any_blank_slate ? mm_site_reaches_object(c, id) : 1;
    /* (the self of a literal an untraced instance_exec runs, ie_rself: any object the run binds, asked as a
       receiver written out is, class by class by its facts) */
    s.rself = s.r >= 0 && (nt_pass_flag(nt, id, NT_PF_RSELF_VCALL) || nt_int(nt, id, "rself_missing", 0)) &&
              (nt_int(nt, s.r, "ie_rself", 0) || nt_int(nt, s.r, "ie_rself_holder", 0));
    int bare = s.r < 0 || (nt_kind(nt, s.r) == NK_SelfNode && !s.rself);
    s.object_answers = reaches_obj ? mm_object_answers(c, id, s.nm, BARE_SELF_ANY, 0)
                     : bare        ? mm_object_builtin_answers(s.nm)
                                   : basicobject_own_method(s.nm);
    if (s.object_answers &&
        (elab_method_may_be_hidden(c, s.nm, !nt_vis_enforce(nt, id) && bare) || cplan_kernel_fn_closed(c, id, -1, s.nm)))
      s.object_answers = 0;
    if (s.object_answers && bare && !reaches_obj && mm_program_written_node(c, id)) s.object_answers = 0;
    if (s.object_answers && !bare && mp.mm_any && cplan_root_word_closed_x(c, id, 1)) s.object_answers = 0;
    s.top_closed = !s.object_answers && cplan_top_def_closed(c, id, s.nm);
    s.top_told = s.top_closed && cplan_top_def_vis(c, id, s.nm) == SP_VIS_PRIVATE;
    if (s.object_answers && !mp.str_missing) continue;
    s.mark = nt->count;
    mm_copy_start(c, s.mark);
    s.dyn = nt_int(nt, id, "dyn_arm", 0);
    s.vsite = mp.vis_rt && s.r >= 0 && nt_kind(nt, s.r) != NK_SelfNode && !is_send_family(s.nm) && !dedit_call_vis_exempt(nt, id) &&
              !nt_safe_nav(nt, id) && !nt_int(nt, id, "attr_write", 0);
    s.a = nt_ref(nt, id, "arguments");
    s.blk = nt_ref(nt, id, "block");
    s.had_block = s.blk >= 0;
    int nmm = 0, nroot = !s.object_answers && (s.r < 0 || (nt_self_receiver_made(nt, id) && !s.rself)) ? cplan_root_selves(c, id, &mp.rsel, &mp.rcap, &nmm) : -1;
    if (nroot >= 0) {
      BareKind mk = cplan_bare_arm(c, id, BARE_SELF_MAIN).kind;
      if (mk == BA_MM || mk == BA_HELD) nroot = -1;
    }
    int made = s.r >= 0 && nroot >= 0;
    s.ie_self = s.r >= 0 && nt_kind(nt, s.r) == NK_SelfNode && !s.rself &&
                (ie_block_self_class_of(c, id) >= 0 || s.r >= c->cls_fact_n || made || !cls_fact_node(c, s.r));
    int kept_cls = -1;
    if (s.ie_self && nt_int(nt, s.r, "ie_rself", 0)) {
      if (!mp.parent) mp.parent = an_parent_map(nt);
      /* (where that class has no hook, the walk of a bare call's classes finds who has) */
      int k = mm_in_kept_block(c, mp.parent, mp.pmax, id) ? ie_class_of(c, id) : -1;
      if (k >= 0 && mm_user_cached(c, id, k, mp.mm_cls_cache) >= 0) { s.ie_self = 0; s.rself = 1; kept_cls = k; }
    }
    s.vcall_site = ((s.r < 0 || made) && s.a < 0 && nt_vcall(nt, id)) || (s.rself && nt_pass_flag(nt, id, NT_PF_RSELF_VCALL));
    s.why = s.vcall_site ? MM_WHY_VCALL : MM_WHY_NONE;
    if (s.r < 0 || s.ie_self) {
      if (!mm_collect_bare_misses(c, &mp, &s, nroot, nmm)) continue;
    } else {
      if (!mm_collect_recv_misses(c, &mp, &s)) continue;
      /* (more classes have a hook than a split lists: the class of the block it stands in, the one known) */
      if (s.nmiss < 0 && kept_cls >= 0 && !mm_answers(c, id, kept_cls, s.nm, 0)) {
        s.miss[0] = kept_cls;
        s.nmiss = s.others = 1;
        s.nansg = 0;
      }
    }
    if (s.revisit && s.nmiss > 0) {
      int keep = 0;
      for (int i = 0; i < s.nmiss; i++) if (!mm_split_covered(s.covered, s.miss[i])) s.miss[keep++] = s.miss[i];
      if (s.str_arm && mm_split_covered(s.covered, s.str_class)) s.str_arm = 0;
      s.nmiss = keep;
    }
    if (s.revisit && s.nil_arm && mm_split_covered(s.covered, -1)) s.nil_arm = 0;
    if (s.revisit && s.cls_arm && mm_split_covered(s.covered, -2)) s.cls_arm = 0;
    if (s.cls_arm && (s.nvmiss || s.own_vis || s.top_closed || s.root_split || s.rself || s.ie_self || s.str_arm || s.bk_only)) s.cls_arm = 0;
    if (s.revisit && (s.nvmiss || s.own_vis || s.top_closed || s.root_split || s.dyn)) continue;
    if (s.nmiss < 0 || (s.nmiss == 0 && !s.nil_arm && !s.nvmiss && !s.cls_arm)) continue;
    /* (a builtin part in bk alone, on a call the split declines: rewritten whole, as a set of the program's classes is) */
    if (s.bk_only && mm_split_declines(c, id, s.r, s.blk, s.reread, 0, 0, s.typed_builtin, 0, mp.parent, s.miss, s.nmiss)) s.others = s.bk_only = 0;
    if (s.nil_own && mm_split_declines(c, id, s.r, s.blk, s.reread, 0, 0, 0, 0, mp.parent, s.miss, s.nmiss)) s.others = s.nil_arm = s.nil_own = 0;
    if (s.dyn && s.r >= 0 && s.others && s.nmiss > 0 && !s.nvmiss && !s.nil_arm && !s.str_arm && !s.bk_only && !s.own_vis && !s.top_closed &&
        !s.root_split && !s.rself && !s.ie_self && !s.nansg && !s.typed_builtin) {
      if (!mp.parent) mp.parent = an_parent_map(nt);
      if (mp.parent && !mm_split_declines(c, id, s.r, s.blk, s.reread, 0, 0, 0, 0, mp.parent, s.miss, s.nmiss) &&
          dsend_miss_defer(c, mp.parent, mp.pmax, id, s.r, s.nm, mp.mm_cls_cache, s.miss, s.nmiss)) {
        mm_relower_all_misses(c, nt, &s, 0);
        changed = 1;
        continue;
      }
    }
    if (s.own_vis) s.top_closed = 0;   /* (as the visibility rules split it) */
    if (s.top_closed) {
      int hidden = 0;
      for (int i = 0; i < s.nmiss; i++) hidden |= c->classes[s.miss[i]].is_singleton_of || comp_class_anonymous(c, s.miss[i]);
      if (hidden && s.others) {
        if (!s.bk_only) continue;
        s.others = 0;
      }
      if (!hidden && !s.non_nil_lit) {
        if (!s.others && s.blk >= 0 && nt_kind(nt, s.blk) == NK_BlockNode &&
            mm_user(c, id, comp_core_class(c, CORE_NILCLASS)) < 0 &&
            mm_user(c, id, comp_core_class(c, CORE_OBJECT)) < 0 &&
            call_target(c, id, -1, "method_missing", CT_TOP, NULL) < 0) {
          s.top_only_nil = 1;
          s.others = 1;
        }
        else if (s.blk >= 0 && nt_kind(nt, s.blk) == NK_BlockNode) continue;
        else s.others = 1;
      }
    }
    if (nt_int(nt, id, "attr_write", 0) && mp.parent[id] >= 0) {
      if (nt_int(nt, id, "safe_nav", 0)) continue;
      int an = 0; const int *av0 = s.a >= 0 ? nt_arr(nt, s.a, "arguments", &an) : NULL;
      if (!comp_scope_of(c, id) || an < 1 || nt_kind(nt, av0[an - 1]) == NK_SplatNode) continue;
      s.hold_value = 1;
    }
    if (s.r < 0 || s.ie_self) s.reread = 1;
    /* a multiple assignment's detached store (desugar_masgn_store_evidence) on a receiver typed as a class that
       misses nm: the store emits this call for that class alone, so it is method_missing's */
    if (s.others && s.r >= 0 && mp.parent[id] < 0 && nt_int(nt, id, "attr_write", 0)) {
      TyKind et = infer_type(c, s.r);
      for (int i = 0; i < s.nmiss && s.others; i++) s.others = !(ty_is_object(et) && ty_object_class(et) == s.miss[i]);
      /* (a boxed receiver: the store's arm for each class that misses nm calls this method_missing, mm_ev) */
      if (s.others && !nt_int(nt, id, "mm_ev", 0)) {
        int mmc = mm_call(c, nt, id, s.r, s.nm, s.a, -1, s.why);
        nt_node_set_int(nt, id, "mm_ev", mmc + 1);
        mm_relower_all_misses(c, nt, &s, 0);
        comp_grow_node_arrays(c);
        comp_stamp_scope_from(c, s.mark, id);
        changed = 1;
        continue;
      }
    }
    /* (a hook whose def may run after the call: an arm of its own, which asks whether it has) */
    if (!s.others && s.r >= 0 && !s.top_only_nil && mp.parent[id] >= 0) mm_late_split(c, &s);
    if (!s.others) {
      if (mm_rewrite_whole(c, &mp, &s)) changed = 1;
      continue;
    }
    if (mm_emit_split(c, &mp, &s)) changed = 1;
  }
  mm_pass_fini(c, &mp);
  nt_work_step("desugar_missing_method_calls", work);
  return changed | renamed;
}

/* `v.m(a)` on a Class value (held in a variable, answered by a call) that
   can be only Class objects of the program's classes, none of which answers
   m (no class method or class-side accessor of it on its chain, and no
   method of Class, Module, Object or Kernel, builtin or reopened), while
   one of them has a class-side method_missing:
   `v.method_missing(:m, a)`, as CRuby's dispatch has it. A class without a
   hook of its own reaches BasicObject's, whose NoMethodError names m: the
   dispatch's default arm reads the written name. The call is rewritten in
   place, its name, the written name, a Symbol in front of its arguments,
   visibility ignored and the reason mark, as the instance side's split
   does. Where none of them has a hook the call keeps its dispatch, which
   raises NoMethodError at run time. */
/* OpenStruct#delete_field with a block: the block answers for a name that
   is no member (called with no argument), and the member leaves otherwise:
     (__o = recv; __k = name; __o.__ostruct_deletable(__k) ? __o.delete_field(__k) : proc { block }.call)
   The test raises FrozenError for a frozen receiver, as the delete does. */
int desugar_ostruct_delete_field_block(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (g_infer_optimistic) return 0;
  int n0 = nt->count, changed = 0;
  for (int id = an_calls_named_first(c, "delete_field"); id >= 0; id = an_calls_named_next(id)) {
    if (id >= n0 || nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) continue;
    int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
    if (recv < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    int argc = 0; const int *argv = nt_call_args(nt, id, &argc);
    if (argc != 1 || nt_kind(nt, argv[0]) == NK_SplatNode) continue;
    /* (a boxed value an OpenStruct can reach too: its test raises for any
       other value, ostruct_boxed_delete_call) */
    TyKind ort = infer_type(c, recv);
    if (ort != TY_OPENSTRUCT &&
        !(ort == TY_POLY && sp_feature_required("ostruct") && cls_fact_may_ostruct(c, recv) &&
          !an_user_defines_or_reads(c, "delete_field"))) continue;
    Scope *es = comp_scope_of(c, id);
    if (!es) continue;
    char on[64], kn[64];
    snprintf(on, sizeof on, "__osdf_o_%s", comp_node_tag(c, id));
    snprintf(kn, sizeof kn, "__osdf_k_%s", comp_node_tag(c, id));
    scope_local_intern(es, on); scope_local_intern(es, kn);
    if (!scope_local(es, on) || !scope_local(es, kn)) continue;
    int base = nt->count;
    int wo = ast_lvar_write(nt, on, recv);
    int wk = ast_lvar_write(nt, kn, argv[0]);
    int k1 = ast_lvar_read(nt, kn);
    int test = ast_call(nt, ast_lvar_read(nt, on), "__ostruct_deletable", ast_args(nt, &k1, 1));
    nt_node_set_ref(nt, test, "block", -1);
    int k2 = ast_lvar_read(nt, kn);
    int del = ast_call(nt, ast_lvar_read(nt, on), "delete_field", ast_args(nt, &k2, 1));
    nt_node_set_ref(nt, del, "block", -1);
    /* (the block is called with no argument: as a proc's call is) */
    int mk = ast_call(nt, -1, "proc", -1);
    nt_node_set_ref(nt, mk, "block", blk);
    int run = ast_call(nt, mk, "call", -1);
    nt_node_set_ref(nt, run, "block", -1);
    int tst = ast_stmts(nt, &del, 1);
    int est = ast_stmts(nt, &run, 1);
    int el = nt_new_node(nt, "ElseNode"); nt_node_set_ref(nt, el, "statements", est);
    int ifn = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, ifn, "predicate", test);
    nt_node_set_ref(nt, ifn, "statements", tst);
    nt_node_set_ref(nt, ifn, "subsequent", el);
    int all[3] = { wo, wk, ifn };
    int ost = ast_stmts(nt, all, 3);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", ost);
    comp_stamp_scope_from(c, base, id);
    changed = 1;
  }
  return changed;
}
/* The value of the one write of a compiler's temporary (`__` in front of its name) that local read r reads, in r's
   scope, or -1 */
static int mm_temp_value(Compiler *c, int r) {
  const NodeTable *nt = c->nt;
  if (r < 0 || r >= c->node_cap || nt_kind(nt, r) != NK_LocalVariableReadNode) return -1;
  const char *nm = nt_str(nt, r, "name");
  int sc = c->nscope[r];
  if (!nm || strncmp(nm, "__", 2) != 0 || sc < 0) return -1;
  int wn = -1;
  for (int w = comp_lvw_first_sc(c, sc, nm); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *n2 = nt_str(nt, w, "name");
    if (!n2 || !sp_streq(n2, nm)) continue;
    if (wn >= 0 || nt_kind(nt, w) != NK_LocalVariableWriteNode) return -1;
    wn = w;
  }
  return wn >= 0 ? nt_ref(nt, wn, "value") : -1;
}
/* (a bare call `m(a)` or `self.m(a)` in a class method of a class, `send(:m, a)` there made one: self is the class or a subclass of
   it, none of which answers m as a class method, nor Class, Module, Object or Kernel, while one has a class-side
   method_missing: as `v.m(a)` below) */
static int mm_cmethod_bare_hit(Compiler *c, int id, const char *nm) {
  const NodeTable *nt = c->nt;
  const Scope *ss = comp_scope_of(c, id);
  if (!ss || !ss->is_cmethod || ss->class_id < 0 || ie_block_self_class_of(c, id) != -1) return 0;
  int k0 = ss->class_id;
  if (comp_class_is_module(c, &c->classes[k0]) || c->classes[k0].is_native_class || c->classes[k0].core_slot >= 0) return 0;
  /* (a call the program wrote: a lowering's own, a guard's or a dispatcher's, keeps its route) */
  if (id >= c->parsed_nodes || nt_ref(nt, id, "arguments") < 0 || nt_vcall(nt, id)) return 0;
  if (nt_pass_flag(nt, id, NT_PF_MM_SPLIT) || nt_int(nt, id, "defined_ask", 0) || nt_int(nt, id, "dyn_arm", 0) ||
      nt_int(nt, id, "attr_write", 0)) return 0;
  if (is_method_missing_method(nm) || builtin_object_method_known(nm) || builtin_method_answers("Module", nm, 0) ||
      builtin_method_answers("Class", nm, 0) || builtin_cmethod_name_any(nm) ||
      builtin_method_known("Kernel", nm) || is_kernel_module_function(nm) ||
      (!root_guard_marked(c, nm) && cplan_object_method_named(c, nm)) ||
      call_target(c, id, -1, nm, CT_TOP, NULL) >= 0) return 0;
  int nd = 0;
  const int *ds = comp_descendants(c, k0, &nd);
  int argc = 0; nt_call_args(nt, id, &argc);
  /* (one hook for them all: the call written so is bound to one method, which a subclass's own would not be) */
  int hook = -2;
  for (int j = -1; j < nd; j++) {
    int k = j < 0 ? k0 : ds[j];
    if (k < 0 || k >= c->nclasses || c->classes[k].is_native_class || c->classes[k].core_slot >= 0) return 0;
    MethodLookup ml; memset(&ml, 0, sizeof ml);
    if (call_target(c, id, k, nm, CT_CMETHOD, &ml) >= 0 || ml.unsure || cplan_cls_own_sg_answers(c, id, k, nm, argc)) return 0;
    MethodLookup mh; memset(&mh, 0, sizeof mh);
    int h = call_target(c, id, k, "method_missing", CT_CMETHOD, &mh);
    if (h < 0 || mh.unsure || (hook != -2 && h != hook)) return 0;
    hook = h;
  }
  for (int k = 0; k < c->nclasses; k++) {
    const char *kn = c->classes[k].name;
    if (kn && (sp_streq(kn, "Class") || sp_streq(kn, "Module")) && call_target(c, id, k, nm, 0, NULL) >= 0) return 0;
  }
  return hook >= 0;
}
int desugar_missing_cvalue_calls(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!c->cls_fact) return 0;
  int n_cm_mm = -1;
  comp_name_responders_nodep(c, "method_missing", 1, &n_cm_mm);
  if (n_cm_mm == 0 && !ct_version_named(c, "method_missing")) return 0;
  int n = 0, changed = 0, nhit = 0, *hit = NULL, nc = c->nclasses, bc_hook = -1;
  const int *ids = nt_nodes_of_kind(nt, NK_CallNode, &n);
  for (int i = 0; i < n; i++) {
    int id = ids[i], r = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if ((r < 0 || nt_kind(nt, r) == NK_SelfNode) && nm && mm_cmethod_bare_hit(c, id, nm)) {
      hit = sp_xrealloc(hit, sizeof *hit * (size_t)(nhit + 1));
      hit[nhit++] = id;
      continue;
    }
    if (r < 0 || !nm || nt_kind(nt, r) == NK_SelfNode) continue;
    /* (a temporary a lowering made after the facts, `__sus = v; __sus.m(a)`: its one write's value's fact) */
    int fr = r >= c->cls_fact_n ? mm_temp_value(c, r) : r;
    if (fr < 0 || fr >= c->cls_fact_n) continue;
    /* (only Class objects of the program's classes, and nil or builtin values none of whose classes answers the
       name or has a hook of the program's: those raise NoMethodError naming it, as BasicObject's method_missing
       does. A builtin's Class object, an instance of the program's, a builtin that answers the name, or every
       class keeps the call's own dispatch. Asked first: it reads the receiver's fact alone, while the name's
       asks below walk every scope (cplan_object_method_named), which per call grew with the program squared.
       An instance of a class among them keeps the dispatch too, the members below nc coming first) */
    const ClsSet *rs = cls_fact_node(c, fr);
    if (!rs || rs->all || rs->os || rs->pr || rs->n == 0 || cls_set_next(rs, -1) < nc) continue;
    if (nt_is_const_ref_kind(nt_kind(nt, fr)) && const_node_class_index(c, fr) >= 0) continue;
    if (nt_pass_flag(nt, id, NT_PF_MM_SPLIT) || nt_int(nt, id, "defined_ask", 0) || nt_int(nt, id, "dyn_arm", 0) ||
        nt_int(nt, id, "attr_write", 0) || nt_safe_nav(nt, id)) continue;
    if (is_method_missing_method(nm) || builtin_object_method_known(nm) ||
        mm_class_builtin_answers(c, id, "Module", nm) || mm_kernel_answers(c, id, nm) ||
        (!root_guard_marked(c, nm) && cplan_object_method_named(c, nm))) continue;
    /* (a name Class answers, new, allocate and superclass among them, or a builtin class's own: a class answers it,
       a module, which is no Class, does not, and where every value of the program's is a module its hook does) */
    int all_mod = 1;
    for (int m = cls_set_next(rs, -1); all_mod && m >= 0; m = cls_set_next(rs, m)) {
      int k = m - nc;
      all_mod = k >= 0 && k < nc && comp_class_is_module(c, &c->classes[k]);
    }
    /* (a builtin's class method answers only a class under a builtin) */
    int from_builtin = !all_mod && mm_class_builtin_answers(c, id, "Class", nm);
    if (!all_mod && !from_builtin && builtin_cmethod_name_any(nm))
      for (int m = cls_set_next(rs, -1); !from_builtin && m >= 0; m = cls_set_next(rs, m)) {
        int k = m - nc;
        from_builtin = k < 0 || k >= nc || class_builtin_parent(c, k) != -116;
      }
    if (from_builtin) continue;
    /* (a builtin's Class object the value may also be, rs->bc, where no builtin class answers the name as its own
       class method and none has a class method of the name or a class-side hook of the program's: it misses the
       name as the rewrite's other values do) */
    if (rs->bc) {
      if (builtin_cmethod_name_any(nm)) continue;
      if (bc_hook < 0) {
        bc_hook = 0;
        for (int k = 0; k < nc && !bc_hook; k++)
          bc_hook = (c->classes[k].is_builtin_const || c->classes[k].core_slot >= 0) &&
                    call_target(c, id, k, "method_missing", CT_CMETHOD, NULL) >= 0;
      }
      int owned = bc_hook;
      for (int k = 0; k < nc && !owned; k++)
        owned = (c->classes[k].is_builtin_const || c->classes[k].core_slot >= 0) && call_target(c, id, k, nm, CT_CMETHOD, NULL) >= 0;
      if (owned) continue;
    }
    if (rs->bv) {
      /* (a builtin the core table does not list, where no builtin class has a method of the name and no
         reopened builtin defines it, or a hook, past a core one's, which the split call reaches on its value:
         any builtin value misses it as well) */
      int other = cls_bk_has(rs, CLS_BK_OTHER);
      int bok = !other || (!core_method_name_any(nm) && !builtin_method_known_any(nm));
      for (int k = 0; bok && other && k < nc; k++)
        if ((c->classes[k].is_builtin_const || c->classes[k].core_slot >= 0) &&
            (call_target(c, id, k, nm, 0, NULL) >= 0 ||
             (c->classes[k].core_slot < 0 && call_target(c, id, k, "method_missing", 0, NULL) >= 0))) bok = 0;
      for (int q = 0; bok && q < CORE_N; q++) {
        if (!cls_bk_has(rs, q)) continue;
        /* (a builtin the program reopens is asked as its class: a def of the name keeps the dispatch; a hook of
           its own is the one the split call reaches on its value) */
        int ci = comp_core_class(c, q);
        const char *cn = core_class_name(q);
        /* (its own or an ancestor's: an Array's inject is Enumerable's) */
        if (!cn || builtin_method_known(cn, nm) || builtin_method_answers(cn, nm, 0) ||
            (ci >= 0 && ci < nc && call_target(c, id, ci, nm, 0, NULL) >= 0))
          bok = 0;
      }
      if (!bok) continue;
    }
    int argc = 0; nt_call_args(nt, id, &argc);
    int ok = 1, hook = 0;
    for (int m = cls_set_next(rs, -1); ok && m >= 0; m = cls_set_next(rs, m)) {
      int k = m - nc;
      if (k < 0 || k >= nc || c->classes[k].is_native_class || c->classes[k].core_slot >= 0) { ok = 0; break; }
      /* A saved constructor may still be waiting for its receiver type.
         Only its fallback can be missing on that class. */
      if (comp_ntype(c, r) != TY_POLY && nt_ref(nt, id, "block") < 0 && !nt_int(nt, id, "record_alias_else", 0) &&
          cplan_record_alias_pending(c, id, k, nm)) { ok = 0; break; }
      MethodLookup ml; memset(&ml, 0, sizeof ml);
      if (call_target(c, id, k, nm, CT_CMETHOD, &ml) >= 0 || ml.unsure || cplan_cls_own_sg_answers(c, id, k, nm, argc)) ok = 0;
      else if (call_target(c, id, k, "method_missing", CT_CMETHOD, NULL) >= 0) hook = 1;
    }
    /* (a reopened Class or Module answers every class value) */
    for (int k = 0; ok && k < nc; k++) {
      const char *kn = c->classes[k].name;
      if (kn && (sp_streq(kn, "Class") || sp_streq(kn, "Module")) && call_target(c, id, k, nm, 0, NULL) >= 0) ok = 0;
    }
    if (!ok || !hook) continue;
    /* (a hook that may be defined after the call: the split's class arm asks whether it has run,
       desugar_missing_method_calls) */
    MmLateClasses late;
    if (fr == r && comp_scope_of(c, id) && mm_late_classes(c, id, rs, &late) && late.n) continue;
    hit = sp_xrealloc(hit, sizeof *hit * (size_t)(nhit + 1));
    hit[nhit++] = id;
  }
  /* (the rewrites once the walk is done: they add nodes) */
  for (int i = 0; i < nhit; i++) {
    int id = hit[i], mark = nt->count;
    int args = nt_ref(nt, id, "arguments");
    mm_retarget_class_call(c, nt, id, args, mark);
    changed = 1;
  }
  free(hit);
  return changed;
}

/* `(<held operands>; <row>(<arg>); <call>)`: a reason row (`__mm_why_set(why)`, `__mm_why_keep`) run after the
   operands of call or super id, which may run a hook, and before it (sd_hold_call_own), under parent p; 1 where a
   held operand moved, with the node that took the call's place in *put */
static int mm_why_put(Compiler *c, NodeTable *nt, int id, int p, const char *row, int arg, int *put) {
  int *pre = NULL, mark = nt->count, np = sd_hold_call_own(c, id, &pre), held = np > 0;
  if (np < 0) np = 0;
  int set = fwd_new_call(nt, -1, row, arg);
  nt_mark_builtin_call(nt, set);
  pre[np++] = set;
  int seq = disp_ahead(nt, pre, np, id);
  if (put) *put = seq;
  an_replace_child(c, p, id, seq);
  free(pre);
  comp_grow_node_arrays(c);
  for (int j = mark; j < nt->count; j++) {
    c->nscope[j] = c->nscope[id];
    if (c->node_cbody && j < c->node_cap && id < c->node_cap) c->node_cbody[j] = c->node_cbody[id];
  }
  return held;
}
/* Each activation of a program's method_missing takes the reason of the dispatch that reached it, as CRuby's
   dispatch hands one to every call of method_missing: its body starts with `__mm_why_enter`, which keeps a reason a
   call set for it and takes a call that found no method's for any other path (a send of a name the run gives, a
   boxed receiver's dispatch), so no reason outlives the call it was set for. A super into another of the program's
   hooks hands the current one on (`__mm_why_super`). A version entry of the name is no hook but the dispatch to
   one (its arms', which take the reason themselves), and its body the if-chain of its arms (ver_entry_targets).
   1 where it changed the tree */
static int mm_why_entries(Compiler *c, NodeTable *nt) {
  int changed = 0;
  for (int si = 0; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (!s->name || s->def_node < 0 || s->entry != ENTRY_NONE || !is_method_missing_method(comp_scope_user_name(s))) continue;
    int b = s->body;
    NodeKind bk = b >= 0 ? nt_kind(nt, b) : NK_StatementsNode;
    if (bk != NK_StatementsNode && bk != NK_BeginNode) continue;
    if (b >= 0 && nt_int(nt, b, "mm_why_entry", 0)) continue;
    int sup[64], dep[64], ns = 0;
    if (b >= 0 && mms_collect(nt, b, 0, sup, dep, 64, &ns) && ns)
      for (int i = 0; i < ns; i++) {
        int t = cplan_user(c, sup[i]).mi;
        if (t < 0 || t >= c->nscopes || !is_method_missing_method(comp_scope_user_name(&c->scopes[t]))) continue;
        const int *parent = nt_parents_pin(nt);
        int sp_p = parent[sup[i]];
        nt_parents_unpin(nt);
        if (sp_p < 0) continue;
        mm_why_put(c, nt, sup[i], sp_p, "__mm_why_super", -1, NULL);
      }
    /* (the statements to start: the body's, a begin's, or new ones for an empty body) */
    int mark = nt->count, st = bk == NK_BeginNode ? nt_ref(nt, b, "statements") : b;
    if (st < 0) {
      st = fwd_new_node_like(nt, s->def_node, "StatementsNode");
      nt_node_set_arr(nt, st, "body", NULL, 0);
      if (b >= 0) nt_node_set_ref(nt, b, "statements", st);
      else { nt_node_set_ref(nt, s->def_node, "body", st); s->body = b = st; comp_touch_scope(s->idx); }
    }
    nt_node_set_int(nt, b, "mm_why_entry", 1);
    int enter = fwd_new_call(nt, -1, "__mm_why_enter", -1);
    nt_mark_builtin_call(nt, enter);
    nt_arr_prepend(nt, st, "body", enter);
    comp_grow_node_arrays(c);
    for (int j = mark; j < nt->count; j++) c->nscope[j] = si;
    changed = 1;
  }
  return changed;
}
/* The parents of the nodes under `node`, itself under `up`, written into a map of *cap entries that grows to the
   table's count: the part of a parent map (an_parent_map) that a rewrite which put new nodes under one node changed */
static void mm_why_parents_under(const NodeTable *nt, int **parent, int *cap, int node, int up) {
  if (nt->count > *cap) {
    *parent = sp_xrealloc(*parent, sizeof(int) * ((size_t)nt->count + 1));
    for (int j = *cap; j < nt->count; j++) (*parent)[j] = -1;
    *cap = nt->count;
  }
  if (node < 0 || node >= nt->count) return;
  /* (a node that stands in two places has the parent of the higher id, as in an_parent_map; the rewrite's
     nodes are new, so theirs are higher than the ones they take a child from) */
  if (up > (*parent)[node]) (*parent)[node] = up;
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (ch < nt->count) mm_why_parents_under(nt, parent, cap, ch, node);
}
/* A call of a method_missing for a call that found no method (mm_why_mark: the
   split's, a super's, the call plan's arms) sets the reason CRuby's
   BasicObject#method_missing tells its error by, as CRuby's dispatch does
   (mm_why_put), a call of method_missing the program writes keeps the reason
   that is set (`__mm_why_keep`), and each hook takes it at its start
   (mm_why_entries). Only once
   a super is rewritten into that error (Compiler.mm_why_read): a program
   without one is as it was. */
int desugar_method_missing_why(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!c->mm_why_read) return 0;
  int n0 = nt->count, *ids = NULL, n = 0, changed = mm_why_entries(c, nt);
  for (int id = comp_kind_first(c, NK_CallNode); id >= 0; id = comp_kind_next(c, id)) {
    /* (and a call of method_missing the program writes, `k.method_missing(:x)` or a send of it, which no
       dispatch makes: the hook keeps the reason that is set, as CRuby's does. A computed send's arms (dsend_mm,
       dyn_arm) are its dispatch's, whose hook takes the normal reason) */
    if (id >= n0 || nt_int(nt, id, "mm_why_put", 0) ||
        (nt_int(nt, id, "mm_why", 0) <= 0 && (!is_method_missing_method(nt_str(nt, id, "name")) || nt_pass_flag(nt, id, NT_PF_DSEND_MM) || nt_int(nt, id, "dyn_arm", 0)))) continue;
    if (!(n & (n - 1))) ids = sp_xrealloc(ids, sizeof(int) * (size_t)(n ? 2 * n : 1));
    ids[n++] = id;
  }
  int *parent = n ? an_parent_map(nt) : NULL, pcap = nt->count;
  for (int i = 0; i < n && parent; i++) {
    int id = ids[i], p = parent[id], r = nt_ref(nt, id, "receiver");
    /* (a call on another object that no program method answers, such as a
       Symbol's method_missing a split's dead arm makes, runs no hook to read
       the reason: asked again next round, as the receiver's classes may grow.
       A call on self reaches a subclass's hook under the split's test of
       self's class, which the call's own plan does not see) */
    CallPlan pl = r >= 0 && nt_kind(nt, r) != NK_SelfNode ? cplan_user(c, id) : (CallPlan){ .mi = 0 };
    if (p < 0 || (pl.dispatch == CP_NONE && pl.mi < 0)) continue;
    nt_node_set_int(nt, id, "mm_why_put", 1);
    int why = (int)nt_int(nt, id, "mm_why", 0) - 1;
    int put = -1;
    if (why >= 0) mm_why_put(c, nt, id, p, "__mm_why_set", nt_new_int(nt, why), &put);
    else mm_why_put(c, nt, id, p, "__mm_why_keep", -1, &put);
    if (r >= 0 && nt_ref(nt, id, "receiver") != r) cls_fact_same(c, nt_ref(nt, id, "receiver"), r);
    cls_fact_same(c, put, id);
    /* (a held operand stands under its write now, which a later call's place may be in: the map takes the
       parents under the call's new place, the one part of the tree the rewrite changed, where a rebuild of the
       whole map for each such call was the square of a program's calls) */
    mm_why_parents_under(nt, &parent, &pcap, put, p);
    changed = 1;
  }
  free(parent);
  free(ids);
  return changed;
}
