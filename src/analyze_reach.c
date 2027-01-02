/* analyze_reach.c -- reachability, class liveness, dead-constant-init,
 * and instantiation analysis extracted from analyze.c. */
#include "analyze_reach.h"
#include "call_plan.h"
#include "decide.h"
#include "holder.h"
#include "implicit_calls.h"
#include "method_table_check.h"
#include <stdint.h>
#include <limits.h>

static int cn_plain(const ANameHash *set, const char *name) {
  SP_NAME(buf);
  return anh_has(set, cr_name_mark(&buf, name));
}

static const char *cr_plain_name(const char *mark) {
  return mark[0] == '\x0d' ? mark + 1 : mark;
}

/* A scope mark ends after the digits. A counted mark has a name after
   the count and an optional miscall flag. */
static int cr_mark_number(const char *digits, const char **name) {
  int value = 0;
  if (*digits < '0' || *digits > '9') return -1;
  do {
    int d = *digits++ - '0';
    if (value > (INT_MAX - d) / 10) return -1;
    value = value * 10 + d;
  } while (*digits >= '0' && *digits <= '9');
  if (!name) return *digits ? -1 : value;
  if (*digits == 'm') digits++;
  if (*digits != ' ') return -1;
  *name = digits + 1;
  return value;
}

int cr_class_is_ancestor(Compiler *c, int sup, int cls) {
  for (int k = cls, hops = 0; k >= 0 && k < c->nclasses && hops < c->nclasses; k = c->classes[k].parent, hops++)
    if (k == sup) return 1;
  return 0;
}

int cr_has_super(const NodeTable *nt, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (nt_is_super_kind(k)) return 1;
  if (k == NK_DefNode) return 0;
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) if (cr_has_super(nt, _ch)) return 1; }
  return 0;
}

/* Bottom-up cache for scope_calls_super: marks ancestors of every SuperNode /
   ForwardingSuperNode up to (but not crossing) NK_DefNode via nt_parents, so
   scope_calls_super is O(1) per scope instead of walking every method body. */
static void cr_sup_cache_sync(Compiler *c) {
  AnMainCaches *am = an_main_get(c);
  const NodeTable *nt = c->nt;
  unsigned ver = nt->version;
  unsigned long edits = nt->edits - nt->int_edits;
  if (am->cr_sup.nt == nt && am->cr_sup.ver == ver &&
      am->cr_sup.edits == edits && am->cr_sup.count == nt->count)
    return;
  am->cr_sup.nt = nt;
  am->cr_sup.ver = ver;
  am->cr_sup.edits = edits;
  am->cr_sup.count = nt->count;
  am->cr_sup.fallback = 0;
  int ns1 = 0, ns2 = 0;
  const int *s1 = nt_nodes_of_kind(nt, NK_SuperNode, &ns1);
  const int *s2 = nt_nodes_of_kind(nt, NK_ForwardingSuperNode, &ns2);
  if (ns1 + ns2 == 0) {
    am->cr_sup.any = 0;
    return;
  }
  am->cr_sup.any = 1;
  if (nt->count > am->cr_sup.cap) {
    int ncap = am->cr_sup.cap ? am->cr_sup.cap * 2 : 1024;
    while (ncap < nt->count) ncap *= 2;
    free(am->cr_sup.gen);
    am->cr_sup.gen = sp_xcalloc((size_t)ncap, sizeof(uint32_t));
    am->cr_sup.cap = ncap;
    am->cr_sup.cur = 0;
  }
  if (++am->cr_sup.cur == 0) {
    memset(am->cr_sup.gen, 0, (size_t)am->cr_sup.cap * sizeof(uint32_t));
    am->cr_sup.cur = 1;
  }
  uint32_t cur = am->cr_sup.cur;
  uint32_t *gen = am->cr_sup.gen;
  const int *par = nt_parents((NodeTable *)nt);
  const int *nref = nt->par_nref;
  int shared[64], nshared = 0;
  for (int pass = 0; pass < 2; pass++) {
    const int *sv = pass ? s2 : s1;
    int sn = pass ? ns2 : ns1;
    for (int i = 0; i < sn; i++) {
      for (int p = sv[i]; p >= 0 && p < nt->count; p = par[p]) {
        if (nt_kind(nt, p) == NK_DefNode) break;
        if (gen[p] == cur) break;
        gen[p] = cur;
        if (nref && nref[p] > 1) {
          if (nshared < 64) shared[nshared++] = p;
          else am->cr_sup.fallback = 1;
        }
      }
    }
  }
  /* If any marked node has >1 parent, verify every parent is a DefNode (shared
     method body). Only a non-DefNode second parent could miss another ancestor
     path, in which case we fall back to exact top-down cr_has_super. */
  if (nshared > 0 && !am->cr_sup.fallback) {
    int def_refs[64] = {0};
    NT_FOREACH_KIND(nt, NK_DefNode, d) {
      int ch;
      for (NtChildIter ci = nt_children(nt, d); nt_child_next(nt, &ci, &ch); ) {
        for (int j = 0; j < nshared; j++)
          if (ch == shared[j]) def_refs[j]++;
      }
    }
    for (int j = 0; j < nshared; j++) {
      if (def_refs[j] < nref[shared[j]]) { am->cr_sup.fallback = 1; break; }
    }
  }
}

int cr_scope_has_super(Compiler *c, int s) {
  const Scope *sc = &c->scopes[s];
  cr_sup_cache_sync(c);
  AnMainCaches *am = c->an_main;
  if (!am->cr_sup.any) return 0;
  if (am->cr_sup.fallback) {
    return cr_has_super(c->nt, sc->body) ||
           (sc->def_node >= 0 && cr_has_super(c->nt, nt_ref(c->nt, sc->def_node, "parameters")));
  }
  uint32_t cur = am->cr_sup.cur;
  const uint32_t *gen = am->cr_sup.gen;
  int cap = am->cr_sup.cap;
  if (sc->body >= 0 && sc->body < cap && gen[sc->body] == cur) return 1;
  if (sc->def_node >= 0) {
    int pr = nt_ref(c->nt, sc->def_node, "parameters");
    if (pr >= 0 && pr < cap && gen[pr] == cur) return 1;
  }
  return 0;
}
/* Does scope s call `super` (cr_scope_has_super) -- the exception text
   dispatch asks it of a #message / #to_s override */
int scope_calls_super(Compiler *c, int s) { return cr_scope_has_super(c, s); }

/* Is `nm` called by bare name, or on an instance, with an argument count the
   call site shows ("\x04<nm>" is added with each "\x04<count> <nm>",
   compute_reachable)? An alias or a prepend chain of it is live whatever the
   count: they are not scopes the count can rule out. */
static int cn_counted(const ANameHash *cn_set, const char *nm, int on_instance) {
  SP_NAME(ab);
  SP_NAME(bare);
  if (!on_instance) nm = cr_name_mark(&bare, nm);
  return anh_has(cn_set, sp_namef(&ab, "\x04%s%s", on_instance ? "\x03" : "", nm));
}

/* Does a call by name reach scope t: not a replaced version, and for a call
   on an instance not a class method (a module function is one an instance
   can run) */
static int cr_extend_only_method(Compiler *c, int t);
/* Is scope t an instance method of the program's module Enumerable that nothing in the program includes, prepends
   or extends, and no Struct stands for an includer of: the builtin receivers take their calls through the copies
   made at each site (desugar_builtin_enum_calls), so no call reaches this scope, whose self nothing types. */
static int cr_enumerable_unmixed_method(Compiler *c, int t) {
  const Scope *sc = &c->scopes[t];
  int mod = sc->class_id;
  if (sc->is_cmethod || sc->is_module_function || sc->is_include_copy || sc->is_extend_copy || mod < 0 ||
      mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod]) || !is_enumerable_module_name(c->classes[mod].name) ||
      cr_module_extended(c, mod, 0))
    return 0;
  for (int i = 0; i < c->ntoplevel_includes; i++) if (c->toplevel_includes[i] == mod) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    if (ci->is_struct || ci->is_singleton_of) return 0;
    for (int j = 0; j < ci->nincluded_mods; j++) if (ci->included_mods[j] == mod) return 0;
    for (int j = 0; j < ci->nprepended_mods; j++) if (ci->prepended_mods[j] == mod) return 0;
    if (ci->nincluded_mod_names > 0) return 0;
  }
  return 1;
}
static int cr_name_reaches(Compiler *c, int t, int on_instance) {
  const Scope *sc = &c->scopes[t];
  return !sc->replaced && !cr_enumerable_unmixed_method(c, t) &&
         (!on_instance || ((!sc->is_cmethod || sc->is_module_function) && !cr_extend_only_method(c, t)));
}

/* Is scope t a method an alias of class ci's names: an instance method
   (a module function is one), for an instance alias; a class method of ci
   or an ancestor, for a singleton alias (one module's `M.g` aliasing its
   own `f` is not live by another's `f`) */
static int cr_alias_side(Compiler *c, int t, int ci, int asg) {
  const Scope *s = &c->scopes[t];
  return asg ? s->is_cmethod && cr_class_is_ancestor(c, s->class_id, ci) : scope_on_side(s, 0);
}

/* Is `nm` called: by bare name, or on a known instance (`K.new.nm`, marked
   "\x03nm" by compute_reachable)? */
static int cn_live(const ANameHash *cn_set, const char *nm) {
  SP_NAME(ibn);
  const char *ib = sp_namef(&ibn, "\x03%s", nm);
  return cn_plain(cn_set, nm) || anh_has(cn_set, ib) || cn_counted(cn_set, nm, 0) || cn_counted(cn_set, nm, 1);
}

/* The settled element kind already includes a literal block's next values.
   Before inference, retain every possible coerce target as before. */
static int an_sum_needs_coerce(Compiler *c, int id, int typed) {
  if (!typed) return 1;
  int blk = nt_ref(c->nt, id, "block"), recv = nt_ref(c->nt, id, "receiver");
  TyKind rt = comp_ntype(c, recv), et;
  if (blk >= 0) {
    if (nt_kind(c->nt, blk) != NK_BlockNode) return 1;
    et = infer_sum_block_ty(c, blk);
    /* a block answering a Rational --int-overflow=promote holds boxed is a
       number of the tower, no object's coerce */
    if (et == TY_POLY) {
      int body = nt_ref(c->nt, blk, "body"), bn = 0;
      const int *bb = body >= 0 && nt_kind(c->nt, body) == NK_StatementsNode ? nt_arr(c->nt, body, "body", &bn) : NULL;
      if (bn > 0 && an_rat_value(c, bb[bn - 1])) et = TY_RATIONAL;
    }
  }
  else et = rt == TY_RANGE ? TY_INT : ty_array_elem(rt);
  return ty_is_untyped(et) || ty_is_object(et);
}

/* Can the receiver of the `%` call `id` be a format String? A String
   literal can; once types are known (typed), a receiver typed String can.
   A boxed one is not counted: the desugared Integer#fdiv takes a boxed `%`
   of its own, which would turn the bridge on with no format at all. */
static int format_recv_maybe_string(Compiler *c, int id, int typed) {
  int r = nt_ref(c->nt, id, "receiver");
  if (r < 0) return 0;
  NodeKind k = nt_kind(c->nt, r);
  if (k == NK_StringNode || k == NK_InterpolatedStringNode) return 1;
  if (k == NK_IntegerNode || k == NK_FloatNode) return 0;
  if (!typed) return 1;
  TyKind t = comp_ntype(c, r);
  return ty_is_string(t) || (t == TY_POLY && c->n_cext_extensions);   /* (rb_str_format's stub: a boxed receiver) */
}

/* Class liveness (#10592). A class the program opens with `class` keeps its
   methods back until something can run them. Its singleton methods run for
   a call on the class: on its constant (`Date.civil`, not as the namespace
   of a longer path like `Date::ITALY`, nor as a class definition's name or
   superclass), on self in one of its singleton methods or a subclass's, on
   `self.class` in one of its instance methods, or with a receiver that is
   none of these (`klass.civil`) once something names the class. Its
   instance methods and initialize run once one of it can exist: reached
   code reads its constant as a value (`k = Date`, `x.is_a?(Date)`), calls a
   class method it does not define on it (`Date.allocate`), or a singleton
   method of it, or of an ancestor it inherits one from, builds one (`new`,
   `allocate`) or hands `self` out. A method a reached call names waits for
   its class to be opened so; reached, it brings its ancestors along.

   A program that finds classes by name or by enumeration -- const_get, eval,
   Marshal, ObjectSpace, subclasses, a C extension, or an included /
   extended / prepended / const_missing hook -- keeps every class open, and
   an inherited hook its class's descendants. Before this, `require "date"`
   compiled most of the date package into a program that never named Date:
   `<=>`, `new` and `jd` are called somewhere, and every initialize was a
   root. */
/* (CR_BODY_CALL: a `self.` call in a class body, self the class there as a
   constant naming it is, CR_CONST_CALL's on that class) */
/* (CR_ARM_CALL: a CR_DYN_CALL that only guesses at a class, comp_scope_only_sent) */
enum { CR_VALUE, CR_CONST_CALL, CR_SELF_CALL, CR_DYN_CALL, CR_BODY_CALL, CR_ARM_CALL };
typedef struct { const char *name, *call; int cls; int kind; int persist; } CrRead;
typedef struct {
  Compiler *c;
  int *queue, *qtail;
  unsigned char *held_c, *held_i, *held_v; /* per class/module: class side, instance side, value escape not open */
  unsigned char *builds;        /* per class: a reached singleton method of it builds one */
  int *pend_c, *pend_i;         /* per class: the first scope held on a side */
  int *pend_next;               /* per scope: the next scope held on the same side */
  unsigned char *pend_mark;     /* per scope: 1 held, 2 held and bound to its call */
  ANameHash seg;                /* a gated class's last name segment */
  int *seg_first, *seg_next;    /* segment -> its classes, class -> the next */
  ANameHash *dyn;               /* names called on a receiver no constant names */
  unsigned char *by_name;       /* per scope: a call names it, on a receiver that may not hold its class */
  ANameHash *adm;               /* "<class>:<name>": called on that class */
  CrRead **reads; int *nreads, *creads;  /* per scope: the classes it names, the calls it makes */
  int *rh_s, *rh_i, rh_cap, rh_n;  /* those reads hashed: a slot's scope and index there, -1 free */
  int *open_next;               /* per class: the next class a side opened with */
  int *cls_first, *cls_next;    /* class -> its scopes, scope -> the next */
  unsigned char *weak_done;     /* per scope: its reads counted unreached */
  int all;
  int typed;                    /* the node types are settled */
  int *kid_first, *kid_next;    /* class -> its first subclass (parent link), class -> the next */
  int *desc, *desc_seen, kid_n, desc_stamp;  /* cr_live_desc's answer and its visit stamps */
  ANameHash host_memo;          /* cr_live_host_method's answer by name, for this call */
  signed char *host_vals; int host_cap;
} CrLive;

/* A builtin exception class the runtime builds whether or not the program writes a `new` of it: the errors
   it raises, the hook that runs a reopened initialize on them (sp_user_exc_reinit), a rescue's binding. Not
   every one is a builtin class name (is_builtin_const): LoadError, NoMemoryError, SystemStackError,
   SystemCallError and the Errno:: family are exceptions only, so a reopening of one was held back as a class
   nothing builds, its initialize left unemitted while the hook named it (K-064: a C error). The Errno family
   is named by its leaf in the class table, so the qualified Ruby name is asked. */
static int cr_live_runtime_built(Compiler *c, int k) {
  const char *rn = class_ruby_name(c, k);
  return is_builtin_exception_name(rn ? rn : c->classes[k].name);
}
/* The one statement of def scope s's body, or -1 */
static int cr_hook_only_stmt(Compiler *c, int s) {
  const NodeTable *nt = c->nt;
  int body = nt_ref(nt, c->scopes[s].def_node, "body"), n = 0;
  if (body < 0) return -1;
  if (nt_kind(nt, body) != NK_StatementsNode) return body;
  const int *st = nt_arr(nt, body, "body", &n);
  return n == 1 ? st[0] : -1;
}
/* Does hook s do nothing a class could be reached through: a body that only
   raises (a stub), or, for const_missing, one that hands its name to
   const_get (Delegator's `::Object.const_get(n)`), which reaches what a
   constant read of that name names already (by its last segment)? */
static int cr_hook_inert(Compiler *c, int s) {
  const NodeTable *nt = c->nt;
  int st = cr_hook_only_stmt(c, s);
  if (st < 0 || nt_kind(nt, st) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, st, "name");
  if (nm && sp_streq(nm, "raise") && nt_ref(nt, st, "receiver") < 0) return 1;
  if (!nm || !sp_streq(nm, "const_get") || !sp_streq(c->scopes[s].name, "const_missing")) return 0;
  int argc = 0;
  const int *av = nt_call_args(nt, st, &argc);
  int pn = nt_ref(nt, c->scopes[s].def_node, "parameters"), nr = 0;
  const int *reqs = pn >= 0 ? nt_arr(nt, pn, "requireds", &nr) : NULL;
  if (argc != 1 || nr != 1 || nt_kind(nt, av[0]) != NK_LocalVariableReadNode) return 0;
  const char *a = nt_str(nt, av[0], "name"), *p = nt_str(nt, reqs[0], "name");
  return a && p && sp_streq(a, p);
}

static int cr_live_gated(Compiler *c, int k) {
  const ClassInfo *ci = &c->classes[k];
  return k != c->toplevel_class && class_def_opens_frame(c->nt, ci->def_node) &&
         !ci->is_builtin_const && !ci->is_native_class && !ci->is_struct && !ci->is_data &&
         !ci->is_anon_struct && !ci->cext_layout && !ci->cext_extension && !cr_live_runtime_built(c, k) &&
         !(ci->name && sp_streq(ci->name, CLASS_REOPEN_NAME));
}

/* is_descendant without its reading of a class an earlier pass left
   unreferenced */
static int cr_live_descends(Compiler *c, int k, int anc) {
  for (int h = 0; k >= 0 && k < c->nclasses && h <= c->nclasses; k = c->classes[k].parent, h++) if (k == anc) return 1;
  return 0;
}

/* anc and the classes whose parent chain reaches it (cr_live_descends),
   ascending, into lv->desc: the walk down the subclass links in place of a
   chain walk from every class of the program. -1 when the class table has
   grown since the links were made. */
static int cr_live_desc(CrLive *lv, int anc) {
  Compiler *c = lv->c;
  if (lv->kid_n != c->nclasses || !lv->desc || anc < 0 || anc >= c->nclasses) return -1;
  int n = 0, stamp = ++lv->desc_stamp;
  lv->desc[n++] = anc; lv->desc_seen[anc] = stamp;
  for (int i = 0; i < n; i++)
    for (int k = lv->kid_first[lv->desc[i]]; k >= 0; k = lv->kid_next[k])
      if (lv->desc_seen[k] != stamp) { lv->desc_seen[k] = stamp; lv->desc[n++] = k; }
  qsort(lv->desc, (size_t)n, sizeof(int), sp_int_cmp);
  return n;
}

static const char *cr_live_segment(const char *nm) {
  const char *p = strrchr(nm, ':');
  return p ? p + 1 : nm;
}

static int cr_read_is(const CrRead *r, int kind, const char *nm, const char *call, int cls) {
  return r->kind == kind && r->cls == cls && (r->name == nm || (r->name && nm && sp_streq(r->name, nm))) &&
         (r->call == call || (r->call && call && sp_streq(r->call, call)));
}
static unsigned cr_read_hash(int s, int kind, const char *nm, const char *call, int cls) {
  unsigned h = (unsigned)s * 2654435761u ^ (unsigned)kind * 40503u ^ (unsigned)cls * 2246822519u;
  if (nm) h ^= sp_strhash(nm);
  if (call) h = h * 31u + sp_strhash(call);
  return h;
}
/* Record that scope s reads (kind, nm, call, cls), once: a scope that names
   N classes or calls looked through all it had for each, N^2 for the top
   level of a program of N classes. */
static void cr_live_add(CrLive *lv, int s, int kind, const char *nm, const char *call, int cls, int persist) {
  if ((kind == CR_VALUE || kind == CR_CONST_CALL) && !nm) return;
  if (kind != CR_VALUE && !call) call = "";
  unsigned h = cr_read_hash(s, kind, nm, call, cls);
  unsigned mask = (unsigned)lv->rh_cap - 1;
  for (unsigned j = h & mask; lv->rh_cap && lv->rh_s[j] >= 0; j = (j + 1) & mask) {
    CrRead *r = &lv->reads[lv->rh_s[j]][lv->rh_i[j]];
    if (lv->rh_s[j] == s && cr_read_is(r, kind, nm, call, cls)) { r->persist |= persist; return; }
  }
  if (2 * (lv->rh_n + 1) > lv->rh_cap) {
    int cap = lv->rh_cap ? 2 * lv->rh_cap : 256;
    int *ns = sp_xmalloc(sizeof(int) * (size_t)cap), *ni = sp_xmalloc(sizeof(int) * (size_t)cap);
    for (int j = 0; j < cap; j++) ns[j] = -1;
    for (int o = 0; o < lv->rh_cap; o++) {
      if (lv->rh_s[o] < 0) continue;
      const CrRead *r = &lv->reads[lv->rh_s[o]][lv->rh_i[o]];
      unsigned j = cr_read_hash(lv->rh_s[o], r->kind, r->name, r->call, r->cls) & (unsigned)(cap - 1);
      while (ns[j] >= 0) j = (j + 1) & (unsigned)(cap - 1);
      ns[j] = lv->rh_s[o]; ni[j] = lv->rh_i[o];
    }
    free(lv->rh_s); free(lv->rh_i);
    lv->rh_s = ns; lv->rh_i = ni; lv->rh_cap = cap;
  }
  SP_VEC_ENSURE(lv->reads[s], lv->creads[s], lv->nreads[s] + 1, 8);
  unsigned j = h & (unsigned)(lv->rh_cap - 1);
  while (lv->rh_s[j] >= 0) j = (j + 1) & (unsigned)(lv->rh_cap - 1);
  lv->rh_s[j] = s; lv->rh_i[j] = lv->nreads[s]; lv->rh_n++;
  lv->reads[s][lv->nreads[s]++] = (CrRead){ nm, call, cls, kind, persist };
}

/* A send's Symbol or String names the method it calls, and `method(:m)`'s the one it
   takes */
static const char *cr_live_call_name(const NodeTable *nt, int id) {
  const char *call = nt_str(nt, id, "name"), *side = cls_side_name(call);
  if (side) return side;
  if (call && (is_send_family(call) ||
               sp_streq(call, "method") || sp_streq(call, "public_method") || sp_streq(call, "singleton_method"))) {
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    return an >= 1 ? vis_arg_name(nt, av[0]) : NULL;
  }
  return call;
}

/* The name a constant node is held under: the last segment of the class the
   load record resolves it to (a bare read of a leaf two namespaces define
   names the one the lookup finds, `Leaf` for H::Leaf), else the node's own
   name. */
static const char *cr_live_read_name(Compiler *c, int node) {
  int k = const_node_class_index(c, node);
  return k >= 0 && k < c->nclasses && c->classes[k].name ? cr_live_segment(c->classes[k].name) : nt_str(c->nt, node, "name");
}

/* Does a node write a slot that outlives the method: an instance, class or
   global variable, or a constant? */
static int cr_live_slot_write(const NodeTable *nt, int id) {
  uint32_t t = nt_kind_traits(nt_kind(nt, id));
  return (t & NTK_NONLOCAL_SLOT) != 0 && (t & NTK_ASSIGN_W) != 0;
}

/* Is the receiver at `r` a slot that outlives the method: an instance,
   class or global variable, or a constant that holds a value, not a class
   (`CACHE << x`)? */
static int cr_live_slot_read(CrLive *lv, int r) {
  const NodeTable *nt = lv->c->nt;
  NodeKind k = nt_kind(nt, r);
  if (k == NK_InstanceVariableReadNode || k == NK_ClassVariableReadNode || k == NK_GlobalVariableReadNode) return 1;
  if (!nt_is_const_ref_kind(k)) return 0;
  const char *nm = cr_live_read_name(lv->c, r);
  return nm && anh_find(&lv->seg, nm) < 0 && const_node_class_index(lv->c, r) < 0;
}

static void cr_live_collect(CrLive *lv, int s, int id, int cls, int persist);
/* On the settled types (the typed pass), does call `id`'s receiver hold no
   Class object that answers `call` (cr_recv_holds_no_answering_class) -- so
   its call reaches an instance method, never a class's singleton method of
   the name (`@proxy.config_param(..)` beside a macro of the name)? */
static int cr_live_recv_instance(CrLive *lv, int id, const char *call) {
  return lv->typed && call && call[0] && cr_recv_holds_no_answering_class(lv->c, id, call);
}
/* Does `cls`'s chain, a Class/Module reopening, or (for BasicObject's
   singleton_method_* hooks) Object/Kernel/BasicObject/top-level define
   hook `hook`? */
static int cr_live_hook_defined(Compiler *c, int cls, const char *hook) {
  if (call_target(c, -1, cls, hook, CT_CMETHOD, NULL) >= 0 || class_reopen_cmethod(c, -1, -1, hook) >= 0) return 1;
  if (!is_basic_object_hook_name(hook)) return 0;
  if (call_target(c, -1, -1, hook, CT_TOP, NULL) >= 0) return 1;
  if (c->toplevel_class >= 0 && call_target(c, -1, c->toplevel_class, hook, 0, NULL) >= 0) return 1;
  static const int roots[] = { CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT };
  for (int i = 0; i < 3; i++) {
    int rc = comp_core_class(c, roots[i]);
    if (rc >= 0 && call_target(c, -1, rc, hook, 0, NULL) >= 0) return 1;
  }
  return 0;
}
/* Is call `id` (with resolved name `call`, on self inside class `cls`'s body)
   a pure builtin class-body declaration -- visibility, class-method or
   constant visibility, attr*, alias_method, undef_method or remove_method --
   that runs no program code and whose receiver does not escape through its
   return value? Skipping CR_SELF_CALL/CR_BODY_CALL keeps `cls`'s class side
   held so an ancestor's `new` does not open unreferenced subclasses. */
static int cr_live_pure_class_decl(Compiler *c, int id, int cls, const char *call) {
  const char *own = nt_str(c->nt, id, "name");
  if (!call || !own || own != call) return 0;
  if (!(visibility_of_name(call) || class_method_vis_of_name(call) || is_const_visibility_name(call) ||
        is_attr_name(call) || is_alias_method_name(call) || is_undef_method_name(call) ||
        is_remove_method_name(call)))
    return 0;
  if ((is_class_self_answer(call) || is_const_visibility_name(call)) &&
      an_def_value_used(c->nt, comp_parent_map(c), id))
    return 0;
  if (call_target(c, -1, cls, call, CT_CMETHOD, NULL) >= 0 || class_reopen_cmethod(c, -1, -1, call) >= 0) return 0;
  const char *hook[2];
  for (int sg = 0; sg < 2; sg++)
    for (int i = definition_form_hooks(call, sg, hook) - 1; i >= 0; i--)
      if (cr_live_hook_defined(c, cls, hook[i])) return 0;
  return 1;
}
/* The event of a call whose name is `call` (the code at `id`, a CallNode, in
   scope s with self the class `cls` or -1): on a class constant, on self, or
   on a value the program may hold a class in. Answers the receiver node a
   constant names (the caller does not collect it again), else -1. */
static int cr_live_call_event(CrLive *lv, int s, int id, const char *call, int cls, int persist) {
  Compiler *c = lv->c;
  const NodeTable *nt = c->nt;
  int skip = -1;
  int r = nt_ref(nt, id, "receiver");
  NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_ProgramNode;
  const Scope *sc = &c->scopes[s];
  if (nt_is_const_ref_kind(rk)) {
    /* a `new` the call plan answers with the builtin constructor (one
       that runs before the class's own `def self.new` is made) builds
       an instance: the call names the class as a value */
    int nc = call && is_new_name(call) ? const_node_class_index(c, r) : -1;
    if (nc >= 0 && !c->classes[nc].is_struct && comp_cmethod_in_chain(c, nc, "new", NULL) >= 0 && cplan_user_new(c, id, nc) < 0) call = "";
    cr_live_add(lv, s, CR_CONST_CALL, cr_live_read_name(c, r), call, -1, persist);
    /* (a constant that holds a value, no class it names: the classes it may
       hold are those the program names, as a call on a variable's) */
    if (cr_live_slot_read(lv, r) && !cr_live_recv_instance(lv, id, call)) cr_live_add(lv, s, CR_DYN_CALL, NULL, call, -1, 0);
    int p = rk == NK_ConstantPathNode ? nt_ref(nt, r, "parent") : -1;
    if (p >= 0 && !nt_is_const_ref_kind(nt_kind(nt, p)))
      cr_live_collect(lv, s, p, cls, persist);
    skip = r;
  }
  else if ((r < 0 || rk == NK_SelfNode) && cls >= 0 && cr_live_pure_class_decl(c, id, cls, call))
    ;
  else if (rk == NK_SelfNode && cls >= 0 && !nt_pass_flag(nt, r, NT_PF_SCLASS_VALUE)) {
    /* (a `new` the plan answers with the builtin constructor, as on the constant) */
    if (call && is_new_name(call) && !c->classes[cls].is_struct && comp_cmethod_in_chain(c, cls, "new", NULL) >= 0 &&
        cplan_user_new(c, id, cls) < 0) call = "";
    cr_live_add(lv, s, CR_BODY_CALL, NULL, call, cls, persist);
  }
  else if ((r < 0 || rk == NK_SelfNode) && cls >= 0)
    cr_live_add(lv, s, CR_SELF_CALL, NULL, call, cls, 0);
  else if ((r < 0 || rk == NK_SelfNode) && sc->is_cmethod && sc->class_id >= 0)
    cr_live_add(lv, s, CR_SELF_CALL, NULL, call, sc->class_id, 0);
  else if (rk == NK_CallNode && !sc->is_cmethod && sc->class_id >= 0 && nt_name_is(nt, r, SYM_CLASS) &&
           nt_ref(nt, r, "receiver") >= 0 && nt_kind(nt, nt_ref(nt, r, "receiver")) == NK_SelfNode &&
           !comp_own_class_method_below(c, r, sc->class_id))   /* (a `class` of its own may answer any class) */
    cr_live_add(lv, s, CR_SELF_CALL, NULL, call, sc->class_id, 0);
  else if ((r >= 0 || s == 0 || cplan_root_scope(c, s)) && !cr_live_recv_instance(lv, id, call)) {
    cr_live_add(lv, s, nt_int(nt, id, "dyn_arm", 0) > 0 || nt_int(nt, id, "dyn_of", -1) >= 0 || (lv->typed && cr_recv_unknown(c, id)) ? CR_ARM_CALL : CR_DYN_CALL, NULL, call, -1, 0);
    /* (`k.instance_method(:m)` on a value: each class with an instance method m may be the one it captures from,
       whose instance side opens as `K.instance_method(:m)` opens K's) */
    const char *sym = r >= 0 && is_instance_method_name(call) ? method_sym_arg(c, id) : NULL;
    for (int t = 1; sym && t < c->nscopes; t++) {
      const Scope *ts = &c->scopes[t];
      if (!ts->is_cmethod && ts->class_id >= 0 && ts->name && sp_streq(ts->name, sym))
        cr_live_add(lv, s, CR_BODY_CALL, NULL, "", ts->class_id, persist);
    }
  }
  return skip;
}

/* The classes the code at `id` names in scope s, and the calls it makes that
   can reach a singleton method, not entering a nested def. `cls` is the
   class whose body the code is in, where self is that class, or -1.
   `persist`: the code's value goes into a slot that outlives the method (a
   write of one, or an argument of a call on one: `@list << K.new`). */
static void cr_live_collect(CrLive *lv, int s, int id, int cls, int persist) {
  Compiler *c = lv->c;
  const NodeTable *nt = c->nt;
  if (id < 0 || an_dead_init_node(id)) return;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode) return;
  if (nt_is_const_ref_kind(k)) {
    cr_live_add(lv, s, CR_VALUE, cr_live_read_name(c, id), NULL, -1, persist);
    int p = k == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
    if (p >= 0 && !nt_is_const_ref_kind(nt_kind(nt, p)))
      cr_live_collect(lv, s, p, cls, persist);
    return;
  }
  /* a definition's body (a header's, a class or module builder's block) runs
     with self the class or module it defines */
  if (class_def_opens_frame(nt, id)) {
    int cp = class_def_path(nt, id);
    int ck = cp >= 0 ? const_node_class_index(c, cp) : -1;
    if (ck < 0) ck = comp_class_of_def(c, id);
    cr_live_collect(lv, s, class_def_body(nt, id), ck, 0);
    return;
  }
  int skip = -1;
  if (cr_live_slot_write(nt, id)) persist = 1;
  if (k == NK_CallNode) {
    /* a send's Symbol names the method it calls, and a `send` of the
       program's own (a class's `def self.send`) answers the call: the call's
       own name runs too */
    const char *call = cr_live_call_name(nt, id), *own = nt_str(nt, id, "name");
    skip = cr_live_call_event(lv, s, id, call, cls, persist);
    if (own && call != own) cr_live_call_event(lv, s, id, own, cls, persist);
    /* a Class.new / Module.new the plan answers names its site class as a value,
       as the constant read of a site evaluated once does (cplan_class_new) */
    int site;
    if (cplan_class_new(c, id, &site) != CNEW_NONE)
      cr_live_add(lv, s, CR_VALUE, cr_live_segment(c->classes[site].name), NULL, -1, persist);
  }
  /* a call on a slot hands its arguments to it: their reads persist, the
     receiver's as it was */
  int recv = k == NK_CallNode ? nt_ref(nt, id, "receiver") : -1;
  int arg_persist = persist || (recv >= 0 && cr_live_slot_read(lv, recv));
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++) { int ch = nt_ref_at(nt, id, i); if (ch != skip) cr_live_collect(lv, s, ch, cls, ch == recv ? persist : arg_persist); }
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) { int nn = 0; const int *ids = nt_arr_at(nt, id, i, &nn); for (int j = 0; j < nn; j++) cr_live_collect(lv, s, ids[j], cls, arg_persist); }
}

/* Does the code at `id`, run with self a class, build an instance of it or
   hand `self` out? `new` or `allocate` on self, `super` in a `new` or
   `allocate` of its own, or in an `exception` of its own (Exception's
   builds as `new` does, desugar_exception_super_new), or self as a value.
   Not entering a nested def or class. */
/* Builtin class/module declarations whose return value is `self`: they only
   escape `self` as a value when their return value is actually read
   (an_def_value_used), so bare statements like `include M` or
   `private_constant :X` keep an unreferenced class/module held. */
static int cr_live_self_returning_decl(const char *nm) {
  return nm && (is_class_self_answer(nm) || is_const_visibility_name(nm) ||
                sp_streq(nm, "set_temporary_name"));
}

static int cr_live_builtin_escapes(const char *nm) {
  return nm && (is_self_copy(nm) || is_tap_alias(nm) || is_singleton_class_name(nm) ||
                is_class_relatives_query(nm) || is_object_receiver_handoff(nm) ||
                is_method_object_maker(nm));
}

static int cr_live_builds(Compiler *c, int id, const char *mname) {
  const NodeTable *nt = c->nt;
  if (id < 0) return 0;
  NodeKind nk = nt_kind(nt, id);
  if (nt_is_class_mod_def_kind(nk)) return 0;
  if (nk == NK_SelfNode) return 1;
  if ((nt_is_super_kind(nk)) && mname &&
      (sp_streq(mname, "new") || sp_streq(mname, "allocate") || sp_streq(mname, "exception") ||
       cr_live_builtin_escapes(mname) || cr_live_self_returning_decl(mname))) return 1;
  int skip = -1;
  if (nk == NK_SingletonClassNode) skip = nt_ref(nt, id, "expression");
  if (nk == NK_CallNode) {
    int r = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
      if (nm && (sp_streq(nm, "new") || sp_streq(nm, "allocate") || cr_live_builtin_escapes(nm) ||
                 (cr_live_self_returning_decl(nm) && an_def_value_used(nt, comp_parent_map(c), id))))
        return 1;
      skip = r;
    }
  }
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++) { int ch = nt_ref_at(nt, id, i); if (ch != skip && cr_live_builds(c, ch, mname)) return 1; }
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) { int nn = 0; const int *ids = nt_arr_at(nt, id, i, &nn); for (int j = 0; j < nn; j++) if (cr_live_builds(c, ids[j], mname)) return 1; }
  return 0;
}

/* Does class k's body, as the program loads, hand `self` out? Not entering
   a def or a nested class; `class << self` and a call on self keep it. */
static int cr_live_body_escapes(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0) return 0;
  NodeKind nk = nt_kind(nt, id);
  if (nt_is_class_mod_def_kind(nk)) return 0;
  if (nk == NK_SelfNode) return 1;
  int skip = -1;
  if (nk == NK_SingletonClassNode) skip = nt_ref(nt, id, "expression");
  if (nk == NK_CallNode) {
    int r = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if ((r < 0 || nt_kind(nt, r) == NK_SelfNode) &&
        (cr_live_builtin_escapes(nm) ||
         (cr_live_self_returning_decl(nm) && an_def_value_used(nt, comp_parent_map(c), id))))
      return 1;
    if (r >= 0 && nt_kind(nt, r) == NK_SelfNode) skip = r;
  }
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++) { int ch = nt_ref_at(nt, id, i); if (ch != skip && cr_live_body_escapes(c, ch)) return 1; }
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) { int nn = 0; const int *ids = nt_arr_at(nt, id, i, &nn); for (int j = 0; j < nn; j++) if (cr_live_body_escapes(c, ids[j])) return 1; }
  return 0;
}

static int cr_live_admitted(CrLive *lv, int k, const char *nm) {
  char key[512];
  snprintf(key, sizeof key, "%d:%s", k, nm);
  return anh_has(lv->adm, key) || (!lv->held_v[k] && anh_has(lv->dyn, nm));
}

/* Reach scope t, or hold it for its class: a singleton method until a call
   that can run it (bound: a call resolved to it, once its class is named),
   an instance method until an instance can exist */
/* What the mark being taken is: a call's, a miscall's ("\x09<scope>", or
   "\x04<count>m <name>" for a scope that cannot take the count), a guess
   ("\x02<name>", "\x0b<scope>"), or none, a held scope let through */
enum { CR_BY_CALL, CR_BY_MISCALL, CR_BY_SEND, CR_BY_RETRY };
static int g_cr_by;
/* Has scope t nothing more to gain from the mark being taken? One reached only
   by a miscall still has to hear of a call that can run it. */
static int cr_reach_settled(const Compiler *c, int t) {
  const Scope *sc = &c->scopes[t];
  return sc->reachable && (g_cr_by == CR_BY_MISCALL || sc->reach_called || (g_cr_by == CR_BY_SEND && sc->reach_sent));
}
/* Is each mark held scope t has had a miscall? (every call that can run it
   leaves a mark of its own, held or not, or it is reached with the scope that
   runs it) */
static int cr_held_miscalled(const CrLive *lv, int t) {
  const Scope *sc = &lv->c->scopes[t];
  return sc->reach_miscalled && !sc->reach_called && !sc->reach_sent && !lv->by_name[t];
}
static void cr_live_reach_as(CrLive *lv, int t, int bound) {
  Compiler *c = lv->c;
  Scope *sc = &c->scopes[t];
  /* (asked at the mark, held or not: a held scope let through later by
     another way than its miscalls counts as called, which only keeps its
     refusals) */
  int first_call = g_cr_by != CR_BY_MISCALL && !sc->reach_called && !sc->reach_sent;
  if (g_cr_by == CR_BY_MISCALL) sc->reach_miscalled = 1;
  else if (g_cr_by == CR_BY_SEND) sc->reach_sent = 1;
  else if (g_cr_by == CR_BY_RETRY) { if (!sc->reach_sent && !lv->by_name[t]) sc->reach_called = 1; }
  /* (a mark by name does not tell which calls made it, and one may reach
     a class's singleton method only where the class is a value:
     cr_live_settle_sent asks once every call is known) */
  else if (!bound && sc->is_cmethod && sc->name && sc->class_id >= 0 && sc->class_id < c->nclasses)
    lv->by_name[t] = 1;
  else sc->reach_called = 1;
  if (sc->reachable) {
    /* (the companion below, reached with it by a miscall, runs from now on) */
    int m = first_call && sc->reach_miscalled && sc->is_cmethod ? dsm_memo_companion(c, t) : -1;
    if (m >= 0 && cplan_dsm_memo(c, c->scopes[m].def_node)) cr_live_reach_as(lv, m, 1);
    return;
  }
  int k = sc->class_id;
  if (k >= 0 && k < c->nclasses && lv->pend_c[k] != -2) {
    /* a copy the compiler made of a singleton method (an inherited or
       included copy `__inc 0 m`, a proc form `m#pf`) runs for the calls the
       compiler routes to it: it waits only for its class to be named */
    const char *nm = sc->name ? sc->name : "";
    if (sc->is_cmethod && (strchr(nm, ' ') || strchr(nm, '#'))) bound = 1;
    int hold;
    if (!sc->is_cmethod) hold = lv->held_i[k];
    else if (sc->is_module_function && !lv->held_v[k]) hold = 0;
    else if (bound) hold = lv->held_c[k];
    else hold = !cr_live_admitted(lv, k, nm);
    if (hold) {
      if (!lv->pend_mark[t]) {
        int *head = sc->is_cmethod ? &lv->pend_c[k] : &lv->pend_i[k];
        lv->pend_next[t] = *head; *head = t;
      }
      if (lv->pend_mark[t] < 1 + bound) lv->pend_mark[t] = (unsigned char)(1 + bound);
      return;
    }
  }
  sc->reachable = 1; comp_touch_scope(sc->idx);
  lv->queue[(*lv->qtail)++] = t;
  /* (the method a define_singleton_method in it makes that replaces it, which it runs from its start once its class
     has run that call, cplan_dsm_memo: no call names it) */
  int m = sc->is_cmethod ? dsm_memo_companion(c, t) : -1;
  if (m >= 0 && cplan_dsm_memo(c, c->scopes[m].def_node)) cr_live_reach_as(lv, m, 1);
  /* (a method of an object's singleton class runs its parent's of the name until the statement that made it has
     run, sg_delegate_scope: one no call names, a conditional include's dispatcher) */
  if (!sc->is_cmethod && sc->name && k >= 0 && k < c->nclasses && c->classes[k].is_singleton_of &&
      !c->classes[k].is_value_type && c->classes[k].parent >= 0) {
    int pm = an_own_behind(c, sc);
    if (pm < 0) pm = call_target(c, -1, c->classes[k].parent, sc->name, CT_METHODS | CT_SHARED, NULL);
    if (pm < 0) pm = an_enum_stream_behind(c, sc);
    if (pm < 0) pm = an_mixin_behind(c, sc);
    if (pm >= 0 && pm < c->nscopes && pm != t) cr_live_reach_as(lv, pm, 1);
  }
}
static void cr_live_reach(CrLive *lv, int t) { cr_live_reach_as(lv, t, 0); }

/* Mark nm, alias i of class ci's counterpart (its new name when new is 1),
   where the alias, not the name, decides: a singleton alias's is ci's own
   class method of the name, not every class's, and a new name no method
   has (named is 0) and no other alias of ci names has nothing to carry on.
   Answers 0 when nm goes by name (an instance alias's target, an inherited
   or aliased one). */
static int cr_alias_mark_own(CrLive *lv, const ClassInfo *cls, int ci, int i, const char *nm, int new, int named) {
  Compiler *c = lv->c;
  if (!nm) return 0;
  if (cls->alias_sg && cls->alias_sg[i]) {
    int t = call_target(c, -1, ci, nm, CT_CMETHOD | CT_OWN, NULL);
    if (t >= 0) { cr_live_reach(lv, t); return 1; }
  }
  if (!new || named) return 0;
  for (int j = 0; j < cls->naliases; j++)
    if (j != i && cls->alias_old[j] && sp_streq(cls->alias_old[j], nm)) return 0;
  return 1;
}

/* Retry each scope held on a side; the ones still held stay listed */
static void cr_live_retry(CrLive *lv, int *head) {
  int t = *head;
  if (t < 0) return;   /* (-2, a class that holds nothing back, stays so) */
  *head = -1;
  for (int nx; t >= 0; t = nx) {
    nx = lv->pend_next[t];
    int bound = lv->pend_mark[t] == 2;
    lv->pend_mark[t] = 0;
    int by = g_cr_by;
    g_cr_by = cr_held_miscalled(lv, t) ? CR_BY_MISCALL : CR_BY_RETRY;
    cr_live_reach_as(lv, t, bound);
    g_cr_by = by;
  }
}

static void cr_live_instance(CrLive *lv, int k);

/* The type fixpoint reads a method whether or not it is reached: a slot an
   unreached method writes (`@enums ||= Enums.new` in a method nothing calls)
   carries its class to the code that reads the slot, which then calls the
   class's methods. So a method of an open owner -- top-level, a module, a
   class not gated, or a gated one once the side it sits on opens -- opens
   the instance side of each class it builds or reads as a value into such a
   slot, reached or not. Class k's methods on one side (cmethod 1, instance 0), or the
   ungated owners' (k -1). */
static void cr_live_weak(CrLive *lv, int k, int cmethod) {
  Compiler *c = lv->c;
  for (int s = k >= 0 ? lv->cls_first[k] : 0; s >= 0 && s < c->nscopes; s = k >= 0 ? lv->cls_next[s] : s + 1) {
    const Scope *sc = &c->scopes[s];
    if (lv->weak_done[s]) continue;
    if (k >= 0 ? (sc->is_cmethod != cmethod) : (sc->class_id >= 0 && lv->pend_c[sc->class_id] != -2)) continue;
    lv->weak_done[s] = 1;
    for (int i = 0; i < lv->nreads[s] && !lv->all; i++) {
      const CrRead *r = &lv->reads[s][i];
      if (r->kind == CR_BODY_CALL && r->persist) {
        int d = r->cls;
        if ((!r->call[0] || comp_cmethod_in_chain(c, d, r->call, NULL) < 0) && (lv->held_i[d] || lv->held_v[d])) cr_live_instance(lv, d);
        continue;
      }
      if ((r->kind != CR_VALUE && r->kind != CR_CONST_CALL) || !r->persist) continue;
      int j = anh_find(&lv->seg, r->name);
      for (int d = j >= 0 ? lv->seg_first[j] : -1; d >= 0; d = lv->seg_next[d])
        if (r->kind == CR_VALUE || !r->call[0] || comp_cmethod_in_chain(c, d, r->call, NULL) < 0)
          if (lv->held_i[d] || lv->held_v[d]) cr_live_instance(lv, d);
    }
  }
}

/* Class k is named: its class side opens, with its ancestors' */
static void cr_live_class(CrLive *lv, int k) {
  Compiler *c = lv->c;
  int k0 = k, builds = 0;
  for (int h = 0; k >= 0 && k < c->nclasses && h <= c->nclasses; k = c->classes[k].parent, h++) {
    builds |= lv->builds[k];
    if (!lv->held_c[k]) continue;
    lv->held_c[k] = 0;
    cr_live_retry(lv, &lv->pend_c[k]);
    cr_live_weak(lv, k, 1);
  }
  /* an ancestor's singleton method a subclass receives builds the subclass */
  if (builds && lv->held_i[k0]) cr_live_instance(lv, k0);
}

/* Class or module k can be held as a runtime value (and its superclasses via
   `k.superclass`): dynamic calls on unknown receivers can reach its singleton
   methods. */
static void cr_live_value(CrLive *lv, int k) {
  Compiler *c = lv->c;
  cr_live_class(lv, k);
  for (int h = 0; k >= 0 && k < c->nclasses && h <= c->nclasses; k = c->classes[k].parent, h++) {
    if (!lv->held_v[k]) continue;
    lv->held_v[k] = 0;
    cr_live_retry(lv, &lv->pend_c[k]);
  }
}

/* A call of nm on class k: k is named, and k's singleton method nm, or the
   one it inherits, can run */
static void cr_live_call(CrLive *lv, int k, const char *nm) {
  Compiler *c = lv->c;
  cr_live_class(lv, k);
  int mi = nm && nm[0] ? cplan_table_method(c, k, nm, CT_CMETHOD) : -1;
  const char *tn = mi >= 0 && c->scopes[mi].name && !sp_streq(c->scopes[mi].name, nm) ? c->scopes[mi].name : NULL;
  for (int h = 0; k >= 0 && k < c->nclasses && h <= c->nclasses; k = c->classes[k].parent, h++) {
    char key[512];
    snprintf(key, sizeof key, "%d:%s", k, nm);
    if (!anh_has(lv->adm, key)) {
      anh_add(lv->adm, sp_xstrdup(key));   /* the table keeps the pointer */
      cr_live_retry(lv, &lv->pend_c[k]);
    }
    if (tn) {
      snprintf(key, sizeof key, "%d:%s", k, tn);
      if (!anh_has(lv->adm, key)) {
        anh_add(lv->adm, sp_xstrdup(key));
        cr_live_retry(lv, &lv->pend_c[k]);
      }
    }
  }
}

/* An instance of class k can exist: its instance side opens, with its
   ancestors' and its class side */
static void cr_live_instance(CrLive *lv, int k) {
  Compiler *c = lv->c;
  int k0 = k, top = -1;
  for (int h = 0; k >= 0 && k < c->nclasses && h <= c->nclasses; k = c->classes[k].parent, h++)
    if (lv->held_i[k]) { lv->held_i[k] = 0; lv->open_next[k] = top; top = k; }
  cr_live_value(lv, k0);
  for (k = top; k >= 0; k = lv->open_next[k]) { cr_live_retry(lv, &lv->pend_i[k]); cr_live_weak(lv, k, 0); }
}

static void cr_live_all(CrLive *lv) {
  if (lv->all) return;
  lv->all = 1;
  for (int k = 0; k < lv->c->nclasses; k++) {
    cr_live_instance(lv, k);
    lv->pend_c[k] = -2;   /* every singleton method is reached as before */
  }
  for (int t = 0; t < lv->c->nscopes; t++)
    if (lv->pend_mark[t]) {
      int by = g_cr_by;
      if (cr_held_miscalled(lv, t)) g_cr_by = CR_BY_MISCALL;
      lv->pend_mark[t] = 0;
      cr_live_reach_as(lv, t, 1);
      g_cr_by = by;
    }
}

/* Does a user/reopened method on Object, Kernel, BasicObject, Module,
   Class__reopen, or top-level answer `nm`? A bare/self call to one inside a
   singleton method or class/module body can hand `self` out.
   (The answer is the same for a name throughout a compute_reachable call --
   the scopes, classes and aliases it scans change only in the scope-shape
   passes, before the calls are made -- so it is memoized in lv->host_memo:
   an event per name had each scan walk every scope and class again.) */
static int cr_live_host_method(CrLive *lv, const char *nm) {
  Compiler *c = lv->c;
  if (!nm || !nm[0]) return 0;
  int ix = anh_find(&lv->host_memo, nm);
  if (ix >= 0) return lv->host_vals[ix];
  int ans = 0;
  for (int s = 1; s < c->nscopes && !ans; s++) {
    const Scope *sc = &c->scopes[s];
    if (sc->is_cmethod || !sc->name || !sp_streq(sc->name, nm)) continue;
    int k = sc->class_id;
    if (k < 0) { ans = 1; break; }
    const char *cn = c->classes[k].name;
    if (cn && (is_builtin_method_host_name(cn) || sp_streq(cn, CLASS_REOPEN_NAME))) ans = 1;
  }
  for (int k = 0; k < c->nclasses && !ans; k++) {
    const char *cn = c->classes[k].name;
    if (!cn || (!is_builtin_method_host_name(cn) && !sp_streq(cn, CLASS_REOPEN_NAME))) continue;
    const ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->naliases; i++)
      if ((!ci->alias_sg || !ci->alias_sg[i]) && ci->alias_new[i] && sp_streq(ci->alias_new[i], nm)) { ans = 1; break; }
  }
  ix = lv->host_memo.n;
  anh_add(&lv->host_memo, sp_xstrdup(nm));
  SP_VEC_ENSURE(lv->host_vals, lv->host_cap, ix + 1, 64);
  lv->host_vals[ix] = (signed char)ans;
  return ans;
}

static void cr_live_self_call_one(CrLive *lv, int d, const char *call, int im, int host_m) {
  Compiler *c = lv->c;
  if (!call[0]) { cr_live_instance(lv, d); return; }
  cr_live_call(lv, d, call);
  if (im) cr_live_instance(lv, d);
  else if (call_target(c, -1, d, call, CT_CMETHOD, NULL) < 0) {
    if (host_m || cr_live_builtin_escapes(call) || class_method_vis_of_name(call) ||
        is_const_visibility_name(call) || is_remove_method_name(call) || is_undef_method_name(call) ||
        sp_streq(call, "set_temporary_name"))
      cr_live_value(lv, d);
    if (call_target(c, -1, d, "method_missing", CT_CMETHOD, NULL) >= 0) cr_live_call(lv, d, "method_missing");
  }
}

static void cr_live_event(CrLive *lv, const CrRead *r) {
  Compiler *c = lv->c;
  if (lv->all) return;
  if (r->kind == CR_SELF_CALL) {
    /* self is the class or a subclass of it the program names */
    /* (`instance_method(:m)` on self captures an instance method the
       program may bind to any object: the instance side opens, the class's
       and each named subclass's, as `K.instance_method(:m)` opens K's) */
    int im = is_instance_method_name(r->call);
    int host_m = cr_live_host_method(lv, r->call);
    int nd = cr_live_desc(lv, r->cls);
    if (nd >= 0) {
      for (int i = 0; i < nd; i++) {
        int d = lv->desc[i];
        if (d == r->cls || !lv->held_c[d]) cr_live_self_call_one(lv, d, r->call, im, host_m);
      }
      return;
    }
    for (int d = 0; d < c->nclasses; d++)
      if (d == r->cls || (!lv->held_c[d] && cr_live_descends(c, d, r->cls)))
        cr_live_self_call_one(lv, d, r->call, im, host_m);
    return;
  }
  if (r->kind == CR_BODY_CALL) {
    /* as a call on a constant naming the class */
    if (r->call[0] && comp_cmethod_in_chain(c, r->cls, r->call, NULL) >= 0) cr_live_call(lv, r->cls, r->call);
    else cr_live_instance(lv, r->cls);
    return;
  }
  if (r->kind == CR_DYN_CALL || r->kind == CR_ARM_CALL) {
    if (!r->call[0] || anh_has(lv->dyn, r->call)) return;
    anh_add(lv->dyn, sp_xstrdup(r->call));
    for (int k = 0; k < c->nclasses; k++) if (!lv->held_v[k] && lv->pend_c[k] >= 0) cr_live_retry(lv, &lv->pend_c[k]);
    return;
  }
  if (sp_streq(r->name, "Marshal") || sp_streq(r->name, "ObjectSpace")) { cr_live_all(lv); return; }
  int i = anh_find(&lv->seg, r->name);
  if (i < 0) return;
  for (int k = lv->seg_first[i]; k >= 0; k = lv->seg_next[k]) {
    /* a singleton method of its own answers the call */
    if (r->kind == CR_CONST_CALL && r->call[0] && comp_cmethod_in_chain(c, k, r->call, NULL) >= 0) cr_live_call(lv, k, r->call);
    else cr_live_instance(lv, k);
  }
}

/* Inference reads every method, reached or not: a parameter a call
   in an unreached method binds (`Frag.matches?(Sel.new)` in a method nothing
   calls) carries its class into reached code, which then calls the class's
   methods directly. So reached code typed with an instance of a class opens
   its instance side. Not entering a nested def. */
static void cr_live_typed(CrLive *lv, int id) {
  Compiler *c = lv->c;
  const NodeTable *nt = c->nt;
  if (id < 0 || lv->all || nt_kind(nt, id) == NK_DefNode) return;
  TyKind t = comp_ntype(c, id);
  int k = ty_is_object(t) ? ty_object_class(t) : ty_is_obj_array(t) ? ty_obj_array_class(t) : -1;
  if (k >= 0 && k < c->nclasses && lv->held_i[k]) cr_live_instance(lv, k);
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++) cr_live_typed(lv, nt_ref_at(nt, id, i));
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) { int nn = 0; const int *ids = nt_arr_at(nt, id, i, &nn); for (int j = 0; j < nn; j++) cr_live_typed(lv, ids[j]); }
}

/* A reached scope: the classes it names, the calls it makes, whether it
   builds its class, and its calls that find classes by name */
static int cr_live_has_super(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0) return 0;
  NodeKind nk = nt_kind(nt, id);
  if (nk == NK_DefNode || nt_is_class_mod_def_kind(nk)) return 0;
  if (nt_is_super_kind(nk)) return 1;
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++) if (cr_live_has_super(c, nt_ref_at(nt, id, i))) return 1;
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) { int nn = 0; const int *ids = nt_arr_at(nt, id, i, &nn); for (int j = 0; j < nn; j++) if (cr_live_has_super(c, ids[j])) return 1; }
  return 0;
}

static void cr_live_super_class_escape(CrLive *lv, int d) {
  Compiler *c = lv->c;
  cr_live_value(lv, d);
  cr_live_call(lv, d, "name");
  cr_live_call(lv, d, "inspect");
  int nmi = call_target(c, -1, d, "name", CT_CMETHOD, NULL);
  if (nmi >= 0) cr_live_reach(lv, nmi);
  int imi = call_target(c, -1, d, "inspect", CT_CMETHOD, NULL);
  if (imi >= 0) cr_live_reach(lv, imi);
}

static void cr_live_scope(CrLive *lv, int s, char **calls, int ncalls, int follow_types) {
  Compiler *c = lv->c;
  if (lv->all) return;
  for (int i = 0; i < lv->nreads[s]; i++) cr_live_event(lv, &lv->reads[s][i]);
  /* Waiting for settled types (lv->typed) can bring an each block into
     reach after capture marking and yield lowering. Follow inferred
     classes on both typed passes, but filter receivers only on the last. */
  if (follow_types && s > 0) {
    cr_live_typed(lv, c->scopes[s].body);
    if (c->scopes[s].def_node >= 0) cr_live_typed(lv, nt_ref(c->nt, c->scopes[s].def_node, "parameters"));
  }
  /* a send whose name is known only at run time can reach any of them */
  /* (one that can reach no method_missing is marked "\x08<mark>", compute_reachable) */
  for (int i = 0; i < ncalls && !lv->all; i++) {
    const char *q = calls[i] && calls[i][0] == '\x08' ? calls[i] + 1 : calls[i];
    if (q && q[0] == '\x02') cr_live_event(lv, &(CrRead){ NULL, q + 1, -1, CR_ARM_CALL, 0 });
  }
  const Scope *sc = &c->scopes[s];
  int k = sc->class_id;
  if (sc->is_cmethod && k >= 0 && k < c->nclasses &&
      (cr_live_has_super(c, sc->body) ||
       (sc->def_node >= 0 && cr_live_has_super(c, nt_ref(c->nt, sc->def_node, "parameters"))))) {
    /* A super in a singleton method that reaches no superclass method raises
       NoMethodError with self as receiver and builds its message via
       self.name / self.inspect (sp_super_nomethod_text). */
    int nd = cr_live_desc(lv, k);
    if (nd >= 0) {
      for (int i = 0; i < nd; i++)
        if (lv->desc[i] == k || !lv->held_c[lv->desc[i]]) cr_live_super_class_escape(lv, lv->desc[i]);
    }
    else
      for (int d = 0; d < c->nclasses; d++)
        if ((d == k || !lv->held_c[d]) && cr_live_descends(c, d, k)) cr_live_super_class_escape(lv, d);
  }
  if (sc->is_cmethod && k >= 0 && k < c->nclasses && !lv->builds[k] &&
      (cr_live_builds(c, sc->body, sc->name) ||
       (sc->def_node >= 0 && cr_live_builds(c, nt_ref(c->nt, sc->def_node, "parameters"), sc->name)))) {
    lv->builds[k] = 1;
    /* it runs for k, or for a subclass the program names */
    int nd = cr_live_desc(lv, k);
    if (nd >= 0) {
      for (int i = 0; i < nd; i++)
        if (lv->desc[i] == k || !lv->held_c[lv->desc[i]]) cr_live_instance(lv, lv->desc[i]);
    }
    else
      for (int d = 0; d < c->nclasses; d++)
        if ((d == k || !lv->held_c[d]) && cr_live_descends(c, d, k)) cr_live_instance(lv, d);
  }
  static const char *const finders[] = {
    "const_get", "eval", "class_eval", "module_eval", "instance_eval", "constants",
    "instance_exec", "class_exec", "module_exec",
    "subclasses", "descendants", "each_object", "const_source_location", NULL };
  for (int i = 0; i < ncalls && !lv->all; i++) {
    const char *nm = calls[i];
    if (nm && nm[0] == '\x08') nm++;
    if (!nm || nm[0] == '\x01' || nm[0] == '\x09' || nm[0] == '\x0b') continue;
    if (nm[0] == '\x02' || nm[0] == '\x03' || nm[0] == '\x0c') nm++;
    else if (nm[0] == '\x04') {
      if (cr_mark_number(nm + 1, &nm) < 0) continue;
      nm += nm[0] == '\x03';
    }
    for (int f = 0; finders[f]; f++) if (sp_streq(nm, finders[f])) { cr_live_all(lv); break; }
  }
}

/* What an earlier pass opened stays open (ClassInfo.live_sides, and these
   two): the passes after the first see the settled types and can name fewer
   calls, and a class whose initialize the type fixpoint saw must not lose it
   to a later pass. */
static Compiler *g_cr_live_owner;
static ANameHash g_cr_live_dyn, g_cr_live_adm;
/* The typed pass names its dynamic calls afresh (cr_live_recv_instance
   tells an instance receiver from one that may hold a class): a name the
   untyped passes admitted on every class for a receiver they could not
   type does not hold there. What the earlier passes opened (live_sides,
   g_cr_live_adm) stays open. */
static ANameHash g_cr_live_dyn_typed;

static void cr_live_begin(CrLive *lv, Compiler *c, int *queue, int *qtail) {
  memset(lv, 0, sizeof *lv);
  lv->c = c; lv->queue = queue; lv->qtail = qtail;
  if (g_cr_live_owner != c) {
    anh_free_owned(&g_cr_live_dyn);
    anh_free_owned(&g_cr_live_adm);
    anh_free_owned(&g_cr_live_dyn_typed);
    g_cr_live_owner = c;
  }
  lv->dyn = &g_cr_live_dyn; lv->adm = &g_cr_live_adm;
  int nc = c->nclasses ? c->nclasses : 1, ns = c->nscopes ? c->nscopes : 1;
  lv->held_c = sp_xcalloc((size_t)nc, 1);
  lv->held_i = sp_xcalloc((size_t)nc, 1);
  lv->held_v = sp_xcalloc((size_t)nc, 1);
  lv->builds = sp_xcalloc((size_t)nc, 1);
  lv->kid_first = sp_xmalloc(sizeof(int) * (size_t)nc);
  lv->kid_next = sp_xmalloc(sizeof(int) * (size_t)nc);
  lv->desc = sp_xmalloc(sizeof(int) * (size_t)nc);
  lv->desc_seen = sp_xcalloc((size_t)nc, sizeof(int));
  for (int k = 0; k < c->nclasses; k++) lv->kid_first[k] = lv->kid_next[k] = -1;
  for (int k = c->nclasses - 1; k >= 0; k--) {
    int p = c->classes[k].parent;
    if (p >= 0 && p < c->nclasses && p != k) { lv->kid_next[k] = lv->kid_first[p]; lv->kid_first[p] = k; }
  }
  lv->kid_n = c->nclasses;
  lv->pend_c = sp_xmalloc(sizeof(int) * (size_t)nc);
  lv->pend_i = sp_xmalloc(sizeof(int) * (size_t)nc);
  lv->seg_next = sp_xmalloc(sizeof(int) * (size_t)nc);
  lv->pend_next = sp_xmalloc(sizeof(int) * (size_t)ns);
  lv->pend_mark = sp_xcalloc((size_t)ns, 1);
  lv->by_name = sp_xcalloc((size_t)ns, 1);
  lv->reads = sp_xcalloc((size_t)ns, sizeof(CrRead *));
  lv->nreads = sp_xcalloc((size_t)ns, sizeof(int));
  lv->creads = sp_xcalloc((size_t)ns, sizeof(int));
  lv->open_next = sp_xmalloc(sizeof(int) * (size_t)nc);
  lv->cls_first = sp_xmalloc(sizeof(int) * (size_t)nc);
  lv->cls_next = sp_xmalloc(sizeof(int) * (size_t)ns);
  lv->weak_done = sp_xcalloc((size_t)ns, 1);
  for (int k = 0; k < c->nclasses; k++) lv->pend_c[k] = lv->pend_i[k] = lv->seg_next[k] = lv->cls_first[k] = -1;
  for (int s = c->nscopes - 1; s >= 0; s--) {
    int k = c->scopes[s].class_id;
    lv->cls_next[s] = -1;
    if (k >= 0 && k < c->nclasses) { lv->cls_next[s] = lv->cls_first[k]; lv->cls_first[k] = s; }
  }
  int all = 0;
  /* a C extension makes classes by name (rb_path2class, rb_const_get) */
  if (c->n_cext_extensions) all = 1;
  /* A hook is handed classes the program does not name there: a module's
     self.included / extended / prepended each class that mixes the module in
     (opened below, as a class whose body hands self out is), a const_missing
     what a constant read names. One that only raises, or a const_missing that
     hands its name to const_get, reaches nothing (cr_hook_inert); any other --
     an instance method of a module extended elsewhere (Concern#included), a
     const_missing that computes -- opens every class, as before. */
  int *hook_mods = NULL, nhook = 0, chook = 0;
  for (int s = 0; s < c->nscopes && !all; s++) {
    const Scope *sc = &c->scopes[s];
    const char *nm = sc->name;
    if (!nm || sc->def_node < 0 || nt_int(c->nt, sc->def_node, "node_bi", 0)) continue;
    int mixin = sp_streq(nm, "included") || sp_streq(nm, "extended") || sp_streq(nm, "prepended");
    if (!mixin && !sp_streq(nm, "const_missing")) continue;
    if (cr_hook_inert(c, s)) continue;
    if (!mixin || !sc->is_cmethod || sc->class_id < 0 || sc->class_id >= c->nclasses) { all = 1; break; }
    SP_VEC_ENSURE(hook_mods, chook, nhook + 1, 8);
    hook_mods[nhook++] = sc->class_id;
  }
  for (int k = 0; k < c->nclasses; k++) {
    /* an ungated class reaches each method by name, as before */
    if (all || !cr_live_gated(c, k)) { lv->pend_c[k] = -2; continue; }
    lv->held_c[k] = !(c->classes[k].live_sides & 1);
    lv->held_i[k] = !(c->classes[k].live_sides & 2);
    lv->held_v[k] = !(c->classes[k].live_sides & 4);
    const char *sg = cr_live_segment(c->classes[k].name);
    int i = anh_find(&lv->seg, sg);
    if (i < 0) {
      int old_cap = lv->seg.cap;
      anh_add(&lv->seg, sg); i = lv->seg.n - 1;
      if (lv->seg.cap != old_cap)
        lv->seg_first = sp_xrealloc(lv->seg_first, sizeof(int) * (size_t)lv->seg.cap);
      lv->seg_first[i] = -1;
    }
    lv->seg_next[k] = lv->seg_first[i]; lv->seg_first[i] = k;
  }
  if (all) { free(hook_mods); lv->all = 1; return; }
  /* an inherited hook is handed each subclass as it is defined, a body that
     hands self out does so as the program loads, and an --ext-entry is
     called from C */
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (sc->name && sc->is_cmethod && sp_streq(sc->name, "inherited") && sc->class_id >= 0)
      for (int k = 0; k < c->nclasses; k++)
        if (k != sc->class_id && cr_live_descends(c, k, sc->class_id) && lv->pend_c[k] != -2) {
          lv->held_c[k] = lv->held_i[k] = lv->held_v[k] = 0; lv->pend_c[k] = -2;
        }
    if ((sc->is_ext_entry || sc->is_ext_method) && sc->class_id >= 0 && lv->pend_c[sc->class_id] != -2) {
      lv->held_c[sc->class_id] = lv->held_i[sc->class_id] = lv->held_v[sc->class_id] = 0; lv->pend_c[sc->class_id] = -2;
    }
  }
  for (int id = 0; id < c->nt->count; id++) {
    if (!class_def_opens_frame(c->nt, id)) continue;
    const char *cn = class_def_key(c, id);
    int i = cn ? anh_find(&lv->seg, cn) : -1;
    if (i < 0 || !cr_live_body_escapes(c, class_def_body(c->nt, id))) continue;
    for (int k = lv->seg_first[i]; k >= 0; k = lv->seg_next[k]) { lv->held_c[k] = lv->held_i[k] = lv->held_v[k] = 0; lv->pend_c[k] = -2; }
  }
  /* (the classes a hook's module is mixed into: included, prepended, or extended by; and the
     module itself, whose singleton holds what the hook's base.class_eval defines) */
  for (int h = 0; h < nhook; h++) {
    int m = hook_mods[h];
    if (lv->pend_c[m] != -2) { lv->held_c[m] = lv->held_i[m] = lv->held_v[m] = 0; lv->pend_c[m] = -2; }
    for (int k = 0; k < c->nclasses; k++) {
      if (lv->pend_c[k] == -2) continue;
      int hit = k != m && comp_mixes_in(c, k, m, 1);
      for (int e = 0; !hit && e < c->classes[k].nextended_mods; e++) hit = comp_mixes_in(c, c->classes[k].extended_mods[e], m, 1);
      if (hit) { lv->held_c[k] = lv->held_i[k] = lv->held_v[k] = 0; lv->pend_c[k] = -2; }
    }
  }
  free(hook_mods);
  /* a class open from the start opens its ancestors */
  for (int k = 0; k < c->nclasses; k++) {
    if (lv->pend_c[k] != -2) continue;
    for (int p = c->classes[k].parent, h = 0; p >= 0 && h <= c->nclasses; p = c->classes[p].parent, h++) {
      lv->held_c[p] = lv->held_i[p] = lv->held_v[p] = 0; lv->pend_c[p] = -2;
    }
  }
}

/* Once every scope's reads are collected: the open owners' unreached
   methods (cr_live_weak), and the classes an earlier pass or the start
   left open */
static void cr_live_start(CrLive *lv) {
  Compiler *c = lv->c;
  if (lv->all) return;
  cr_live_weak(lv, -1, 0);
  for (int k = 0; k < c->nclasses && !lv->all; k++) {
    if (lv->pend_c[k] == -2) continue;
    if (!lv->held_c[k]) cr_live_weak(lv, k, 1);
    if (!lv->held_i[k]) cr_live_weak(lv, k, 0);
  }
}

/* The singleton methods calls name (by_name): called where a call reached
   code makes can reach the class, else reached by guesses alone
   (CR_ARM_CALL). The names: a call on a value that may hold a class, or
   ("\x01<name>") one on self, which counts for a class open from the start;
   for any other cr_live_call admitted the class it is made on. */
static void cr_live_settle_sent(CrLive *lv) {
  Compiler *c = lv->c;
  ANameHash names; memset(&names, 0, sizeof names);
  for (int s = 0; s < c->nscopes; s++)
    for (int i = 0; c->scopes[s].reachable && i < lv->nreads[s]; i++) {
      const CrRead *r = &lv->reads[s][i];
      int self = r->kind == CR_SELF_CALL || r->kind == CR_BODY_CALL;
      if ((r->kind != CR_DYN_CALL && !self) || !r->call || !r->call[0]) continue;
      SP_NAME(kb);
      const char *key = self ? sp_namef(&kb, "\x01%s", r->call) : r->call;
      if (!anh_has(&names, key)) anh_add(&names, sp_xstrdup(key));
    }
  for (int t = 0; t < c->nscopes; t++) {
    Scope *sc = &c->scopes[t];
    if (!lv->by_name[t] || !sc->reachable || sc->reach_called) continue;
    int k = sc->class_id, open = lv->all || lv->pend_c[k] == -2;
    char key[512];
    snprintf(key, sizeof key, "%d:%s", k, sc->name);
    int called = anh_has(lv->adm, key) || ((open || !lv->held_v[k]) && anh_has(&names, sc->name));
    if (!called && open) {
      snprintf(key, sizeof key, "\x01%s", sc->name);
      called = anh_has(&names, key);
    }
    if (called) sc->reach_called = 1;
    else sc->reach_sent = 1;
  }
  anh_free_owned(&names);
}

/* Record what stayed held, and free the state */
static void cr_live_end(CrLive *lv) {
  Compiler *c = lv->c;
  cr_live_settle_sent(lv);
  for (int k = 0; k < c->nclasses; k++) {
    int is_cls = class_def_is_class(c->nt, c->classes[k].def_node);
    int u = is_cls && !lv->all && lv->held_c[k] && lv->held_i[k];
    int ni = is_cls && !lv->all && lv->held_i[k];
    int nv = !lv->all && lv->held_v[k];
    int sides = c->classes[k].live_sides | (lv->all || !lv->held_c[k] ? 1 : 0) |
                (lv->all || !lv->held_i[k] ? 2 : 0) | (lv->all || !lv->held_v[k] ? 4 : 0);
    if (c->classes[k].unreferenced != u || c->classes[k].no_instance != ni ||
        c->classes[k].no_class_value != nv || c->classes[k].live_sides != sides) {
      if (c->classes[k].unreferenced != u) c->cls_pool_gen++;   /* (cls_set_member_ancestors and exc_writers_of read it) */
      c->classes[k].unreferenced = u; c->classes[k].no_instance = ni;
      c->classes[k].no_class_value = nv; c->classes[k].live_sides = sides;
      comp_touch_class(c->classes[k].idx);
    }
  }
  for (int s = 0; s < c->nscopes; s++) free(lv->reads[s]);
  free(lv->reads); free(lv->nreads); free(lv->creads); free(lv->rh_s); free(lv->rh_i);
  free(lv->held_c); free(lv->held_i); free(lv->held_v); free(lv->builds);
  free(lv->pend_c); free(lv->pend_i); free(lv->pend_next); free(lv->pend_mark); free(lv->by_name);
  free(lv->open_next); free(lv->cls_first); free(lv->cls_next); free(lv->weak_done);
  free(lv->seg_first); free(lv->seg_next); anh_free(&lv->seg);
  free(lv->kid_first); free(lv->kid_next); free(lv->desc); free(lv->desc_seen);
  anh_free_owned(&lv->host_memo); free(lv->host_vals);
}

/* The scopes of a name, from `first` along `link`, that can take `argc`
   positional arguments: a call by name with a count the call shows
   ("\x04<count> <name>", compute_reachable). With all, the others too: as
   only miscalled where the count raises before the body runs (cr_miscalls) */
static void cr_reach_counted(CrLive *lv, int first, const int *link, int argc, int on_instance, int all) {
  for (int t = first; t >= 0; t = link[t]) {
    if (all && !on_instance ? lv->c->scopes[t].replaced : !cr_name_reaches(lv->c, t, on_instance)) continue;
    if (!all && !cplan_def_takes_argc(lv->c, t, argc)) continue;
    if (all && cr_miscalls(lv->c, t, argc)) g_cr_by = CR_BY_MISCALL;
    if (!cr_reach_settled(lv->c, t)) cr_live_reach(lv, t);
    g_cr_by = CR_BY_CALL;
  }
}

/* Whether a class or module anywhere extends module `mod`, directly or
   through a module an extender includes: its instance methods are then class
   methods of the extender, which a call CRuby makes on a class can reach. */
int cr_module_extended(Compiler *c, int mod, int depth) {
  if (depth > 8) return 1;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int e = 0; e < ci->nextended_mods; e++) if (ci->extended_mods[e] == mod) return 1;
    if (!comp_class_is_module(c, ci)) continue;
    for (int j = 0; j < ci->nincluded_mods; j++)
      if (ci->included_mods[j] == mod && cr_module_extended(c, k, depth + 1)) return 1;
  }
  return 0;
}

/* Is scope t an instance method of a module that classes extend and that
   nothing includes or prepends (no class or module, nor the top level, nor
   a class by a name the table did not resolve): the extenders run it as
   their class methods, and a `obj.extend(M)` runs a copy in the object's
   singleton class, so no call on an instance runs this scope
   (`ClassMethods#config_param`, beside a `Proxy#config_param` an
   instance's call reaches by name) */
static int cr_extend_only_method(Compiler *c, int t) {
  const Scope *sc = &c->scopes[t];
  int mod = sc->class_id;
  if (sc->is_cmethod || sc->is_module_function || sc->is_include_copy || sc->is_extend_copy || mod < 0 ||
      mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod]) || !cr_module_extended(c, mod, 0))
    return 0;
  const char *mn = c->classes[mod].name, *leaf = mn ? strrchr(mn, ':') : NULL;
  leaf = leaf ? leaf + 1 : mn;
  for (int i = 0; i < c->ntoplevel_includes; i++) if (c->toplevel_includes[i] == mod) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int j = 0; j < ci->nincluded_mods; j++) if (ci->included_mods[j] == mod) return 0;
    for (int j = 0; j < ci->nprepended_mods; j++) if (ci->prepended_mods[j] == mod) return 0;
    for (int j = 0; j < ci->nincluded_mod_names; j++) {
      const char *in = ci->included_mod_names[j], *il = in ? strrchr(in, ':') : NULL;
      il = il ? il + 1 : in;
      if (!il || !leaf || sp_streq(il, leaf)) return 0;
    }
  }
  return 1;
}

/* Can scope `t` answer a call made on a class or module: a class method, a
   module_function, or an instance method of a module some class extends. An
   instance method of a class, or of a module nothing extends, cannot. */
static int cr_class_side_scope(Compiler *c, int t) {
  const Scope *s = &c->scopes[t];
  if (s->is_cmethod || s->is_module_function) return 1;
  if (s->class_id < 0 || !comp_class_is_module(c, &c->classes[s->class_id])) return 0;
  return cr_module_extended(c, s->class_id, 0);
}

/* Constructor keyword conversions have no explicit call in the AST.
   A **spread can supply either capacity: (#to_int) or encoding: (#to_str). */
void new_call_conversions(Compiler *c, int id, int *capacity, int *encoding) {
  const NodeTable *nt = c->nt;
  if (!nt_name_is(nt, id, SYM_NEW)) return;
  if (nt_ref(nt, id, "hash_capacity") >= 0) *capacity = 1;
  int n = 0, en = 0;
  const int *av = nt_call_args(nt, id, &n);
  int kh = nt_argv_kwh(nt, av, n);
  const int *el = kh >= 0 ? nt_arr(nt, kh, "elements", &en) : NULL;
  for (int j = 0; j < en; j++) {
    int key = nt_kind(nt, el[j]) == NK_AssocNode ? nt_ref(nt, el[j], "key") : -1;
    const char *name = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    if (!name || is_capacity_keyword(name)) *capacity = 1;
    if (!*encoding && (!name || sp_streq(name, "encoding"))) {
      const char *cn = const_recv_builtin_name(c, nt_ref(nt, id, "receiver"));
      if (cn && builtin_keywords_new_own(cn)) *encoding = 1;
    }
  }
}
/* Each --ext-entry designation, Module.method, in the order given: f(Module,
   method, ud). A designation with no dot is refused, as the host calls only a
   module's singleton methods (v1). */
void ext_entries_each(void (*f)(const char *cls, const char *meth, void *ud), void *ud) {
  if (!g_ext_entries || !*g_ext_entries) return;
  /* a copy as long as the list: a fixed buffer cut a long one short, and
     the cut piece read as a method name (or the entries after it were
     dropped without a word) */
  char *list = sp_xstrdup(g_ext_entries);
  for (char *tok = strtok(list, ","); tok; tok = strtok(NULL, ",")) {
    char *dot = strrchr(tok, '.');
    if (!dot) {
      fprintf(stderr, "spinel: --ext-entry `%s`: spell it Module.method "
                      "(module singleton methods export in v1)\n", tok);
      exit(1);
    }
    *dot = '\0';
    f(tok, dot + 1, ud);
  }
  free(list);
}
static void mark_ext_entry(const char *cls, const char *meth, void *ud) {
  Compiler *c = ud;
  int ci2 = comp_class_for_ext_entry(c, cls);
  int mi2 = ci2 >= 0 ? comp_cmethod_in_chain(c, ci2, meth, NULL) : -1;
  if (mi2 < 0) {
    fprintf(stderr, "spinel: --ext-entry `%s.%s` does not name a "
                    "`def self.%s` in module %s\n",
            cls, meth, meth, cls);
    exit(1);
  }
  c->scopes[mi2].is_ext_entry = 1;
}
/* The names that arrived at a forwarding method_missing in the last
   compute_reachable (its fw_seen), for the emitter: an arm of a name that
   did not arrive is never run, and what it calls was left unreached. */
static ANameHash g_fwd_arrived;
static int g_fwd_all = 1;
static int g_fwd_any_name = 1;   /* (a method_missing may be handed a name only the run knows: CrReachCtx.fw_all) */
int an_fwd_any_name(void) { return g_fwd_any_name; }
static void cr_fwd_arrived_set(const ANameHash *seen, int all, int parked) {
  anh_free_owned(&g_fwd_arrived);
  g_fwd_all = all || !parked;
  if (g_fwd_all) return;
  for (int i = 0; i < seen->n; i++)
    anh_add(&g_fwd_arrived, sp_xstrdup(seen->key[i]));
}
/* See analyze.h */
int an_fwd_name_arrives(const char *nm) {
  return g_fwd_all || !nm || anh_has(&g_fwd_arrived, nm);
}
/* The method name a reach mark is of (compute_reachable's MARK_NAME): none
   for a mark of one scope */
static const char *cr_fwd_base(const char *nm) {
  if (!nm || nm[0] == '\x01' || nm[0] == '\x06' || nm[0] == '\x09' || nm[0] == '\x0b') return NULL;
  if (nm[0] == '\x04' && cr_mark_number(nm + 1, &nm) < 0) return NULL;
  if (nm[0] == '\x02' || nm[0] == '\x03' || nm[0] == '\x05' || nm[0] == '\x07' || nm[0] == '\x0c') nm++;
  else nm = cr_plain_name(nm);
  return *nm ? nm : NULL;
}
/* ---- Constants whose value nothing reads ----
   A constant written once, by an unconditional statement of a file's top
   level or a class body, whose value is inert -- a literal, an Array or a
   Hash of inert values, a lambda, another such constant or an element of
   one such Hash -- and that no reached code reads (a read in a method
   reachability leaves out, or in the value of another such constant, is
   none) is not built: its value is no root of the calls a lambda in it
   makes, and the C does not write it (cg_prune_unread_pure_consts). The
   set is found after a reachability walk and the walk is run again without
   those values; a walk without them reaches less, so each read it left out
   stays left out. A program that finds a constant by name or enumeration
   (const_get, constants, eval, ObjectSpace: cg_program_has_const_reflection)
   keeps them all. */
static unsigned char *g_dead_init;      /* per node: the value of such a constant */
static unsigned char *g_dead_write;     /* per node: the write of one */
static int g_dead_init_n;
int an_dead_init_node(int id) { return g_dead_init && id >= 0 && id < g_dead_init_n && g_dead_init[id]; }
int an_dead_const_write(int id) { return g_dead_write && id >= 0 && id < g_dead_init_n && g_dead_write[id]; }

/* the constant slot a write or a read names, NULL where the holder does not say */
static LocalVar *di_slot(Compiler *c, int id) {
  HolderRef h;
  return holder_of_node_slot(c, id, &h) && h.kind == HK_CONST ? h.lv : NULL;
}
/* a literal key whose hash and eql? are the builtin's */
static int di_key_plain(Compiler *c, int k) {
  NodeKind kk = nt_kind(c->nt, k);
  const char *cls = kk == NK_SymbolNode ? "Symbol" : kk == NK_IntegerNode ? "Integer" : "String";
  return cplan_builtin_reopen_def(c, k, cls, "hash", NULL) == -1 && cplan_builtin_reopen_def(c, k, cls, "eql?", NULL) == -1;
}
/* `Struct.new(:a, :b)`: Symbols only, no block; the class it makes builds nothing as it loads */
static int di_plain_struct_new(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, v, "name");
  int r = nt_ref(nt, v, "receiver"), an = 0;
  if (!nm || !sp_streq(nm, "new") || r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || nt_ref(nt, v, "block") >= 0) return 0;
  const char *rn = nt_str(nt, r, "name");
  if (!rn || !sp_streq(rn, "Struct") || an_const_read_finds(c, r, "Struct") ||
      cplan_builtin_reopen_def(c, v, "Struct", "new", NULL) != -1) return 0;
  const int *av = nt_call_args(nt, v, &an);
  if (an < 1) return 0;
  for (int i = 0; i < an; i++) if (av[i] < 0 || nt_kind(nt, av[i]) != NK_SymbolNode) return 0;
  return 1;
}
/* Is `v` inert? `cand` marks the slots written once in place (by slot index) */
static int di_inert(Compiler *c, int v, const unsigned char *cand, const int *wval, int depth) {
  const NodeTable *nt = c->nt;
  if (v < 0 || depth > 32) return 0;
  switch (nt_kind(nt, v)) {
  case NK_IntegerNode: case NK_FloatNode: case NK_TrueNode: case NK_FalseNode: case NK_NilNode:
  case NK_StringNode: case NK_SymbolNode: case NK_RationalNode: case NK_ImaginaryNode:
    return 1;
  case NK_LambdaNode:
    return 1;   /* (made, not run) */
  case NK_ArrayNode: {
    int n = 0; const int *els = nt_arr(nt, v, "elements", &n);
    for (int i = 0; i < n; i++)
      if (els[i] < 0 || nt_kind(nt, els[i]) == NK_SplatNode || !di_inert(c, els[i], cand, wval, depth + 1)) return 0;
    return 1;
  }
  case NK_HashNode: {
    int n = 0; const int *els = nt_arr(nt, v, "elements", &n);
    for (int i = 0; i < n; i++) {
      if (els[i] < 0 || nt_kind(nt, els[i]) != NK_AssocNode) return 0;
      int k = nt_ref(nt, els[i], "key");
      NodeKind kk = k >= 0 ? nt_kind(nt, k) : NK_NONE;
      if (kk != NK_SymbolNode && kk != NK_IntegerNode && kk != NK_StringNode) return 0;
      if (!di_key_plain(c, k)) return 0;
      if (!di_inert(c, nt_ref(nt, els[i], "value"), cand, wval, depth + 1)) return 0;
    }
    return 1;
  }
  case NK_ConstantReadNode: {
    LocalVar *lv = di_slot(c, v);
    int ci = lv && c->consts && lv >= c->consts && lv < c->consts + c->nconsts ? (int)(lv - c->consts) : -1;
    return ci >= 0 && cand[ci] && an_const_read_finds(c, v, lv->name);
  }
  case NK_CallNode: {
    if (di_plain_struct_new(c, v)) return depth == 0;   /* (the class a constant names, not a part of a value) */
    /* `H[:k]` of such a constant holding a Hash literal: no default proc runs (a program that sets one keeps it) */
    const char *nm = nt_str(nt, v, "name");
    int r = nt_ref(nt, v, "receiver"), an = 0;
    const int *av = nt_call_args(nt, v, &an);
    if (!nm || !sp_streq(nm, "[]") || r < 0 || an != 1 || nt_ref(nt, v, "block") >= 0 || nt_safe_nav(nt, v)) return 0;
    NodeKind ak = nt_kind(nt, av[0]);
    if (ak != NK_SymbolNode && ak != NK_IntegerNode && ak != NK_StringNode) return 0;
    if (!di_key_plain(c, av[0]) || cplan_builtin_reopen_def(c, v, "Hash", "[]", NULL) != -1) return 0;
    if (nt_kind(nt, r) != NK_ConstantReadNode || !di_inert(c, r, cand, wval, depth + 1)) return 0;
    LocalVar *lv = di_slot(c, r);
    int ci = (int)(lv - c->consts);
    return wval[ci] >= 0 && nt_kind(nt, wval[ci]) == NK_HashNode;
  }
  case NK_ConstantPathNode: {
    /* `Encoding::UTF_8`: a builtin constant of a builtin class no program constant shadows */
    int p = nt_ref(nt, v, "parent");
    const char *pn = p >= 0 && nt_kind(nt, p) == NK_ConstantReadNode ? nt_str(nt, p, "name") : NULL;
    return pn && sp_streq(pn, "Encoding") && !an_const_read_finds(c, p, "Encoding") && !di_slot(c, v);
  }
  default:
    /* (a Regexp, a Range, a sign or small arithmetic: what the codegen's own pass takes) */
    return cg_expr_is_pure(c, v);
  }
}
static int di_program_blocks(Compiler *c) {
  /* a default proc set on a Hash */
  if (an_calls_named_first(c, "default_proc=") >= 0) return 1;
  return cg_program_has_const_reflection(c);
}
static void cr_dead_marks_grow(int nn) {
  if (g_dead_init_n >= nn) return;
  g_dead_init = sp_xrealloc(g_dead_init, (size_t)nn);
  g_dead_write = sp_xrealloc(g_dead_write, (size_t)nn);
  memset(g_dead_init + g_dead_init_n, 0, (size_t)(nn - g_dead_init_n));
  memset(g_dead_write + g_dead_init_n, 0, (size_t)(nn - g_dead_init_n));
  g_dead_init_n = nn;
}
/* ---- Stored blocks nothing runs ----
   A hook's copy of a stored block (`base.class_eval(&@b)`) is what runs in each
   includer. The block as written is a proc kept in @b: its body runs only if
   reached code reads @b for more than `defined?` or `.source_location`. Where
   none does, the body is not walked and the C writes an empty proc. */

/* May node u be in code the C writes? A copy of a method has its body in no
   tree, so every node counts but one known to be in no code: the `&@b` a hook's
   splice took off its call. */
static int cr_stored_in_written_code(Compiler *c, const int *par, int u) {
  const NodeTable *nt = c->nt;
  int si = u < c->node_cap ? c->nscope[u] : 0;
  if (si > 0 && si < c->nscopes && !scope_written(c, &c->scopes[si])) return 0;
  int top = u;
  for (int d = 0; par[top] >= 0 && d < nt->count; d++) top = par[top];
  return nt_kind(nt, top) != NK_BlockArgumentNode;
}
/* May read u of the ivar run what it holds? */
static int cr_stored_read_runs(Compiler *c, const int *par, int u) {
  const NodeTable *nt = c->nt;
  int p = par[u];
  if (p < 0) return 1;
  if (nt_kind(nt, p) == NK_DefinedNode) return 0;
  const char *nm = nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == u ? nt_str(nt, p, "name") : NULL;
  return !(nm && sp_streq(nm, "source_location"));
}
static int self_rebinding_block(Compiler *c, int call);
/* Is the self call u reads from an object no stored block is held by: an
   instance method of a class, or of a module nothing extends, outside a lambda
   or block that may run with another self? */
static int cr_stored_self_is_instance(Compiler *c, const int *par, int u) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, u, "receiver"), si = u < c->node_cap ? c->nscope[u] : 0;
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return 0;
  if (si <= 0 || si >= c->nscopes) return 0;
  const Scope *sc = &c->scopes[si];
  if (!sc->name || sc->is_cmethod || sc->class_id < 0) return 0;
  const char *cn = c->classes[sc->class_id].name;
  if (sp_streq(cn, "Object") || sp_streq(cn, "BasicObject") || sp_streq(cn, "Module") ||
      sp_streq(cn, "Class") || sp_streq(cn, "Kernel")) return 0;
  if (comp_class_is_module(c, &c->classes[sc->class_id]) &&
      (sc->is_module_function || cr_module_extended(c, sc->class_id, 0))) return 0;
  for (int a = par[u], d = 0; a >= 0 && d < nt->count && nt_kind(nt, a) != NK_DefNode; a = par[a], d++) {
    if (nt_kind(nt, a) == NK_LambdaNode) return 0;
    if (nt_kind(nt, a) == NK_BlockNode && self_rebinding_block(c, par[a])) return 0;
  }
  return 1;
}
/* May call u read an ivar whose name it computes (`m.instance_variable_get(v)`)? */
static int cr_stored_name_computed(Compiler *c, const int *par, int u) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, u, "name");
  if (!nm || !sp_streq(nm, "instance_variable_get")) return 0;
  int n = 0; const int *av = nt_call_args(nt, u, &n);
  if (n == 1 && (nt_kind(nt, av[0]) == NK_SymbolNode || nt_kind(nt, av[0]) == NK_StringNode)) return 0;
  return !cr_stored_self_is_instance(c, par, u);
}
/* Does literal u spell ivar iv, or its bare name, where code may read the ivar by
   it (`instance_variable_get(:@b)`, `attr_reader :b`)? */
static int cr_stored_name_spelled(Compiler *c, const int *par, int u, const char *iv) {
  const NodeTable *nt = c->nt;
  const char *v = nt_str(nt, u, nt_kind(nt, u) == NK_SymbolNode ? "value" : "content");
  if (v && sp_streq(v, "instance_variable_get")) return 1;   /* (sent or bound by a name) */
  if (!v || !(sp_streq(v, iv) || sp_streq(v, iv + 1))) return 0;
  int p = par[u];
  if (p >= 0 && nt_kind(nt, p) == NK_ArgumentsNode) p = par[p];
  const char *nm = p >= 0 && nt_kind(nt, p) == NK_CallNode ? nt_str(nt, p, "name") : NULL;
  return !(nm && sp_streq(nm, "instance_variable_defined?"));
}
/* May reached code run the block that ivar iv holds? */
static int cr_stored_block_runs(Compiler *c, const int *par, const char *iv) {
  const NodeTable *nt = c->nt;
  static const NodeKind kinds[] = { NK_InstanceVariableReadNode, NK_InstanceVariableOrWriteNode,
                                    NK_InstanceVariableAndWriteNode, NK_InstanceVariableOperatorWriteNode,
                                    NK_SymbolNode, NK_StringNode, NK_CallNode };
  for (int k = 0; k < (int)(sizeof kinds / sizeof *kinds); k++)
    NT_FOREACH_KIND(nt, kinds[k], u) {
      int runs;
      if (kinds[k] == NK_SymbolNode || kinds[k] == NK_StringNode) runs = cr_stored_name_spelled(c, par, u, iv);
      else if (kinds[k] == NK_CallNode) runs = cr_stored_name_computed(c, par, u);
      else {
        const char *un = nt_str(nt, u, "name");
        runs = un && sp_streq(un, iv) && cr_stored_read_runs(c, par, u);
      }
      if (runs && cr_stored_in_written_code(c, par, u)) return 1;
    }
  return 0;
}
/* The set after a walk: 1 when a block's body is newly left out */
static int cr_dead_blocks_update(Compiler *c) {
  const NodeTable *nt = c->nt;
  const struct StoredBlocks *sb = &c->stored_blocks;
  const int *par = sb->n ? comp_parent_map(c) : NULL;
  if (!par || g_ext_init_name) return 0;
  /* (a reopened Proc#source_location may call the block wherever it is asked) */
  if (cplan_builtin_reopen_def(c, sb->blk[0], "Proc", "source_location", NULL) != -1) return 0;
  int grew = 0;
  for (int i = 0; i < sb->n; i++) {
    int body = nt_ref(nt, sb->blk[i], "body");
    const char *iv = nt_str(nt, sb->write[i], "name");
    if (body < 0 || !iv || cr_stored_block_runs(c, par, iv) ||
        !decide_node(nt, sb->blk[i], "block-unbuilt", iv)) continue;
    cr_dead_marks_grow(nt->count);
    g_dead_init[body] = 1;
    grew = 1;
  }
  return grew;
}

/* The set after a walk: 1 when it grew */
static int cr_dead_inits_update(Compiler *c) {
  const NodeTable *nt = c->nt;
  int nc = c->nconsts, nn = nt->count;
  if (nc <= 0 || g_ext_init_name || di_program_blocks(c)) return 0;
  const int *par = comp_parent_map(c);
  int *wcount = sp_xcalloc((size_t)nc, sizeof(int)), *wnode = sp_xmalloc(sizeof(int) * (size_t)nc);
  int *wval = sp_xmalloc(sizeof(int) * (size_t)nc);
  for (int i = 0; i < nc; i++) wnode[i] = wval[i] = -1;
  for (int id = 0; id < nn; id++) {
    uint32_t t = nt_kind_traits(nt_kind(nt, id));
    if (!(t & NTK_CONST_SLOT) || !(t & NTK_ANY_WRITE)) continue;
    LocalVar *lv = di_slot(c, id);
    int ci = lv && lv >= c->consts && lv < c->consts + nc ? (int)(lv - c->consts) : -1;
    if (ci < 0) { free(wcount); free(wnode); free(wval); return 0; }   /* (a write the holder does not place: any) */
    wcount[ci]++;
    if (nt_kind(nt, id) == NK_ConstantWriteNode) { wnode[ci] = id; wval[ci] = nt_ref(nt, id, "value"); }
    else wcount[ci] = 2;
  }
  unsigned char *cand = sp_xcalloc((size_t)nc, 1), *dead = sp_xcalloc((size_t)nc, 1);
  for (int i = 0; i < nc; i++)
    if (wcount[i] == 1 && wnode[i] >= 0 && wval[i] >= 0 && nt_in_top_or_class_body(nt, par, wnode[i]) &&
        !c->consts[i].init_guarded && !comp_is_wellknown_const(c->consts[i].name) &&
        ((comp_class_of_def(c, wnode[i]) < 0 && elab_builder_class(c, wnode[i]) < 0) || di_plain_struct_new(c, wval[i])))
      cand[i] = 1;
  /* inert as the candidates stand, to a fixed point (a value reading a candidate that is not one is not inert) */
  for (int ch = 1; ch;) {
    ch = 0;
    for (int i = 0; i < nc; i++)
      if (cand[i] && !di_inert(c, wval[i], cand, wval, 0)) { cand[i] = 0; ch = 1; }
  }
  int any = 0;
  for (int i = 0; i < nc; i++) { dead[i] = cand[i]; any |= cand[i]; }
  if (any) {
    unsigned char *in_dead = sp_xcalloc((size_t)nn + 1, 1);
    for (int ch = 1; ch;) {
      ch = 0;
      memset(in_dead, 0, (size_t)nn + 1);
      for (int i = 0; i < nc; i++) if (dead[i]) in_dead[wval[i]] = 1;
      for (int id = 0; id < nn; id++) {
        NodeKind k = nt_kind(nt, id);
        if (k != NK_ConstantReadNode && k != NK_ConstantPathNode) continue;
        int p = par[id];
        if (p >= 0 && nt_ref(nt, p, "target") == id) continue;   /* (a path write's own target) */
        int si = id < c->node_cap ? c->nscope[id] : 0;
        if (si > 0 && si < c->nscopes && !scope_written(c, &c->scopes[si])) continue;
        int skip = 0;
        for (int a = id, d = 0; a >= 0 && d < 256; a = par[a], d++) if (in_dead[a]) { skip = 1; break; }
        if (skip) continue;
        LocalVar *lv = di_slot(c, id);
        int ci = lv && lv >= c->consts && lv < c->consts + nc ? (int)(lv - c->consts) : -1;
        if (ci >= 0) { if (dead[ci]) { dead[ci] = 0; ch = 1; } continue; }
        /* (a read the holder does not place: every candidate of its leaf name) */
        const char *leaf = nt_str(nt, id, "name");
        for (int i = 0; leaf && i < nc; i++)
          if (dead[i] && sp_streq(const_key_leaf(c->consts[i].name), leaf)) { dead[i] = 0; ch = 1; }
      }
    }
    free(in_dead);
  }
  int grew = 0;
  cr_dead_marks_grow(nn);
  for (int i = 0; i < nc; i++)
    if (dead[i] && !g_dead_write[wnode[i]] && decide_node(nt, wnode[i], "const-unbuilt", c->consts[i].name)) {
      g_dead_write[wnode[i]] = 1; g_dead_init[wval[i]] = 1; grew = 1;
    }
  free(cand); free(dead); free(wcount); free(wnode); free(wval);
  return grew;
}

static void compute_reachable_once(Compiler *c, int typed);
/* Is recv the hop (__enum_to_a, a window's __to_enum#each) of an object of a Range subclass with an #each of its own? */
static int walk_range_sub_hop(Compiler *c, int recv) {
  const char *hn = nt_kind(c->nt, recv) == NK_CallNode ? nt_str(c->nt, recv, "name") : NULL;
  const NodeTable *nt = c->nt;
  if (hn && nt_str(nt, recv, "enum_hop") && sp_streq(hn, "to_a") && nt_ref(nt, recv, "receiver") >= 0) {
    recv = nt_ref(nt, recv, "receiver");
    hn = nt_kind(nt, recv) == NK_CallNode ? nt_str(nt, recv, "name") : NULL;
  }
  int obj = hn && (sp_streq(hn, "__enum_to_a") || sp_streq(hn, "__to_enum#each")) ? nt_ref(c->nt, recv, "receiver") : -1;
  TyKind t = obj >= 0 ? comp_ntype(c, obj) : TY_UNKNOWN;
  return ty_is_untyped(t) ? obj >= 0 : ty_is_object(t) && an_range_sub_own_each(c, ty_object_class(t));
}
/* Enumerator.product over a value that may be an object of the program, of any class: its size is made of its factors' */
int comp_product_asks_size(Compiler *c, int id, int typed) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), an = 0;
  if (recv < 0 || !sp_streq(nt_str(nt, id, "name"), "product") || nt_kind(nt, recv) != NK_ConstantReadNode ||
      !sp_streq(nt_str(nt, recv, "name"), "Enumerator")) return 0;
  const int *av = nt_call_args(nt, id, &an);
  for (int i = 0; i < an; i++) {
    TyKind t = typed ? comp_ntype(c, av[i]) : TY_UNKNOWN;
    if (ty_is_untyped(t) || ty_is_object(t) || nt_kind(nt, av[i]) == NK_SplatNode) return 1;
  }
  return 0;
}
/* A blockless cycle or walk (map, each_entry, a builtins/ copy of one) on a receiver that may be a boxed object of the
   program: the Enumerator's size asks the object's own (sp_obj_size_hook), which no call names. Before inference
   (typed 0) any receiver may be one. */
int comp_cycle_asks_size(Compiler *c, int id, int typed) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  const char *nm = nt_str(nt, id, "name");
  if (!nm || nt_ref(nt, id, "block") >= 0) return 0;
  if (comp_product_asks_size(c, id, typed)) return 1;
  if (recv < 0 && strncmp(nm, "__enum_", 7) == 0) {   /* (the walked value first) */
    int an = 0;
    const int *av = nt_call_args(nt, id, &an);
    recv = an > 0 ? av[0] : -1;
  }
  else if (!sp_streq(nm, "cycle") && !is_each_walk_or_with_index(nm) && !poly_blockless_enum_name(nm) &&
           !poly_blockless_walk_enum_name(nm) && !sp_streq(nm, "each_with_object")) return 0;
  if (recv < 0 || sp_streq(nm, "each")) return 0;
  return !typed || ty_is_untyped(comp_ntype(c, recv)) || comp_cycle_object(c, recv) >= 0 || walk_range_sub_hop(c, recv);
}
/* The program object under `recv`, the __enum_to_a hop a cycle's receiver takes: a blockless cycle goes over the object
   itself, as a boxed one's does (sp_poly_cycle), for the hop walks the whole #each and has the Array's size. -1 where
   recv is no such hop, or is an Array subclass's, whose cycle is Array's and is sized by its length. */
int comp_cycle_object(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode || !sp_streq(nt_str(nt, recv, "name"), "__enum_to_a")) return -1;
  int obj = nt_ref(nt, recv, "receiver");
  TyKind t = obj >= 0 ? comp_ntype(c, obj) : TY_UNKNOWN;
  if (t == TY_UNKNOWN && obj >= 0) t = infer_type(c, obj);
  if (!ty_is_object(t)) return -1;
  int cid = ty_object_class(t);
  return comp_ary_root(c, cid) < 0 && (comp_enum_reaches(c, cid) || struct_walks_own_each(c, cid)) ? obj : -1;
}

void compute_reachable(Compiler *c, int typed) {
  /* (the marks are the program's as it stands: a node table edited since may have moved them) */
  if (g_dead_init) memset(g_dead_init, 0, (size_t)g_dead_init_n);
  if (g_dead_write) memset(g_dead_write, 0, (size_t)g_dead_init_n);
  compute_reachable_once(c, typed);
  int dead = cr_dead_inits_update(c);
  dead |= cr_dead_blocks_update(c);
  if (dead) {
    int reach_passes = c->reach_passes;
    compute_reachable_once(c, typed);
    c->reach_passes = reach_passes;   /* (one pass of the pipeline's) */
  }
  cr_implied_end();
}
/* May a <=> of the program's answer an object: a def of the name, from scope s on by link, or a method an alias names
   so? Comparable reads the answer through its > and < (rb_cmpint, sp_poly_cmp_ans), which the program need not name. */
static int cr_cmp_answers_object(Compiler *c, int typed, int s, const int *link) {
  for (; s >= 0; s = link[s])
    if (!typed || ty_is_object(c->scopes[s].ret) || c->scopes[s].ret == TY_POLY) return 1;
  for (int k = 0; k < c->nclasses; k++)
    for (int i = 0; i < c->classes[k].naliases; i++) {
      if (!c->classes[k].alias_new[i] || !sp_streq(c->classes[k].alias_new[i], "<=>")) continue;
      int mi = comp_method_in_chain(c, k, "<=>", NULL);
      if (mi >= 0 && (!typed || ty_is_object(c->scopes[mi].ret) || c->scopes[mi].ret == TY_POLY)) return 1;
    }
  return 0;
}
typedef struct {
  Compiler *c;
  int typed;
  CrLive lv;
  char ***scope_calls;
  int *sc_n, *sc_cap;
  int *queue;
  int qhead, qtail;
  /* called_names + cn_set: every method name reached from any reachable scope,
     used by alias and prep_to propagation (aliases have no scope of their own). */
  char **called_names;
  int cn_n, cn_cap;
  ANameHash cn_set;
  /* name -> its scopes, ascending: scope names are fixed for this pass */
  ANameHash sn_set;
  int *sn_first, *sn_link;
  /* The names a forwarding method_missing can be handed: a send of its own
     name parameter (`target.__send__(m, ...)`, a Delegator's) runs the arm
     of a name only once that name arrives, as one a reached scope calls or
     sends by (cr_fwd_base) or hands a method_missing. Until then what the
     arm calls is parked ("\x06<name>\x1f<mark>", cr_collect_node): fw_seen
     holds the names that arrived, fw_park the marks waiting for theirs,
     fw_ready those whose name arrived since; fw_all is a name computed at
     run time handed to a method_missing, when every name arrives. */
  ANameHash fw_seen, fw_parked;
  char **fw_names;
  int fw_n, fw_cap, fw_all, fw_dirty;
  const char **fw_park, **fw_ready;
  int fw_pn, fw_pcap, fw_rn, fw_rcap, fw_rh;
} CrReachCtx;

static int cr_sn_first(const CrReachCtx *R, const char *nm) {
  if (!nm) return -1;
  int i = anh_find(&R->sn_set, nm);
  return i >= 0 ? R->sn_first[i] : -1;
}

static int cr_has_or_names(const CrReachCtx *R, const char *nm) {
  return cr_sn_first(R, nm) >= 0 || an_prog_names_method(nm);
}

static int cr_nt_has_kind(const NodeTable *nt, NodeKind k) {
  int n = 0;
  nt_nodes_of_kind(nt, k, &n);
  return n > 0;
}

static const char *cr_fw_keep(CrReachCtx *R, const char *nm) {
  SP_VEC_ENSURE(R->fw_names, R->fw_cap, R->fw_n + 1, 32);
  return R->fw_names[R->fw_n++] = sp_xstrdup(nm);
}

static void cr_fw_seen(CrReachCtx *R, const char *nm) {
  const char *b = cr_fwd_base(nm);
  if (b && !anh_has(&R->fw_seen, b)) {
    anh_add(&R->fw_seen, cr_fw_keep(R, b));
    if (anh_has(&R->fw_parked, b)) R->fw_dirty = 1;
  }
}

static void cr_cn_add(CrReachCtx *R, const char *nm) {
  if (nm && !anh_has(&R->cn_set, nm)) {
    SP_VEC_ENSURE(R->called_names, R->cn_cap, R->cn_n + 1, 32);
    R->called_names[R->cn_n++] = sp_xstrdup(nm);
    anh_add(&R->cn_set, R->called_names[R->cn_n - 1]);
  }
}

static void cr_reach_bound_with_super(CrReachCtx *R, int t) {
  Compiler *c = R->c;
  cr_live_reach_as(&R->lv, t, 1);
  /* (an instance method's super reaches no class method: one of its name may be the macro that defined it) */
  if (!cr_scope_has_super(c, t) || !cr_class_side_scope(c, t)) return;
  for (int u = cr_sn_first(R, c->scopes[t].name); u >= 0; u = R->sn_link[u])
    if (!cr_reach_settled(c, u) && c->scopes[u].is_cmethod &&
        cr_class_is_ancestor(c, c->scopes[u].class_id, c->scopes[t].class_id))
      cr_live_reach_as(&R->lv, u, 1);
}

/* "\x02<name>" is a runtime-name send's arm: the method of that name in every
   class's chain, a top-level def of it (a private method of Object every
   receiver has), main's singleton method, and every class's class method.
   "\x0c<name>" leaves the last out: the arm marks the ones it may run itself. */
static void cr_mark_dyn(CrReachCtx *R, const char *dn) {
  Compiler *c = R->c;
  if (anh_has(&R->cn_set, dn)) return;
  cr_cn_add(R, dn);
  const char *name = dn + 1;
  for (int k = 0; k < c->nclasses; k++) {
    if (comp_class_is_module(c, &c->classes[k])) continue;
    for (int p = k, h = 0; p >= 0 && p < c->nclasses && h < 64; p = c->classes[p].parent, h++) {
      int t = comp_method_in_chain(c, p, name, NULL);
      if (t >= 0 && !cr_reach_settled(c, t)) cr_live_reach(&R->lv, t);
    }
  }
  for (int t = cr_sn_first(R, name); t >= 0; t = R->sn_link[t])
    if (c->scopes[t].class_id < 0 && !c->scopes[t].replaced && !cr_reach_settled(c, t))
      cr_live_reach(&R->lv, t); /* (main's singleton method too, `def self.m` at the top level) */
  int r = class_reopen_cmethod(c, -1, -1, name);
  if (r >= 0 && !c->scopes[r].replaced && !cr_reach_settled(c, r)) cr_live_reach(&R->lv, r);
  for (int k = 0; k < c->nclasses && dn[0] != '\x0c'; k++) {
    int t = comp_cmethod_in_chain(c, k, name, NULL);
    if (t >= 0 && t != r && !c->scopes[t].replaced && !cr_reach_settled(c, t)) cr_live_reach(&R->lv, t);
  }
}

/* Mark one reachability token:
   "\x01<scope>" marks one resolved scope; "\x09<scope>" one only miscalled
   (comp_scope_only_miscalled); "\x0b<scope>" one only guessed at by send
   (comp_scope_only_sent). "\x02<name>" is a runtime-name send's arm,
   "\x0c<name>" one that marks the class methods it may run itself.
   "\x03<name>" is a call on a known instance (excluding class methods).
   "\x05<name>" is a call on a class or module (class-side scopes only).
   "\x04<count> [\x03]<name>" restricts by known positional argument count,
   and "\x04<count>m [\x03]<name>" reaches the rest as only miscalled.
   "\x06<name>\x1f<mark>" parks a forwarding method_missing arm until <name>
   arrives; "\x07" opens all parked arms; "\x08" suppresses fw_seen recording.
   "\x0d<name>" quotes a bare name that starts with a control byte.
   None of these reaches a replaced method version, which only bound "\x01"
   marks reach (cr_collect_versions). */
static void cr_mark_name1(CrReachCtx *R, const char *mn) {
  Compiler *c = R->c;
  if (!mn) return;
  if (mn[0] == '\x08') mn++;
  else cr_fw_seen(R, mn);
  switch ((unsigned char)mn[0]) {
  case '\x01': case '\x0b': {
    int t = cr_mark_number(mn + 1, NULL);
    if (mn[0] == '\x0b') g_cr_by = CR_BY_SEND;
    if (t >= 0 && t < c->nscopes && !cr_reach_settled(c, t))
      cr_reach_bound_with_super(R, t);
    g_cr_by = CR_BY_CALL;
    break;
  }
  case '\x09': {
    int t = cr_mark_number(mn + 1, NULL);
    /* (its body is still written out, and names its supers) */
    if (t >= 0 && t < c->nscopes && !c->scopes[t].reachable) {
      g_cr_by = CR_BY_MISCALL;
      cr_reach_bound_with_super(R, t);
      g_cr_by = CR_BY_CALL;
    }
    break;
  }
  case '\x02': case '\x0c':
    g_cr_by = CR_BY_SEND;
    cr_mark_dyn(R, mn);
    g_cr_by = CR_BY_CALL;
    break;
  case '\x06': {
    const char *sep = strchr(mn + 1, '\x1f');
    if (sep) {
      SP_NAME(nbn);
      const char *nb = sp_namef(&nbn, "%.*s", (int)(sep - (mn + 1)), mn + 1);
      if (R->fw_all || anh_has(&R->fw_seen, nb)) {
        SP_VEC_ENSURE(R->fw_ready, R->fw_rcap, R->fw_rn + 1, 32);
        R->fw_ready[R->fw_rn++] = sep + 1;
      } else {
        SP_VEC_ENSURE(R->fw_park, R->fw_pcap, R->fw_pn + 1, 32);
        R->fw_park[R->fw_pn++] = mn + 1;
        if (!anh_has(&R->fw_parked, nb)) anh_add(&R->fw_parked, cr_fw_keep(R, nb));
      }
    }
    break;
  }
  case '\x07':
    if (!mn[1] && !R->fw_all) { R->fw_all = 1; R->fw_dirty = 1; }
    break;
  case '\x03':
    if (!anh_has(&R->cn_set, mn) && !cn_plain(&R->cn_set, mn + 1)) {
      cr_cn_add(R, mn);
      for (int t = cr_sn_first(R, mn + 1); t >= 0; t = R->sn_link[t])
        if (cr_name_reaches(c, t, 1) && !cr_reach_settled(c, t))
          cr_live_reach(&R->lv, t);
    }
    break;
  case '\x05':
    if (!anh_has(&R->cn_set, mn) && !cn_plain(&R->cn_set, mn + 1)) {
      cr_cn_add(R, mn);
      for (int t = cr_sn_first(R, mn + 1); t >= 0; t = R->sn_link[t])
        if (cr_class_side_scope(c, t) && !c->scopes[t].replaced && !cr_reach_settled(c, t))
          cr_live_reach(&R->lv, t);
    }
    break;
  case '\x04': {
    const char *nm;
    int count = cr_mark_number(mn + 1, &nm);
    if (count < 0) break;
    int in = nm[0] == '\x03';
    const char *name = in ? nm + 1 : cr_plain_name(nm);
    if (!anh_has(&R->cn_set, mn) && !anh_has(&R->cn_set, nm) && !(in && cn_plain(&R->cn_set, name))) {
      SP_NAME(skn);
      const char *sk = sp_namef(&skn, "\x04%s", nm);
      cr_cn_add(R, mn);
      cr_cn_add(R, sk);
      cr_reach_counted(&R->lv, cr_sn_first(R, name), R->sn_link, count, in, nm[-2] == 'm');
    }
    break;
  }
  default:
    if (!anh_has(&R->cn_set, mn)) {
      cr_cn_add(R, mn);
      for (int t = cr_sn_first(R, cr_plain_name(mn)); t >= 0; t = R->sn_link[t])
        if (!c->scopes[t].replaced && !cr_reach_settled(c, t))
          cr_live_reach(&R->lv, t);
    }
    break;
  }
}

/* Mark `nm`, then any parked forwarding marks it released and theirs. */
static void cr_mark_token(CrReachCtx *R, const char *nm) {
  cr_mark_name1(R, nm);
  while (R->fw_dirty || R->fw_rh < R->fw_rn) {
    if (R->fw_dirty) {
      R->fw_dirty = 0;
      for (int fi = 0; fi < R->fw_pn; fi++) {
        const char *fp = R->fw_park[fi], *fs = fp ? strchr(fp, '\x1f') : NULL;
        if (!fs) continue;
        SP_NAME(fbn);
        const char *fb = sp_namef(&fbn, "%.*s", (int)(fs - fp), fp);
        if (R->fw_all || anh_has(&R->fw_seen, fb)) {
          SP_VEC_ENSURE(R->fw_ready, R->fw_rcap, R->fw_rn + 1, 32);
          R->fw_ready[R->fw_rn++] = fs + 1;
          R->fw_park[fi] = NULL;
        }
      }
    }
    while (R->fw_rh < R->fw_rn) {
      const char *rm = R->fw_ready[R->fw_rh++];
      if (rm[0] == '\x08') rm++;
      if (rm[0] == '\x02' && !R->lv.all)
        cr_live_event(&R->lv, &(CrRead){ NULL, rm + 1, -1, CR_ARM_CALL, 0 });
      cr_mark_name1(R, rm);
    }
  }
}

static void cr_mark_name(CrReachCtx *R, const char *name) {
  SP_NAME(buf);
  cr_mark_token(R, cr_name_mark(&buf, name));
}

static int g_cr_asking;   /* an_reach_ask's census: untyped, but the classes reached code is typed with are open */
static void cr_drain_bfs(CrReachCtx *R) {
  const Compiler *c = R->c;
  while (R->qhead < R->qtail) {
    int s = R->queue[R->qhead++];
    for (int ni = 0; ni < R->sc_n[s]; ni++) cr_mark_token(R, R->scope_calls[s][ni]);
    /* (its proc-form clone, which may run in its place, calls what it calls, but a super the method splices the clone
       passes its block on: to the clone of a version entry, which nothing else may reach) */
    int pf = c->scopes[s].pf_clone - 1;
    for (int ni = 0; pf >= 0 && ni < R->sc_n[pf]; ni++) {
      const char *mn = R->scope_calls[pf][ni];
      int t = mn[0] == '\x01' ? cr_mark_number(mn + 1, NULL) : -1;
      if (t >= 0 && t < c->nscopes && c->scopes[t].is_proc_form && c->scopes[t].pf_source > 0 &&
          c->scopes[c->scopes[t].pf_source - 1].entry == ENTRY_DISPATCH) cr_mark_token(R, mn);
    }
    cr_live_scope(&R->lv, s, R->scope_calls[s], R->sc_n[s], R->typed || g_cr_asking);
  }
}

/* Mark an implicit conversion method and any chain entry a class's hook row
   calls where an instance may meet more than one version (cplan_hook_entry). */
static void cr_mark_conv(CrReachCtx *R, const char *nm) {
  Compiler *c = R->c;
  cr_mark_name(R, nm);
  for (int k = 0; k < c->nclasses; k++) {
    int e = cplan_hook_entry(c, k, nm, 0);
    if (e >= 0 && !c->scopes[e].replaced && !cr_reach_settled(c, e))
      cr_live_reach(&R->lv, e);
  }
}

/* --ext-entry and --ext-class designations join the graph as roots before the
   census (cr_live_collect), which opens the class of an exported method from
   the start (ext-design.md, Layer 1). */
static void cr_mark_ext_exports(Compiler *c) {
  ext_entries_each(mark_ext_entry, c);
  if (g_ext_classes && *g_ext_classes) {
    if (!sp_streq(g_ext_classes, "all")) {
      char *list = sp_xstrdup(g_ext_classes);
      for (char *tok = strtok(list, ","); tok; tok = strtok(NULL, ",")) {
        int a, b;
        int n = ext_item_classes(c, tok, &a, &b);
        if (n == 0) {
          fprintf(stderr, "spinel: --ext-class `%s` does not name a class of the program\n", tok);
          exit(1);
        }
        if (n > 1) {
          fprintf(stderr, "spinel: --ext-class `%s` names %d classes (%s, %s%s): name one by its path\n",
                  tok, n, class_ruby_name(c, a), class_ruby_name(c, b), n > 2 ? ", ..." : "");
          exit(1);
        }
      }
      free(list);
    }
    for (int ci2 = 0; ci2 < c->nclasses; ci2++) {
      if (!ext_class_exported(c, ci2)) continue;
      for (int s = 1; s < c->nscopes; s++)
        if (ext_method_exported(c, ci2, s, 0)) c->scopes[s].is_ext_method = 1;
    }
  }
  /* an exported method's parameters are the ABI the host calls with */
  for (int s = 1; s < c->nscopes; s++) {
    Scope *es = &c->scopes[s];
    if (!es->is_ext_entry && !es->is_ext_method) continue;
    for (int i = 0; i < es->nparams; i++) {
      LocalVar *ep = es->pnames[i] ? scope_local(es, es->pnames[i]) : NULL;
      if (ep) ep->ext_abi = 1;
    }
  }
}

static void cr_collect_scopes(CrReachCtx *R) {
  Compiler *c = R->c;
  /* by def: does an extend run a copy of it as a class method? */
  unsigned char *ext_copied = sp_xcalloc((size_t)c->nt->count + 1, 1);
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].is_extend_copy && c->scopes[s].is_cmethod && c->scopes[s].def_node >= 0)
      ext_copied[c->scopes[s].def_node] = 1;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    /* (a method of a module runs on an instance too where nothing extends
       the module, or where the extenders run copies of it: register_extends) */
    int instance_self = sc->name && !sc->is_cmethod && sc->class_id >= 0 &&
                        (!comp_class_is_module(c, &c->classes[sc->class_id]) ||
                         (!sc->is_module_function &&
                          ((sc->def_node >= 0 && ext_copied[sc->def_node]) || !cr_module_extended(c, sc->class_id, 0))));
    ic_scope(c, s);
    if (sc->body >= 0) {
      cr_collect_calls(c, c->nt, sc->body, &R->scope_calls[s], &R->sc_n[s], &R->sc_cap[s], instance_self);
      cr_live_collect(&R->lv, s, sc->body, -1, 0);
    }
    /* Also scan parameter defaults (e.g. def foo(opt = bar)) -- these emit calls
       within the method scope but live in the DefNode parameters subtree. */
    if (sc->def_node >= 0) {
      int pn = nt_ref(c->nt, sc->def_node, "parameters");
      if (pn >= 0) {
        cr_collect_calls(c, c->nt, pn, &R->scope_calls[s], &R->sc_n[s], &R->sc_cap[s], instance_self);
        cr_live_collect(&R->lv, s, pn, -1, 0);
      }
    }
  }
  free(ext_copied);
  ic_scope(c, 0);
  cr_collect_program_end(c, &R->scope_calls[0], &R->sc_n[0], &R->sc_cap[0]);
  ic_scope(c, -1);
  cr_live_start(&R->lv);
  g_cr_typed = NULL;
  g_cr_untyped = NULL;
}

static void cr_seed_roots_and_index(CrReachCtx *R) {
  Compiler *c = R->c;
  for (int s = 0; s < c->nscopes; s++) {
    c->scopes[s].reachable = 0;
    c->scopes[s].reach_miscalled = c->scopes[s].reach_called = c->scopes[s].reach_sent = 0;
    comp_touch_scope(c->scopes[s].idx);
  }
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    /* The roots: the top level, a def with no name, initialize, and an
       --ext-entry/--ext-method. Replaced or version entries are reached only
       by calls bound to them. */
    int bound = sc->replaced || sc->attr_version || sc->entry != ENTRY_NONE;
    if (s == 0 || !sc->name || (!bound && is_initialize_name(sc->name)) || sc->is_ext_entry || sc->is_ext_method)
      cr_live_reach(&R->lv, s);
  }
  /* The host of --ext-class copies an object it holds with sp_poly_dup, which
     runs the copy hook of the class (its own, an ancestor's, or an alias). */
  if (g_ext_classes && *g_ext_classes) {
    static const char *const hooks[] = { "initialize_copy", "initialize_dup", "initialize_clone" };
    for (int k = 0; k < c->nclasses; k++) {
      if (comp_class_is_module(c, &c->classes[k])) continue;
      for (int i = 0; i < 3; i++) {
        int mi = comp_method_in_chain(c, k, hooks[i], NULL);
        if (mi >= 0) cr_live_reach(&R->lv, mi);
      }
      /* (and what the switch runs for it, where that is the entry over the hook's versions) */
      for (int i = 1; i < 3; i++) {
        int dc = -1, mi = cplan_copy_hook_fn(c, -1, k, hooks[i], &dc);
        if (mi >= 0) cr_live_reach(&R->lv, mi);
      }
    }
  }
  /* A class method `name` of a class's or module's own is called from
     sp_class_user_name_fn when formatting NoMethodError, with no AST call site. */
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (!sc->is_cmethod || !sc->name || !sp_streq(sc->name, "name") || sc->class_id < 0 || sc->class_id >= c->nclasses ||
        sc->replaced || sc->entry != ENTRY_NONE || is_builtin_reopen(c->classes[sc->class_id].name))
      continue;
    cr_live_call(&R->lv, sc->class_id, "name");
    cr_live_reach(&R->lv, s);
  }
  /* Index name -> ascending linked list of scopes. */
  R->sn_link = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1));
  int *sn_last = NULL;
  for (int t = 0; t < c->nscopes; t++) {
    R->sn_link[t] = -1;
    const char *tn = c->scopes[t].name;
    /* entries and accessor versions are reached by their bound calls or
       table routes; a named entry is the method by name */
    if (!tn || c->scopes[t].attr_version ||
        (c->scopes[t].entry != ENTRY_NONE && c->scopes[t].entry != ENTRY_NAMED)) continue;
    int k = anh_find(&R->sn_set, tn);
    if (k < 0) {
      int old_cap = R->sn_set.cap;
      anh_add(&R->sn_set, tn);
      k = R->sn_set.n - 1;
      if (R->sn_set.cap != old_cap) {
        R->sn_first = sp_xrealloc(R->sn_first, sizeof(int) * (size_t)R->sn_set.cap);
        sn_last = sp_xrealloc(sn_last, sizeof(int) * (size_t)R->sn_set.cap);
      }
      R->sn_first[k] = sn_last[k] = t;
    } else {
      R->sn_link[sn_last[k]] = t;
      sn_last[k] = t;
    }
  }
  free(sn_last);
}

/* Can this fold seed only ever be a BUILTIN? A literal, or an expression whose
   value a literal decides, can never reach a user class's `+`, so a seeded
   `sum` written with one must not keep every `+` in the program alive. Asked
   of the Prism node because compute_reachable runs before inference. */
static int an_seed_is_builtin(const NodeTable *nt, int id) {
  if (id < 0) return 0;
  switch (nt_kind(nt, id)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_StringNode:
    case NK_InterpolatedStringNode: case NK_SymbolNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
    case NK_ArrayNode: case NK_HashNode: case NK_RangeNode:
    case NK_RationalNode: case NK_ImaginaryNode:
      return 1;
    case NK_CallNode: {
      const char *nm = nt_str(nt, id, "name");
      int rcv = nt_ref(nt, id, "receiver");
      if (!nm) return 0;
      /* the Kernel constructors, which name a builtin class and answer one */
      if (rcv < 0 &&
          (sp_streq(nm, "Rational") || sp_streq(nm, "Complex") ||
           sp_streq(nm, "Float") || sp_streq(nm, "Integer") ||
           sp_streq(nm, "String") || sp_streq(nm, "Array")))
        return 1;
      /* arithmetic ON a literal is still a literal's class: `10**30`, `-1`.
         An operator name is the one that does not start like an identifier. */
      if (rcv >= 0 && nm[0] &&
          !((nm[0] >= 'a' && nm[0] <= 'z') || (nm[0] >= 'A' && nm[0] <= 'Z') || nm[0] == '_'))
        return an_seed_is_builtin(nt, rcv);
      return 0;
    }
    default: return 0;
  }
}

/* Mark methods invoked implicitly by AST constructs that have no explicit
   CallNode naming them: CallOrWrite/CallAndWrite reader+writer, case/when/in
   `===`/`==`, reduce/inject symbol ops, sum/step/cycle/div/upto/Range coerce
   and operator callbacks, and pattern matching deconstruct/deconstruct_keys. */
static void cr_mark_implicit_ast_calls(CrReachCtx *R) {
  Compiler *c = R->c;
  const NodeTable *nt = c->nt;
  int typed = R->typed;

  static const NodeKind cw_kinds[2] = { NK_CallOrWriteNode, NK_CallAndWriteNode };
  for (int ki = 0; ki < 2; ki++)
    NT_FOREACH_KIND(nt, cw_kinds[ki], id) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm) continue;
      SP_NAME(wnmn);
      cr_mark_name(R, nm);
      cr_mark_name(R, sp_namef(&wnmn, "%s=", nm));
    }
  cr_drain_bfs(R);

  if (cr_nt_has_kind(nt, NK_WhenNode) || cr_nt_has_kind(nt, NK_InNode)) {
    cr_mark_name(R, "===");
    cr_mark_name(R, "==");
    for (int k = 0; k < c->nclasses; k++) {
      int emi = class_own_cmethod_eqq(c, -1, -1, k);
      if (emi < 0) continue;
      char sk[24];
      snprintf(sk, sizeof sk, "\x01%d", emi);
      cr_mark_token(R, sk);
    }
    cr_drain_bfs(R);
  }

  int has_coerce = cr_sn_first(R, "coerce") >= 0;
  int has_size = cr_sn_first(R, "size") >= 0;
  int done_sum = 0, done_step = 0, done_cycle = 0, done_upto = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    if (sp_streq(nm, "reduce") || sp_streq(nm, "inject")) {
      int an = 0;
      const int *av = nt_call_args(nt, id, &an);
      for (int k = 0; k < an; k++)
        if (nt_kind(nt, av[k]) == NK_SymbolNode && nt_str(nt, av[k], "value"))
          cr_mark_name(R, nt_str(nt, av[k], "value"));
      int blk = nt_call_block_arg(nt, id);
      if (blk >= 0) {
        int ex = nt_ref(nt, blk, "expression");
        if (ex >= 0 && nt_kind(nt, ex) == NK_SymbolNode && nt_str(nt, ex, "value"))
          cr_mark_name(R, nt_str(nt, ex, "value"));
      }
      continue;
    }
    if (!done_sum && sp_streq(nm, "sum")) {
      int rcv = nt_ref(nt, id, "receiver");
      if (rcv < 0 || nt_kind(nt, rcv) != NK_StringNode) {
        int an = 0;
        const int *av = nt_call_args(nt, id, &an);
        if (has_coerce && an_sum_needs_coerce(c, id, typed)) {
          cr_mark_name(R, "coerce");
          cr_mark_name(R, "+");
          done_sum = 1;
        } else if (an >= 1 && av && !an_seed_is_builtin(nt, av[0])) {
          cr_mark_name(R, "+");
          done_sum = 1;
        }
      }
      continue;
    }
    if (has_size && !done_cycle && comp_cycle_asks_size(c, id, typed)) {
      cr_mark_name(R, "size");
      done_cycle = 1;
      continue;
    }
    if (!has_coerce) continue;
    if (!done_step) {
      int an = 0;
      const int *av = nt_call_args(nt, id, &an);
      int aseq = sp_streq(nm, "__aseq_step") && an == 3;
      if (aseq || ((sp_streq(nm, "step") || sp_streq(nm, "%")) && an == 1 && nt_ref(nt, id, "receiver") >= 0)) {
        TyKind at = typed ? comp_ntype(c, av[aseq ? 1 : 0]) : TY_UNKNOWN;
        if (!typed || ty_is_untyped(at) || ty_is_object(at)) {
          cr_mark_name(R, "coerce");
          done_step = 1;
        }
        continue;
      }
    }
    if (sp_streq(nm, "pow")) { cr_mark_name(R, "**"); continue; }
    int dm = sp_streq(nm, "divmod");
    if (dm || sp_streq(nm, "div") || sp_streq(nm, "quo") || sp_streq(nm, "fdiv")) {
      cr_mark_name(R, "/");
      if (dm || sp_streq(nm, "div")) cr_mark_name(R, "floor");
      if (dm) { cr_mark_name(R, "*"); cr_mark_name(R, "-"); }
      continue;
    }
    if (!done_upto && (is_upto_name(nm) || sp_streq(nm, "downto"))) {
      cr_mark_name(R, "coerce");
      cr_mark_name(R, "<=>");
      cr_mark_name(R, ">");
      cr_mark_name(R, "<");
      done_upto = 1;
    }
  }

  if (has_coerce || cr_sn_first(R, "<=>") >= 0) {
    int has_range = cr_nt_has_kind(nt, NK_RangeNode);
    if (!has_range)
      NT_FOREACH_KIND(nt, NK_ConstantReadNode, id)
        if (nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), "Range")) { has_range = 1; break; }
    if (has_range) { cr_mark_name(R, "coerce"); cr_mark_name(R, "<=>"); }
  }
  if (cr_cmp_answers_object(c, typed, cr_sn_first(R, "<=>"), R->sn_link)) { cr_mark_name(R, ">"); cr_mark_name(R, "<"); }
  cr_drain_bfs(R);

  if (cr_nt_has_kind(nt, NK_ArrayPatternNode) || cr_nt_has_kind(nt, NK_FindPatternNode))
    cr_mark_name(R, "deconstruct");
  if (cr_nt_has_kind(nt, NK_HashPatternNode))
    cr_mark_name(R, "deconstruct_keys");
  cr_drain_bfs(R);
}

enum { CR_CONV_HASH = 1, CR_CONV_REGEXP = 2, CR_CONV_RAT = 4, CR_CONV_CPX = 8 };
static unsigned cr_conv_def_bit(const char *nm) {
  if (!nm) return 0;
  if (sp_streq(nm, "to_hash")) return CR_CONV_HASH;
  if (sp_streq(nm, "to_regexp")) return CR_CONV_REGEXP;
  if (sp_streq(nm, "to_r") || sp_streq(nm, "to_int")) return CR_CONV_RAT;
  if (sp_streq(nm, "to_c")) return CR_CONV_CPX;
  return 0;
}

/* Does a warn of the program take a category that may be an object to convert with #to_sym: one that is no literal,
   or one that a `**` may give? */
int warn_category_may_convert(Compiler *c) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (!nt_str(nt, id, "name") || !sp_streq(nt_str(nt, id, "name"), "warn")) continue;
    int args = nt_ref(nt, id, "arguments"), an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an < 1 || nt_kind(nt, av[an - 1]) != NK_KeywordHashNode) continue;
    int en = 0;
    const int *el = nt_arr(nt, av[an - 1], "elements", &en);
    for (int e = 0; e < en; e++) {
      if (nt_kind(nt, el[e]) == NK_AssocSplatNode) return 1;
      int key = nt_ref(nt, el[e], "key"), val = nt_ref(nt, el[e], "value");
      if (key < 0 || val < 0) continue;
      if (nt_kind(nt, key) == NK_SymbolNode && !sp_streq(nt_str(nt, key, "value"), "category")) continue;
      NodeKind vk = nt_kind(nt, val);
      if (vk != NK_SymbolNode && vk != NK_StringNode && vk != NK_NilNode) return 1;
    }
  }
  return 0;
}
/* Is call id a sub or gsub given a replacement, which may be an object that converts through #to_hash? */
static int sub_with_replacement(const NodeTable *nt, int id, const char *nm) {
  int ac = 0;
  const int *av = is_substitution(nm) || sp_streq(nm, "sub!") || sp_streq(nm, "gsub!") ? nt_call_args(nt, id, &ac) : NULL;
  if (ac != 2) return 0;
  NodeKind k = nt_kind(nt, av[1]);
  return k != NK_StringNode && k != NK_InterpolatedStringNode && k != NK_HashNode && k != NK_KeywordHashNode;
}
/* Record which implicit conversion bridges the program needs (Kernel#Integer,
   Float, Rational, Complex, format/printf/%, Hash/Regexp/Time conversions,
   native String args, json) and mark their target conversion methods live. */
static void cr_mark_implicit_conversions(CrReachCtx *R) {
  Compiler *c = R->c;
  const NodeTable *nt = c->nt;
  int typed = R->typed;
  int prog_int_conv = cr_has_or_names(R, "to_int") || cr_has_or_names(R, "to_i");
  int prog_flt_conv = prog_int_conv || cr_has_or_names(R, "to_f");

  int has_kint = 0, has_kflt = 0, has_hmerge = 0, has_kcap = 0, has_kenc = 0;
  int has_tryconv = 0, has_krat = 0, has_kcpx = 0, has_dkey = 0, has_eqcall = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    if (!has_kcap || !has_kenc) new_call_conversions(c, id, &has_kcap, &has_kenc);
    /* a Data's keyword key may be an object that converts through its #to_str (rb_check_id) */
    if (!has_dkey && sp_streq(nm, "define")) {
      int dr = nt_ref(nt, id, "receiver");
      const char *dn = dr >= 0 ? key_name(c, dr) : NULL;
      if (dn && sp_streq(dn, "Data")) has_dkey = 1;
    }
    /* setrlimit needs the boxed #to_int row too: rlim_t may be unsigned. */
    if (sp_streq(nm, "Integer") || (prog_int_conv && sp_streq(nm, "setrlimit"))) has_kint = 1;
    else if (sp_streq(nm, "Rational") && nt_ref(nt, id, "receiver") < 0) has_krat = 1;
    else if (sp_streq(nm, "Float")) has_kflt = 1;
    else if (sp_streq(nm, "merge") || sp_streq(nm, "merge!") || (!has_hmerge && sub_with_replacement(nt, id, nm)) || sp_streq(nm, "update") || sp_streq(nm, "Hash") ||
             sp_streq(nm, "replace") || nt_is_hash_brackets(nt, id) ||
             ((sp_streq(nm, "transform_keys") || sp_streq(nm, "transform_keys!")) && nt_ref(nt, id, "arguments") >= 0) ||
             sp_streq(nm, "<") || sp_streq(nm, "<=") || sp_streq(nm, ">") || sp_streq(nm, ">=")) has_hmerge = 1;
    else if (sp_streq(nm, "try_convert")) has_tryconv = 1;
    else if (sp_streq(nm, "Complex")) has_kcpx = 1;
    else if (!has_eqcall && (sp_streq(nm, "==") || sp_streq(nm, "!=") || sp_streq(nm, "eql?"))) has_eqcall = 1;
    else if (((!has_kflt && prog_flt_conv) || (!has_kint && prog_int_conv)) &&
             (is_format_alias(nm) || is_printf_name(nm) ||
              (sp_streq(nm, "%") && format_recv_maybe_string(c, id, typed)))) {
      if (prog_flt_conv) has_kflt = 1;
      if (prog_int_conv) has_kint = 1;
    }
  }

  /* a Numeric of the program's own converts through its #to_f wherever a
     Float argument is taken (Math.sqrt(big_decimal)): the same bridge */
  int has_unum = 0, ndk = 0;
  const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk && !has_unum; dh++) NT_FOREACH_KIND(nt, dk[dh], cid) {
    int sup = class_def_is_class(nt, cid) ? class_def_super(nt, cid) : -1;
    const char *sn = sup >= 0 ? key_name(c, sup) : NULL;
    if (sn && sp_streq(sn, "Numeric")) { has_unum = 1; break; }
  }
  /* a method_missing that answers an implicit #to_int or #to_str, by its helper, which the bridge calls */
  int mm_int = cr_sn_first(R, "__mmc to_int") >= 0, mm_str = cr_sn_first(R, "__mmc to_str") >= 0;
  c->uses_kconv = has_kint || has_kflt || has_unum || mm_int || mm_str;

  int has_kwsplat = 0;
  NT_FOREACH_KIND(nt, NK_AssocSplatNode, sid)
    if (nt_ref(nt, sid, "value") >= 0) { has_kwsplat = 1; break; }

  unsigned conv_defs = 0;
  NT_FOREACH_KIND(nt, NK_DefNode, did) conv_defs |= cr_conv_def_bit(nt_str(nt, did, "name"));
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, aid) {
    int nn = nt_ref(nt, aid, "new_name");
    if (nn >= 0) conv_defs |= cr_conv_def_bit(nt_str(nt, nn, "value"));
  }

  int has_to_hash = (conv_defs & CR_CONV_HASH) || an_prog_names_method("to_hash");
  int has_to_regexp = (conv_defs & CR_CONV_REGEXP) || an_prog_names_method("to_regexp");
  c->uses_kw_to_hash = (has_kwsplat || has_hmerge || has_tryconv || has_eqcall) && has_to_hash;
  c->uses_to_hash_eq = has_eqcall && has_to_hash;
  c->uses_re_conv = has_tryconv && has_to_regexp;
  c->uses_rat_conv = has_krat && ((conv_defs & CR_CONV_RAT) || an_prog_names_method("to_r") || an_prog_names_method("to_int"));
  c->uses_time_conv = 0;
  if (an_user_defines_method(c, "to_r") || an_user_defines_method(c, "to_int"))
    NT_FOREACH_KIND(nt, NK_ConstantReadNode, tid)
      if (nt_str(nt, tid, "name") && sp_streq(nt_str(nt, tid, "name"), "Time")) { c->uses_time_conv = c->uses_rat_conv = 1; break; }
  c->uses_c_conv = has_kcpx && ((conv_defs & CR_CONV_CPX) || an_prog_names_method("to_c"));

  c->uses_sym_conv = (c->has_conv_mm || an_prog_names_method("to_sym") || an_scopes_named_first(c, "to_sym") >= 0) &&
                     warn_category_may_convert(c);

  if (has_kint) { cr_mark_conv(R, "to_int"); cr_mark_conv(R, "to_str"); cr_mark_conv(R, "to_i"); }
  if (has_dkey || has_kenc || mm_str) cr_mark_conv(R, "to_str");
  /* a native binding's String parameter, or one of its rest, takes a program object through #to_str */
  for (int k = 0; k < c->n_native_methods; k++) {
    const NativeMethod *m = &c->native_methods[k];
    int str = m->rest;
    for (int a = 0; !str && a < m->nargs; a++) str = m->args[a] && sp_streq(m->args[a], "string");
    if (str) { cr_mark_conv(R, "to_str"); break; }
  }
  if (has_kcap || mm_int || cr_sn_first(R, "to_int") >= 0) cr_mark_conv(R, "to_int");
  if (has_kflt || has_unum) cr_mark_conv(R, "to_f");
  if (c->uses_kw_to_hash) {
    cr_mark_conv(R, "to_hash");
    /* The class conversion dispatcher calls the no-block function. */
    for (int t = cr_sn_first(R, "to_hash"); t >= 0; t = R->sn_link[t]) {
      if (!c->scopes[t].is_cmethod || !c->scopes[t].yields || c->scopes[t].replaced) continue;
      int fn = cplan_arm_fn(c, t);
      if (fn >= 0 && !c->scopes[fn].reachable) cr_live_reach(&R->lv, fn);
    }
  }
  if (c->uses_blk_conv) cr_mark_conv(R, "to_proc");
  if (c->uses_re_conv) cr_mark_conv(R, "to_regexp");
  if (c->uses_rat_conv) { cr_mark_conv(R, "to_r"); cr_mark_conv(R, "to_int"); }
  if (c->uses_c_conv) cr_mark_conv(R, "to_c");
  if (c->uses_sym_conv) cr_mark_conv(R, "to_sym");
  cr_drain_bfs(R);
  if (sp_feature_required("json")) {
    cr_mark_name(R, "to_json");
    cr_drain_bfs(R);
  }
}

static int cr_alias_side_live(const CrReachCtx *R, const char *nm, int ci, int asg) {
  if (!nm) return 0;
  if (cn_live(&R->cn_set, nm)) return 1;
  for (int t = cr_sn_first(R, nm); t >= 0; t = R->sn_link[t])
    if (R->c->scopes[t].reachable && cr_alias_side(R->c, t, ci, asg)) return 1;
  return 0;
}

static int cr_alias_propagate_one(CrReachCtx *R, const ClassInfo *cls, int ci, int i,
                                  const char *nm, int is_new, int named) {
  /* (a class's instance alias names no class method: one of its name may be the macro that made the alias) */
  int inst = nm && !(cls->alias_sg && cls->alias_sg[i]) && !comp_class_is_module(R->c, cls);
  SP_NAME(ib);
  int prev_qtail = R->qtail, prev_cn = R->cn_n;
  if (!cr_alias_mark_own(&R->lv, cls, ci, i, nm, is_new, named))
    cr_mark_token(R, inst ? sp_namef(&ib, "\x03%s", nm) : cr_name_mark(&ib, nm));
  int grew = (R->qtail > prev_qtail || R->cn_n > prev_cn);
  cr_drain_bfs(R);
  return grew;
}

/* Fixed-point propagation for synthesized protocol helpers (`__enum_to_a`,
   `__noarg to_s`), aliases (no scope of their own), and prepend/include
   shadow chains. */
static void cr_propagate_aliases_and_prep(CrReachCtx *R) {
  Compiler *c = R->c;
  for (int changed = 1; changed;) {
    changed = 0;
    for (int t = 0; t < c->nscopes; t++) {
      const char *proto = NULL;
      const Scope *st = &c->scopes[t];
      int live = 0;
      if (st->reachable || st->entry || !st->name || st->replaced) continue;
      /* (the generator over #each also by the arm a send of a computed name has, "\x02first", which reads the boxed
         receiver through it as a written call does) */
      int gen = sp_streq(st->name, "__to_enum#each") || sp_streq(st->name, "__to_win_enum#each");
      for (int i = 0; !live && synth_stands_for(st->name, i, &proto); i++) {
        SP_NAME(arm);
        live = cn_live(&R->cn_set, proto) || (gen && anh_has(&R->cn_set, sp_namef(&arm, "\x02%s", proto)));
      }
      if (!live && st->class_id >= 0 && sp_streq(st->name, "__enum_to_a") &&
          comp_method_in_chain(c, st->class_id, "each", NULL) < 0)
        for (int i = 0; !live && (proto = extend_enumerable_name(i)) != NULL; i++) live = cn_live(&R->cn_set, proto);
      if (!live) continue;
      int prev_qtail = R->qtail;
      cr_mark_name(R, st->name);
      if (R->qtail > prev_qtail) changed = 1;
      cr_drain_bfs(R);
    }
    for (int ci = 0; ci < c->nclasses; ci++) {
      ClassInfo *cls = &c->classes[ci];
      for (int i = 0; i < cls->naliases; i++) {
        int asg = cls->alias_sg && cls->alias_sg[i];
        if (!R->lv.all && R->lv.pend_c[ci] != -2 && (asg ? R->lv.held_c[ci] : R->lv.held_i[ci])) continue;
        const char *an = cls->alias_new[i], *ao = cls->alias_old[i];
        int an_live = cr_alias_side_live(R, an, ci, asg);
        int ao_live = cr_alias_side_live(R, ao, ci, asg);
        if (an_live && cr_alias_propagate_one(R, cls, ci, i, ao, 0, 1)) changed = 1;
        if (ao_live && cr_alias_propagate_one(R, cls, ci, i, an, 1, cr_sn_first(R, an) >= 0)) changed = 1;
      }
      for (int i = 0; i < cls->nprep_chain; i++) {
        const char *pf = cls->prep_from[i]; /* user-facing name, e.g. "hi" */
        const char *pt = cls->prep_to[i];   /* shadow name, e.g. "__prep 0 hi" */
        if (!pf || !pt) continue;
        int cside = strncmp(pf, "self.", 5) == 0;   /* a class method's chain */
        if (cside) pf += 5;
        int pf_in_called = cside ? (cn_plain(&R->cn_set, pf) || cn_counted(&R->cn_set, pf, 0)) : cn_live(&R->cn_set, pf);
        if (!pf_in_called)
          for (int t = cr_sn_first(R, pf); t >= 0; t = R->sn_link[t])
            if (c->scopes[t].reachable && (!cside || c->scopes[t].is_cmethod)) { pf_in_called = 1; break; }
        if (!pf_in_called) continue;
        int prev_qtail = R->qtail;
        /* A class's include shadow is local to it; module chains can still be copied into other owners. */
        int t = cside || comp_class_is_module(c, cls) ? -1 : call_target(c, -1, ci, pt, CT_OWN, NULL);
        if (t >= 0 && c->scopes[t].shadow == SHADOW_INC && !c->scopes[t].replaced) cr_live_reach(&R->lv, t);
        else cr_mark_name(R, pt);
        if (R->qtail > prev_qtail) { changed = 1; cr_drain_bfs(R); }
      }
    }
  }
}

/* What compute_reachable_once takes as reached beside what the tree reaches (an_reach_ask): names, and scopes */
static const ANameHash *g_cr_also;
static const unsigned char *g_cr_also_sc;
static void compute_reachable_once(Compiler *c, int typed) {
  cr_implied_begin();
  cr_hook_memo_reset();   /* the entries and the typed filter the lists read change only between calls */
  mtab_enter(c);   /* (a scan of every call's name) */

  CrReachCtx R = {0};
  R.c = c;
  R.typed = typed;
  R.scope_calls = sp_xcalloc((size_t)c->nscopes, sizeof(char **));
  R.sc_n        = sp_xcalloc((size_t)c->nscopes, sizeof(int));
  R.sc_cap      = sp_xcalloc((size_t)c->nscopes, sizeof(int));
  R.queue       = sp_xmalloc((size_t)(c->nscopes ? c->nscopes : 1) * sizeof(int));

  cr_mark_ext_exports(c);
  cr_live_begin(&R.lv, c, R.queue, &R.qtail);
  R.lv.typed = typed == 2;
  if (R.lv.typed) {
    anh_free_owned(&g_cr_live_dyn_typed);
    R.lv.dyn = &g_cr_live_dyn_typed;
  }
  ic_begin(c, typed);
  if (typed == 2) { g_cr_typed = &c->ic->class_only; cplan_targets_drop(); }
  else {
    g_cr_untyped = &c->ic->class_only;
    /* (a local only literals write may be typed as more, by what is pushed on it: the settled census goes by the type) */
    if (g_cr_asking) cr_literal_locals_drop();
    else cr_literal_locals_build(c);
  }

  cr_collect_scopes(&R);
  cr_seed_roots_and_index(&R);
  for (int s = 0; g_cr_also_sc && s < c->nscopes; s++) if (g_cr_also_sc[s]) cr_live_reach_as(&R.lv, s, 1);
  for (int i = 0; g_cr_also && i < g_cr_also->n; i++) cr_mark_name(&R, g_cr_also->key[i]);
  cr_drain_bfs(&R);
  cr_mark_implicit_ast_calls(&R);
  cr_mark_implicit_conversions(&R);
  cr_propagate_aliases_and_prep(&R);

  for (int i = 0; i < R.cn_n; i++) free(R.called_names[i]);
  free(R.called_names);
  anh_free(&R.cn_set); anh_free(&R.sn_set); free(R.sn_first); free(R.sn_link);
  cr_fwd_arrived_set(&R.fw_seen, R.fw_all, R.fw_parked.n > 0);
  g_fwd_any_name = R.fw_all;
  anh_free(&R.fw_seen); anh_free(&R.fw_parked); free(R.fw_park); free(R.fw_ready);
  for (int i = 0; i < R.fw_n; i++) free(R.fw_names[i]);
  free(R.fw_names);

  ic_end(c);
  cr_live_end(&R.lv);
  for (int s = 0; s < c->nscopes; s++) {
    for (int i = 0; i < R.sc_n[s]; i++) free(R.scope_calls[s][i]);
    free(R.scope_calls[s]);
    refuse_native_singleton_reopen(c, &c->scopes[s]);
  }
  free(R.scope_calls); free(R.sc_n); free(R.sc_cap); free(R.queue);
  mtab_leave(c);
  cr_hook_memo_reset();
  if (typed) c->reach_passes++;
}
/* What compute_reachable would reach on the tree as it stands, were the names of `also` called and the scopes of
   `roots` reached too: 1 in live[s] for each scope s. Only an answer: what the last compute_reachable
   said of the program stays as it was, but for the names it opens (g_cr_live_dyn, g_cr_live_adm), which only grow. */
void an_reach_ask(Compiler *c, const ANameHash *also, const unsigned char *roots, unsigned char *live) {
  int ns = c->nscopes, nc = c->nclasses, dead_n = g_dead_init_n;
  int (*sf)[4] = sp_xmalloc(sizeof *sf * (size_t)(ns + 1)), (*cf)[4] = sp_xmalloc(sizeof *cf * (size_t)(nc + 1));
  for (int s = 0; s < ns; s++) {
    const Scope *q = &c->scopes[s];
    sf[s][0] = q->reachable; sf[s][1] = q->reach_miscalled; sf[s][2] = q->reach_called; sf[s][3] = q->reach_sent;
  }
  for (int k = 0; k < nc; k++) {
    const ClassInfo *q = &c->classes[k];
    cf[k][0] = q->unreferenced; cf[k][1] = q->no_instance; cf[k][2] = q->no_class_value; cf[k][3] = q->live_sides;
  }
  g_dead_init_n = 0;   /* (no constant's value is left out: its marks are the last tree's) */
  g_cr_also = also; g_cr_also_sc = roots; g_cr_asking = 1;
  compute_reachable_once(c, 0);
  cr_implied_end();
  g_cr_also = NULL; g_cr_also_sc = NULL; g_cr_asking = 0;
  g_dead_init_n = dead_n;
  for (int s = 0; s < ns; s++) {
    Scope *q = &c->scopes[s];
    live[s] = q->reachable != 0;
    q->reachable = sf[s][0]; q->reach_miscalled = sf[s][1]; q->reach_called = sf[s][2]; q->reach_sent = sf[s][3];
    comp_touch_scope(q->idx);
  }
  for (int k = 0; k < nc; k++) {
    ClassInfo *q = &c->classes[k];
    if (q->unreferenced != cf[k][0]) c->cls_pool_gen++;
    q->unreferenced = cf[k][0]; q->no_instance = cf[k][1]; q->no_class_value = cf[k][2]; q->live_sides = cf[k][3];
    comp_touch_class(q->idx);
  }
  free(sf); free(cf);
}

/* Mark each user class whose exact cls_id can appear at runtime. A poly value
   carries class C's cls_id only if a C instance was minted: `C.new`,
   `C.allocate`, `raise C` (exception construct), or a `Struct.new`-defined C.
   `dup`/`clone` copy an existing C value (propagate, never originate) and a
   subclass D mints cls_id D (not C), so neither marks C. `Marshal.load` /
   `Marshal.restore` can mint *any* user class, as can `.new` on a dynamic Class
   value -- either disables the gating (every class kept) so we never drop a
   live arm. Conservative by construction: this is a whole-program scan (it does
   not require the origination site to be reachable), so it only over-marks,
   never under-marks. The poly-dispatch switch reads `instantiated` to skip the
   `case` arm of a class no value can be (codegen_call.c). */
/* Is the Marshal module read as a value anywhere: a constant read that is not
   the receiver of Marshal's own dump or load? Any other call on it may answer
   the module (`Marshal.freeze`, `itself`, `then`, `tap`). Only then can a
   receiver the types cannot name hold it. */
static int marshal_read_as_value(Compiler *c) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  NT_FOREACH_KIND(nt, NK_ConstantReadNode, id) {
    const char *nm = key_name(c, id);
    if (!is_marshal_const(nm)) continue;
    int p = par[id];
    const char *meth = p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id ? nt_str(nt, p, "name") : NULL;
    if (!meth || !(is_marshal_dump(nm, meth) || is_object_loader(nm, meth, 1))) return 1;
  }
  return 0;
}

/* Can the block of call `call` run with another self: instance_eval and
   class_eval and their kin, a method definition, a Class.new, Struct.new
   or Data.define body, a proc or lambda a later instance_exec may run, or
   a block a method of the program takes (which may pass it on to one)? */
static int self_rebinding_block(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *n = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
  if (!n) return 1;
  if (is_instance_eval_family(n) || sp_streq(n, "class_eval") || sp_streq(n, "class_exec") ||
      sp_streq(n, "module_eval") || sp_streq(n, "module_exec") || sp_streq(n, "define_method") ||
      sp_streq(n, "define_singleton_method") || sp_streq(n, "new") || sp_streq(n, "define") ||
      sp_streq(n, "proc") || sp_streq(n, "lambda") || sp_streq(n, "public_send") ||
      sp_streq(n, "send") || sp_streq(n, "__send__")) return 1;
  for (int s = 1; s < c->nscopes; s++)
    if (c->scopes[s].name && !c->scopes[s].is_proc_form && sp_streq(c->scopes[s].name, n)) return 1;
  return 0;
}

/* Twice: `early`, before the type fixpoint, so that the return type a poly
   receiver's call unifies over its candidates (analyze_infer.c) leaves out a
   class no reachable code constructs -- a dead FFI wrapper's `Vector2.new`
   put Vector2's float `x` into every `x` read in the program, and a Struct
   field read beside it went poly (#4460); and again after it, when a `.new`
   on a receiver the types can name as a Class value can be told from one
   that cannot. The early pass has no types, so it takes every `.new` on a
   non-constant receiver as the dynamic case and keeps every class (and a
   `[]` on one as building every Array or Hash subclass): it can only
   over-mark relative to the late pass, and the late pass can only
   un-mark, so an arm codegen drops was never in the inferred union. */
void compute_instantiated(Compiler *c, int early) {
  const NodeTable *nt = c->nt;
  int disable = 0, marshal_val = -1;   /* marshal_val: Marshal is read as a value (found on first need) */
  int cv_aref = 0;   /* early: a reachable `[]` may build on a Class value */
  /* The early pass writes ctor_reachable and leaves `instantiated` as the
     fixpoint has always seen it (unset); the late pass writes both. */
  int *keep = NULL;
  if (early) { keep = (int *)sp_xmalloc(sizeof(int) * (size_t)(c->nclasses ? c->nclasses : 1)); for (int k = 0; k < c->nclasses; k++) keep[k] = c->classes[k].instantiated; }
  for (int k = 0; k < c->nclasses; k++) c->classes[k].instantiated = 0;
  /* Struct classes: conservatively live (their instances flow as poly). A
     native (C-backed) class too: its instances can be minted on the C side
     and handed back boxed through a :any binding, with no `.new` in the
     program for this census to see, and a class it left uninstantiated had
     its arms dropped from every poly dispatch (#4504). */
  /* (forced after the scan, which records what it saw in ctor_site first) */
  for (int id = 0; id < nt->count && !disable; id++) {
    /* super in a reachable `self.new` constructs the receiving class: this
       one, or a descendant inheriting the method */
    /* and so does a super in a reachable `self.exception` of an Exception
       class, which desugar_exception_super_new spells `self.new` after
       this early pass (a super it keeps raises, building nothing: marked
       all the same, as the early pass may over-mark) */
    if (comp_super_is_class_new(c, id) || allocate_super_reaches_class(c, id) ||
        (early && exc_super_in_exception_cmethod(c, id))) {
      Scope *encl = comp_scope_of(c, id);
      if (encl && encl->reachable)
        for (int k = 0; k < c->nclasses; k++)
          if (k == encl->class_id || is_descendant(c, k, encl->class_id))
            c->classes[k].instantiated = 1;
      continue;
    }
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *name = call_node_own_name(nt, id);
    if (!name) continue;
    int recv = nt_ref(nt, id, "receiver");
    /* A class selected before a splat length dispatch also builds its subclass. */
    if (!cv_aref && sp_streq(name, "__class#aref")) {
      Scope *encl = comp_scope_of(c, id);
      if (!encl || encl->reachable) cv_aref = 1;
    }
    /* Marshal.load / Marshal.restore -> any class can be minted. Only from a
       method something reaches: date's `Date._load` loads with Marshal, and
       a program that required date but never called Marshal kept every
       class, with each one's methods and every poly arm (#10592). */
    if (recv >= 0 && (sp_streq(name, "load") || sp_streq(name, "restore"))) {
      NodeKind rk = nt_kind(nt, recv);
      const char *rn = key_name(c, recv);
      Scope *encl = comp_scope_of(c, id);
      if (rk == NK_ConstantReadNode && rn && sp_streq(rn, "Marshal") && (!encl || encl->reachable)) {
        disable = 1; break;
      }
      /* the same on a receiver that may hold the Marshal module (`m.load(s)`
         with Marshal handed in as an argument), when the program reads
         Marshal as a value anywhere */
      if (rk != NK_ConstantReadNode && (!encl || encl->reachable) &&
          (comp_ntype(c, recv) == TY_CLASS || comp_ntype(c, recv) == TY_POLY || comp_ntype(c, recv) == TY_UNKNOWN)) {
        if (marshal_val < 0) marshal_val = marshal_read_as_value(c);
        if (marshal_val) { disable = 1; break; }
      }
    }
    /* allocate on the method's own class, or `self.class.new(...)` in one of
       its instance methods: that class, and each subclass the method can run
       for. date's Infinity#abs builds `self.class.new`; reachable through
       any `abs`, it read as a Class known only at run time and kept every
       class of the program (#10592). */
    {
      int oc = allocate_on_own_class(c, id);
      if (oc < 0 && sp_streq(name, "new")) oc = self_class_base_ci(c, recv);
      /* (...and in a reopened builtin, whose `self.class.allocate`, or bare
         allocate in a class method, is the class value's: each subclass of
         the program's the method can run for) */
      if (oc < 0 && is_allocate_name(name) && (cplan_class_value_allocate(c, id) || self_class_base_ci(c, recv) >= 0)) {
        Scope *as = comp_scope_of(c, id);
        if (as && as->class_id >= 0 && as->class_id < c->nclasses && is_builtin_reopen(c->classes[as->class_id].name))
          oc = as->class_id;
      }
      if (oc >= 0) {
        Scope *encl = comp_scope_of(c, id);
        if (!encl || encl->reachable)
          for (int k = 0; k < c->nclasses; k++)
            if (k == oc || is_descendant(c, k, oc)) c->classes[k].instantiated = 1;
        continue;
      }
    }
    /* a Class value's `k[..]` builds an instance of each Array or Hash
       subclass it may hold (cplan_cv_ctor). Ahead of the fixpoint no type
       tells a Class receiver from an indexed one, nor which classes it
       holds, so a reachable `[]` of that shape (cplan_cv_ctor_shape) may
       build any of them: they are marked once, after the scan, as a `.new`
       on such a receiver keeps every class. Left to the late pass, a
       subclass that `pick(0)[1, 2]` alone builds was out of the census the
       fixpoint and the desugars read, and `b[0] += 10` on a box holding one
       skipped its own `[]` and `[]=` (#11501). */
    if (early ? !cv_aref && cplan_cv_ctor_shape(c, id) == CVC_AREF : cplan_cv_ctor(c, id) == CVC_AREF) {
      Scope *encl = comp_scope_of(c, id);
      if (!encl || encl->reachable) {
        if (early) cv_aref = 1;
        else
          for (int k = 0; k < c->nclasses; k++)
            if (cplan_cv_ctor_builds(c, id, k)) c->classes[k].instantiated = 1;
      }
    }
    /* (...as one on a boxed value that may be such a class does) */
    else if (!early && c->has_arysub && nt_name_is(nt, id, SYM_AREF)) {
      Scope *encl = comp_scope_of(c, id);
      if (!encl || encl->reachable)
        for (int k = 0; k < c->nclasses; k++)
          if (cplan_boxed_aref_builds(c, id, k)) c->classes[k].instantiated = 1;
    }
    /* `self.new(...)` in a class method builds what a bare `new(...)` there
       builds (below), and only from a method something reaches. In a block
       that may run on another self (`Other.instance_eval { self.new }`, a
       `Class.new` body, a lambda, a block a program method takes): the
       dynamic case below. */
    if (recv >= 0 && nt_kind(nt, recv) == NK_SelfNode && sp_streq(name, "new")) {
      Scope *encl = comp_scope_of(c, id);
      const int *par = encl && encl->is_cmethod ? comp_parent_map(c) : NULL;
      int in_block = 0, p = par ? par[id] : -1;
      for (int d = 0; p >= 0 && p != encl->def_node && d < 256; p = par[p], d++)
        if (nt_kind(nt, p) == NK_LambdaNode || (nt_kind(nt, p) == NK_BlockNode && self_rebinding_block(c, par[p]))) {
          in_block = 1; break;
        }
      /* (a walk that stops short of the def: the dynamic case too) */
      if (par && p >= 0 && p != encl->def_node) in_block = 1;
      if (encl && encl->class_id >= 0 && encl->is_cmethod && !in_block) {
        if (encl->reachable)
          for (int k = 0; k < c->nclasses; k++)
            if (k == encl->class_id || is_descendant(c, k, encl->class_id)) c->classes[k].instantiated = 1;
        continue;
      }
    }
    /* C.new / C.allocate */
    if (recv >= 0 && (sp_streq(name, "new") || sp_streq(name, "allocate"))) {
      NodeKind rk = nt_kind(nt, recv);
      if (nt_is_const_ref_kind(rk)) {
        /* (the class the node names: an alias's, `M::Top2.new`) */
        int ci = const_node_class_index(c, recv);
        /* A construction inside a method nothing reaches mints nothing:
           compute_reachable has run, and its answer is conservative (every
           method whose name is mentioned anywhere is reachable), so a site
           it leaves dead is dead. A dead FFI wrapper's `Vector2.new` used to
           make Vector2 an arm of every `x` / `y` dispatch in the program,
           and the float it returns widened an unrelated hot loop's Struct
           field reads to poly (#4460). */
        Scope *encl = comp_scope_of(c, id);
        /* (an `allocate` of the program's own is a method like any other, and
           makes no object of the class or module it is called on) */
        int own = ci >= 0 && sp_streq(name, "allocate") && cplan_own_allocate(c, id, ci);
        if (ci >= 0 && !own && (!encl || encl->reachable)) c->classes[ci].instantiated = 1;
        /* a constant holding a class value (`K = make`) is a Class value
           known only at run time, as a variable's below; ahead of the
           fixpoint, one whose writes may hold a class (no slot type yet) */
        else if (ci < 0 && (early ? class_recv_may_be_dynamic(c, recv) : class_recv_is_dynamic(c, recv))) { disable = 1; break; }
        /* an unknown constant is a builtin (Array.new, ...) -- not a user arm */
      }
      else if (early || comp_ntype(c, recv) == TY_CLASS || comp_ntype(c, recv) == TY_POLY ||
               (comp_ntype(c, recv) == TY_UNKNOWN && (!comp_scope_of(c, id) || comp_scope_of(c, id)->reachable))) {
        /* `klass.new` on a dynamic Class value -- typed TY_CLASS, or a poly
           value that is a Class at run time (`REG["c"].new`, #2888): the class
           is unresolvable at compile time, so keep every class instantiated
           (its constructor and methods must exist for the runtime dispatch).
           A reachable receiver whose type is not known yet may be one too: a
           parameter seeded `untyped` that its call sites hand a Class (#9208). */
        disable = 1; break;
      }
    }
    /* bare `new(...)` (no receiver) inside a class/singleton method (`def
       self.foo; ...; new(...); end`) is implicit `self.new(...)`, i.e. the
       enclosing class -- e.g. doom's `Texture.parse_texture` builds each
       Texture via a bare `new(name, ...)`. Missing this meant such a
       class's `instantiated` flag never got set unless some other call
       site also did `Texture.new` explicitly -- so a poly-array element
       member-read dispatch silently dropped its case arm, reading back
       nil/0 for every field of an otherwise fully-constructed object.
       Class methods only: inside an *instance* method bare `new` is not
       Class#new (Ruby raises NameError unless a method `new` is in
       scope), so it must not mark the class instantiated. */
    if (recv < 0 && sp_streq(name, "new")) {
      Scope *encl = comp_scope_of(c, id);
      /* the singleton method is inherited: it builds the receiving class,
         this one or a descendant (cmethod_super_receiving_class) */
      if (encl && encl->class_id >= 0 && encl->is_cmethod && encl->reachable)
        for (int k = 0; k < c->nclasses; k++)
          if (k == encl->class_id || is_descendant(c, k, encl->class_id)) c->classes[k].instantiated = 1;
    }
    /* raise Cls / raise Cls, msg : constructs an instance of Cls */
    if (recv < 0 && sp_streq(name, "raise")) {
      int ran; const int *rav = nt_call_args(nt, id, &ran);
      if (ran >= 1 && rav) {
        NodeKind ak = nt_kind(nt, rav[0]);
        if (nt_is_const_ref_kind(ak) && !const_writes_may_hold_class(c, rav[0])) {
          int ci = const_node_class_index(c, rav[0]);
          if (ci >= 0) c->classes[ci].instantiated = 1;
        }
        /* `raise k, msg` on a Class value (`k = WidgetError`): the runtime
           builds whichever exception class k holds, so each one of the
           program's may be an instance */
        else if (rav[0] >= 0 && (early || comp_ntype(c, rav[0]) == TY_CLASS || comp_ntype(c, rav[0]) == TY_POLY ||
                                 comp_ntype(c, rav[0]) == TY_UNKNOWN)) {
          Scope *encl = comp_scope_of(c, id);
          if (!encl || encl->reachable)
            for (int k = 0; k < c->nclasses; k++)
              if (class_is_exc_subclass(c, k)) c->classes[k].instantiated = 1;
        }
      }
    }
  }
  /* The object a `rescue ... => e` binds is built at the clause when the
     exception was raised with none (Thread#raise, Fiber#raise,
     Timeout.timeout(n, Cls) and the runtime's own raises take a class, not an
     object): a binding typed as a program exception class is handed an
     instance of the class the clause names, or a subclass of it, which no
     `new` of the program writes (emit_rescue). */
  if (!early && !disable)
    NT_FOREACH_KIND(nt, NK_RescueNode, id) {
      int ref = nt_ref(nt, id, "reference");
      if (ref < 0 || nt_kind(nt, ref) != NK_LocalVariableTargetNode) continue;
      Scope *encl = comp_scope_of(c, ref);
      if (!encl || !encl->reachable) continue;
      LocalVar *lv = scope_local(encl, nt_str(nt, ref, "name"));
      int xc = lv && ty_is_object(lv->type) ? ty_object_class(lv->type) : -1;
      if (xc < 0 || !class_is_exc_subclass(c, xc)) continue;
      for (int k = 0; k < c->nclasses; k++)
        if (k == xc || is_descendant(c, k, xc)) c->classes[k].instantiated = 1;
    }
  if (cv_aref)
    for (int k = 0; k < c->nclasses; k++)
      if (cplan_cv_ctor_class(c, -1, CVC_AREF, k)) c->classes[k].instantiated = 1;
  if (disable)
    for (int k = 0; k < c->nclasses; k++) {
      /* main's ivars live on the Toplevel pseudo-class, which is never built */
      if (k == c->toplevel_class) continue;
      /* a module has no instances, whatever `klass.new` can reach */
      if (comp_class_is_module(c, &c->classes[k])) continue;
      c->classes[k].instantiated = 1;
    }
  for (int k = 0; k < c->nclasses; k++) {
    /* no reached code can make one (compute_reachable) */
    if (c->classes[k].no_instance) c->classes[k].instantiated = 0;
    c->classes[k].ctor_site = c->classes[k].instantiated;
    /* a TypedData class (or a Ruby subclass of one) has its objects made by
       C, with TypedData_Make_Struct, and no `new` of the program names it */
    if (c->classes[k].is_struct || c->classes[k].is_native_class || c->classes[k].cext_extension) c->classes[k].instantiated = 1;
    /* a C extension makes any exception class of the program's by name
       (rb_exc_new2 through sp_cext_exception_new_fn), with no `.new` here */
    if (c->n_cext_extensions && class_is_exc_subclass(c, k)) c->classes[k].instantiated = 1;
  }
  /* A singleton class's constructor stamps its objects with the parent's id
     until the singleton's first method runs (ctor_cls_id), and each `extend`
     moves the object up one link of the chain (sg_chain_link, whose parent is
     the previous link), so an object whose exact class is the original class,
     or any link below the last, exists wherever the last link is built. */
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].instantiated || !c->classes[k].is_singleton_of) continue;
    for (int p = c->classes[k].parent; p >= 0 && p < c->nclasses && c->classes[p].is_singleton_of; p = c->classes[p].parent)
      c->classes[p].instantiated = 1;
    c->classes[c->classes[k].is_singleton_of - 1].instantiated = 1;
  }
  /* (one a `class << self` in a method gives its object: wherever such an object is, register_self_accessors) */
  for (int k = 0; k < c->nclasses; k++)
    if (c->classes[k].sg_self == 2) c->classes[k].instantiated = c->classes[c->classes[k].is_singleton_of - 1].instantiated;
  for (int k = 0; k < c->nclasses; k++) c->classes[k].inst_below = 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].instantiated) continue;
    int hops = 0;
    for (int p = c->classes[k].parent; p >= 0 && p < c->nclasses && hops <= c->nclasses; p = c->classes[p].parent, hops++)
      c->classes[p].inst_below = 1;
  }
  for (int k = 0; k < c->nclasses; k++) { c->classes[k].ctor_reachable = c->classes[k].instantiated; comp_touch_class(c->classes[k].idx); }
  if (early) { for (int k = 0; k < c->nclasses; k++) c->classes[k].instantiated = keep[k]; free(keep); }
  comp_instantiated_gen++;
  comp_touch_global();   /* instantiated and ctor_reachable moved: inference reads them (respond_to? on a box, the plans) */
}

/* Is class k one of a family whose own initialize is asked whether it sets what its parents' does, and made nowhere the
   census saw? */
static int never_made_candidate(Compiler *c, int k) {
  const ClassInfo *ci = &c->classes[k];
  if (ci->instantiated || ci->is_struct || ci->is_data || ci->is_native_class || ci->is_singleton_of || ci->cext_extension ||
      ci->parent < 0 || ci->parent == k || !class_def_is_class(c->nt, ci->def_node)) return 0;
  return c->classes[ci->parent].def_node >= 0 && cplan_table_method(c, k, "initialize", CT_OWN) >= 0;
}
/* The classes no object can be of (ClassInfo.never_made): the census saw no construction, no code holds the class as a
   value, and none names it ahead of a call, which the last census may find reached and open. A bare `new` in its own
   body or class method counts as such a name. Where C or an interpreter may name a class, each may be made. */
void mark_classes_never_made(Compiler *c) {
  const NodeTable *nt = c->nt;
  int n = 0;
  for (int k = 0; k < c->nclasses; k++) n += c->classes[k].never_made = never_made_candidate(c, k);
  if (!n) return;
  if (c->n_cext_extensions || (g_ext_classes && *g_ext_classes)) {
    for (int k = 0; k < c->nclasses; k++) c->classes[k].never_made = 0;
    return;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int recv = nt_ref(nt, id, "receiver"), k = -1;
    NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_NONE;
    if (nt_is_const_ref_kind(rk)) k = const_node_class_index(c, recv);
    else if (recv < 0 || rk == NK_SelfNode) {
      const char *nm = nt_str(nt, id, "name");
      const Scope *s = nm && (is_new_name(nm) || is_allocate_name(nm) || is_send_family(nm)) ? comp_scope_of(c, id) : NULL;
      k = s ? s->class_id : -1;
    }
    if (k >= 0 && k < c->nclasses) c->classes[k].never_made = 0;
  }
  for (int k = 0; k < c->nclasses; k++)
    if (c->classes[k].never_made && comp_class_may_be_value(c, k)) c->classes[k].never_made = 0;
}

void analyze_reach_caches_free(void) {
  anh_free_owned(&g_cr_live_dyn);
  anh_free_owned(&g_cr_live_adm);
  anh_free_owned(&g_cr_live_dyn_typed);
  g_cr_live_owner = NULL;
  anh_free_owned(&g_fwd_arrived);
  g_fwd_all = 1;
  g_fwd_any_name = 1;
  free(g_dead_init);
  free(g_dead_write);
  g_dead_init = NULL;
  g_dead_write = NULL;
  g_dead_init_n = 0;
  g_cr_by = CR_BY_CALL;
}
