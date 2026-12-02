/* String-buffer (handle) promotion, alias lifting, and call-target indexing.
 * Extracted from src/analyze.c. */
#include "cext_bridge.h"
#include "method_table_check.h"
#include <assert.h>
#include <stdint.h>
#include <limits.h>
#include <ctype.h>
#include "analyze_internal.h"
#include "implicit_calls.h"
#include "builtin_ops.h"
#include "repr.h"
#include "order_plan.h"
#include "decide.h"
#include "call_plan.h"
#include "share.h"
#include "timing.h"
#include "value_pos.h"
#include "builtin_names.h"
#include "holder.h"

/* Shared-mutable strings, phase 3 (#3227): a container STORE (array/hash
   literal element, `arr << s`, `arr[i] = s`) or an `equal?` argument of an
   in-place-mutated string local promotes it to a shared TY_STRBUF handle
   DURING the fixpoint, and marks that read in c->strbuf_box so infer types
   it TY_STRBUF (the container then unifies to a poly variant and emit_boxed
   wraps the sp_String* as SP_BUILTIN_STRBUF). Unmarked reads of the same
   local keep demoting to TY_STRING, so ordinary consumers are unchanged. */
/* Both mutation probes below ask "over EVERY call whose receiver names this
   local (or this ivar), was it mutated in place?" -- and the promotion asks
   them per candidate, from inside whole-table walks, so a probe that rescans
   the node table makes the pass O(candidates x nodes). On roundhouse's
   lobsters emit (41k lines of generated Ruby, the #3115 tree one scale up)
   the two together are ~35% of compile time in a `sample` profile.

   The answer is a pure function of call-site syntax and scope homing, so one
   sweep over the CallNode kind list computes it for EVERY key at once into a
   (name, key) table the probes then read in O(1). Cached while the scope index
   is frozen and stamped with comp_scope_index_gen() -- the same invalidation
   the LWIndex behind local_all_writes_empty_hash rides; while unfrozen it
   rebuilds per query, which costs one kind-list walk, strictly less than the
   whole-table scan it replaces. */
typedef struct {
  const char **name;  /* receiver name, borrowed from the node table */
  int *key;           /* scope index (locals) / class id (ivars) */
  signed char *val;   /* 1 = mutated in place, -1 = disqualified */
  int *next;          /* next record in the same bucket, or -1 */
  int *head;          /* hash buckets: head record index, or -1 */
  int cap;            /* bucket count (power of two) */
  int n, ncap;        /* records used / allocated */
} SbMutTab;

static unsigned sb_mut_hash(const char *name, int key) {
  return (name ? sp_strhash(name) : 2166136261u) ^ ((unsigned)key * 2654435761u);
}

/* `n` bounds the record count: the sweep adds at most one record per call
   node, so a table sized to the CallNode population never fills. */
static void sb_mut_tab_init(SbMutTab *t, int n) {
  int cap = 16;
  while (cap < n * 2) cap <<= 1;
  t->cap = cap; t->n = 0; t->ncap = n > 0 ? n : 1;
  t->name = (const char **)sp_xmalloc(sizeof(const char *) * t->ncap);
  t->key = (int *)sp_xmalloc(sizeof(int) * t->ncap);
  t->val = (signed char *)sp_xmalloc(sizeof(signed char) * t->ncap);
  t->next = (int *)sp_xmalloc(sizeof(int) * t->ncap);
  t->head = (int *)sp_xmalloc(sizeof(int) * cap);
  for (int i = 0; i < cap; i++) t->head[i] = -1;
}

static void sb_mut_tab_free(SbMutTab *t) {
  free((void *)t->name); free(t->key); free(t->val); free(t->next); free(t->head);
}

/* Status cell for (name, key); appends a fresh 0 cell when `add` and absent. */
static signed char *sb_mut_tab_slot(SbMutTab *t, const char *name, int key, int add) {
  unsigned h = sb_mut_hash(name, key) & (unsigned)(t->cap - 1);
  for (int r = t->head[h]; r >= 0; r = t->next[r])
    if (t->key[r] == key && sp_streq(t->name[r], name)) return &t->val[r];
  if (!add || t->n >= t->ncap) return NULL;
  int r = t->n++;
  t->name[r] = name; t->key[r] = key; t->val[r] = 0;
  t->next[r] = t->head[h]; t->head[h] = r;
  return &t->val[r];
}

/* -1 wins over 1 whichever order the calls appear, matching the scans' early
   `return -1`; 1 only lifts a cell still at 0. */
static void sb_mut_tab_note(SbMutTab *t, const char *name, int key, signed char v) {
  signed char *slot = sb_mut_tab_slot(t, name, key, 1);
  if (slot && (v < 0 || *slot == 0)) *slot = v;
}

static void sb_mut_tabs_build(Compiler *c, SbMutTab *lt, SbMutTab *it, SbMutTab *at,
                              SbMutTab *iat, int toplevel) {
  const NodeTable *nt = c->nt;
  int ncalls = 0;
  nt_nodes_of_kind(nt, NK_CallNode, &ncalls);
  sb_mut_tab_init(lt, ncalls);
  sb_mut_tab_init(it, ncalls);
  sb_mut_tab_init(at, ncalls);
  sb_mut_tab_init(iat, ncalls);
  NT_FOREACH_KIND(nt, NK_CallNode, u) {
    int ur = nt_ref(nt, u, "receiver");
    if (ur < 0) continue;
    NodeKind rk = nt_kind(nt, ur);
    if (!nt_is_lvar_or_ivar_read_kind(rk)) continue;
    const char *urn = nt_str(nt, ur, "name");
    const char *un = nt_str(nt, u, "name");
    if (!urn || !un) continue;
    size_t ul = strlen(un);
    Scope *us = comp_scope_of(c, ur);
    if (rk == NK_LocalVariableReadNode) {
      if (sp_str_mutator(un, SP_MUT_LOCAL)) {
        sb_mut_tab_note(lt, urn, us ? (int)(us - c->scopes) : -1, 1);
        sb_mut_tab_note(at, urn, us ? (int)(us - c->scopes) : -1, 1);
      }
      else if (ul > 0 && un[ul - 1] == '!')
        sb_mut_tab_note(lt, urn, us ? (int)(us - c->scopes) : -1, -1);
      continue;
    }
    signed char v = 0;
    /* slice! and setbyte used to count as disqualifying, which kept the ivar
       a plain string for good, and a mutation through its reader elsewhere
       (`obj.name << x`) then landed in a copy. */
    if (sp_str_mutator(un, SP_MUT_IVAR)) v = 1;
    else if (ul > 0 && un[ul - 1] == '!') v = -1;
    int ucid = -1;
    if (us) ucid = us->class_id >= 0 ? us->class_id : toplevel;
    if (sp_str_mutator(un, SP_MUT_LOCAL)) sb_mut_tab_note(iat, urn, ucid, 1);
    if (v) sb_mut_tab_note(it, urn, ucid, v);
  }
}

static SbMutTab sb_local_mut_tab, sb_ivar_mut_tab, sb_local_anymut_tab, sb_ivar_anymut_tab;
static const NodeTable *sb_mut_nt = NULL;
static int sb_mut_ntc = -1;
static int sb_mut_toplevel = -1;
static unsigned sb_mut_ntver = 0;
static unsigned sb_mut_gen = 0;
static void sb_mut_tabs_sync(Compiler *c) {
  unsigned gen = comp_scope_index_gen();
  /* A top-level ivar keys on the Toplevel class id, which comp_class_index
     only answers once that class has been seeded -- a fact that arrives
     independently of the scope-index epoch, so it joins the stamp rather than
     being resolved once and cached wrong (the #3227 P4 top-level case). */
  int toplevel = c->toplevel_class;
  /* nt->version as well as count: a rename pass rewrites a call's `name` in
     place (nt_set_str) without growing the table, and this index is keyed by
     name. Worst case the version churns and we rebuild per query -- one
     kind-list walk, still less than the whole-table scan this replaces. */
  if (comp_scope_index_is_frozen() && sb_mut_nt == c->nt &&
      sb_mut_ntc == c->nt->count && sb_mut_ntver == c->nt->version &&
      sb_mut_gen == gen && sb_mut_toplevel == toplevel)
    return;
  if (sb_mut_nt) {
    sb_mut_tab_free(&sb_local_mut_tab); sb_mut_tab_free(&sb_ivar_mut_tab);
    sb_mut_tab_free(&sb_local_anymut_tab); sb_mut_tab_free(&sb_ivar_anymut_tab);
  }
  sb_mut_tabs_build(c, &sb_local_mut_tab, &sb_ivar_mut_tab, &sb_local_anymut_tab,
                    &sb_ivar_anymut_tab, toplevel);
  sb_mut_nt = c->nt; sb_mut_ntc = c->nt->count; sb_mut_ntver = c->nt->version;
  sb_mut_gen = gen; sb_mut_toplevel = toplevel;
}

/* In-place mutation status of string local `vn` in scope `vs`:
   1 = mutated via a handle-capable mutator, -1 = disqualified (a mutator
   codegen cannot yet run in place on the handle), 0 = not mutated. */
static int strbuf_mut_kind(Compiler *c, const char *vn, Scope *vs) {
  if (!vn) return 0;
  sb_mut_tabs_sync(c);
  signed char *v = sb_mut_tab_slot(&sb_local_mut_tab, vn,
                                   vs ? (int)(vs - c->scopes) : -1, 0);
  return v ? *v : 0;
}
/* Is local `vn` in scope `vs` the receiver of any String in-place mutator,
   whatever other bang methods it also receives? A poly local answers an
   Array's map! as readily as a String's upcase!, so the -1 that keeps a
   typed string slot out of the handle set says nothing about it. */
int strbuf_any_str_mut(Compiler *c, const char *vn, Scope *vs) {
  if (!vn) return 0;
  sb_mut_tabs_sync(c);
  signed char *v = sb_mut_tab_slot(&sb_local_anymut_tab, vn,
                                   vs ? (int)(vs - c->scopes) : -1, 0);
  return v && *v == 1;
}
/* In-place mutation status of ivar `nm` of class `cid` (same contract as
   strbuf_mut_kind). The supported set is narrower: the shadow-copy shim
   cannot rename an ivar, so []=/insert/slice!/setbyte disqualify. */
/* True if ivar `nm` of class `cid` is handed to a method as an argument
   anywhere in that class's own scopes. Such a call may take the slot by
   reference, which only works when the receiver itself is a heap object.
   A keyword hands over its value just as a positional argument does. */
int an_ivar_passed_as_arg(Compiler *c, int cid, const char *nm) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int args = nt_ref(nt, id, "arguments");
    if (args < 0) continue;
    int an = 0; const int *av = nt_arr(nt, args, "arguments", &an);
    for (int k = 0; k < an; k++) {
      int en = 1;
      const int *el = &av[k];
      int kw = nt_kind(nt, av[k]) == NK_KeywordHashNode;
      if (kw) el = nt_arr(nt, av[k], "elements", &en);
      for (int e = 0; e < en; e++) {
        int v = kw ? nt_ref(nt, el[e], "value") : el[e];
        if (nt_kind(nt, v) != NK_InstanceVariableReadNode) continue;
        const char *ivn = nt_str(nt, v, "name");
        if (!ivn || !nm || !sp_streq(ivn, nm)) continue;
        Scope *sc = comp_scope_of(c, v);
        if (sc && sc->class_id == cid) return 1;
      }
    }
  }
  return 0;
}

int strbuf_ivar_mut_kind(Compiler *c, int cid, const char *nm) {
  if (!nm) return 0;
  sb_mut_tabs_sync(c);
  signed char *v = sb_mut_tab_slot(&sb_ivar_mut_tab, nm, cid, 0);
  return v ? *v : 0;
}
/* The ivar node a local write's value hands over as the slot's own object:
   a read, or a plain / or / and write of it (the value of the write is the
   slot), through single-statement parentheses. A read is also reached
   through the calls whose value is their receiver -- `+@s` (the slot's own
   String unless it is frozen), an append chain `@s << x`, and the String
   methods str_self_call names (`@s.to_s`, `@s.insert(i, x)`) -- since the
   local then names the slot's object as `l = @s` does. -1 for anything else. */
int strbuf_ivar_alias_value(const NodeTable *nt, int v) {
  int stepped = 0;
  for (;;) {
    while (v >= 0 && nt_kind(nt, v) == NK_ParenthesesNode) {
      int body = nt_ref(nt, v, "body");
      int n = 0;
      const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode
                      ? nt_arr(nt, body, "body", &n) : NULL;
      if (!st || n != 1) return -1;
      v = st[0];
    }
    if (v < 0 || nt_kind(nt, v) != NK_CallNode) break;
    const char *cn = nt_str(nt, v, "name");
    int cr = nt_ref(nt, v, "receiver");
    int ca = nt_ref(nt, v, "arguments"); int cac = 0;
    if (ca >= 0) nt_arr(nt, ca, "arguments", &cac);
    if (!cn || cr < 0 || nt_ref(nt, v, "block") >= 0) return -1;
    if (!((cac == 1 && (is_append_concat(cn))) ||
          (cac == 0 && sp_streq(cn, "+@")) || str_self_call(nt, v))) return -1;
    v = cr; stepped = 1;
  }
  if (v < 0) return -1;
  NodeKind k = nt_kind(nt, v);
  /* a write under such a call runs inside the call's own value, which the
     write-handle emitter would skip */
  if (stepped) return k == NK_InstanceVariableReadNode ? v : -1;
  return k == NK_InstanceVariableReadNode || k == NK_InstanceVariableWriteNode ||
         k == NK_InstanceVariableOrWriteNode || k == NK_InstanceVariableAndWriteNode ? v : -1;
}
/* Promote ivar slot (cid, iv) to the shared handle if eligible; returns 1
   on a state change. */
static int strbuf_promote_ivar(Compiler *c, int cid, const char *nm) {
  if (cid < 0) return 0;
  ClassInfo *ci = &c->classes[cid];
  int iv = comp_ivar_index(ci, nm);
  if (iv < 0) return 0;
  if (!ty_is_string(ci->ivar_types[iv])) return 0;
  if (ci->ivar_types[iv] == TY_STRBUF && ci->ivar_str_shared[iv]) return 0;
  /* An inherited slot has one representation in the whole family: an
     ancestor's methods reach it through their own struct. So the
     promotion starts at the topmost ancestor holding the String slot, and
     a class pinned below one that is not (an --rbs seed on a subclass's
     writer) no longer leaves the two apart (#8390). */
  int top = cid;
  for (int p = c->classes[cid].parent; p >= 0; p = c->classes[p].parent) {
    int pi = comp_ivar_index(&c->classes[p], nm);
    if (pi < 0) break;
    TyKind pt = c->classes[p].ivar_types[pi];
    if (!ty_is_string(pt)) break;
    top = p;
  }
  ClassInfo *tc = &c->classes[top];
  int ti = comp_ivar_index(tc, nm);
  ivar_set_type(tc, ti, TY_STRBUF);
  { tc->ivar_str_shared[ti] = 1; comp_touch_class(tc->idx); }
  ivar_set_type(ci, iv, TY_STRBUF);
  { ci->ivar_str_shared[iv] = 1; comp_touch_class(ci->idx); }
  /* The inherited field has this representation in every descendant,
     including one with no ivar node of its own (and so no share holder):
     the ancestor's methods reach it through their own struct, in either
     build. sh_ivar already joins a child's holder to its ancestor's; carry
     the promotion to the passive copies of that slot. A subclass
     constructed alone (`B.new(buf)` with A's methods appending to the
     slot) was left a value slot and its layout refused. */
  {
    int nk = 0;
    const int *ks = comp_descendants(c, top, &nk);
    for (int k = 0; k < nk; k++) {
      ClassInfo *sc = &c->classes[ks[k]];
      int si = comp_ivar_index(sc, nm);
      if (si < 0 || (!ty_is_string(sc->ivar_types[si]))) continue;
      ivar_set_type(sc, si, TY_STRBUF);
      { sc->ivar_str_shared[si] = 1; comp_touch_class(sc->idx); }
    }
  }
  return 1;
}

/* Every String local, parameter, instance variable, class variable and
   global holds the handle (one-string). A local takes it where its type
   settles (lv_keep_decisions); this catches the slots typed after that
   write, and a seeded one. */
int all_handle_slots(Compiler *c) {
  int changed = 0;
  for (int s = 0; s < c->nscopes; s++)
    for (int i = 0; i < c->scopes[s].nlocals; i++) changed |= slot_take_string_handle(c, &c->scopes[s].locals[i]);
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->nivars; i++)
      if (ci->ivar_types[i] == TY_STRING || (ci->ivar_types[i] == TY_STRBUF && !ci->ivar_str_shared[i]))
        changed |= strbuf_promote_ivar(c, k, ci->ivars[i]);
    for (int i = 0; i < ci->ncvars; i++)
      if (ci->cvar_types[i] == TY_STRING || (ci->cvar_types[i] == TY_STRBUF && !ci->cvar_str_shared[i])) {
        cvar_set_type(ci, i, TY_STRBUF);
        ci->cvar_str_shared[i] = 1;
        changed = 1;
      }
  }
  for (int g = 0; g < c->ngvars; g++) {
    LocalVar *gv = &c->gvars[g];
    if (gv->type != TY_STRING) continue;
    lv_set_type(gv, TY_STRBUF);
    { gv->str_shared = 1; comp_touch_scope(gv->owner); }
    changed = 1;
  }
  return changed;
}

/* The class whose C-global ivar slots `self` reads at `node`: Toplevel at
   top level or in a top-level method, the class in one of its class
   methods; -1 elsewhere. */
static int an_static_self(Compiler *c, int node) {
  Scope *s = comp_scope_of(c, node);
  if (!s) return -1;
  if (s->is_cmethod) return s->class_id;
  if (s->class_id >= 0) return -1;
  return c->toplevel_class;
}
/* The ivar a method of class `sc` (a class method when `cm`, else a
   top-level method) reads or memoizes (`def buf = (@buf ||= +"")`), owned
   by the class: the slot a call of it hands out. */
static const char *an_static_reader_ivar(Compiler *c, int call, int sc, int cm, const char *mn,
                                         int *defc, char *buf, size_t cap) {
  if (sc < 0 || !mn) return NULL;
  MethodLookup ml = { .def_class = sc };
  int rmi = cm ? call_target(c, call, sc, mn, CT_CMETHOD, &ml) : call_target(c, call, -1, mn, CT_TOP, NULL);
  if (rmi < 0) return NULL;
  if (!c->scopes[rmi].is_cmethod && c->scopes[rmi].class_id >= 0) return NULL;
  const char *ivn = an_memo_reader_ivar(c, rmi);
  int last = scope_body_last(c, rmi);
  if (!ivn && last >= 0 && nt_kind(c->nt, last) == NK_InstanceVariableReadNode)
    ivn = nt_str(c->nt, last, "name");
  if (!ivn) return NULL;
  snprintf(buf, cap, "%s", ivn);
  *defc = ml.def_class;
  return buf;
}

/* A reflective read, `obj.instance_variable_get(:@iv)` with a literal name,
   of an ivar in the layout of a statically typed object's class: the slot
   it reads (emit_object_ivar_call), as a reader of that ivar hands it out.
   The ivar's name into buf and *defc the class, else NULL. */
static const char *an_ivar_get_ivar_of(Compiler *c, int node, int *defc, char *buf, size_t cap) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, node, "name");
  int recv = nt_ref(nt, node, "receiver"), a = nt_ref(nt, node, "arguments"), argc = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &argc) : NULL;
  if (!nm || recv < 0 || argc != 1 || bop_share_named(BOP_ANY_RECV, nm) != BSH_IVAR_GET) return NULL;
  NodeKind ak = nt_kind(nt, av[0]);
  const char *sym = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
  TyKind rt = infer_type(c, recv);
  if (!sym || sym[0] != '@' || !ty_is_object(rt)) return NULL;
  int cid = ty_object_class(rt);
  if (cid < 0 || cid >= c->nclasses || c->classes[cid].is_native_class || call_target(c, node, cid, nm, 0, NULL) >= 0) return NULL;
  /* (a Struct's members are no ivars of CRuby's: a read answers nil;
     nor is a class-level ivar the object's) */
  int iv = comp_inst_ivar_index(&c->classes[cid], sym);
  if (iv < 0 || (c->classes[cid].is_struct && iv < c->classes[cid].nmembers)) return NULL;
  snprintf(buf, cap, "%s", sym);
  *defc = cid;
  return buf;
}

/* When `node` is an argument-less reader call (attr or a simple
   `def m = @iv` method) over an object receiver or implicit self, resolve
   the backing ivar; so is a reflective read of a literal ivar name
   (an_ivar_get_ivar_of):
   returns the ivar name (into buf) and sets *defc, else NULL. */
const char *an_reader_ivar_of(Compiler *c, int node, int *defc,
                                     char *buf, size_t cap) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_CallNode) return NULL;
  if (nt_ref(nt, node, "block") >= 0) return NULL;
  { const char *ig = an_ivar_get_ivar_of(c, node, defc, buf, cap);
    if (ig) return ig; }
  { int a2 = nt_ref(nt, node, "arguments"); int an2 = 0;
    if (a2 >= 0) nt_arr(nt, a2, "arguments", &an2);
    if (an2 != 0) return NULL; }
  int rrecv = nt_ref(nt, node, "receiver");
  int rcid;
  if (rrecv < 0) {
    rcid = ie_receiverless_self_class(c, node);
    if (rcid < 0) {
      Scope *ns = comp_scope_of(c, node);
      return an_static_reader_ivar(c, node, an_static_self(c, node), ns && ns->is_cmethod,
                                   nt_str(nt, node, "name"), defc, buf, cap);
    }
  }
  else {
    TyKind rrt = infer_type(c, rrecv);
    if (rrt == TY_CLASS)
      return an_static_reader_ivar(c, node, class_recv_static_ci(c, rrecv), 1,
                                   nt_str(nt, node, "name"), defc, buf, cap);
    if (!ty_is_object(rrt)) return NULL;
    rcid = ty_object_class(rrt);
  }
  const char *mn = nt_str(nt, node, "name");
  if (!mn) return NULL;
  *defc = rcid;
  MethodLookup ml = { .def_class = *defc };
  int rmi = call_target(c, node, rcid, mn, 0, &ml);
  if (rmi < 0 && ml.kind == ML_ATTR) {
    *defc = ml.def_class;
    snprintf(buf, cap, "@%s", comp_resolve_alias(c, rcid, mn));
    return buf;
  }
  *defc = ml.def_class;
  if (rmi < 0) return NULL;
  int last2 = scope_body_last(c, rmi);
  /* a memoizing `def m = (@iv ||= v)` hands out the slot too */
  const char *ivn = an_memo_reader_ivar(c, rmi);
  if (!ivn && last2 >= 0 && nt_kind(nt, last2) == NK_InstanceVariableReadNode)
    ivn = nt_str(nt, last2, "name");
  if (!ivn) return NULL;
  snprintf(buf, cap, "%s", ivn);
  if (*defc < 0) *defc = c->scopes[rmi].class_id;
  return buf;
}
/* Does local `vn` participate in a pure alias (`x = vn` or `vn = x`)? */
/* The LocalVariableReadNode an aliasing string write bottoms out at: a bare
   local read, or a value-position `<<`/`concat` chain over one (the chain's
   value IS its base object). Parens unwrap. -1 when the shape is neither. */
static int an_strbuf_alias_source(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  int via_self = 0;
  for (int depth = 0; v >= 0 && depth < 64; depth++) {
    NodeKind vk = nt_kind(nt, v);
    if (vk == NK_NONE) return -1;
    if (vk == NK_ParenthesesNode) {
      int pb = nt_ref(nt, v, "body");
      int bn = 0; const int *bb = pb >= 0 ? nt_arr(nt, pb, "body", &bn) : NULL;
      if (bn != 1) return -1;
      v = bb[0]; continue;
    }
    /* `to_s` and the rest are any class's names: only a String's answer is
       the String itself */
    if (vk == NK_LocalVariableReadNode) {
      if (via_self) {
        Scope *vs = comp_scope_of(c, v);
        LocalVar *vl = vs ? scope_local(vs, nt_str(nt, v, "name")) : NULL;
        if (!vl || (!ty_is_string(vl->type))) return -1;
      }
      return v;
    }
    /* a chained assignment (`u = t = s`): its value is t's object, and the
       write node names t as a read does */
    if (vk == NK_LocalVariableWriteNode) return v;
    if (vk == NK_CallNode) {
      const char *cn = nt_str(nt, v, "name");
      int cr = nt_ref(nt, v, "receiver");
      int ca = nt_ref(nt, v, "arguments"); int cac = 0;
      if (ca >= 0) nt_arr(nt, ca, "arguments", &cac);
      if (cn && (is_append_concat(cn)) &&
          cr >= 0 && cac == 1) { v = cr; continue; }
      /* +s is s itself unless s is frozen (sp_String_uplus decides) */
      if (cn && sp_streq(cn, "+@") && cr >= 0 && cac == 0) { v = cr; continue; }
      /* the String methods whose value is their receiver (str_self_call) */
      if (str_self_call(nt, v)) { v = cr; via_self = 1; continue; }
      return -1;
    }
    return -1;
  }
  return -1;
}
/* The local reads a write's value may hand over as the written object: the
   one an_strbuf_alias_source finds, or each arm's of a conditional (`h = c ?
   x : g`, `if`/`unless`, `g || d`, the right of `a && g`, each `when` and
   `else` of a `case`), an arm that is another value being a fresh String
   the write wraps. Each such read is a second name for the target on the
   path that takes it, so it joins the target's alias set, and the write emits
   the handle per arm (emit_strbuf_cond_value). Answers the count written to `out` (at most
   `cap`). */
typedef struct { Compiler *c; int *out; int cap, n; } AliasLeaves;
static int alias_leaf(const VpLeaf *lf, void *ud) {
  AliasLeaves *a = ud;
  if (lf->kind == VPK_NIL || lf->kind == VPK_GAVE_UP) return 0;
  int one = an_strbuf_alias_source(a->c, lf->node);
  if (one >= 0) a->out[a->n++] = one;
  return a->n >= a->cap;
}
/* (the arms are read through the iterator: if, unless, case, `||` both
   operands and `&&` its right; a missing arm is nil, and the walk has no
   depth) */
static int an_strbuf_alias_leaves(Compiler *c, int v, int *out, int cap) {
  if (v < 0 || cap <= 0) return 0;
  AliasLeaves a = { c, out, cap, 0 };
  for_each_value_position(c->nt, v, VPS_IF | VPS_UNLESS | VPS_CASE | VPS_LOGIC, alias_leaf, &a);
  return a.n;
}
/* The local read a multiple assignment's value hands target `t` (a
   LocalVariableTargetNode among its `lefts`): `t, u = s, 1` makes t another
   name for s, element for target, when the value is an Array literal with no
   splat. -1 for anything else. */
static int an_masgn_alias_source(Compiler *c, int mw, int t) {
  const NodeTable *nt = c->nt;
  int ln = 0; const int *lefts = nt_arr(nt, mw, "lefts", &ln);
  int value = nt_ref(nt, mw, "value");
  if (value < 0 || nt_kind(nt, value) != NK_ArrayNode) return -1;
  int en = 0; const int *els = nt_arr(nt, value, "elements", &en);
  for (int i = 0; i < en; i++) if (nt_kind(nt, els[i]) == NK_SplatNode) return -1;
  for (int i = 0; i < ln && i < en; i++)
    if (lefts[i] == t) return an_strbuf_alias_source(c, els[i]);
  return -1;
}
/* The aliasing writes (`b = a`, `b = a << x`) of every scope, collected in
   one walk of the table. Asked once per call site of a lent parameter, a
   walk each made the pass (sites x nodes): a method defined in a thousand
   classes, each calling its own with a local, is a thousand sites. The
   writes are syntax, so one collection serves a whole pass. */
typedef struct { int *head, *next; const char **wn, **rn; int n; } ALocalAliases;

/* A cache cut short would read a missing alias as none, and promotion would
   keep a slot or a copy where the handle is needed: a failed allocation
   stops the compile instead, as argov_reserve does. */
static void an_local_aliases_add(ALocalAliases *t, int *cap, int si, const char *wn, const char *rn) {
  if (!wn || !rn || sp_streq(wn, rn)) return;
  if (t->n == *cap) {
    *cap = *cap ? *cap * 2 : 64;
    int *nn = (int *)realloc(t->next, sizeof(int) * (size_t)*cap);
    const char **nw = nn ? (const char **)sp_xrealloc(t->wn, sizeof(char *) * (size_t)*cap) : NULL;
    const char **nr = nw ? (const char **)sp_xrealloc(t->rn, sizeof(char *) * (size_t)*cap) : NULL;
    if (!nn || !nw || !nr) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    t->next = nn; t->wn = nw; t->rn = nr;
  }
  t->wn[t->n] = wn; t->rn[t->n] = rn;
  t->next[t->n] = t->head[si]; t->head[si] = t->n; t->n++;
}
static void an_local_aliases_build(Compiler *c, ALocalAliases *t) {
  const NodeTable *nt = c->nt;
  memset(t, 0, sizeof *t);
  t->head = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes > 0 ? c->nscopes : 1));
  for (int i = 0; i < c->nscopes; i++) t->head[i] = -1;
  int cap = 0;
  for (int w = comp_kind_first(c, NK_LocalVariableWriteNode); w >= 0; w = comp_kind_next(c, w)) {
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
    Scope *ws = comp_scope_of(c, w);
    int si = ws ? (int)(ws - c->scopes) : -1;
    if (si < 0 || si >= c->nscopes) continue;
    const char *wn = nt_str(nt, w, "name");
    int lv[16];
    int nl = an_strbuf_alias_leaves(c, nt_ref(nt, w, "value"), lv, 16);
    for (int l = 0; l < nl; l++) an_local_aliases_add(t, &cap, si, wn, nt_str(nt, lv[l], "name"));
  }
  /* `h ||= g`, `h &&= g` */
  for (int k = 0; k < 2; k++)
    for (int w = comp_kind_first(c, k ? NK_LocalVariableAndWriteNode : NK_LocalVariableOrWriteNode); w >= 0;
         w = comp_kind_next(c, w)) {
      if (nt_kind(nt, w) != (k ? NK_LocalVariableAndWriteNode : NK_LocalVariableOrWriteNode)) continue;
      Scope *ws = comp_scope_of(c, w);
      int si = ws ? (int)(ws - c->scopes) : -1;
      if (si < 0 || si >= c->nscopes) continue;
      int lv[16];
      int nl = an_strbuf_alias_leaves(c, nt_ref(nt, w, "value"), lv, 16);
      for (int l = 0; l < nl; l++) an_local_aliases_add(t, &cap, si, nt_str(nt, w, "name"), nt_str(nt, lv[l], "name"));
    }
  /* `t, u = s, 1`: each target an element names */
  for (int mw = comp_kind_first(c, NK_MultiWriteNode); mw >= 0; mw = comp_kind_next(c, mw)) {
    if (nt_kind(nt, mw) != NK_MultiWriteNode) continue;
    Scope *ws = comp_scope_of(c, mw);
    int si = ws ? (int)(ws - c->scopes) : -1;
    if (si < 0 || si >= c->nscopes) continue;
    int ln = 0; const int *lefts = nt_arr(nt, mw, "lefts", &ln);
    for (int i = 0; i < ln; i++) {
      if (nt_kind(nt, lefts[i]) != NK_LocalVariableTargetNode) continue;
      int sv = an_masgn_alias_source(c, mw, lefts[i]);
      if (sv >= 0) an_local_aliases_add(t, &cap, si, nt_str(nt, lefts[i], "name"), nt_str(nt, sv, "name"));
    }
  }
}

static void an_local_aliases_free(ALocalAliases *t) {
  free(t->head); free(t->next); free(t->wn); free(t->rn);
  memset(t, 0, sizeof *t);
}

static int an_param_mutated_in_place(Compiler *c, int mi, int pi);
static int an_local_pure_alias_of(Compiler *c, int mi, const char *ln, const char *pn, int depth);
/* Does scope `bs` hand local `vn` to a user method's parameter that the
   method appends to in place (`grow(t)`)? Asked inside the fixpoint, so the
   method's body answers, as the handle conversion that follows the fixpoint
   is not settled yet. */
static int an_local_handed_to_appender(Compiler *c, Scope *bs, const char *vn) {
  const NodeTable *nt = c->nt;
  int si = (int)(bs - c->scopes);
  for (int u = comp_scall_first(c, si); u >= 0; u = comp_scall_next(c, u)) {
    if (nt_kind(nt, u) != NK_CallNode || comp_scope_of(c, u) != bs) continue;
    int mi = an_call_target_mi(c, u);
    if (mi < 0) continue;
    Scope *m = &c->scopes[mi];
    for (int j = 0; j < m->nparams; j++) {
      int an = arg_layout_param_node(c, m, u, j, NULL);
      if (an >= 0 && nt_kind(nt, an) == NK_LocalVariableReadNode && nt_str(nt, an, "name") &&
          sp_streq(nt_str(nt, an, "name"), vn) && an_param_mutated_in_place(c, mi, j)) return 1;
    }
  }
  return 0;
}
/* Is block parameter `bp` (of block scope `bs`) appended to through another
   name: a local only ever written from it (`t = x`, or a chain `u = t`)
   that is appended to in place, handed to a method that appends to it, or
   is the shared handle? The element the iterator bound is then mutated as
   surely as by `x << y`, so the parameter has to be the handle the alias
   shares. */
static int an_block_param_alias_mutated(Compiler *c, const ALocalAliases *t, Scope *bs, const char *bp) {
  int si = bs ? (int)(bs - c->scopes) : -1;
  if (!t->head || si < 0 || si >= c->nscopes || !bp) return 0;
  const char *names[8]; int nn = 0;
  names[nn++] = bp;
  for (int i = 0; i < nn; i++)
    for (int r = t->head[si]; r >= 0; r = t->next[r]) {
      if (!sp_streq(t->rn[r], names[i])) continue;
      const char *wn = t->wn[r];
      int seen = 0;
      for (int j = 0; j < nn && !seen; j++) seen = sp_streq(names[j], wn);
      if (seen) continue;
      LocalVar *wl = scope_local(bs, wn);
      if (!wl || wl->is_param || wl->is_cell) continue;
      /* only a local that is never another String: one also rebound
         (`line = line.strip`, the rebinding #5669 desugars a reassigned
         parameter to) appends to what it was rebound to */
      if (!an_local_pure_alias_of(c, si, wn, bp, 0)) continue;
      if (strbuf_mut_kind(c, wn, bs) == 1 || (wl->type == TY_STRBUF && wl->str_shared) ||
          an_local_handed_to_appender(c, bs, wn)) return 1;
      if (nn < 8) names[nn++] = wn;
    }
  return 0;
}
/* Is local `to` written, in scope si, from local `from` (`to = from`), or
   through a chain of such writes? */
static int an_local_aliases_reach(const ALocalAliases *t, int si, const char *from, const char *to) {
  if (!t->head || si < 0 || !from || !to) return 0;
  const char *names[8]; int nn = 0;
  names[nn++] = from;
  for (int i = 0; i < nn; i++)
    for (int r = t->head[si]; r >= 0; r = t->next[r]) {
      if (!sp_streq(t->rn[r], names[i])) continue;
      if (sp_streq(t->wn[r], to)) return 1;
      int seen = 0;
      for (int j = 0; j < nn && !seen; j++) seen = sp_streq(names[j], t->wn[r]);
      if (!seen && nn < 8) names[nn++] = t->wn[r];
    }
  return 0;
}
/* Is this argument node a shared-handle slot read (a str_shared local or a
   shared ivar)? */
static int strbuf_container_stores_string(Compiler *c, const char *contn, Scope *conts);
static int strbuf_container_stores_nonstring(Compiler *c, const char *contn, Scope *conts);
/* Is the last statement of statement list `st` a shared handle's slot
   (an_arg_is_shared_handle)? */
static int an_stmts_last_shared(Compiler *c, int st) {
  int n = 0; const int *b = st >= 0 && nt_kind(c->nt, st) == NK_StatementsNode ? nt_arr(c->nt, st, "body", &n) : NULL;
  if (n == 0) return 0;
  /* an arm that raises leaves no value (a method's body ahead of its
     rescue, `def r(x); raise "e"; rescue; x; end`) */
  int l = b[n - 1];
  if (an_call_raises(c, l)) return 1;
  return an_arg_is_shared_handle(c, l);
}
int an_arg_is_shared_handle(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0) return 0;
  if (repr_self_shared(c, node)) return 1;
  int ops[3];
  if (strbuf_route_clamp(c, node, ops)) return 1;
  if (nt_kind(nt, node) == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, node, "name");
    Scope *vs = vn ? comp_scope_of(c, node) : NULL;
    LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
    /* str_shared is the durable flag; the slot type may transiently read
       TY_STRING until the post-fixpoint re-assert runs */
    return lv && lv->str_shared &&
           (ty_is_string(lv->type));
  }
  if (nt_kind(nt, node) == NK_InstanceVariableReadNode) {
    const char *vn = nt_str(nt, node, "name");
    int cid = vn ? comp_ivar_owner(c, node) : -1;
    if (cid < 0) return 0;
    int iv = comp_ivar_index(&c->classes[cid], vn);
    return iv >= 0 && c->classes[cid].ivar_types[iv] == TY_STRBUF &&
           c->classes[cid].ivar_str_shared[iv];
  }
  /* a global holding the handle (--share-strings): its read, or its write
     (`($g = s)`), whose value is the slot */
  { int g = node;
    while (g >= 0 && nt_kind(nt, g) == NK_ParenthesesNode) {
      int body = nt_ref(nt, g, "body");
      int k = 0; const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &k) : NULL;
      g = k > 0 ? st[k - 1] : -1;
    }
    if (g >= 0 && repr_static_share(c, g)) return 1;
    /* any write whose slot holds the rule's handle (an ivar's `=`, `||=`,
       `&&=`): its value is that slot, and the write publishes it */
    if (g >= 0 && repr_write_share(c, g)) return 1;
    /* a begin's value is its body's last value, or a rescue's or its
       else's: each must be one (an ensure's is dropped, and so is the
       body's when an else follows it) */
    if (g >= 0 && nt_kind(nt, g) == NK_BeginNode) {
      int el = nt_ref(nt, g, "else_clause");
      int ok = el >= 0 || an_stmts_last_shared(c, nt_ref(nt, g, "statements"));
      for (int rc = nt_ref(nt, g, "rescue_clause"); ok && rc >= 0; rc = nt_ref(nt, rc, "subsequent"))
        ok = an_stmts_last_shared(c, nt_ref(nt, rc, "statements"));
      if (ok && el >= 0) ok = an_stmts_last_shared(c, nt_ref(nt, el, "statements"));
      return ok;
    }
    /* `x.then { |v| v }`: a block that is one read of a handle answers it,
       and that read publishes it */
    if (g >= 0 && nt_kind(nt, g) == NK_CallNode && nt_str(nt, g, "name") && is_then_alias(nt_str(nt, g, "name")) &&
        nt_ref(nt, g, "receiver") >= 0 && nt_ref(nt, g, "arguments") < 0) {
      int blk = nt_ref(nt, g, "block");
      int body = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1;
      int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      return bn == 1 && nt_kind(nt, bb[0]) == NK_LocalVariableReadNode && an_arg_is_shared_handle(c, bb[0]);
    } }
  /* `h[:k]` / `a[0]` -- an element of a container that holds strings. The
     container-store rules make those elements shared handles as soon as one
     is mutated through, so the element read hands a handle over the same way
     a promoted local does; counting it as a plain value left the OTHER call
     sites' plain locals unpromoted, and their appends died in a copy. */
  if (container_elem_read_p(nt, node)) {
    int cr = nt_ref(nt, node, "receiver");
    if (cr < 0 || nt_kind(nt, cr) != NK_LocalVariableReadNode) return 0;
    const char *cn = nt_str(nt, cr, "name");
    Scope *cs = comp_scope_of(c, cr);
    return cn && cs && strbuf_container_stores_string(c, cn, cs) &&
           !strbuf_container_stores_nonstring(c, cn, cs);
  }
  return 0;
}

static int strbuf_slot_eligible(Compiler *c, const char *vn, Scope *vs, LocalVar *lv);
static int strbuf_mut_kind(Compiler *c, const char *vn, Scope *vs);
/* Demand every string stored into container local (contn, conts) to be a
   shared handle: stored eligible locals promote, everything else marks for
   a fresh-handle wrap at the store site. Returns changed. */
/* True when some value STORED into container local `contn` is a string: the
   evidence that makes a mutator on an element read out of it a string
   mutation. Without it a name-keyed mutator table cannot tell `out << "x"`
   (a string append) from `b0 << 4` (an integer shift), and an Integer element
   bound to a local was promoted to a string handle (#3971). */
/* The element a COLLECTING iterator stores into the array it builds: the tail
   of its block. `["a"].map { |s| s.dup }` fills the array with fresh mutable
   strings exactly as `["a".dup]` does, and the two shapes have to be read the
   same way -- only the literal was, so mutating an element of a mapped array
   was silently dropped (#4037). Answers -1 when the value is not one. */
static int strbuf_map_block_tail(Compiler *c, int val) {
  const NodeTable *nt = c->nt;
  if (val < 0 || nt_kind(nt, val) != NK_CallNode) return -1;
  const char *mn = nt_str(nt, val, "name");
  /* map / collect only: flat_map's block tail is an ARRAY of elements, not one
     element, so its stores are a level deeper than this reads. That shape is
     still dropped. */
  if (!mn || !(is_map_alias(mn))) return -1;
  int blk = nt_ref(nt, val, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return -1;
  /* A user method of the name that answers every receiver the call can
     have (CP_DIRECT) returns what it returns, not its block's values. */
  if (cplan_user_fresh(c, val).dispatch == CP_DIRECT) return -1;
  int body = nt_ref(nt, blk, "body");
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return -1;
  int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
  return bn > 0 ? bb[bn - 1] : -1;
}

/* The values a store walk collects, grown to the call's or literal's whole
   length: a fixed buffer left the values past it out of the walk (a
   `push` or an Array literal of 70 Strings). */
typedef struct { int *v; int n, cap; } StoreVals;
static void store_vals_add(StoreVals *sv, int node) {
  SP_VEC_ENSURE(sv->v, sv->cap, sv->n + 1, 16);
  sv->v[sv->n++] = node;
}
/* The values Array call w (`<<`, push, unshift, `[]=`, prepend and insert,
   a store with a block, fill) stores into its receiver, into sv; answers
   how many. insert's first argument is the index. */
static int array_call_store_values(Compiler *c, int w, StoreVals *sv) {
  const NodeTable *nt = c->nt;
  const char *wcn = nt_str(nt, w, "name");
  int a = nt_ref(nt, w, "arguments");
  int an = 0; const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  sv->n = 0;
  if (!wcn) return 0;
  int add = array_unseen_add_kind(wcn);
  /* prepend and insert under --share-strings, whose rule demands what they
     store (the default build refuses a named String they add: sa_refuse) */
  if (is_push_unshift(wcn) || ((add == ARRAY_ADD_PREPEND || (add == ARRAY_ADD_INSERT && an >= 2))))
    for (int e = add == ARRAY_ADD_INSERT ? 1 : 0; e < an; e++) store_vals_add(sv, av[e]);
  else if (is_index_assign(wcn) && an >= 2) store_vals_add(sv, av[an - 1]);
  /* under --share-strings a store with a block (not rewritten to []=)
     stores its value as well (#6765) */
  else if (is_store_alias(wcn) && an == 2 && nt_ref(nt, w, "block") >= 0)
    store_vals_add(sv, av[1]);
  else if (is_fill_name(wcn) && an >= 1 && an <= 3 &&
           nt_ref(nt, w, "block") < 0) store_vals_add(sv, av[0]);
  else if (is_fill_name(wcn) && an <= 2) {
    int blk = nt_ref(nt, w, "block");
    int body = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1;
    int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    if (bn > 0) store_vals_add(sv, bb[bn - 1]);
  }
  /* under --share-strings the pushes chained on a push answer its
     container too (`o << a << b`): their values are stored as a separate
     `o << b` stores b, which the store walks otherwise never see for a
     call whose receiver is not the container itself */
  if (is_push_unshift(wcn))
    for (int p = comp_recv_parent(c, w); p >= 0 && nt_kind(nt, p) == NK_CallNode; p = comp_recv_parent(c, p)) {
      const char *pn = nt_str(nt, p, "name");
      if (!pn || !is_push_unshift(pn)) break;
      int pan; const int *pav = nt_call_args(nt, p, &pan);
      for (int e = 0; e < pan; e++) store_vals_add(sv, pav[e]);
    }
  return sv->n;
}
/* The values node `w` stores into container local (contn, conts): the
   elements of an array/hash literal written to it (with `map_tail`, also a
   collecting iterator's block tail), or the arguments of a push/<</[]= on
   it. Fills sv and answers the count; 0 when not a store. */
static int strbuf_container_store_values(Compiler *c, int w, const char *contn, Scope *conts,
                                         int map_tail, StoreVals *sv) {
  const NodeTable *nt = c->nt;
  sv->n = 0;
  NodeKind wk = nt_kind(nt, w);
  if (wk == NK_LocalVariableWriteNode) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, contn) || comp_scope_of(c, w) != conts) return 0;
    int val = nt_ref(nt, w, "value");
    if (val < 0) return 0;
    NodeKind vk = nt_kind(nt, val);
    if (vk == NK_ArrayNode) {
      int en = 0; const int *el = nt_arr(nt, val, "elements", &en);
      for (int e = 0; e < en; e++) store_vals_add(sv, el[e]);
    }
    else if (map_tail && strbuf_map_block_tail(c, val) >= 0)
      store_vals_add(sv, strbuf_map_block_tail(c, val));
    else if (nt_is_hash_kind(vk)) {
      int en = 0; const int *el = nt_arr(nt, val, "elements", &en);
      for (int e = 0; e < en; e++)
        if (nt_kind(nt, el[e]) == NK_AssocNode) store_vals_add(sv, nt_ref(nt, el[e], "value"));
    }
  }
  else if (wk == NK_CallNode) {
    int wr = nt_ref(nt, w, "receiver");
    if (wr < 0 || nt_kind(nt, wr) != NK_LocalVariableReadNode) return 0;
    const char *wrn = nt_str(nt, wr, "name");
    if (!wrn || !sp_streq(wrn, contn) || comp_scope_of(c, wr) != conts) return 0;
    array_call_store_values(c, w, sv);
  }
  return sv->n;
}
/* What a walk over the values stored into a container does with each one:
   demand it into a shared handle, or ask whether it is (provably not) a
   string. The bits above SB_KIND_MASK count how many container levels lie
   between the walked expression and the strings: `r[0][0] << "!"` walks `r`
   one level out, so the values stored into r are themselves containers whose
   stores are walked in turn. */
enum { SB_DEMAND, SB_HAS_STRING, SB_HAS_NONSTRING, SB_DEMAND_NAMED, SB_KIND_MASK = 3, SB_NEST1 = 4 };
#define SB_KIND(m) ((m) & SB_KIND_MASK)
/* What one outermost store walk has already walked: an expression, a
   method's return, an ivar's or a local container's stores, each by mode,
   with the shallowest depth it was walked at and its answer. The walks
   reach the same method or container along many paths -- a method's return
   through every call naming it, a local through each read of it -- and
   each reached it again in full, so a large program's walk grew with the
   number of paths, not of the things walked. A thing walked again within
   the same walk, no shallower than before, answers what it answered (0
   while its walk is still running: a cycle adds nothing); its demands are
   already made. The memo is dropped when the outermost walk returns.

   Inside the share pass (sb_share_begin / sb_share_end) it is kept across
   the outermost walks instead: the pass starts one from every holder slot
   and every store it visits, and the walks fan out over the same methods,
   containers and parameters, so each slot walked the web the one before it
   had walked. A thing an earlier walk found changing nothing, in the same
   state, changes nothing now, and its demands are made: a generation ends
   wherever the pass reports a change (sb_share_step, as a walk begins: the
   pass's `changed` is folded into `any` and cleared), so no walk reads a
   record left before a write it has not seen, and the records that survive
   to a later walk all answer 0 -- a walk that changed something ended the
   generation it wrote in. */
enum { SBM_EXPR, SBM_RET, SBM_IVAR, SBM_LOCAL };
typedef struct { unsigned long long key; int depth, res, gen, walk; } SbMemo;
static SbMemo *sb_memo;
static int sb_memo_cap, sb_memo_n, sb_memo_gen = 1, sb_walk_nest, sb_walk_id;
static int sb_shared, *sb_share_changed, *sb_share_any, *sb_share_prev_changed, *sb_share_prev_any;
/* the pass's `changed` and `any`; the generation ends here, and again at the end */
static void sb_share_begin(int *changed, int *any) {
  sb_share_prev_changed = sb_share_changed; sb_share_prev_any = sb_share_any;   /* (the pass around the rule: one level) */
  sb_shared++; sb_memo_gen++; sb_memo_n = 0;
  sb_share_changed = changed; sb_share_any = any;
}
/* a change the pass reported since the last step ends the generation */
static void sb_share_step(void) {
  if (sb_share_changed && *sb_share_changed) { sb_memo_gen++; sb_memo_n = 0; *sb_share_any = 1; *sb_share_changed = 0; }
}
/* ... and what was folded into `any` goes back into `changed` */
static void sb_share_end(void) {
  if (sb_share_changed) *sb_share_changed |= *sb_share_any;
  sb_shared--; sb_memo_gen++; sb_memo_n = 0;
  sb_share_changed = sb_share_prev_changed; sb_share_any = sb_share_prev_any;
  sb_share_prev_changed = sb_share_prev_any = NULL;
}
static unsigned long long sb_memo_key(int kind, int a, int b, int mode) {
  return ((unsigned long long)(unsigned)kind << 60) ^ ((unsigned long long)(unsigned)mode << 52) ^
         ((unsigned long long)(unsigned)a << 24) ^ (unsigned long long)(unsigned)(b + 1);
}
static SbMemo *sb_memo_slot(unsigned long long key) {
  if (sb_memo_n * 2 >= sb_memo_cap) {
    int oc = sb_memo_cap; SbMemo *old = sb_memo;
    sb_memo_cap = oc ? oc * 2 : 1024;
    sb_memo = sp_xcalloc((size_t)sb_memo_cap, sizeof *sb_memo);
    sb_memo_n = 0;
    for (int i = 0; i < oc; i++)
      if (old[i].gen == sb_memo_gen) { *sb_memo_slot(old[i].key) = old[i]; sb_memo_n++; }
    free(old);
  }
  unsigned long long h = key * 0x9E3779B97F4A7C15ull;
  for (int i = (int)(h >> 40) & (sb_memo_cap - 1);; i = (i + 1) & (sb_memo_cap - 1))
    if (sb_memo[i].gen != sb_memo_gen || sb_memo[i].key == key) return &sb_memo[i];
}
/* Enter a walk of (kind, a, b, mode) at depth: 1 with *res set when it has
   been walked already, else 0 (the caller walks it and sb_memo_leave's). */
static int sb_memo_enter(int kind, int a, int b, int mode, int depth, int *res) {
  if (sb_walk_nest++ == 0) {
    sb_walk_id++;
    if (!sb_shared) { sb_memo_gen++; sb_memo_n = 0; }
    else sb_share_step();
  }
  unsigned long long key = sb_memo_key(kind, a, b, mode);
  SbMemo *m = sb_memo_slot(key);
  if (m->gen == sb_memo_gen && m->depth <= depth) {
    *res = m->res; sb_walk_nest--; return 1;
  }
  if (m->gen != sb_memo_gen) sb_memo_n++;
  m->key = key; m->gen = sb_memo_gen; m->depth = depth; m->res = 0; m->walk = sb_walk_id;
  return 0;
}
static int sb_memo_leave(int kind, int a, int b, int mode, int res) {
  SbMemo *m = sb_memo_slot(sb_memo_key(kind, a, b, mode));
  if (m->gen == sb_memo_gen && m->key == sb_memo_key(kind, a, b, mode)) m->res |= res;
  sb_walk_nest--;
  return res;
}
static int strbuf_container_source_walk(Compiler *c, int node, int depth, int mode);
static int strbuf_store_leaf(Compiler *c, int sn, int depth, int mode);
/* Some value stored into this container is a string (mode SB_HAS_STRING), or
   provably NOT one (SB_HAS_NONSTRING): a local bound from a method result or
   another variable answers for what that expression built. */
/* The nodes that can store into a local named `name`, ascending: its
   writes, and the calls on a read of it (strbuf_container_store_values
   answers 0 for every other node). Rebuilt when the node table changes;
   each query walked every node of the program, once per container element
   a call argument reads. */
static ANameHash g_cst_names;
static int *g_cst_first, *g_cst_next, g_cst_cap = 0, g_cst_cnt = -1;
static const NodeTable *g_cst_nt;
static unsigned g_cst_ver;
/* The same nodes chained by (scope, name) as well, where the scope is the
   one strbuf_container_store_values tests: the write's own, or the
   receiver read's. The by-name chain carries every store of a local of
   that name in the program -- thousands for a common name on a Rails
   application -- and the walks below asked about one scope's local, so
   each ask read and rejected every other scope's stores: a fifth of the
   storage phase. A bucket's chain is ascending too, and may mix other
   (scope, name) pairs, which the walks' own tests reject as before. */
static int *g_cst_sc_head, *g_cst_sc_next, g_cst_sc_nb;
static unsigned cst_sc_bucket(int si, const char *name) {
  return (sp_strhash(name) ^ ((unsigned)si * 2654435761u)) & (unsigned)(g_cst_sc_nb - 1);
}
static void cst_ready(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (g_cst_nt != nt || g_cst_ver != nt->version || g_cst_cnt != nt->count) {
    anh_free(&g_cst_names); memset(&g_cst_names, 0, sizeof g_cst_names);
    free(g_cst_first); free(g_cst_next); free(g_cst_sc_head); free(g_cst_sc_next);
    g_cst_cap = 64;
    g_cst_first = sp_xmalloc(sizeof(int) * (size_t)g_cst_cap);
    int *last = sp_xmalloc(sizeof(int) * (size_t)g_cst_cap);
    g_cst_next = sp_xmalloc(sizeof(int) * (size_t)(nt->count > 0 ? nt->count : 1));
    g_cst_sc_nb = 16;
    while (g_cst_sc_nb < nt->count && g_cst_sc_nb < (1 << 22)) g_cst_sc_nb <<= 1;
    g_cst_sc_head = sp_xmalloc(sizeof(int) * (size_t)g_cst_sc_nb);
    int *sc_last = sp_xmalloc(sizeof(int) * (size_t)g_cst_sc_nb);
    g_cst_sc_next = sp_xmalloc(sizeof(int) * (size_t)(nt->count > 0 ? nt->count : 1));
    if (!g_cst_first || !last || !g_cst_next || !g_cst_sc_head || !sc_last || !g_cst_sc_next) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    for (int b = 0; b < g_cst_sc_nb; b++) g_cst_sc_head[b] = -1;
    for (int w = 0; w < nt->count; w++) {
      NodeKind wk = nt_kind(nt, w);
      const char *nm = NULL;
      int sn = w;   /* the node whose scope the walks test */
      if (wk == NK_LocalVariableWriteNode) nm = nt_str(nt, w, "name");
      else if (wk == NK_CallNode) {
        int r = nt_ref(nt, w, "receiver");
        if (r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode) { nm = nt_str(nt, r, "name"); sn = r; }
      }
      if (!nm) continue;
      g_cst_next[w] = -1;
      g_cst_sc_next[w] = -1;
      unsigned b = cst_sc_bucket((int)(comp_scope_of(c, sn) - c->scopes), nm);
      if (g_cst_sc_head[b] < 0) g_cst_sc_head[b] = w; else g_cst_sc_next[sc_last[b]] = w;
      sc_last[b] = w;
      int k = anh_find(&g_cst_names, nm);
      if (k < 0) {
        anh_add(&g_cst_names, nm); k = g_cst_names.n - 1;
        if (k >= g_cst_cap) {
          g_cst_cap *= 2;
          g_cst_first = sp_xrealloc(g_cst_first,
                                    sizeof(int) * (size_t)g_cst_cap);
          last = sp_xrealloc(last, sizeof(int) * (size_t)g_cst_cap);
        }
        g_cst_first[k] = w;
      }
      else g_cst_next[last[k]] = w;
      last[k] = w;
    }
    free(last); free(sc_last);
    g_cst_nt = nt; g_cst_ver = nt->version; g_cst_cnt = nt->count;
  }
}
static int cst_first(Compiler *c, const char *name) {
  cst_ready(c);
  int k = name ? anh_find(&g_cst_names, name) : -1;
  return k >= 0 ? g_cst_first[k] : -1;
}
/* the stores that can be local `name` of `scope`'s, ascending, among others
   of the bucket: cst_first's list for the scope, when the walk has one */
static int cst_first_sc(Compiler *c, Scope *scope, const char *name) {
  cst_ready(c);
  if (!name || !scope) return cst_first(c, name);
  return g_cst_sc_head[cst_sc_bucket((int)(scope - c->scopes), name)];
}
static int cst_next_sc(Scope *scope, int w) { return scope ? g_cst_sc_next[w] : g_cst_next[w]; }
/* The same indexed stores used by String sharing, for containers that cross
 * the C extension boundary. The caller owns the returned producer list. */
int *cext_container_stores(Compiler *c, const char *name, Scope *scope, int *count) {
  StoreVals all = {0}, values = {0};
  for (int w = cst_first_sc(c, scope, name); w >= 0; w = cst_next_sc(scope, w)) {
    strbuf_container_store_values(c, w, name, scope, 1, &values);
    for (int j = 0; j < values.n; j++) store_vals_add(&all, values.v[j]);
  }
  free(values.v); *count = all.n; return all.v;
}
/* The calls whose receiver reads an instance variable, chained by the
   variable's name in node order, as cst_ready chains the stores of a local.
   cext_ivar_container_stores read every call of the program per instance
   variable read the container-widening walk reached (and that walk reaches
   each again for every binding of an extension method's parameter): a
   third of the storage phase's samples on an application with a hundred
   thousand scopes. The chains are made again when the table's version
   moves, and extended over the nodes appended since when only its count
   grew (the appended nodes come after every chained one, so the chains stay
   ascending). */
static ANameHash g_ivc_names;
static int *g_ivc_first, *g_ivc_last, *g_ivc_next, g_ivc_cap, g_ivc_cnt;
static const NodeTable *g_ivc_nt;
static unsigned g_ivc_ver;
static void ivc_ready(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (g_ivc_nt != nt || g_ivc_ver != nt->version) {
    anh_free(&g_ivc_names); memset(&g_ivc_names, 0, sizeof g_ivc_names);
    free(g_ivc_first); free(g_ivc_last); free(g_ivc_next);
    g_ivc_cap = 64;
    g_ivc_first = sp_xmalloc(sizeof(int) * (size_t)g_ivc_cap);
    g_ivc_last = sp_xmalloc(sizeof(int) * (size_t)g_ivc_cap);
    g_ivc_next = NULL;
    g_ivc_nt = nt; g_ivc_ver = nt->version; g_ivc_cnt = 0;
  }
  if (g_ivc_cnt == nt->count) return;
  g_ivc_next = sp_xrealloc(g_ivc_next, sizeof(int) * (size_t)nt->count);
  for (int w = g_ivc_cnt; w < nt->count; w++) {
    g_ivc_next[w] = -1;
    if (nt_kind(nt, w) != NK_CallNode) continue;
    int r = nt_ref(nt, w, "receiver");
    if (r < 0 || nt_kind(nt, r) != NK_InstanceVariableReadNode) continue;
    const char *nm = nt_str(nt, r, "name");
    if (!nm) continue;
    int k = anh_find(&g_ivc_names, nm);
    if (k < 0) {
      anh_add(&g_ivc_names, nm); k = g_ivc_names.n - 1;
      if (k >= g_ivc_cap) {
        g_ivc_cap *= 2;
        g_ivc_first = sp_xrealloc(g_ivc_first,
                                  sizeof(int) * (size_t)g_ivc_cap);
        g_ivc_last = sp_xrealloc(g_ivc_last, sizeof(int) * (size_t)g_ivc_cap);
      }
      g_ivc_first[k] = w;
    }
    else g_ivc_next[g_ivc_last[k]] = w;
    g_ivc_last[k] = w;
  }
  g_ivc_cnt = nt->count;
}
/* The values element stores (`@q.push(x)`, `@q << x`, `@q[i] = x`) put into
 * the container an instance variable of class `cls` holds. */
int *cext_ivar_container_stores(Compiler *c, const char *name, int cls, int *count) {
  const NodeTable *nt = c->nt;
  StoreVals all = {0}, values = {0};
  /* the chain is copied before the walk runs over it: a store's values may
     append nodes or move the table's version, which makes the chains again */
  ivc_ready(c);
  int k = name ? anh_find(&g_ivc_names, name) : -1, n = 0, *calls = NULL;
  for (int call = k >= 0 ? g_ivc_first[k] : -1; call >= 0; call = g_ivc_next[call]) {
    if (!(n & (n - 1))) calls = realloc(calls, sizeof(int) * (size_t)(n ? 2 * n : 1));
    if (!calls) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    calls[n++] = call;
  }
  for (int i = 0; i < n; i++) {
    int call = calls[i], r = nt_ref(nt, call, "receiver");   /* (the chain's: a read of name) */
    if (comp_ivar_owner(c, r) != cls) continue;
    values.n = 0; array_call_store_values(c, call, &values);
    for (int j = 0; j < values.n; j++) store_vals_add(&all, values.v[j]);
  }
  free(calls);
  free(values.v); *count = all.n; return all.v;
}

static int strbuf_container_stores_kind(Compiler *c, const char *contn, Scope *conts,
                                        int depth, int mode) {
  const NodeTable *nt = c->nt;
  if (depth > 8) return 0;
  StoreVals stores = {0};
  int found = 0;
  /* the indexed nodes in ascending order, then any the walk itself added */
  int n0 = nt->count;
  int *cand = NULL, ncand = 0;
  for (int w = cst_first_sc(c, conts, contn); w >= 0; w = cst_next_sc(conts, w)) {
    if (!(ncand & (ncand - 1))) cand = realloc(cand, sizeof(int) * (size_t)(ncand ? ncand * 2 : 1));
    cand[ncand++] = w;
  }
  for (int i = 0; !found && i < ncand + (nt->count - n0); i++) {
    int w = i < ncand ? cand[i] : n0 + (i - ncand);
    int nst = strbuf_container_store_values(c, w, contn, conts, SB_KIND(mode) == SB_HAS_STRING, &stores);
    for (int e = 0; e < nst && !found; e++)
      found = strbuf_store_leaf(c, stores.v[e], depth, mode);
    if (!found && nst == 0 && nt_kind(nt, w) == NK_LocalVariableWriteNode) {
      const char *wn = nt_str(nt, w, "name");
      if (wn && sp_streq(wn, contn) && comp_scope_of(c, w) == conts &&
          strbuf_container_source_walk(c, nt_ref(nt, w, "value"), depth + 1, mode))
        found = 1;
    }
  }
  free(cand);
  free(stores.v);
  return found;
}
static int strbuf_container_stores_string(Compiler *c, const char *contn, Scope *conts) {
  return strbuf_container_stores_kind(c, contn, conts, 0, SB_HAS_STRING);
}
/* The complement of the test above: some value stored into this container is
   provably NOT a string. Such a container is heterogeneous, so a local bound
   from one of its elements is not an alias for a string, whatever the
   mutator-name table says about the calls made on it (#4240). Only a store
   whose type the analysis actually knows counts -- an UNKNOWN one says
   nothing, and answering yes on it would give up the promotion everywhere. */
static int strbuf_container_stores_nonstring(Compiler *c, const char *contn, Scope *conts) {
  return strbuf_container_stores_kind(c, contn, conts, 0, SB_HAS_NONSTRING);
}
/* Is every write of local `rn` (read at `recv`) an array literal? Then the
   local BUILT its array and a widened slot keeps naming it; bound from an
   element or an ivar read it is another name for storage something else
   holds, and the widening's converted copy would cut the alias (#4412). */
int pw_local_owns_array(Compiler *c, int recv, const char *rn) {
  const NodeTable *nt = c->nt;
  Scope *ls = comp_scope_of(c, recv);
  int owns = 1, saw = 0;
  for (int w = comp_kind_first(c, NK_LocalVariableWriteNode); w >= 0 && owns; w = comp_kind_next(c, w)) {
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, rn) || comp_scope_of(c, w) != ls) continue;
    saw = 1;
    int wv = nt_ref(nt, w, "value");
    if (wv < 0 || nt_kind(nt, wv) != NK_ArrayNode) owns = 0;
  }
  return saw && owns;
}
/* Does method scope `mi` mutate its parameter `name` in place (a push, a
   store, a bang), directly or by handing it to a receiverless user method
   that does? The promote reconciliation keeps such a parameter at its kind:
   the argument is passed by reference only while the two agree (#4480). */
int pw_scope_mutates_param(Compiler *c, int mi, const char *name) {
  static const char *const muts[] = {
    "<<", "push", "append", "unshift", "prepend", "insert", "[]=", "concat",
    "pop", "shift", "delete", "delete_at", "delete_if", "clear", "replace",
    "fill", "map!", "collect!", "select!", "filter!", "reject!", "sort!",
    "sort_by!", "uniq!", "compact!", "reverse!", "shuffle!", "rotate!",
    "slice!", "keep_if", "flatten!", NULL };
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, q) {
    if (c->nscope[q] != mi) continue;
    const char *cnm = nt_str(nt, q, "name");
    if (!cnm) continue;
    int r = nt_ref(nt, q, "receiver");
    if (r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode) {
      const char *rn = nt_str(nt, r, "name");
      if (rn && sp_streq(rn, name))
        for (int k = 0; muts[k]; k++) if (sp_streq(cnm, muts[k])) return 1;
    }
    if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) continue;
    int aa = nt_ref(nt, q, "arguments"); int an = 0;
    const int *av = aa >= 0 ? nt_arr(nt, aa, "arguments", &an) : NULL;
    for (int k = 0; k < an; k++) {
      if (nt_kind(nt, av[k]) != NK_LocalVariableReadNode) continue;
      const char *vn = nt_str(nt, av[k], "name");
      if (!vn || !sp_streq(vn, name)) continue;
      /* passed on: conservatively, a callee that takes it may mutate it */
      return 1;
    }
  }
  return 0;
}
/* Iterators whose block receives the ELEMENT as its first parameter. */
int strbuf_elem_first_iterator(const char *n) {
  static const char *const names[] = {
    "each", "each_with_index", "each_with_object", "each_entry", "reverse_each",
    "cycle", "map", "collect", "map!", "collect!", "flat_map", "collect_concat",
    "select", "filter", "select!", "filter!", "find_all", "reject", "reject!",
    "delete_if", "keep_if", "filter_map", "find", "detect", "find_index",
    "index", "rindex", "count", "any?", "all?", "none?", "one?", "sum",
    "min_by", "max_by", "minmax_by", "sort_by", "sort_by!", "group_by",
    "partition", "take_while", "drop_while", "uniq", "tally_by", "to_h",
    NULL };
  return str_in(n, names);
}
/* The nodes that can store into a local, keyed by (name, scope): a write of
   it, and a call on it as the receiver. The question below was answered by a
   walk of the whole node table per container, and it is asked per container
   per round -- the largest single term of lobsters' analysis. Built once per
   promote_shared_stored_strings run (a round's desugars rename and re-point
   nodes in between) and again if the table grows; each list is ascending, so
   the stores are met in the order the walk met them. */
typedef struct SbStoreEnt { const char *name; Scope *sc; int *ids; int n, cap; struct SbStoreEnt *next; } SbStoreEnt;
/* (the buckets grow with the program: a fixed 4096 left a large one's
   chains hundreds long, walked by every add and every lookup) */
static SbStoreEnt **sb_store_tab;
static unsigned sb_store_nb;
static const NodeTable *sb_store_nt; static int sb_store_count = -1; static int sb_store_valid;
static unsigned sb_store_hash(const char *nm, Scope *sc) {
  return sp_strhash(nm) ^ (unsigned)((uintptr_t)sc >> 4);
}
static void svc_clear(void);
static void sb_store_clear(void) {
  svc_clear();
  for (unsigned b = 0; b < sb_store_nb; b++) {
    for (SbStoreEnt *e = sb_store_tab[b]; e; ) { SbStoreEnt *nx = e->next; free(e->ids); free(e); e = nx; }
    sb_store_tab[b] = NULL;
  }
  sb_store_valid = 0;
}
static void sb_store_add(const char *nm, Scope *sc, int id) {
  unsigned b = sb_store_hash(nm, sc) & (sb_store_nb - 1);
  SbStoreEnt *e = sb_store_tab[b];
  while (e && !(e->sc == sc && sp_streq(e->name, nm))) e = e->next;
  if (!e) {
    e = sp_xcalloc(1, sizeof *e); e->name = nm; e->sc = sc;
    e->next = sb_store_tab[b]; sb_store_tab[b] = e;
  }
  SP_VEC_ENSURE(e->ids, e->cap, e->n + 1, 4);
  e->ids[e->n++] = id;
}
static const int *sb_store_nodes(Compiler *c, const char *nm, Scope *sc, int *n) {
  const NodeTable *nt = c->nt;
  if (!sb_store_valid || sb_store_nt != nt || sb_store_count != nt->count) {
    sb_store_clear();
    unsigned nb = 4096;
    while (nb < (unsigned)nt->count / 2 && nb < (1u << 24)) nb <<= 1;
    if (nb != sb_store_nb) {
      free(sb_store_tab);
      sb_store_tab = sp_xcalloc(nb, sizeof *sb_store_tab);
      sb_store_nb = nb;
    }
    for (int id = 0; id < nt->count; id++) {
      NodeKind k = nt_kind(nt, id);
      if (k == NK_LocalVariableWriteNode) {
        const char *wn = nt_str(nt, id, "name");
        if (wn) sb_store_add(wn, comp_scope_of(c, id), id);
      }
      /* `(h[k] ||= []) << s` hands out the element it reads or stores */
      else if (k == NK_CallNode || k == NK_IndexOrWriteNode) {
        int r = nt_ref(nt, id, "receiver");
        if (r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode) continue;
        const char *rn = nt_str(nt, r, "name");
        if (rn) sb_store_add(rn, comp_scope_of(c, r), id);
      }
    }
    sb_store_nt = nt; sb_store_count = nt->count; sb_store_valid = 1;
  }
  for (SbStoreEnt *e = sb_store_tab[sb_store_hash(nm, sc) & (sb_store_nb - 1)]; e; e = e->next)
    if (e->sc == sc && sp_streq(e->name, nm)) { *n = e->n; return e->ids; }
  *n = 0; return NULL;
}
/* The values each indexed store stores, kept beside the index (and dropped
   with it): a container's stores are walked once per outermost walk that
   reaches the container, the walk memo being dropped between, and every
   walk read each store's name, receiver and arguments over again -- on a
   Rails program 9% of a sampled window of the share pass. A write of a
   call's value is not kept: the collecting iterator's tail it may store
   goes with the call's plan, which moves as the pass promotes. The values
   go with the table's version and edits as well as with the index: an
   edit that replaces a store's argument array moves neither the node count
   nor the version, only edits. */
static int *svc_off, *svc_n, *svc_pool, svc_cap, svc_pool_n, svc_pool_cap;
static const NodeTable *svc_nt; static unsigned svc_ver; static unsigned long svc_edits;
static void svc_clear(void) {
  free(svc_off); free(svc_n); svc_off = svc_n = NULL; svc_cap = 0; svc_pool_n = 0;
}
static int sb_store_values(Compiler *c, int w, const char *contn, Scope *conts, StoreVals *sv) {
  const NodeTable *nt = c->nt;
  if (svc_nt != nt || svc_ver != nt->version || svc_edits != nt->edits) {
    svc_clear();
    svc_nt = nt; svc_ver = nt->version; svc_edits = nt->edits;
  }
  if (w >= svc_cap) {
    int cap = nt->count > w + 1 ? nt->count : w + 1;
    svc_off = sp_xrealloc(svc_off, sizeof(int) * (size_t)cap);
    svc_n = sp_xrealloc(svc_n, sizeof(int) * (size_t)cap);
    for (int i = svc_cap; i < cap; i++) svc_off[i] = -2;
    svc_cap = cap;
  }
  if (svc_off[w] >= 0) {
    sv->n = 0;
    for (int i = 0; i < svc_n[w]; i++) store_vals_add(sv, svc_pool[svc_off[w] + i]);
    return sv->n;
  }
  int n = strbuf_container_store_values(c, w, contn, conts, 1, sv);
  if (svc_off[w] == -1) return n;
  if (nt_kind(nt, w) == NK_LocalVariableWriteNode) {
    int val = nt_ref(nt, w, "value");
    if (val >= 0 && nt_kind(nt, val) == NK_CallNode) { svc_off[w] = -1; return n; }
  }
  if (svc_pool_n + n > svc_pool_cap) {
    svc_pool_cap = (svc_pool_n + n) * 2 + 256;
    svc_pool = sp_xrealloc(svc_pool, sizeof(int) * (size_t)svc_pool_cap);
  }
  svc_off[w] = svc_pool_n; svc_n[w] = n;
  for (int i = 0; i < n; i++) svc_pool[svc_pool_n++] = sv->v[i];
  return n;
}
static int strbuf_demand_value_leaves(Compiler *c, int node, int depth);
/* One value stored into a container whose elements are mutated through it:
   an eligible string local promotes, a string expression marks for a
   fresh-handle wrap at the store site. */
static int strbuf_block_param_source_walk(Compiler *c, const char *vn, Scope *vs,
                                          int depth, int mode, int leaf, int *bound);
/* Does value `v` show it can be a String: a String-typed expression, a
   branch of a conditional that is one, or an element read of an Array or
   Hash literal holding one? Unlike poly_var_may_hold_string, a value it
   cannot see answers no: what asks is a refusal. */
static int poly_value_shows_string(Compiler *c, int v);
static int poly_leaf_shows_string(const VpLeaf *lf, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  /* (a walk cut short saw nothing: a value it cannot see answers no) */
  if (lf->kind != VPK_EXPR && lf->kind != VPK_JUMP) return 0;
  int v = lf->node;
  TyKind vt = infer_type(c, v);
  if (ty_is_string(vt)) return 1;
  if (nt_kind(nt, v) != NK_CallNode) return 0;
  int r = nt_paren_single(nt, nt_ref(nt, v, "receiver"));
  if (r < 0 || !container_elem_read_p(nt, v)) return 0;
  int en = 0; const int *el = NULL;
  if (nt_kind(nt, r) == NK_ArrayNode) el = nt_arr(nt, r, "elements", &en);
  for (int e = 0; e < en; e++) if (poly_value_shows_string(c, el[e])) return 1;
  if (nt_kind(nt, r) == NK_HashNode) {
    el = nt_arr(nt, r, "elements", &en);
    for (int e = 0; e < en; e++)
      if (nt_kind(nt, el[e]) == NK_AssocNode && poly_value_shows_string(c, nt_ref(nt, el[e], "value")))
        return 1;
  }
  return 0;
}
static int poly_value_shows_string(Compiler *c, int v) {
  return for_each_value_position(c->nt, v, VP_AND_LEFT | VPS_IF | VPS_UNLESS | VPS_LOGIC, poly_leaf_shows_string, c);
}
/* Can boxed local (vn, vs) hold a String, by what one of its writes shows? */
static int poly_local_shows_string(Compiler *c, const char *vn, Scope *vs) {
  const NodeTable *nt = c->nt;
  for (int w = comp_lvw_first_sc(c, (int)(vs - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w))
    if (nt_kind(nt, w) == NK_LocalVariableWriteNode && comp_scope_of(c, w) == vs &&
        sp_streq(nt_str(nt, w, "name"), vn) && poly_value_shows_string(c, nt_ref(nt, w, "value")))
      return 1;
  return 0;
}
/* Is block parameter (vn, vs) bound only by the yields of user methods
   (`each { |e| acc << e }` over a yielding each, inlined or taking its
   block as a proc), which hand over what they yield? A Struct's each is
   the compiler's own, over members the share facts do not follow. */
static int block_param_user_yield_only(Compiler *c, const char *vn, Scope *vs) {
  const NodeTable *nt = c->nt;
  int any = 0;
  /* the calls whose literal block's parameters live in vs (comp_bcall_first) */
  for (int w = comp_bcall_first(c, (int)(vs - c->scopes)); w >= 0; w = comp_bcall_next(c, w)) {
    int blk = nt_ref(nt, w, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || comp_scope_of(c, blk) != vs) continue;
    int named = 0;
    for (int k = 0; k < 4 && !named; k++) {
      const char *bp = block_param_name(c, blk, k);
      if (!bp) break;
      named = sp_streq(bp, vn);
    }
    if (!named) continue;
    int mi = an_call_target_mi(c, w);
    Scope *m = mi >= 0 ? &c->scopes[mi] : NULL;
    if (!m || !(m->yields || m->is_lowered_yield) || (m->class_id >= 0 && c->classes[m->class_id].is_struct))
      return 0;
    any = 1;
  }
  return any;
}
/* Is n a call on a boxed receiver whose answer is a new String whatever
   class the receiver is (`v.upcase`): a builtin of a name no method of the
   program defines, which String's own share row and every other builtin
   family's that has it answer with a value they were not handed
   (BSH_PURE)? One that can answer its receiver, an element or an argument
   (`itself`, `first`, `max`), or a name String has no row for (`value`,
   `resume`, `deq`, which answer what another object holds), is no new
   String. */
static int strbuf_poly_call_fresh(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0 || nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "receiver") < 0 || nt_ref(nt, n, "block") >= 0 ||
      container_elem_read_p(nt, n) || infer_type(c, n) != TY_POLY ||
      infer_type(c, nt_ref(nt, n, "receiver")) != TY_POLY) return 0;
  const char *nm = nt_str(nt, n, "name");
  if (!nm || an_any_scope_by_name(c, nm) >= 0 || bop_share_named(TY_STRING, nm) != BSH_PURE) return 0;
  static const TyKind fams[] = { BOP_ANY_ARRAY, BOP_ANY_HASH, BOP_ANY_RECV };
  for (size_t i = 0; i < sizeof fams / sizeof fams[0]; i++) {
    int sh = bop_share_named(fams[i], nm);
    if (sh && sh != BSH_PURE) return 0;
  }
  return 1;
}
static int lift_poly_read_store(Compiler *c, int a);
/* The local a String's own conversion reads (`s.to_s`, `s.to_str`,
   `s.itself`, no program method of the name reaching it), whose value is
   that local's String; -1 for any other node. */
int an_str_conversion_local(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  v = nt_paren_single(nt, v);
  if (v < 0 || nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "block") >= 0 || call_plain_argc(c, v) != 0)
    return -1;
  const char *nm = nt_str(nt, v, "name");
  int r = nt_paren_single(nt, nt_ref(nt, v, "receiver"));
  if (!nm || r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode ||
      !(sp_streq(nm, "to_s") || sp_streq(nm, "to_str") || sp_streq(nm, "itself")))
    return -1;
  TyKind rt = comp_ntype(c, r);
  int ms[CPT_MAX];
  return (ty_is_string(rt)) && cplan_targets(c, v, ms, CPT_MAX) == 0 ? r : -1;
}
static int strbuf_demand_store_leaf(Compiler *c, int sn, int depth);
/* --share-strings: the Strings of nested literal lit (an Array's elements,
   a Hash's values) are demanded as the outer literal's are, but for a
   String literal: it is frozen, so no mutation needs its handle (its plain
   box raises the FrozenError). */
static int strbuf_demand_nested_literal(Compiler *c, int lit, int depth) {
  const NodeTable *nt = c->nt;
  if (depth > 8) return 0;
  int en = 0, changed = 0, hash = nt_kind(nt, lit) == NK_HashNode;
  const int *el = nt_arr(nt, lit, "elements", &en);
  for (int e = 0; e < en; e++) {
    int v = hash ? (nt_kind(nt, el[e]) == NK_AssocNode ? nt_ref(nt, el[e], "value") : -1) : el[e];
    if (v < 0 || nt_kind(nt, nt_paren_single(nt, v)) == NK_StringNode) continue;
    changed |= strbuf_demand_store_leaf(c, v, depth);
  }
  return changed;
}
static int strbuf_demand_store_leaf(Compiler *c, int sn, int depth) {
  const NodeTable *nt = c->nt;
  if (sn < 0 || comp_strbuf_box_stored(c, sn)) return 0;
  /* A frozen String (a literal, repr_frozen_literal) needs no handle: no
     mutation reaches it, its plain box raises the FrozenError, and it is
     the one object each read answers, as strbuf_demand_nested_literal
     leaves a nested literal's. Wrapped in a handle, the store copied it
     for nothing. */
  if (repr_frozen_literal(c, sn)) return 0;
  /* Parentheses around one statement are transparent: the demand is the
     statement's, as if they were not there, and the parenthesis carries
     the mark only once the statement does. emit_boxed_impl boxes the
     statement itself, so a mark on the parenthesis alone stored a plain
     box over a copy, and `r << (+"a")` or `r << (c ? s : t)` lost a later
     `r[0] << x`; the parenthesis keeps its mark for a call argument that
     ran first into a temp, which is boxed by the parenthesis's own type. */
  int snp = nt_paren_single(nt, sn);
  if (snp >= 0 && snp != sn) {
    int ch = strbuf_demand_store_leaf(c, snp, depth);
    if (comp_strbuf_box_stored(c, snp)) { comp_set_strbuf_box(c, sn, 1); ch = 1; }
    return ch;
  }
  /* --share-strings: a nested Array or Hash literal whose own elements the
     rule shares (`[[+"ab", 1], 2]` with `id(x[0][0]).upcase!`) */
  NodeKind snk = nt_kind(nt, nt_paren_single(nt, sn));
  if ((snk == NK_ArrayNode || snk == NK_HashNode))
    return strbuf_demand_nested_literal(c, nt_paren_single(nt, sn), depth + 1);
  /* the node's type is asked once here, which refreshes the cache the
     cases below read */
  int snu = nt_paren_single(nt, sn);
  if (snu >= 0 && nt_kind(nt, snu) == NK_CallNode) infer_type(c, snu);
  if (nt_kind(nt, sn) == NK_LocalVariableReadNode) {
    const char *snm = nt_str(nt, sn, "name");
    Scope *sns = comp_scope_of(c, sn);
    LocalVar *snv = (snm && sns) ? scope_local(sns, snm) : NULL;
    if (!snv) return 0;
    /* a block parameter is what the iterator hands it: those strings are
       the ones stored */
    /* a parameter no element iterator binds holds a String the walk
       cannot reach (refuse_stored_block_param); a boxed one is asked about
       once the mutation is known to be a String's (refuse_string_read_copies) */
    if (snv->is_block_param) {
      /* The share rule's slot already carries the handle. A literal
         stores that read without demanding its iterator's sources again. */
      if (an_arg_is_shared_handle(c, sn)) {
        comp_set_strbuf_box(c, sn, 1);
        return 1;
      }
      int bound = 0;
      int ch = strbuf_block_param_source_walk(c, snm, sns, depth, SB_DEMAND, 1, &bound);
      if (!bound && (ty_is_string(snv->type))) {
        /* --share-strings: the route is the rule's (share_route_defer, in the refusal).
           A parameter the rule shares holds the handle what binds it hands over
           (share_default_apply), or the seal refuses it by name, and the element is
           that handle (`each { |e| acc << e }` over a yielding each) */
        int yo = block_param_user_yield_only(c, snm, sns);
        if (yo && c->share_applied &&
            repr_local_shares(c, sns, snv)) {
          if (snv->type != TY_STRBUF || !snv->str_shared) { lv_set_type(snv, TY_STRBUF); { snv->str_shared = 1; comp_touch_scope(snv->owner); } ch = 1; }
          if (!comp_strbuf_box_stored(c, sn)) { comp_set_strbuf_box(c, sn, 1); ch = 1; }
        }
      }
      return ch;
    }
    /* a method parameter stores the caller's string: the parameter becomes
       a handle, and the handle pass pulls each caller's argument in */
    if (snv->is_param && !snv->is_cell &&
        an_param_idx(sns, snm) >= 0 &&
        (ty_is_string(snv->type))) {
      lv_set_type(snv, TY_STRBUF); { snv->str_shared = 1; comp_touch_scope(snv->owner); }
      comp_set_strbuf_box(c, sn, 1);
      return 1;
    }
    /* a poly parameter stored into the container (`def <<(v) = @values
       << v` reached through a poly receiver; its type may not be settled
       yet, and a read that ends up typed is not lifted): the read lifts a String it
       holds into the handle, stored back, and the callers' Strings are
       pulled in as for any parameter appended to */
    if (snv->is_param && !snv->is_cell && !snv->is_block_param &&
        an_param_idx(sns, snm) >= 0 && (ty_is_untyped(snv->type))) {
      if (comp_poly_strbuf_lift_stored(c, sn)) return 0;
      comp_mark_poly_strbuf_lift(c, sn, 1);
      snv->poly_lift |= POLY_LIFT_APPENDED;
      return 1;
    }
    /* A boxed local (`s = [+"xy", 1][k]`) has no handle route here: the
       element the container keeps is a copy of the String it holds, and a
       mutation through the element (`[s][0].prepend(x)`, `[s].each { |e|
       e << x }`) is lost or finds no method. Refused (#6765) rather than
       compiled with the change lost; a container flowing in is left out,
       its own mutations reach it. */
    if (snv->type == TY_POLY && !snv->is_param && !snv->poly_ctr && poly_local_shows_string(c, snm, sns)) {
      /* Lift the stored read so aliases and elements can keep the same
         String handle when the local's type widens. */
      int ch = 0;
      {
        ch = lift_poly_read_store(c, sn);
        return ch;
      }
    }
    if (!strbuf_slot_eligible(c, snm, sns, snv)) return 0;
    if (strbuf_mut_kind(c, snm, sns) < 0) return 0;
    lv_set_type(snv, TY_STRBUF); { snv->str_shared = 1; comp_touch_scope(snv->owner); }
    comp_set_strbuf_box(c, sn, 1);
    return 1;
  }
  /* an ivar stores its own String the way a local does: the slot takes the
     handle and the element is that handle. Wrapped fresh at the store site,
     the element was a copy, and an append through it never reached the
     ivar (#6179). */
  if (nt_kind(nt, sn) == NK_InstanceVariableReadNode) {
    const char *ivn = nt_str(nt, sn, "name");
    int icid = comp_ivar_owner(c, sn);
    if (ivn && icid >= 0 && strbuf_ivar_mut_kind(c, icid, ivn) >= 0) {
      int ch = strbuf_promote_ivar(c, icid, ivn);
      int iv = comp_ivar_index(&c->classes[icid], ivn);
      if (iv >= 0 && c->classes[icid].ivar_str_shared[iv]) {
        comp_set_strbuf_box(c, sn, 1);
        return 1;
      }
      if (ch) return 1;
    }
  }
  TyKind st2 = infer_type(c, sn);
  if (st2 == TY_POLY) {
    int ch = strbuf_demand_value_leaves(c, sn, 0);
    /* --share-strings: a boxed call's new String (`k << v.upcase` over a
       boxed v, strbuf_poly_call_fresh) is a plain box, which a mutation
       through the element cannot change: `k[0] << "!"` appended to a copy
       and the element kept its old text. The store lifts it into a handle
       (sp_poly_strbuf_lift), so the element is the String the mutation
       reaches; no other name holds that String. */
    if (strbuf_poly_call_fresh(c, snu) && !comp_poly_strbuf_lift_stored(c, snu)) {
      comp_mark_poly_strbuf_lift(c, snu, STRBUF_LIFT_FRESH_CALL);
      ch = 1;
    }
    return ch;
  }
  if (!ty_is_string(st2)) return 0;
  comp_set_strbuf_box(c, sn, 1);
  return 1;
}
static int strbuf_store_leaf(Compiler *c, int sn, int depth, int mode) {
  if (mode >= SB_NEST1) return strbuf_container_source_walk(c, sn, depth + 1, mode - SB_NEST1);
  if (mode == SB_DEMAND_NAMED || mode == SB_DEMAND) return strbuf_demand_store_leaf(c, sn, depth);
  TyKind st = sn >= 0 ? infer_type(c, sn) : TY_UNKNOWN;
  if (mode == SB_HAS_STRING) return ty_is_string(st);
  return st != TY_UNKNOWN && st != TY_POLY && st != TY_STRING && st != TY_STRBUF;
}
static int strbuf_demand_container_stores_here(Compiler *c, const char *contn, Scope *conts,
                                               int depth, int mode) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  if (depth > 8) return 0;
    /* every store into this container local (same scope): array/hash
       literal writes, push/<<, []= */
    int nsn = 0;
    const int *sns0 = sb_store_nodes(c, contn, conts, &nsn);
    StoreVals stores = {0};
    for (int si = 0; si < nsn; si++) {
      int nst = sb_store_values(c, sns0[si], contn, conts, &stores);
      for (int e3 = 0; e3 < nst; e3++)
        changed |= strbuf_store_leaf(c, stores.v[e3], depth, mode);
      /* the strings sit a level in (`h.each { |k, vs| vs.each(&:strip!) }`)
         and a push lands in an element the container hands out (`h[k] <<
         s`): the push stores into that inner container */
      int orw = nt_kind(nt, sns0[si]) == NK_IndexOrWriteNode;
      if (orw) changed |= strbuf_store_leaf(c, nt_ref(nt, sns0[si], "value"), depth, mode);
      if (mode >= SB_NEST1 && nst == 0 && (orw || container_elem_read_p(nt, sns0[si]))) {
        int p = comp_recv_parent(c, sns0[si]);
        StoreVals inner = {0};
        int ni = p >= 0 && nt_kind(nt, p) == NK_CallNode ? array_call_store_values(c, p, &inner) : 0;
        for (int e3 = 0; e3 < ni; e3++)
          changed |= strbuf_store_leaf(c, inner.v[e3], depth, mode - SB_NEST1);
        free(inner.v);
      }
      /* bound from a method result, an ivar or another local: the container
         is whatever that expression built (`x = mk; x[0] << "q"`) */
      if (nst == 0 && nt_kind(nt, sns0[si]) == NK_LocalVariableWriteNode) {
        const char *wn = nt_str(nt, sns0[si], "name");
        if (wn && sp_streq(wn, contn) && comp_scope_of(c, sns0[si]) == conts)
          changed |= strbuf_container_source_walk(c, nt_ref(nt, sns0[si], "value"), depth + 1, mode);
      }
    }
    free(stores.v);
  return changed;
}

/* A container that is a PARAMETER has no stores of its own: they live at the
   call sites, in whatever the callers pass. `def bang(a) = a.each { |w| w <<
   "#" }` mutates the caller's elements through the parameter, so the demand
   has to reach the caller's container -- and a caller that passes its own
   parameter on carries it one level further. Without this the callee's block
   param became a handle while the caller's array stayed typed, and the two
   did not even agree on the element's C type. A literal argument is its own
   store site: its string elements mark for the handle wrap directly. */
int an_call_targets_scope(Compiler *c, int u, int mi2, Scope *m2);
static int an_class_dynamic_new_risk(Compiler *c, int cid);
static int sb_call_reaches(Compiler *c, int u, int mi, Scope *m);
static int strbuf_demand_local_container(Compiler *c, const char *vn, Scope *vs, int depth, int mode);
/* After inference, the argument bindings no longer move. Keep their reverse
   edges on the compiler: a parameter query visits its sources, not every
   call with the same name. A bare super carries a source parameter instead
   of an argument node. Before storage the existing per-pass walk is used. */
typedef struct { int next, node, scope, param, loose; } SbArgEdge;
/* Plain argument lists of up to SB_PLAIN_MAX - 1 arguments, bound to a method
   by its layout, give the same parameter -> argument-index map whatever the
   call: `plain` holds it per (method, count), built when first asked, only
   while the index is being built (strbuf_arg_index_build). */
enum { SB_PLAIN_MAX = 8 };
typedef struct SbArgIndex {
  int *off, *head;
  SbArgEdge *edges;
  int n, cap, changed;
  int **plain;
} SbArgIndex;
void strbuf_arg_index_free(Compiler *c) {
  SbArgIndex *x = c->sb_args;
  if (!x) return;
  free(x->off); free(x->head); free(x->edges); free(x);
  c->sb_args = NULL;
}
int strbuf_arg_index_changed(Compiler *c) {
  return c->sb_args && c->sb_args->changed;
}
void strbuf_arg_index_set_changed(Compiler *c, int v) {
  if (c->sb_args) c->sb_args->changed = v;
}
/* The parameters one outermost walk has already followed back to their
   callers, each with the shallowest depth it was walked at. A parameter
   handed on through a chain of methods, each called from several places,
   was walked once per path to it -- exponential in the chain's length, and
   each walk scans every call. Walking it again within the same walk, no
   shallower than before, demands nothing new. */
typedef struct { int mi, pj, mode, depth; } SbParamSeen;
static SbParamSeen *sb_param_seen;
static int sb_param_seen_n, sb_param_seen_cap, sb_param_walk_nest;
static int sb_param_seen_check(int mi, int pj, int mode, int depth) {
  for (int i = 0; i < sb_param_seen_n; i++) {
    SbParamSeen *s = &sb_param_seen[i];
    if (s->mi != mi || s->pj != pj || s->mode != mode) continue;
    if (s->depth <= depth) return 1;
    s->depth = depth;
    return 0;
  }
  SP_VEC_ENSURE(sb_param_seen, sb_param_seen_cap, sb_param_seen_n + 1, 64);
  sb_param_seen[sb_param_seen_n++] = (SbParamSeen){ mi, pj, mode, depth };
  return 0;
}
static int strbuf_demand_param_container_stores_walk(Compiler *c, const char *pn, Scope *ps,
                                                     int depth, int mode);
/* The calls that can reach method scope m, ascending, as an_call_targets_scope
   decides it: those named as m is, those under a name some class aliases a
   method as, and `new` for an initialize. Every other call answers no there,
   so the walk below asks only these -- it asked every call of the program for
   each parameter it followed, and a large program's walk spent its time in
   that scan. Collected up front: the walk can rebuild the by-name lists. */
int an_alias_name(Compiler *c, const char *nm);
int an_alias_by_old_first(Compiler *c, const char *nm);
static int *ao_next; static const char **ao_new;
static int sb_int_cmp(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  return (x > y) - (x < y);
}
/* v[0..n), made of nr ascending runs starting at run[0..nr) (run[nr] == n),
   in ascending order: adjacent runs merged pairwise until one is left. v
   is freed; the merged copy is returned. */
static int *sb_merge_runs(int *v, int n, int *run, int nr) {
  int *w = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
  while (nr > 1) {
    int k = 0;
    for (int r = 0; r < nr; r += 2) {
      int lo = run[r], mid = run[r + 1 < nr ? r + 1 : nr], hi = run[r + 2 < nr ? r + 2 : nr];
      int i = lo, j = mid, o = lo;
      while (i < mid && j < hi) w[o++] = v[i] <= v[j] ? v[i++] : v[j++];
      while (i < mid) w[o++] = v[i++];
      while (j < hi) w[o++] = v[j++];
      run[k++] = lo;
    }
    run[k] = n;
    nr = k;
    int *t = v; v = w; w = t;
  }
  free(w);
  return v;
}
int *an_scope_call_candidates(Compiler *c, Scope *m, int *n) {
  int cap = 16, cnt = 0;
  int *v = sp_xmalloc(sizeof(int) * (size_t)cap);
  const char *names[2] = { m->name, sp_streq(m->name ? m->name : "", "initialize") ? "new" : NULL };
  ANameHash seen; memset(&seen, 0, sizeof seen);
  int nnames = 0; const char **all = NULL;
  for (int i = 0; i < 2; i++)
    if (names[i] && !anh_has(&seen, names[i])) {
      anh_add(&seen, names[i]);
      all = sp_xrealloc(all, sizeof *all * (size_t)(nnames + 1)); all[nnames++] = names[i];
    }
  /* ... and the alias names that lead to one of them: an alias resolves by
     name, from its new name to its old (comp_resolve_alias_ex), so only a
     name whose chain of old names reaches the method's can call it. Every
     alias name of the program was a candidate before, and each method asked
     every call on all of them through its receiver's classes. The names
     found are walked in turn (`all` grows under the walk), each through the
     aliases of that old name: reading every class's aliases per step, for
     every method the pass walked back from, was 4% of a Rails program's
     share pass. */
  for (int i = 0; i < nnames; i++)
    for (int e = an_alias_by_old_first(c, all[i]); e >= 0; e = ao_next[e]) {
      const char *an = ao_new[e];
      if (anh_has(&seen, an)) continue;
      anh_add(&seen, an);
      all = sp_xrealloc(all, sizeof *all * (size_t)(nnames + 1)); all[nnames++] = an;
    }
  /* each name's chain is ascending (an_calls_named_first), so v is one
     ascending run per name: the runs are merged, not sorted. qsort of a
     common name's calls, asked again for each method of the name, was most
     of this function on a Rails program. A run out of order is sorted as
     before. */
  int runs_sorted = 1;
  int *run = sp_xmalloc(sizeof(int) * (size_t)(nnames + 1));
  for (int i = 0; i < nnames; i++) {
    run[i] = cnt;
    for (int u = an_calls_named_first(c, all[i]); u >= 0; u = an_calls_named_next(u)) {
      if (cnt == cap) {
        cap *= 2; v = sp_xrealloc(v, sizeof(int) * (size_t)cap);
      }
      if (cnt > run[i] && v[cnt - 1] > u) runs_sorted = 0;
      v[cnt++] = u;
    }
  }
  run[nnames] = cnt;
  anh_free(&seen); free(all);
  if (!runs_sorted) qsort(v, (size_t)cnt, sizeof(int), sb_int_cmp);
  else if (nnames > 1) v = sb_merge_runs(v, cnt, run, nnames);
  free(run);
  *n = cnt;
  return v;
}
/* The calls that reach method scope mi (an_call_targets_scope), ascending.
   During one promote_shared_stored_strings pass the answer for a method is
   kept: the pass walks back to the same method's callers from many
   containers, and asking every candidate call again -- a common name's
   calls, each resolved through its receiver's possible classes -- was what
   a large program's pass spent its time on. The pass marks Strings shared;
   it does not change what a call resolves to. Outside the pass nothing is
   kept. The caller frees the list. */
static int sb_targets_gen, sb_targets_on;
typedef struct { int gen, n; int *ids; } SbTargets;
static SbTargets *sb_targets; static int sb_targets_cap;
/* The memo under a pass (infer_param_types, whose walks back from a
   parameter ask a method's callers once per parameter and per walk: on an
   application with a hundred thousand scopes, resolving the same methods'
   callers again was most of the pass): the pass's `changed` and `any`, as
   wbas_share_begin's (analyze_pass.c). A change the pass reported since the
   last ask ends the generation, so no ask reads a list left before a write
   it has not seen; what was folded into `any` goes back to `changed` at the
   end. The promote passes that first kept it are gone (a2eb878c1). */
static int *sb_targets_changed, *sb_targets_any;
void sb_targets_share_begin(int *changed, int *any) {
  sb_targets_gen++; sb_targets_on = 1;
  sb_targets_changed = changed; sb_targets_any = any;
}
void sb_targets_share_end(void) {
  if (sb_targets_changed) *sb_targets_changed |= *sb_targets_any;
  sb_targets_on = 0; sb_targets_gen++;
  sb_targets_changed = sb_targets_any = NULL;
}
static void sb_targets_share_step(void) {
  if (sb_targets_changed && *sb_targets_changed) { sb_targets_gen++; *sb_targets_any = 1; *sb_targets_changed = 0; }
}
static int *strbuf_scope_callers(Compiler *c, int mi, Scope *m, int *n) {
  const NodeTable *nt = c->nt;
  if (sb_targets_on) sb_targets_share_step();
  if (sb_targets_on && mi < sb_targets_cap && sb_targets[mi].gen == sb_targets_gen) {
    *n = sb_targets[mi].n;
    int *cp = sp_xmalloc(sizeof(int) * (size_t)(*n > 0 ? *n : 1));
    memcpy(cp, sb_targets[mi].ids, sizeof(int) * (size_t)*n);
    return cp;
  }
  int ncand = 0, k = 0;
  int *cand = an_scope_call_candidates(c, m, &ncand);
  for (int i = 0; i < ncand; i++) {
    int u = cand[i];
    if (nt_kind(nt, u) != NK_CallNode || !sb_call_reaches(c, u, mi, m)) continue;
    cand[k++] = u;
  }
  *n = k;
  if (sb_targets_on) {
    if (mi >= sb_targets_cap) {
      int oc = sb_targets_cap;
      sb_targets_cap = c->nscopes > mi ? c->nscopes + 64 : mi + 64;
      sb_targets = sp_xrealloc(sb_targets,
                               sizeof *sb_targets * (size_t)sb_targets_cap);
      memset(sb_targets + oc, 0, sizeof *sb_targets * (size_t)(sb_targets_cap - oc));
    }
    free(sb_targets[mi].ids);
    sb_targets[mi].ids = sp_xmalloc(sizeof(int) * (size_t)(k > 0 ? k : 1));
    memcpy(sb_targets[mi].ids, cand, sizeof(int) * (size_t)k);
    sb_targets[mi].n = k; sb_targets[mi].gen = sb_targets_gen;
  }
  return cand;
}
static int strbuf_demand_param_container_stores(Compiler *c, const char *pn, Scope *ps,
                                                int depth, int mode) {
  if (sb_param_walk_nest == 0) sb_param_seen_n = 0;
  sb_param_walk_nest++;
  int r = strbuf_demand_param_container_stores_walk(c, pn, ps, depth, mode);
  sb_param_walk_nest--;
  return r;
}
static int strbuf_demand_param_container_stores_walk(Compiler *c, const char *pn, Scope *ps,
                                                     int depth, int mode) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  if (depth > 8 || !ps || !pn) return 0;
  LocalVar *plv = scope_local(ps, pn);
  if (!plv || !plv->is_param || plv->is_block_param) return 0;
  int pj = an_param_idx(ps, pn);
  if (pj < 0) return 0;
  int mi = (int)(ps - c->scopes);
  if (sb_param_seen_check(mi, pj, mode, depth)) return 0;
  int ncand = 0;
  SbArgIndex *x = c->sb_args;
  int e = x ? x->head[x->off[mi] + pj] : -1;
  int *cand = x ? NULL : strbuf_scope_callers(c, mi, ps, &ncand);
  for (int ci = 0; x ? e >= 0 : ci < ncand; ci++) {
    int an;
    if (x) {
      SbArgEdge *a = &x->edges[e];
      e = a->next;
      if (a->loose) continue;
      if (a->scope >= 0) {
        Scope *s = &c->scopes[a->scope];
        changed |= strbuf_demand_local_container(c, s->pnames[a->param], s, depth + 1, mode);
        continue;
      }
      an = a->node;
    }
    else {
      int u = cand[ci];
      if (nt_kind(nt, u) != NK_CallNode) continue;
      an = arg_layout_param_node(c, ps, u, pj, NULL);
    }
    if (an < 0) continue;
    NodeKind ak = nt_kind(nt, an);
    if (ak == NK_LocalVariableReadNode) {
      const char *avn = nt_str(nt, an, "name");
      Scope *avs = avn ? comp_scope_of(c, an) : NULL;
      LocalVar *alv = avs ? scope_local(avs, avn) : NULL;
      if (!alv) continue;
      if (alv->is_param && !alv->is_block_param)
        changed |= strbuf_demand_param_container_stores(c, avn, avs, depth + 1, mode);
      else if (ty_is_array(alv->type) || ty_is_hash(alv->type) || alv->type == TY_UNKNOWN)
        changed |= strbuf_demand_local_container(c, avn, avs, depth + 1, mode);
    }
    /* a literal argument is a store site of its own: an element that is a
       String local promotes to the handle like any stored one (marked
       alone, the local's plain `const char *` went into the handle's box
       and the C did not build) */
    else if (ak == NK_ArrayNode && mode == SB_DEMAND) {
      int en = 0; const int *el = nt_arr(nt, an, "elements", &en);
      for (int e = 0; e < en; e++) changed |= strbuf_store_leaf(c, el[e], depth, mode);
    }
    else changed |= strbuf_container_source_walk(c, an, depth + 1, mode);
  }
  free(cand);
  if (x && changed && (SB_KIND(mode) == SB_DEMAND || SB_KIND(mode) == SB_DEMAND_NAMED)) x->changed = 1;
  return changed;
}
/* A block parameter names what the iterator hands the block: the receiver
   itself for `tap`/`then`, an element of it for `each`/`map`/..., and the
   memo for each_with_object's second parameter. With `leaf` the parameter
   is itself the value stored, not a container of them. *bound (when given)
   is set when one of those iterators binds the parameter. */
static int strbuf_block_param_source_walk(Compiler *c, const char *vn, Scope *vs,
                                          int depth, int mode, int leaf, int *bound) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  if (depth > 8) return 0;
  /* the calls whose literal block's parameters live in vs (comp_bcall_first) */
  for (int w = comp_bcall_first(c, (int)(vs - c->scopes)); w >= 0; w = comp_bcall_next(c, w)) {
    int blk = nt_ref(nt, w, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || comp_scope_of(c, blk) != vs) continue;
    int k = 0;
    const char *bp = NULL;
    for (; k < 4; k++) {
      bp = block_param_name(c, blk, k);
      if (!bp || sp_streq(bp, vn)) break;
    }
    if (k >= 4 || !bp) continue;
    const char *itn = nt_str(nt, w, "name");
    int recv = nt_ref(nt, w, "receiver");
    int an; const int *av = nt_call_args(nt, w, &an);
    if (!itn) continue;
    /* the builtin's own copy carries the receiver as its first argument
       (desugar_builtin_enum_calls) */
    char nb[128];
    if (recv < 0 && strncmp(itn, "__enum_", 7) == 0 && an >= 1) {
      const char *bn = itn + 7;
      const char *sep = strstr(bn, "__");
      if (!sep || (size_t)(sep - bn) >= sizeof nb) continue;
      memcpy(nb, bn, (size_t)(sep - bn)); nb[sep - bn] = 0;
      itn = nb; recv = av[0]; av++; an--;
    }
    if (recv < 0) continue;
    int self = -1;
    if (k == 0 && is_tap_alias(itn))
      self = recv;
    else if (k == 1 && sp_streq(itn, "each_with_object") && an >= 1)
      self = av[0];
    int elem = ty_is_hash(infer_type(c, recv))
      ? (k == 1 && (is_each_or_pair(itn))) ||
        (k == 0 && sp_streq(itn, "each_value"))
      : k == 0 && strbuf_elem_first_iterator(itn);
    /* an iterator binding the receiver's elements binds the parameter: the
       same test as the element walk below, `each_value` included */
    if (bound && (self >= 0 || elem))
      *bound = 1;
    if (self >= 0) {
      changed |= leaf ? strbuf_store_leaf(c, self, depth + 1, mode)
                      : strbuf_container_source_walk(c, self, depth + 1, mode);
      continue;
    }
    if (elem)
      changed |= strbuf_container_source_walk(c, recv, depth + 1, leaf ? mode : mode + SB_NEST1);
  }
  return changed;
}
/* A local container handed to a method that stores into the parameter
   binding it (`def keep(a) = (a << n)`, `keep(a)`): the walk follows a
   container's stores in its own scope and back to the callers of a
   parameter, not on into a callee, so a String stored there stays a copy
   the caller's element mutation never reaches. Refused (#6765), unless the
   callee's own demand already made the stored value the handle. */
/* Does store `st` of method scope m run after a statement of m's body that
   binds parameter pn to a new Array or Hash (`pn = []`)? The store then
   fills that container, not the caller's: the body's statements run in
   order, once per call, so whatever a later statement holds runs after the
   rebinding. A store before it, or with no such statement, still reaches
   the caller's container. */
static int store_after_param_rebind(Compiler *c, Scope *m, const char *pn, int st) {
  const NodeTable *nt = c->nt;
  int bn = 0; const int *bb = m->body >= 0 && nt_kind(nt, m->body) == NK_StatementsNode
                              ? nt_arr(nt, m->body, "body", &bn) : NULL;
  int i = 0;
  for (; i < bn; i++) {
    int w = nt_paren_single(nt, bb[i]), v = w >= 0 && nt_kind(nt, w) == NK_LocalVariableWriteNode
                                       ? nt_paren_single(nt, nt_ref(nt, w, "value")) : -1;
    if (v >= 0 && sp_streq(nt_str(nt, w, "name"), pn) && comp_scope_of(c, w) == m &&
        (nt_kind(nt, v) == NK_ArrayNode || nt_kind(nt, v) == NK_HashNode))
      break;
  }
  for (int j = i + 1; j < bn; j++)
    if (nt_subtree_contains(nt, bb[j], st)) return 1;
  return 0;
}
/* Does call u hand a read of local `vn` as an argument, where
   arg_layout_param_node could answer it: a positional, or a keyword's
   value? The walk below resolved every call's target before asking, and
   a scope's calls are asked per container local, every round. */
static int call_passes_local(const NodeTable *nt, int u, const char *vn) {
  int ac; const int *av = nt_call_args(nt, u, &ac);
  for (int i = 0; i < ac; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k == NK_LocalVariableReadNode) {
      const char *an = nt_str(nt, av[i], "name");
      if (an && sp_streq(an, vn)) return 1;
    }
    else if (k == NK_KeywordHashNode) {
      int en = 0; const int *el = nt_arr(nt, av[i], "elements", &en);
      for (int e = 0; e < en; e++) {
        if (nt_kind(nt, el[e]) != NK_AssocNode) continue;
        int v = nt_ref(nt, el[e], "value");
        if (v >= 0 && nt_kind(nt, v) == NK_LocalVariableReadNode && nt_str(nt, v, "name") && sp_streq(nt_str(nt, v, "name"), vn)) return 1;
      }
    }
  }
  return 0;
}
/* The calls of a scope that hand local (vn, vs) as an argument, by (scope,
   name), kept while the node table and the scopes hold still, as
   an_local_array_changed's answers are: the test reads only the calls'
   arguments. The refusal walk is asked per container local, every round,
   and each ask read every call of the scope: on a Rails program late in
   its fixpoint that reading was 6% of a sampled window. The ids live in
   one pool the entries index by offset. */
typedef struct { int sidx; const char *name; int off, n; } RcmEntry;
static RcmEntry *rcm_tab; static int rcm_cap, rcm_n;
static int *rcm_ids; static int rcm_ids_n, rcm_ids_cap;
static const NodeTable *rcm_nt; static unsigned rcm_ver, rcm_gen; static int rcm_count, rcm_nscopes = -1;
static RcmEntry *rcm_slot(int sidx, const char *name) {
  unsigned h = (sp_strhash(name) ^ ((unsigned)sidx * 2654435761u)) & (unsigned)(rcm_cap - 1);
  while (rcm_tab[h].name && !(rcm_tab[h].sidx == sidx && sp_streq(rcm_tab[h].name, name))) h = (h + 1) & (unsigned)(rcm_cap - 1);
  return &rcm_tab[h];
}
static RcmEntry *rcm_find(Compiler *c, int sidx, const char *name) {
  const NodeTable *nt = c->nt;
  if (rcm_nt != nt || rcm_ver != nt->version || rcm_count != nt->count || rcm_gen != comp_scope_index_gen() || rcm_nscopes != c->nscopes) {
    free(rcm_tab); rcm_cap = 1024; rcm_n = 0; rcm_ids_n = 0;
    rcm_tab = sp_xcalloc((size_t)rcm_cap, sizeof *rcm_tab);
    rcm_nt = nt; rcm_ver = nt->version; rcm_count = nt->count; rcm_gen = comp_scope_index_gen(); rcm_nscopes = c->nscopes;
  }
  if (rcm_n * 2 >= rcm_cap) {
    RcmEntry *old = rcm_tab; int ocap = rcm_cap;
    rcm_cap *= 2;
    rcm_tab = sp_xcalloc((size_t)rcm_cap, sizeof *rcm_tab);
    for (int i = 0; i < ocap; i++) if (old[i].name) *rcm_slot(old[i].sidx, old[i].name) = old[i];
    free(old);
  }
  return rcm_slot(sidx, name);
}
/* Those calls, copied out for the caller: the walk under each one may ask
   for another local's, which can move the pool. */
static int *rcm_calls(Compiler *c, const char *vn, Scope *vs, int *n) {
  const NodeTable *nt = c->nt;
  int sidx = (int)(vs - c->scopes);
  RcmEntry *e = rcm_find(c, sidx, vn);
  if (!e->name) {
    int off = rcm_ids_n;
    for (int u = comp_scall_first(c, sidx); u >= 0; u = comp_scall_next(c, u)) {
      if (nt_kind(nt, u) != NK_CallNode || !call_passes_local(nt, u, vn)) continue;
      SP_VEC_ENSURE(rcm_ids, rcm_ids_cap, rcm_ids_n + 1, 1024);
      rcm_ids[rcm_ids_n++] = u;
    }
    e->sidx = sidx; e->name = vn; e->off = off; e->n = rcm_ids_n - off; rcm_n++;
  }
  *n = e->n;
  if (e->n == 0) return NULL;
  int *out = sp_xmalloc(sizeof(int) * (size_t)e->n);
  memcpy(out, rcm_ids + e->off, sizeof(int) * (size_t)e->n);
  return out;
}
static void refuse_callee_container_stores(Compiler *c, const char *vn, Scope *vs) {
  const NodeTable *nt = c->nt;
  StoreVals st = {0};
  int nu = 0; int *us = rcm_calls(c, vn, vs, &nu);
  for (int k = 0; k < nu; k++) {
    int u = us[k];
    int mi = comp_scope_of(c, u) == vs ? an_call_target_mi(c, u) : -1;
    Scope *m = mi > 0 ? &c->scopes[mi] : NULL;
    for (int j = 0; m && j < m->nparams; j++) {
      int a = arg_layout_param_node(c, m, u, j, NULL);
      const char *pn = m->pnames[j];
      if (!pn || a < 0 || nt_kind(nt, a) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, a, "name"), vn))
        continue;
      int ns = 0;
      const int *sn = sb_store_nodes(c, pn, m, &ns);
      for (int i = 0; i < ns; i++) {
        /* `def keep(a) = (a = []; a << s)`: a store into the method's own Array */
        if (store_after_param_rebind(c, m, pn, sn[i])) continue;
        int n = strbuf_container_store_values(c, sn[i], pn, m, 0, &st);
        for (int e = 0; e < n; e++) {
          int l = nt_paren_single(nt, st.v[e]);
          TyKind lt = infer_type(c, l);
          LocalVar *ll = nt_kind(nt, l) == NK_LocalVariableReadNode
                         ? scope_local(comp_scope_of(c, l), nt_str(nt, l, "name")) : NULL;
          (void)lt; (void)ll;
        }
      }
    }
  }
  free(st.v);
  free(us);
}
/* The stores into container local (vn, vs): its own, and for a parameter
   or a block parameter, those of what the caller or the iterator binds it
   to. */
static int strbuf_demand_local_container(Compiler *c, const char *vn, Scope *vs, int depth, int mode) {
  LocalVar *lv = scope_local(vs, vn);
  if (!lv || depth > 8) return 0;
  if (lv->owner != vs->idx) vs = &c->scopes[lv->owner];
  int si = (int)(vs - c->scopes), li = (int)(lv - vs->locals), res;
  if (sb_memo_enter(SBM_LOCAL, si, li, mode, depth, &res)) return res;
  int changed = strbuf_demand_container_stores_here(c, vn, vs, depth, mode);
  if (lv->is_block_param) changed |= strbuf_block_param_source_walk(c, vn, vs, depth, mode, 0, NULL);
  else if (lv->is_param) changed |= strbuf_demand_param_container_stores(c, vn, vs, depth, mode);
  else if (mode == SB_DEMAND) refuse_callee_container_stores(c, vn, vs);
  return sb_memo_leave(SBM_LOCAL, si, li, mode, changed);
}
static int strbuf_demand_container_stores(Compiler *c, const char *contn, Scope *conts) {
  return strbuf_demand_local_container(c, contn, conts, 0, SB_DEMAND);
}
/* The literal Symbol key a Hash element read or store names (`h[:k]`,
   `h.fetch(:k)`, `h[:k] = v`, `h.store(:k, v)`, `h[:k] ||= v`), or NULL. */
static const char *hash_literal_sym_key(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (k != NK_CallNode && k != NK_IndexOrWriteNode) return NULL;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, id, "name");
    int want = !nm ? 0 : sp_streq(nm, "[]") || sp_streq(nm, "fetch") ? 1 : is_store_alias(nm) ? 2 : 0;
    if (!want || an != want || nt_ref(nt, id, "block") >= 0) return NULL;
  }
  else if (an != 1) return NULL;
  return nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
}
/* Is v never a String: a literal of another class, or of a type that is
   none? */
static int hash_value_no_string(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  v = nt_paren_single(nt, v);
  if (v < 0) return 0;
  switch (nt_kind(nt, v)) {
    case NK_ArrayNode: case NK_HashNode: case NK_IntegerNode: case NK_FloatNode: case NK_SymbolNode:
    case NK_TrueNode: case NK_FalseNode: case NK_NilNode:
      return 1;
    default: break;
  }
  TyKind t = infer_type(c, v);
  return t != TY_UNKNOWN && t != TY_POLY && t != TY_STRING && t != TY_STRBUF;
}
static int hash_local_key_no_string(Compiler *c, const char *vn, Scope *vs, const char *key, int depth);
/* Is v a new Hash no other name holds, with no String under `key` or under
   a key that is no literal Symbol: a literal, a bare `Hash.new`, or what a
   call to one user method answers when each of its values is one, or a
   local of it that holds none there? */
static int hash_new_no_string_at(Compiler *c, int v, const char *key, int depth) {
  const NodeTable *nt = c->nt;
  v = nt_paren_single(nt, v);
  NodeKind k = v >= 0 ? nt_kind(nt, v) : NK_NONE;
  if (k == NK_HashNode) {
    int en = 0;
    const int *el = nt_arr(nt, v, "elements", &en);
    for (int e = 0; e < en; e++) {
      if (nt_kind(nt, el[e]) != NK_AssocNode) return 0;   /* `**opts` */
      int ek = nt_ref(nt, el[e], "key");
      const char *sk = nt_kind(nt, ek) == NK_SymbolNode ? nt_str(nt, ek, "value") : NULL;
      if (sk && !sp_streq(sk, key)) continue;
      if (!hash_value_no_string(c, nt_ref(nt, el[e], "value"))) return 0;
    }
    return 1;
  }
  if (k != NK_CallNode || depth > 4) return 0;
  int r = nt_ref(nt, v, "receiver");
  if (r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode && sp_streq(nt_str(nt, r, "name"), "Hash"))
    return sp_streq(nt_str(nt, v, "name"), "new") && nt_ref(nt, v, "arguments") < 0 && nt_ref(nt, v, "block") < 0;
  const CallPlan p = cplan_user_fresh(c, v);
  int mi = p.dispatch == CP_DIRECT ? p.mi : -1;
  if (mi < 0 || mi >= c->nscopes) return 0;
  Scope *m = &c->scopes[mi];
  int out[32];
  int n = method_value_leaves_or_nil(c, mi, out, 32);
  if (n <= 0) return 0;
  for (int i = 0; i < n; i++) {
    int l = nt_paren_single(nt, out[i]);
    int ok = nt_kind(nt, l) == NK_LocalVariableReadNode && comp_scope_of(c, l) == m
           ? hash_local_key_no_string(c, nt_str(nt, l, "name"), m, key, depth + 1)
           : hash_new_no_string_at(c, l, key, depth + 1);
    if (!ok) return 0;
  }
  return 1;
}
/* Is read r of a local a value method scope si answers: its body's tail
   (through a begin/rescue body), or one of its values? */
static int scope_answers_leaf(const VpLeaf *leaf, void *ud) {
  return leaf->kind == VPK_EXPR && leaf->node == *(int *)ud;
}
static int scope_answers_read(Compiler *c, int si, int r) {
  const NodeTable *nt = c->nt;
  int b = c->scopes[si].body;
  if (b >= 0 && for_each_value_position(nt, b, VPS_BEGIN | VP_BEGIN_BOTH, scope_answers_leaf, &r)) return 1;
  int out[32];
  int n = method_value_leaves_or_nil(c, si, out, 32);
  for (int i = 0; i < n; i++) if (nt_paren_single(nt, out[i]) == r) return 1;
  return 0;
}
/* Is read r of a local an argument of `p r` (`pp`, `puts`, `print`) whose
   value is dropped or its method's, which hands the value on no further
   than answering it does? */
static int scope_prints_read(Compiler *c, int si, int r) {
  const NodeTable *nt = c->nt;
  for (int u = comp_scall_first(c, si); u >= 0; u = comp_scall_next(c, u)) {
    const char *un = nt_ref(nt, u, "receiver") < 0 ? nt_str(nt, u, "name") : NULL;
    if (!un || !(is_print_display_name(un)) ||
        an_user_defines_method(c, un) || !(comp_value_dropped(c, u) || scope_answers_read(c, si, u))) continue;
    int uc; const int *uv = nt_call_args(nt, u, &uc);
    for (int k = 0; k < uc; k++) if (nt_paren_single(nt, uv[k]) == r) return 1;
  }
  return 0;
}
/* Does Hash local (vn, vs) never hold a String under literal Symbol key
   `key`? Each value it stores there, or under a key that is no literal
   Symbol, is none (hash_value_no_string), and no String moves there from
   another key out of sight: no other name holds the Hash. Each write is a
   statement storing a new Hash (hash_new_no_string_at); each read is a
   store's receiver, the receiver of a call that hands out no Hash and moves
   no value, an argument `p` prints, or a value its method answers. A value
   another key hands out (`h[:k] = h[:j]`) is a stored value like any other,
   and a possible String. */
static int hash_local_key_no_string(Compiler *c, const char *vn, Scope *vs, const char *key, int depth) {
  static const char *const keep[] = {
    "[]", "fetch", "dig", "key?", "has_key?", "include?", "member?", "delete", "size", "length",
    "empty?", "any?", "keys", "values", "values_at", "fetch_values", "inspect", "to_s", "==", "frozen?", NULL };
  const NodeTable *nt = c->nt;
  LocalVar *lv = vn ? scope_local(vs, vn) : NULL;
  if (!lv || lv->is_param || lv->is_block_param || depth > 4) return 0;
  int si = (int)(vs - c->scopes), saw = 0;
  for (int w = comp_lvw_first_sc(c, si, vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (w >= c->node_cap || c->nscope[w] != si || !wn || !sp_streq(wn, vn)) continue;
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode || !comp_value_dropped(c, w) ||
        !hash_new_no_string_at(c, nt_ref(nt, w, "value"), key, depth)) return 0;
    saw = 1;
  }
  if (!saw) return 0;
  for (int e = comp_vsite_first(c, VS_READ, NK_LocalVariableReadNode, vn, si); e >= 0; e = comp_vsite_next(c, e)) {
    int r = comp_vsite_var(c, e);
    if (nt_kind(nt, r) != NK_LocalVariableReadNode || comp_scope_of(c, r) != vs ||
        !sp_streq(nt_str(nt, r, "name"), vn)) continue;
    int p = comp_recv_parent(c, r);
    /* comp_recv_parent indexes calls: `h[:k] ||= v`'s receiver is looked up */
    for (int u = p < 0 ? comp_kind_first(c, NK_IndexOrWriteNode) : -1; u >= 0 && p < 0; u = comp_kind_next(c, u))
      if (nt_paren_single(nt, nt_ref(nt, u, "receiver")) == r) p = u;
    NodeKind pk = p >= 0 ? nt_kind(nt, p) : NK_NONE;
    const char *pn = pk == NK_CallNode ? nt_str(nt, p, "name") : NULL;
    if (pk == NK_IndexOrWriteNode || (pn && is_store_alias(pn))) {
      const char *sk = hash_literal_sym_key(nt, p);
      if (sk && !sp_streq(sk, key)) continue;
      int an; const int *av = nt_call_args(nt, p, &an);
      int v = pk == NK_IndexOrWriteNode ? nt_ref(nt, p, "value") : an == 2 ? av[1] : -1;
      if (!hash_value_no_string(c, v)) return 0;
      continue;
    }
    if (pn && str_in(pn, keep)) continue;
    if (p < 0 && (scope_prints_read(c, si, r) || scope_answers_read(c, si, r))) continue;
    return 0;
  }
  return 1;
}

/* The values stored into container ivar (cid, ivn): what is written to it,
   and what is pushed or []='d into it. */
static int strbuf_ivar_source_walk_body(Compiler *c, int cid, const char *ivn, int depth, int mode);
static int strbuf_ivar_source_walk(Compiler *c, int cid, const char *ivn, int depth, int mode) {
  int iv = comp_ivar_index(&c->classes[cid], ivn), res;
  if (iv < 0) return strbuf_ivar_source_walk_body(c, cid, ivn, depth, mode);
  if (sb_memo_enter(SBM_IVAR, cid, iv, mode, depth, &res)) return res;
  return sb_memo_leave(SBM_IVAR, cid, iv, mode, strbuf_ivar_source_walk_body(c, cid, ivn, depth, mode));
}
static int strbuf_ivar_source_walk_body(Compiler *c, int cid, const char *ivn, int depth, int mode) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  /* its `=`, `||=` and `&&=` (VS_STORE) */
  for (int e = comp_vsite_first(c, VS_STORE, NK_InstanceVariableReadNode, ivn, cid); e >= 0;
       e = comp_vsite_next(c, e)) {
    int w = comp_vsite_node(c, e);
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, ivn) || comp_ivar_owner(c, w) != cid) continue;
    changed |= strbuf_container_source_walk(c, nt_ref(nt, w, "value"), depth + 1, mode);
  }
  /* the calls on it (VS_RECV): asking every call of the program, for each
     ivar the walk reaches, was a large program's costliest line */
  StoreVals stores = {0};
  for (int e = comp_vsite_first(c, VS_RECV, NK_InstanceVariableReadNode, ivn, cid); e >= 0;
       e = comp_vsite_next(c, e)) {
    int w = comp_vsite_node(c, e);
    if (nt_kind(nt, w) != NK_CallNode) continue;
    int r = nt_ref(nt, w, "receiver");
    if (r < 0 || nt_kind(nt, r) != NK_InstanceVariableReadNode) continue;
    const char *rn = nt_str(nt, r, "name");
    if (!rn || !sp_streq(rn, ivn) || comp_ivar_owner(c, r) != cid) continue;
    int nst = array_call_store_values(c, w, &stores);
    for (int e = 0; e < nst; e++) changed |= strbuf_store_leaf(c, stores.v[e], depth, mode);
  }
  free(stores.v);
  /* `@h[k] ||= v` and `@h[k] &&= v` store v, as a local container's do
     (strbuf_demand_container_stores_here): the write is no call */
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, q ? NK_IndexAndWriteNode : NK_IndexOrWriteNode, w) {
      int r = nt_paren_single(nt, nt_ref(nt, w, "receiver"));
      const char *rn = r >= 0 && nt_kind(nt, r) == NK_InstanceVariableReadNode ? nt_str(nt, r, "name") : NULL;
      if (!rn || !sp_streq(rn, ivn) || comp_ivar_owner(c, r) != cid) continue;
      int v = nt_ref(nt, w, "value");
      if (v >= 0) changed |= strbuf_store_leaf(c, v, depth, mode);
    }
  return changed;
}
/* A builtin call whose result holds the receiver's own element objects,
   as CRuby's shallow copies and element reads do: `a + b`, `a.dup`, `a[0,
   2]`, `a.select { }` are new arrays over the same strings, and `a[0]`,
   `a.first`, `h.fetch(k)` are one of them -- one container level further in.
   Answers 1 (with *changed filled) when `node` is such a call. */
static int strbuf_elem_sharing_call(Compiler *c, int node, int depth, int mode, int *changed) {
  static const char *const same[] = {
    "dup", "clone", "to_a", "to_ary", "entries", "values", "itself", "freeze",
    "take", "drop", "select", "filter", "reject", "find_all", "sort", "sort_by",
    "reverse", "rotate", "uniq", "compact", "shuffle", "take_while",
    "drop_while", "values_at", "+", "-", "&", "|", "*",
    "concat", "merge", "union", "difference", "intersection", NULL };
  static const char *const elem[] = {
    "fetch", "find", "detect", "min", "max", "min_by", "max_by", "pop", "shift",
    "at", NULL };
  const NodeTable *nt = c->nt;
  const char *mn = nt_str(nt, node, "name");
  int recv = nt_ref(nt, node, "receiver");
  if (!mn || recv < 0) return 0;
  TyKind rt = infer_type(c, recv);
  int a = nt_ref(nt, node, "arguments");
  int an = 0; const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  if ((rt == TY_STRING || rt == TY_POLY) && an == 1 &&
      is_partition_family(mn) && infer_type(c, av[0]) == TY_STRING && an_call_target_mi(c, node) < 0) {
    *changed |= strbuf_store_leaf(c, av[0], depth, mode);
    return 1;
  }
  if (!ty_is_array(rt) && !ty_is_hash(rt)) return 0;
  int nest = -1;
  if (is_slice_alias(mn))
    nest = (an == 1 && nt_kind(nt, av[0]) != NK_RangeNode) || ty_is_hash(rt) ? 1 : 0;
  else if (is_element_pick(mn))
    nest = an == 0 ? 1 : 0;
  else if (sp_streq(mn, "dig")) nest = an;
  else if (sp_streq(mn, "flatten")) {
    /* one level flattened: the result holds elements of both depths */
    *changed |= strbuf_container_source_walk(c, recv, depth + 1, mode + SB_NEST1);
    nest = 0;
  }
  else if (is_push_unshift(mn)) {
    for (int e = 0; e < an; e++) *changed |= strbuf_store_leaf(c, av[e], depth, mode);
    nest = 0;
  }
  else {
    for (int k = 0; same[k] && nest < 0; k++) if (sp_streq(mn, same[k])) nest = 0;
    for (int k = 0; elem[k] && nest < 0; k++) if (sp_streq(mn, elem[k])) nest = 1;
  }
  if (nest < 0) return 0;
  *changed |= strbuf_container_source_walk(c, recv, depth + 1, mode + nest * SB_NEST1);
  /* the operands of a combining call contribute their elements as well */
  if (nest == 0 && (sp_streq(mn, "+") || sp_streq(mn, "|") || sp_streq(mn, "concat") ||
                    sp_streq(mn, "merge") || sp_streq(mn, "union")))
    for (int e = 0; e < an; e++) *changed |= strbuf_container_source_walk(c, av[e], depth + 1, mode);
  return 1;
}
/* The values stored into the container that expression `node` evaluates to
   -- a literal's elements, a collecting block's tail, the stores into a
   local, ivar or global, the return tails of the user methods a call can
   reach -- each demanded into a shared handle or tested, per `mode`. Without
   following those, a mutation through an element of a method's result (`x =
   mk; x[1] << "q"`) landed in a copy. */
/* A String global Array `grn` holds that is no handle, or -1. A global's
   Array is a String Array, or a boxed one its pushes fill with plain
   Strings: the walk below demands only what its writes store, and a String
   Array cannot hold a handle at all. A frozen literal raises FrozenError
   on mutation either way. */
/* Is variable-site entry e (comp_vsite_first) one of global grn's? The
   chains carry hash collisions. */
static int gvar_site_is(Compiler *c, int e, const char *grn) {
  int v = comp_vsite_var(c, e);
  const char *vn = v >= 0 ? nt_str(c->nt, v, "name") : NULL;
  NodeKind vk = v >= 0 ? nt_kind(c->nt, v) : NK_NONE;
  const char *vrn = vn && (vk == NK_GlobalVariableReadNode || vk == NK_GlobalVariableWriteNode)
                    ? comp_resolve_gvar(c, vn + 1) : NULL;
  return vrn && sp_streq(vrn, grn);
}
/* --share-strings: the values stored into global grn's container where
   the rule shares its elements: its pushes' and `<<`'s, and the last
   argument of its `[]=` and `store`, each demanded into a shared handle
   (a fresh String wrapped as a new one), as a local's or an ivar's stores
   are. Without them a global's Array or Hash kept the plain String, and a
   change through an element was lost. */
/* Is variable-site entry e of a global (kind NK_GlobalVariableReadNode,
   grn its resolved name), or of a constant or a class variable
   (NK_ConstantReadNode, NK_ClassVariableReadNode) named name? (A chain
   carries hash collisions.) */
static int static_site_is(Compiler *c, NodeKind kind, int e, const char *name) {
  if (kind == NK_GlobalVariableReadNode) return gvar_site_is(c, e, name);
  int v = comp_vsite_var(c, e);
  const char *vn = v < 0 ? NULL : kind == NK_ConstantReadNode ? const_key_at(c, v) : nt_str(c->nt, v, "name");
  return vn && sp_streq(vn, name);
}
static int strbuf_static_store_walk(Compiler *c, NodeKind kind, const char *grn, int depth) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  StoreVals stores = {0};
  for (int e = comp_vsite_first(c, VS_RECV, kind, grn, -1); e >= 0;
       e = comp_vsite_next(c, e)) {
    int u = comp_vsite_node(c, e);
    if (!static_site_is(c, kind, e, grn)) continue;
    int nst = array_call_store_values(c, u, &stores);
    for (int k = 0; k < nst; k++) {
      /* a block parameter whose String the rule shares holds the handle
         what binds it hands over (share_default_apply, or the seal refuses
         it by name): it is stored as itself, the handle the container (a
         poly Array of handles) then holds */
      int sv = nt_paren_single(nt, stores.v[k]);
      Scope *svs = sv >= 0 && nt_kind(nt, sv) == NK_LocalVariableReadNode ? comp_scope_of(c, sv) : NULL;
      LocalVar *slv = svs ? scope_local(svs, nt_str(nt, sv, "name")) : NULL;
      if (slv && slv->is_block_param &&
          repr_local_shares(c, svs, slv))
        continue;
      changed |= strbuf_store_leaf(c, stores.v[k], depth, SB_DEMAND);
    }
  }
  free(stores.v);
  return changed;
}
static int strbuf_gvar_store_walk(Compiler *c, const char *grn, int depth) {
  return strbuf_static_store_walk(c, NK_GlobalVariableReadNode, grn, depth);
}
/* May a method defined in class k answer a call on a receiver of class
   rcid: k is rcid or a subclass of it, a module, or no class? */
static int strbuf_class_may_answer(Compiler *c, int k, int rcid) {
  if (k < 0 || k >= c->nclasses || comp_class_is_module(c, &c->classes[k])) return 1;
  for (int d = 0; k >= 0 && k < c->nclasses && d < 64; k = c->classes[k].parent, d++)
    if (k == rcid) return 1;
  return 0;
}
/* The containers method mi answers: its body's last value and each
   `return v`; for `def mk = yield`, the block blk of the call. */
static int strbuf_method_ret_source_walk(Compiler *c, int mi, int blk, int depth, int mode);
/* --share-strings: a value of method mi that is a `super` (`def parts =
   super`): the containers the method it calls answers, handed the
   super's own block or, with none, mi's (blk) */
static int strbuf_super_ret_walk(Compiler *c, int mi, int v, int blk, int depth, int mode) {
  const NodeTable *nt = c->nt;
  v = nt_paren_single(nt, v);
  if (v < 0 || (!nt_is_super_kind(nt_kind(nt, v))))
    return -1;
  Scope *m = &c->scopes[mi];
  int t = m->class_id >= 0 ? cplan_super_target(c, v, m, NULL) : -1;
  if (t < 0 || t == mi) return 0;
  int sb = nt_ref(nt, v, "block");
  return strbuf_method_ret_source_walk(c, t, sb >= 0 && nt_kind(nt, sb) == NK_BlockNode ? sb : blk, depth + 1, mode);
}
static int strbuf_method_ret_source_walk_body(Compiler *c, int mi, int blk, int depth, int mode);
static int strbuf_method_ret_source_walk(Compiler *c, int mi, int blk, int depth, int mode) {
  int res;
  if (depth > 8) return 0;
  if (sb_memo_enter(SBM_RET, mi, blk, mode, depth, &res)) return res;
  return sb_memo_leave(SBM_RET, mi, blk, mode, strbuf_method_ret_source_walk_body(c, mi, blk, depth, mode));
}
static int strbuf_method_ret_source_walk_body(Compiler *c, int mi, int blk, int depth, int mode) {
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  int changed = 0, sw;
  if (depth > 8) return 0;
  int last = scope_body_last(c, mi);
  if (last >= 0 && nt_kind(nt, last) == NK_YieldNode) {
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode)
      changed |= strbuf_container_source_walk(c, nt_ref(nt, blk, "body"), depth + 1, mode);
  }
  else if ((sw = strbuf_super_ret_walk(c, mi, last, blk, depth, mode)) >= 0) changed |= sw;
  else changed |= strbuf_container_source_walk(c, last, depth + 1, mode);
  for (int u = comp_ret_first(c, mi); u >= 0; u = comp_ret_next(c, u)) {
    if (nt_kind(nt, u) != NK_ReturnNode || comp_scope_of(c, u) != m) continue;
    int rn2; const int *rv2 = nt_call_args(nt, u, &rn2);
    if (rn2 != 1) continue;
    if ((sw = strbuf_super_ret_walk(c, mi, rv2[0], blk, depth, mode)) >= 0) changed |= sw;
    else changed |= strbuf_container_source_walk(c, rv2[0], depth + 1, mode);
  }
  return changed;
}
static int strbuf_container_source_walk_body(Compiler *c, int node, int depth, int mode);
static int strbuf_container_source_walk(Compiler *c, int node, int depth, int mode) {
  int res;
  if (node < 0 || depth > 8) return 0;
  if (sb_memo_enter(SBM_EXPR, node, 0, mode, depth, &res)) return res;
  return sb_memo_leave(SBM_EXPR, node, 0, mode, strbuf_container_source_walk_body(c, node, depth, mode));
}
static int strbuf_container_source_walk_body(Compiler *c, int node, int depth, int mode) {
  const NodeTable *nt = c->nt;
  if (c->n_cext_extensions && node >= 0) {
    int producer = nt_int(nt, node, "cext_producer", -1);
    if (producer >= 0) return strbuf_container_source_walk(c, producer, depth, mode);
  }

  if (node < 0 || depth > 8) return 0;
  int changed = 0;
  switch (nt_kind(nt, node)) {
    case NK_ArrayNode: {
      int en = 0; const int *el = nt_arr(nt, node, "elements", &en);
      for (int e = 0; e < en; e++) changed |= strbuf_store_leaf(c, el[e], depth, mode);
      return changed;
    }
    case NK_HashNode: case NK_KeywordHashNode: {
      int en = 0; const int *el = nt_arr(nt, node, "elements", &en);
      for (int e = 0; e < en; e++)
        if (nt_kind(nt, el[e]) == NK_AssocNode)
          changed |= strbuf_store_leaf(c, nt_ref(nt, el[e], "value"), depth, mode);
      return changed;
    }
    case NK_ParenthesesNode:
      return strbuf_container_source_walk(c, nt_ref(nt, node, "body"), depth + 1, mode);
    case NK_StatementsNode: {
      int n = 0; const int *b = nt_arr(nt, node, "body", &n);
      return n > 0 ? strbuf_container_source_walk(c, b[n - 1], depth + 1, mode) : 0;
    }
    case NK_ElseNode:
      return strbuf_container_source_walk(c, nt_ref(nt, node, "statements"), depth + 1, mode);
    case NK_IfNode:
      return strbuf_container_source_walk(c, nt_ref(nt, node, "statements"), depth + 1, mode) |
             strbuf_container_source_walk(c, nt_ref(nt, node, "subsequent"), depth + 1, mode);
    case NK_UnlessNode:
      return strbuf_container_source_walk(c, nt_ref(nt, node, "statements"), depth + 1, mode) |
             strbuf_container_source_walk(c, nt_ref(nt, node, "else_clause"), depth + 1, mode);
    case NK_OrNode: case NK_AndNode:
      return strbuf_container_source_walk(c, nt_ref(nt, node, "left"), depth + 1, mode) |
             strbuf_container_source_walk(c, nt_ref(nt, node, "right"), depth + 1, mode);
    case NK_LocalVariableReadNode: {
      const char *vn = nt_str(nt, node, "name");
      Scope *vs = vn ? comp_scope_of(c, node) : NULL;
      LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
      if (!lv) return 0;
      if (SB_KIND(mode) != SB_DEMAND)
        return lv->is_param ? 0 : strbuf_container_stores_kind(c, vn, vs, depth + 1, mode);
      return strbuf_demand_local_container(c, vn, vs, depth + 1, mode);
    }
    case NK_InstanceVariableReadNode: {
      const char *ivn = nt_str(nt, node, "name");
      int cid = ivn ? comp_ivar_owner(c, node) : -1;
      return cid < 0 ? 0 : strbuf_ivar_source_walk(c, cid, ivn, depth + 1, mode);
    }
    case NK_GlobalVariableReadNode: {
      const char *gn = nt_str(nt, node, "name");
      const char *grn = gn ? comp_resolve_gvar(c, gn + 1) : NULL;
      if (!grn) return 0;
      for (int w = comp_kind_first(c, NK_GlobalVariableWriteNode); w >= 0; w = comp_kind_next(c, w)) {
        if (nt_kind(nt, w) != NK_GlobalVariableWriteNode) continue;
        const char *wn = nt_str(nt, w, "name");
        const char *wrn = wn ? comp_resolve_gvar(c, wn + 1) : NULL;
        if (!wrn || !sp_streq(wrn, grn)) continue;
        changed |= strbuf_container_source_walk(c, nt_ref(nt, w, "value"), depth + 1, mode);
      }
      if (mode == SB_DEMAND) changed |= strbuf_gvar_store_walk(c, grn, depth + 1);
      return changed;
    }
    case NK_CallNode: {
      int tail = strbuf_map_block_tail(c, node);
      if (tail >= 0) return SB_KIND(mode) == SB_HAS_NONSTRING ? 0 : strbuf_store_leaf(c, tail, depth, mode);
      const char *mn = nt_str(nt, node, "name");
      if (!mn) return 0;
      int recv = nt_ref(nt, node, "receiver");
      int blk = nt_ref(nt, node, "block");
      int nsh = strbuf_elem_sharing_call(c, node, depth, mode, &changed);
      if (nsh) return changed;
      /* an attr_reader has no body to walk: its ivar is the container */
      { char ivb[300]; int defc = -1;
        const char *riv = an_reader_ivar_of(c, node, &defc, ivb, sizeof ivb);
        if (riv && defc >= 0) return strbuf_ivar_source_walk(c, defc, riv, depth + 1, mode); }
      /* `Hash.new { |hh, k| hh[k] = v }`: the default block's first
         parameter is the Hash itself, and what it stores there is the
         Hash's */
      int hnew = sp_streq(mn, "new") && recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode &&
                 nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "Hash");
      /* `Hash.new(v)`: a read of a missing key answers v itself (not
         counted as a value the Hash holds when asking for a non-String) */
      if (hnew && blk < 0 && SB_KIND(mode) != SB_HAS_NONSTRING) {
        int hn; const int *hv = nt_call_args(nt, node, &hn);
        if (hn >= 1 && nt_kind(nt, hv[0]) != NK_KeywordHashNode)
          return strbuf_store_leaf(c, hv[0], depth, mode);
      }
      if (hnew && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
        const char *hp = block_param_name(c, blk, 0);
        Scope *hs = hp ? comp_scope_of(c, blk) : NULL;
        if (hs && SB_KIND(mode) != SB_DEMAND)
          return strbuf_container_stores_kind(c, hp, hs, depth + 1, mode);
        return hs ? strbuf_demand_container_stores_here(c, hp, hs, depth + 1, mode) : 0;
      }
      /* `Array.new(n) { ... }` fills the array with its block's tail */
      if (sp_streq(mn, "new") && recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode &&
          nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "Array")) {
        /* --share-strings: `Array.new(n, s)` fills every slot with s
           itself, so s is what it stores (and a poly form holds its
           handle, infer_call's Array.new arm) */
        int fn; const int *fv = nt_call_args(nt, node, &fn);
        /* A shallow copy stores the source's elements, including fresh
           Strings that have no holder of their own. */
        if (fn == 1 && blk < 0 && ty_is_array(infer_type(c, fv[0])))
          return strbuf_container_source_walk(c, fv[0], depth + 1, mode);
        if (fn == 2 && blk < 0) return strbuf_store_leaf(c, fv[1], depth, mode);
        if (SB_KIND(mode) == SB_HAS_NONSTRING || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
        int body = nt_ref(nt, blk, "body");
        if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
        int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
        return bn > 0 ? strbuf_store_leaf(c, bb[bn - 1], depth, mode) : 0;
      }
      if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode &&
          !ty_is_object(infer_type(c, recv))) return 0;
      /* every user method of the name a call resolves to: by name, but on
         a receiver of a known class only that class's own (resolved
         through its chain), its subclasses' and a module's. Walking every
         class's method of a common name (each class's to_a) from each call
         was quadratic in the classes. */
      int rcid = recv >= 0 && nt_kind(nt, recv) != NK_SelfNode ? ty_object_class(infer_type(c, recv)) : -1;
      int rdef = rcid >= 0 ? call_target(c, node, rcid, mn, CT_METHODS, NULL) : -1;
      for (int mi = an_scopes_named_first(c, mn); mi >= 1; mi = an_scopes_named_next(c, mn, mi)) {
        Scope *m = &c->scopes[mi];
        if (rcid >= 0 && mi != rdef && !strbuf_class_may_answer(c, m->class_id, rcid)) continue;
        changed |= strbuf_method_ret_source_walk(c, mi, blk, depth, mode);
      }
      return changed;
    }
    default:
      return 0;
  }
}

/* An opaque extension may change any String it can obtain from a container.
 * Demand those producer values explicitly; no Ruby []/append body exists from
 * which the ordinary mutation summaries could discover the inner effect. */
int cext_demand_reader(Compiler *c, int call) {
  const char *name = nt_str(c->nt, call, "name");
  int recv = nt_ref(c->nt, call, "receiver");
  if (!name || recv < 0) return 0;
  int changed = 0;
  size_t size = strlen(name) + 2;
  char *ivar = sp_xmalloc(size);
  snprintf(ivar, size, "@%s", name);
  MethodLookup ml = { .def_class = -1 };
  for (int k = 0; k < c->nclasses; k++) {
    if (cls_fact_excludes(c, recv, k) ||
        !call_attr_target(c, -1, k, name, 0, &ml)) continue;
    changed |= strbuf_promote_ivar(c, ml.def_class, ivar);
  }
  free(ivar);
  return changed;
}
int cext_demand_string(Compiler *c, int value) {
  if (repr_frozen_literal(c, value)) return 0;
  if(nt_kind(c->nt,value)==NK_InstanceVariableReadNode) {
    Scope *scope=comp_scope_of(c,value);
    const char *name=nt_str(c->nt,value,"name");
    if(scope && scope->class_id>=0 && name) {
      int changed = strbuf_promote_ivar(c,scope->class_id,name);
      if (!comp_strbuf_box_stored(c, value)) { comp_set_strbuf_box(c, value, 1); changed = 1; }
      return changed;
    }
  }
  if (nt_kind(c->nt, value) == NK_ConstantReadNode) {
    const char *name = const_key_at(c, value);
    LocalVar *slot = comp_const_at(c, value);
    if (slot && (ty_is_string(slot->type))) {
      int changed = slot->type != TY_STRBUF || !slot->str_shared || !comp_strbuf_box_stored(c, value);
      lv_set_type(slot, TY_STRBUF); { slot->str_shared = 1; comp_touch_scope(slot->owner); } comp_set_strbuf_box(c, value, 1);
      /* All reads of this holder must retain its identity across a C mutation. */
      for (int read = 0; read < c->nt->count; read++) {
        NodeKind kind = nt_kind(c->nt, read);
        if (!nt_is_const_ref_kind(kind)) continue;
        const char *key = nt_str(c->nt, read, "name");
        if (!key || !sp_streq(key, name) || comp_strbuf_box_stored(c, read)) continue;
        comp_set_strbuf_box(c, read, 1); changed = 1;
      }
      return changed;
    }
  }
  if (nt_kind(c->nt, value) == NK_CallNode) {
    int targets[CPT_MAX];
    /* Walk user method return producers in cext_widen_containers. Demanding
     * a copy of the call here would lose the producer's alias identity. */
    if (cplan_targets(c, value, targets, CPT_MAX)>0) return 0;
    int owner = -1; char ivar[256];
    if (an_reader_ivar_of(c, value, &owner, ivar, sizeof ivar)) return strbuf_promote_ivar(c,owner,ivar);
  }
  return strbuf_demand_store_leaf(c, value, 0);
}
int cext_demand_container_strings(Compiler *c, int value) {
  return strbuf_container_source_walk(c, value, 0, SB_DEMAND);
}

/* Slot-shape eligibility for the shared handle: parameters, cells and
   rbs-pinned slots wait for the cross-method phase. */
static int strbuf_slot_eligible_shape(Compiler *c, const char *vn, Scope *vs, LocalVar *lv);
static int strbuf_slot_eligible(Compiler *c, const char *vn, Scope *vs, LocalVar *lv) {
  if (!lv) return 0;
  if (!ty_is_string(lv->type)) return 0;
  return strbuf_slot_eligible_shape(c, vn, vs, lv);
}
/* shape-only eligibility (no type gate): the ALIAS arm may see the local
   while its type is still a transient UNKNOWN/POLY mid-fixpoint */
static int strbuf_slot_eligible_shape(Compiler *c, const char *vn, Scope *vs, LocalVar *lv) {
  const NodeTable *nt = c->nt;
  /* an rbs-seeded String slot may still take the handle REPRESENTATION:
     the pin constrains the Ruby-level type, not the C storage (#3227) */
  if (!lv || lv->is_param) return 0;
  /* A local written from a HASH or ARRAY literal is not a string, whatever a
     mutator name suggests. The evidence that promotes a slot is a name-keyed
     mutator table, and `[]=`, `insert`, `slice!` and `setbyte` are Hash's and
     Array's as much as String's -- so `data = parse_object(s); data[k] = v`
     demanded the callee's returned `out = {}` into the shared set, and the
     Hash came back through a `const char *` return (#4177). The write is what
     the local IS; a shared name is only what was done to it. Checked
     syntactically because it has to hold in the fixpoint's first round, before
     any type has settled -- the promotion is sticky once made. */
  /* the walk below ran over the WHOLE node table once per candidate local
     (and this shape check runs per fixpoint round): the (scope, name) write
     chain makes it the handful of nodes the scope actually holds. The chain
     carries hash collisions and every filter stays. */
  int vsi = (int)(vs - c->scopes);
  for (int w = comp_lvw_first_sc(c, vsi, vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
    if (comp_scope_of(c, w) != vs) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn)) continue;
    int wv = nt_ref(nt, w, "value");
    if (wv < 0) continue;
    NodeKind vk = nt_kind(nt, wv);
    if (vk == NK_HashNode || vk == NK_KeywordHashNode || vk == NK_ArrayNode) return 0;
  }
  return 1;
}

/* Is local `ln` of scope `mi` only ever another name for local `pn` (every
   write `ln = pn`, `ln = t` with t such an alias, or `ln = (pn << x)`)? Then
   an append through it is an append to pn's object, and a parameter appended to that way is appended to in
   place: a nil argument must not widen it to a boxed copy. */
static int an_local_pure_alias_of(Compiler *c, int mi, const char *ln, const char *pn, int depth) {
  const NodeTable *nt = c->nt;
  if (depth > 3 || sp_streq(ln, pn)) return 0;
  int any = 0;
  for (int w = comp_lvw_first_sc(c, mi, ln); w >= 0; w = comp_lvw_next_sc(c, w)) {
    /* the chain is a hash bucket: another local's write can share it, and
       taken for one of ln's it made a pure alias look rebound */
    if (c->nscope[w] != mi || !nt_str(nt, w, "name") || !sp_streq(nt_str(nt, w, "name"), ln)) continue;
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode) return 0;
    int v = an_strbuf_alias_source(c, nt_ref(nt, w, "value"));
    const char *vn = v >= 0 ? nt_str(nt, v, "name") : NULL;
    if (!vn) return 0;
    if (!sp_streq(vn, pn) && !an_local_pure_alias_of(c, mi, vn, pn, depth + 1)) return 0;
    any = 1;
  }
  return any;
}

/* The calls of each scope whose name is a String mutator's (or a bang
   name), chained in node order: the comp_scall_first chain with the
   name test already applied. an_param_mutated_in_place is asked for every
   argument of every resolvable call site, every fixpoint round, and testing
   each of the callee's calls against the mutator table was most of its cost
   on a large program. Rebuilt with the node table (a rename moves its
   version) or when scopes are added, as that chain is. */
static int *smc_head, *smc_next, smc_nscopes, smc_count, smc_built;
static unsigned smc_version;
static const NodeTable *smc_nt;
static int smc_first(Compiler *c, int si) {
  const NodeTable *nt = c->nt;
  if (!smc_built || smc_nt != nt || smc_version != nt->version || smc_count != nt->count ||
      smc_nscopes < c->nscopes) {
    free(smc_head); free(smc_next);
    int n = nt->count, ns = c->nscopes > 0 ? c->nscopes : 1;
    smc_head = sp_xmalloc((size_t)ns * sizeof(int));
    smc_next = sp_xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int));
    smc_built = 1;
    for (int s = 0; s < ns; s++) smc_head[s] = -1;
    for (int u = n - 1; u >= 0; u--) {   /* reverse: chains run in node order */
      smc_next[u] = -1;
      if (nt_kind(nt, u) != NK_CallNode) continue;
      const char *un = nt_str(nt, u, "name");
      if (!un || (!an_str_mutator_name(un) && !(bop_name_mutates(un, 0)))) continue;
      int s = c->nscope ? c->nscope[u] : 0;
      if (s < 0 || s >= ns) s = 0;
      smc_next[u] = smc_head[s];
      smc_head[s] = u;
    }
    smc_nt = nt; smc_version = nt->version; smc_count = n; smc_nscopes = ns;
  }
  return si >= 0 && si < smc_nscopes ? smc_head[si] : -1;
}
static int smc_next_of(int u) { return u >= 0 && u < smc_count ? smc_next[u] : -1; }

/* Does scope `mi` mutate its parameter `pi` in place (`p << x`, `p.gsub!`)?
   Asked of the body directly, as this pass runs inside the fixpoint. Only a
   plain local read of the parameter counts, and not one after the body
   rebinds it to a fresh String (an_param_fresh_at). Encoding and
   frozen-state changes under sharing need the same parameter handle as
   byte mutations. */
static int an_param_mutated_in_place(Compiler *c, int mi, int pi) {
  if (mi < 0 || mi >= c->nscopes) return 0;
  Scope *m = &c->scopes[mi];
  if (cext_scope(c, mi)) return 1;
  if (pi < 0 || pi >= m->nparams || !m->pnames[pi]) return 0;
  const char *pn = m->pnames[pi];
  const NodeTable *nt = c->nt;
  /* the callee's OWN calls, not the program's: the sweep below asks this for
     every argument of every resolvable call site, every fixpoint round, and
     the whole-table walk made that quadratic on a large program (the same
     chain strbuf_slot_eligible_shape moved to), and of those only the ones
     a mutator's name calls (smc_first) */
  for (int u = smc_first(c, mi); u >= 0; u = smc_next_of(u)) {
    int ur = nt_ref(nt, u, "receiver");
    if (ur < 0 || nt_kind(nt, ur) != NK_LocalVariableReadNode) continue;
    const char *urn = nt_str(nt, ur, "name");
    if (urn && sp_streq(urn, pn) && !an_param_fresh_at(c, m, pn, u)) return 1;
    if (urn && an_local_pure_alias_of(c, mi, urn, pn, 0)) return 1;
  }
  return 0;
}

/* The demand below is a depth-bounded walk with no visited set: a poly
   variable's read goes to every write of it, and those values read other
   variables in turn, so a variable with W writes was walked W^hops times
   (a machine-generated method appends to every boxed local it has). The
   memo remembers a variable whose writes were walked from some depth and
   changed nothing -- marked no node, promoted no local -- and skips its walk
   from that depth or deeper. Nothing having changed since, the skipped walk
   would see what the remembered one saw with less budget left, and so also
   change nothing. Every change moves the generation on, which forgets every
   entry; so does each run of the demand block, as other passes run between
   them. Off (sbd_memo_on) outside that block. */
typedef struct { int kind, owner; const char *name; unsigned gen; int depth; } SbdMemo;
static SbdMemo *sbd_memo;
static int sbd_memo_cap, sbd_memo_n, sbd_memo_on;
static unsigned sbd_gen = 1;
static SbdMemo *sbd_memo_slot(int kind, int owner, const char *name, int add) {
  if (add && (sbd_memo_n + 1) * 2 > sbd_memo_cap) {
    int ncap = sbd_memo_cap ? sbd_memo_cap * 2 : 256;
    SbdMemo *nm = calloc((size_t)ncap, sizeof(SbdMemo));
    if (!nm) return NULL;
    for (int i = 0; i < sbd_memo_cap; i++) {
      if (!sbd_memo[i].name) continue;
      unsigned h = (sp_strhash(sbd_memo[i].name) ^ ((unsigned)sbd_memo[i].owner * 2654435761u) ^
                    (unsigned)sbd_memo[i].kind) & (unsigned)(ncap - 1);
      while (nm[h].name) h = (h + 1) & (unsigned)(ncap - 1);
      nm[h] = sbd_memo[i];
    }
    free(sbd_memo);
    sbd_memo = nm; sbd_memo_cap = ncap;
  }
  if (!sbd_memo_cap) return NULL;
  unsigned h = (sp_strhash(name) ^ ((unsigned)owner * 2654435761u) ^ (unsigned)kind) &
               (unsigned)(sbd_memo_cap - 1);
  for (; sbd_memo[h].name; h = (h + 1) & (unsigned)(sbd_memo_cap - 1))
    if (sbd_memo[h].kind == kind && sbd_memo[h].owner == owner && sp_streq(sbd_memo[h].name, name))
      return &sbd_memo[h];
  if (!add) return NULL;
  sbd_memo[h].kind = kind; sbd_memo[h].owner = owner; sbd_memo[h].name = name;
  sbd_memo[h].gen = 0; sbd_memo_n++;
  return &sbd_memo[h];
}
/* Is this variable's walk from `depth` known to change nothing? */
static int sbd_memo_covers(int kind, int owner, const char *name, int depth) {
  if (!sbd_memo_on || !name) return 0;
  SbdMemo *e = sbd_memo_slot(kind, owner, name, 0);
  return e && e->gen == sbd_gen && e->depth <= depth;
}
/* Its walk from `depth`, begun at generation `gen0`, is done: remembered
   when nothing changed on the way. */
static void sbd_memo_done(int kind, int owner, const char *name, int depth, unsigned gen0) {
  if (!sbd_memo_on || !name || sbd_gen != gen0) return;
  SbdMemo *e = sbd_memo_slot(kind, owner, name, 1);
  if (e) { e->gen = gen0; e->depth = depth; }
}

/* The writes of a poly local, ivar or global, each demanded in turn: the
   variable is another name for whatever was written to it. */
static int strbuf_demand_local_writes(Compiler *c, const char *vn, Scope *vs, int depth) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  if (!vn || !vs) return 0;
  int vsi = (int)(vs - c->scopes);
  if (sbd_memo_covers(0, vsi, vn, depth)) return 0;
  unsigned gen0 = sbd_gen;
  for (int w = comp_lvw_first_sc(c, vsi, vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode || comp_scope_of(c, w) != vs) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn)) continue;
    changed |= strbuf_demand_value_leaves(c, nt_ref(nt, w, "value"), depth);
  }
  sbd_memo_done(0, vsi, vn, depth, gen0);
  return changed;
}
static int strbuf_demand_ivar_writes(Compiler *c, int cid, const char *ivn, int depth) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  if (sbd_memo_covers(1, cid, ivn, depth)) return 0;
  unsigned gen0 = sbd_gen;
  for (int w = comp_kind_first(c, NK_InstanceVariableWriteNode); w >= 0; w = comp_kind_next(c, w)) {
    if (nt_kind(nt, w) != NK_InstanceVariableWriteNode) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, ivn) || comp_ivar_owner(c, w) != cid) continue;
    changed |= strbuf_demand_value_leaves(c, nt_ref(nt, w, "value"), depth);
  }
  sbd_memo_done(1, cid, ivn, depth, gen0);
  return changed;
}
static int strbuf_demand_gvar_writes(Compiler *c, const char *grn, int depth) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  if (sbd_memo_covers(2, 0, grn, depth)) return 0;
  unsigned gen0 = sbd_gen;
  for (int w = comp_kind_first(c, NK_GlobalVariableWriteNode); w >= 0; w = comp_kind_next(c, w)) {
    if (nt_kind(nt, w) != NK_GlobalVariableWriteNode) continue;
    const char *wn = nt_str(nt, w, "name");
    const char *wrn = wn ? comp_resolve_gvar(c, wn + 1) : NULL;
    if (!wrn || !sp_streq(wrn, grn)) continue;
    changed |= strbuf_demand_value_leaves(c, nt_ref(nt, w, "value"), depth);
  }
  sbd_memo_done(2, 0, grn, depth, gen0);
  return changed;
}
static int strbuf_poly_ivar_read(Compiler *c, int node, int *cid) {
  const char *ivn = nt_str(c->nt, node, "name");
  *cid = ivn ? comp_ivar_owner(c, node) : -1;
  if (*cid < 0) return 0;
  int iv = comp_ivar_index(&c->classes[*cid], ivn);
  return iv >= 0 && c->classes[*cid].ivar_types[iv] == TY_POLY;
}
static LocalVar *strbuf_poly_gvar(Compiler *c, int node, const char **grn) {
  const char *gn = nt_str(c->nt, node, "name");
  *grn = gn ? comp_resolve_gvar(c, gn + 1) : NULL;
  LocalVar *glv = *grn ? comp_gvar(c, *grn) : NULL;
  return glv && glv->type == TY_POLY ? glv : NULL;
}

/* Demand the String values `node` can evaluate to into shared handles,
   through the branches of a conditional and the writes of a poly variable
   it reads: a string-valued expression marks for a fresh-handle wrap, an
   eligible string local promotes. */
static int strbuf_demand_elem_arg(Compiler *c, int an);
typedef struct { Compiler *c; int depth; int changed; } StrbufDemand;
static int strbuf_demand_leaf(const VpLeaf *lf, void *ud) {
  StrbufDemand *w = ud;
  Compiler *c = w->c;
  const NodeTable *nt = c->nt;
  int node = lf->node, depth = w->depth;
  if (lf->kind != VPK_EXPR && lf->kind != VPK_JUMP) return 0;
  switch (nt_kind(nt, node)) {
    case NK_InstanceVariableReadNode: {
      int cid;
      if (!strbuf_poly_ivar_read(c, node, &cid)) return 0;
      w->changed |= strbuf_demand_ivar_writes(c, cid, nt_str(nt, node, "name"), depth + 4);
      return 0;
    }
    case NK_GlobalVariableReadNode: {
      const char *grn;
      if (!strbuf_poly_gvar(c, node, &grn)) return 0;
      w->changed |= strbuf_demand_gvar_writes(c, grn, depth + 4);
      return 0;
    }
    case NK_LocalVariableReadNode: {
      if (comp_strbuf_box_stored(c, node)) return 0;
      const char *vn = nt_str(nt, node, "name");
      Scope *vs = vn ? comp_scope_of(c, node) : NULL;
      LocalVar *vlv = vs ? scope_local(vs, vn) : NULL;
      if (vlv && vlv->type == TY_POLY && !vlv->is_param) {
        w->changed |= strbuf_demand_local_writes(c, vn, vs, depth + 4);
        return 0;
      }
      if (!vlv || !strbuf_slot_eligible(c, vn, vs, vlv)) return 0;
      if (strbuf_mut_kind(c, vn, vs) < 0) return 0;
      lv_set_type(vlv, TY_STRBUF); { vlv->str_shared = 1; comp_touch_scope(vlv->owner); }
      comp_set_strbuf_box(c, node, 1);
      sbd_gen++;
      w->changed = 1;
      return 0;
    }
    default: {
      if (comp_strbuf_box_stored(c, node)) return 0;
      /* an element read (`v = h[:a]`): the variable names the String the
         container holds, so the container's Strings become handles */
      if (infer_type(c, node) == TY_POLY) {
        int d = strbuf_demand_elem_arg(c, node);
        if (d >= 0) sbd_gen++;   /* it may have marked stores, changed or not */
        w->changed |= d > 0 ? d : 0;
        return 0;
      }
      if (infer_type(c, node) != TY_STRING) return 0;
      comp_set_strbuf_box(c, node, 1);
      sbd_gen++;
      w->changed = 1;
      return 0;
    }
  }
}
/* (the walk is the arms of a conditional, each leaf demanded in turn; `depth`
   counts the variables hopped through, not the shapes) */
static int strbuf_demand_value_leaves(Compiler *c, int node, int depth) {
  if (node < 0 || depth > 16) return 0;
  StrbufDemand w = { c, depth, 0 };
  for_each_value_position(c->nt, node, VP_AND_LEFT | VPS_IF | VPS_UNLESS | VPS_CASE | VPS_CASE_IN | VPS_LOGIC,
                          strbuf_demand_leaf, &w);
  return w.changed;
}

/* String methods that only READ the receiver's bytes and keep no pointer past
   the call: the live handle can serve them through sp_String_cstr, with no
   copy. Deliberately narrow -- nothing here allocates from the pointer or
   retains it, so no collection can run while an interior pointer is held. */
static int an_str_read_only_accessor(const char *n) {
  return sp_streq(n, "getbyte") || sp_streq(n, "bytesize") ||
         is_len_alias(n) || sp_streq(n, "empty?");
}

const char *proc_param_name(Compiler *c, int create, int idx);

/* --share-strings (#6765): apply the one rule. Every slot that can hold a
   String is the shared handle (slot_holders); this sets the flags repr_of
   reads for them, through each holder kind's own representation: a local or a
   parameter takes STRBUF + str_shared (a lent parameter gives up its slot,
   and pull_args_into_handle_params then pulls its callers), an ivar or a
   global the shared slot, and a container whose elements share demands the
   handle at each of its stores. A holder whose kind has no handle yet is left as it
   is; repr_seal refuses it. The route rules after this only carry the
   handles it made, and add none it did not (#6765's stats count them). */
/* --share-strings: ivar `name` of class cid is a box (it also holds nil,
   or another kind) whose class the rule shares: each String written into it
   (an ivar write, an attribute writer, instance_variable_set) is boxed as
   its handle (emit_boxed's lift), so a `<<` through the box appends to the
   String every name holds rather than replacing the slot's own copy. */
/* (a read of a holder is not lifted: the rule makes that holder the
   handle, whose box is the handle already) */
static int share_lift_value(Compiler *c, int v);
static int share_lift_jumps(Compiler *c, int n, NodeKind k);
/* An arm of a conditional value: its last statement, through parentheses
   and an `else`, which the iterator peels. No shape is looked through, so
   the arm is the leaf, whatever it is: share_lift_value takes a conditional
   in an arm apart, or marks it whole where it is String-typed (it needs the
   conditional itself, which a flat walk of its arms does not give). */
typedef struct { Compiler *c; int changed; } ShareLiftArm;
static int share_lift_arm(const VpLeaf *lf, void *ud) {
  ShareLiftArm *a = ud;
  if (lf->kind == VPK_EXPR || lf->kind == VPK_JUMP) a->changed = share_lift_value(a->c, lf->node);
  return 0;
}
static int share_lift_arms(Compiler *c, int n) {
  ShareLiftArm a = { c, 0 };
  for_each_value_position(c->nt, n, VPS_NONE, share_lift_arm, &a);
  return a.changed;
}
static int share_lift_value(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, v);
  if (repr_var_read_kind(k)) return 0;
  /* (nor is a frozen literal: nothing changes it in place, and its box is
     the one object each evaluation answers, which a new handle would not
     be) */
  if (k == NK_StringNode) return 0;
  /* a String-typed value, a conditional's included, is boxed whole */
  if (k != NK_BeginNode && infer_type(c, v) == TY_STRING) {
    int changed = 0;
    if (!comp_poly_strbuf_lift_stored(c, v)) { comp_mark_poly_strbuf_lift(c, v, 1); changed = 1; }
    /* a `||` or `&&` marked whole marks its operands too, as one of mixed
       types does below: the box of each is what an enclosing logic node or
       the return unboxes (an_boxed_logic_ok accepts them as it does). A
       conditional's arms are lifted by its own box (emit_boxed_cond_arms) */
    if (nt_is_logical_op_kind(k))
      changed |= share_lift_arms(c, nt_ref(nt, v, "left")) | share_lift_arms(c, nt_ref(nt, v, "right"));
    return changed;
  }
  /* a conditional value of mixed types: each arm that can be a String (the
     boxed slot's value boxes each arm on its own). A `case`, `case`/`in`
     and `begin` value is its arms' and handlers' values, as the typing
     unifies them: an `else` replaces a `begin`'s body, `ensure` adds none. */
  switch (k) {
    case NK_IfNode: case NK_UnlessNode:
      return share_lift_arms(c, nt_ref(nt, v, "statements")) |
             share_lift_arms(c, nt_ref(nt, v, k == NK_IfNode ? "subsequent" : "else_clause"));
    case NK_OrNode: case NK_AndNode:
      return share_lift_arms(c, nt_ref(nt, v, "left")) | share_lift_arms(c, nt_ref(nt, v, "right"));
    case NK_CaseNode: case NK_CaseMatchNode: {
      int nw = 0, changed = 0;
      const int *arms = nt_arr(nt, v, "conditions", &nw);
      for (int i = 0; i < nw; i++) changed |= share_lift_arms(c, nt_ref(nt, arms[i], "statements"));
      return changed | share_lift_arms(c, nt_ref(nt, v, "else_clause"));
    }
    case NK_BeginNode: {
      int els = nt_ref(nt, v, "else_clause");
      int changed = share_lift_arms(c, els >= 0 ? els : nt_ref(nt, v, "statements"));
      /* Expression-position begins still box their String result whole;
         boxed tails use the arm flags instead. Keep both facts. */
      if (infer_type(c, v) == TY_STRING && !comp_poly_strbuf_lift_stored(c, v)) {
        comp_mark_poly_strbuf_lift(c, v, 1);
        changed = 1;
      }
      for (int r = nt_ref(nt, v, "rescue_clause"); r >= 0; r = nt_ref(nt, r, "subsequent"))
        changed |= share_lift_arms(c, nt_ref(nt, r, "statements"));
      return changed;
    }
    case NK_RescueModifierNode:
      return share_lift_arms(c, nt_ref(nt, v, "expression")) | share_lift_arms(c, nt_ref(nt, v, "rescue_expression"));
    /* a loop's value is what a `break` gives it, as is the value of a
       call whose literal block breaks */
    case NK_WhileNode: case NK_UntilNode:
      return share_lift_jumps(c, nt_ref(nt, v, "statements"), NK_BreakNode);
    case NK_CallNode: {
      int blk = nt_ref(nt, v, "block");
      return blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? share_lift_jumps(c, nt_ref(nt, blk, "body"), NK_BreakNode) : 0;
    }
    default: return 0;
  }
}
/* Each `next` (k NK_NextNode) or `break` (NK_BreakNode) under n that leaves
   what n is the body of, not one in a nested block, lambda, method or loop:
   its value is boxed as share_lift_value boxes. */
static int share_lift_jumps(Compiler *c, int n, NodeKind k) {
  const NodeTable *nt = c->nt;
  if (n < 0) return 0;
  NodeKind nk = nt_kind(nt, n);
  if (nk == NK_BlockNode || nk == NK_LambdaNode || nk == NK_DefNode || nk == NK_WhileNode || nk == NK_UntilNode ||
      nk == NK_ForNode)
    return 0;
  int changed = 0;
  if (nk == k) {
    int argc; const int *argv = nt_call_args(nt, n, &argc);
    if (argc == 1 && nt_paren_single(nt, argv[0]) >= 0) changed |= share_lift_value(c, nt_paren_single(nt, argv[0]));
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) changed |= share_lift_jumps(c, _ch, k); }
  return changed;
}
/* A parameter is stored to by its call sites: each argument bound to it is
   boxed as the handle too (the settled argument index), and its default. An
   argument that is a parameter handed on is a read, which its own holder
   covers. The index is built at storage, so the rule's later applications
   lift them; resolving the callers of every sharing parameter in each
   fixpoint round would scan every `new` for every class. The lift marks no
   type, so storage is soon enough. */
/* A literal String is frozen and static, so no name can change it; boxed
   as it is, every site of the literal stays the one object (equal?). */
static int share_lift_arg(Compiler *c, int v) {
  return v >= 0 && nt_kind(c->nt, v) != NK_StringNode ? share_lift_value(c, v) : 0;
}
static int share_lift_param_args(Compiler *c, int mi, int pj) {
  const NodeTable *nt = c->nt;
  Scope *ps = &c->scopes[mi];
  int changed = 0;
  SbArgIndex *x = c->sb_args;
  if (!x) return 0;
  for (int e = x->head[x->off[mi] + pj]; e >= 0; e = x->edges[e].next)
    if (x->edges[e].scope < 0) changed |= share_lift_arg(c, nt_paren_single(nt, x->edges[e].node));
  /* and the default a call that omits the argument takes */
  if (ps->pdefault && ps->pdefault[pj] >= 0) changed |= share_lift_arg(c, nt_paren_single(nt, ps->pdefault[pj]));
  return changed;
}
/* The same for local `name` of scope `scope`: its `=`, `||=` and `&&=`
   (comp_lvw_first_sc, the local write index), and for a parameter the
   arguments of its calls. */
static int share_lift_poly_local_stores(Compiler *c, int scope, const char *name) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  LocalVar *plv = scope_local(&c->scopes[scope], name);
  int pj = plv && plv->is_param && !plv->is_block_param ? an_param_idx(&c->scopes[scope], name) : -1;
  if (pj >= 0) changed |= share_lift_param_args(c, scope, pj);
  for (int w = comp_lvw_first_sc(c, scope, name); w >= 0; w = comp_lvw_next_sc(c, w)) {
    NodeKind k = nt_kind(nt, w);
    if ((k != NK_LocalVariableWriteNode && k != NK_LocalVariableOrWriteNode && k != NK_LocalVariableAndWriteNode) ||
        !sp_streq(nt_str(nt, w, "name"), name) || comp_scope_of(c, w) != &c->scopes[scope]) continue;
    int v = nt_paren_single(nt, nt_ref(nt, w, "value"));
    if (v >= 0) changed |= share_lift_value(c, v);
  }
  return changed;
}
/* The same for a global's, a class variable's or a constant's writes
   (holder kind `kind`, the share facts' name): `=`, `||=` and `&&=`. A
   class variable is every class's of the name, as the facts key it. */
static int share_lift_poly_static_stores(Compiler *c, int kind, const char *name) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  NodeKind rk = kind == SHK_GVAR ? NK_GlobalVariableReadNode : kind == SHK_CVAR ? NK_ClassVariableReadNode
                                                                                 : NK_ConstantReadNode;
  const char *want = kind == SHK_GVAR && name && name[0] == '$' ? comp_resolve_gvar(c, name + 1) : name;
  if (!want) return 0;
  for (int e = comp_vsite_first(c, VS_STORE, rk, want, -1); e >= 0; e = comp_vsite_next(c, e)) {
    int w = comp_vsite_node(c, e);
    const char *wn = kind == SHK_CONST ? const_key_at(c, w) : nt_str(nt, w, "name");
    const char *rn = kind == SHK_GVAR && wn && wn[0] == '$' ? comp_resolve_gvar(c, wn + 1) : wn;
    NodeKind wk = nt_kind(nt, w);
    int wkind = wk == NK_GlobalVariableWriteNode || wk == NK_GlobalVariableOrWriteNode ||
                wk == NK_GlobalVariableAndWriteNode ? SHK_GVAR
              : wk == NK_ClassVariableWriteNode || wk == NK_ClassVariableOrWriteNode ||
                wk == NK_ClassVariableAndWriteNode ? SHK_CVAR
              : wk == NK_ConstantWriteNode || wk == NK_ConstantOrWriteNode || wk == NK_ConstantAndWriteNode ? SHK_CONST
              : -1;
    if (!rn || !sp_streq(rn, want) || wkind != kind) continue;   /* a chain's collisions */
    int v = nt_paren_single(nt, nt_ref(nt, w, "value"));
    if (v >= 0) changed |= share_lift_value(c, v);
  }
  return changed;
}
/* Has share_lift_poly_ivar_stores lifted the writer calls of ivar `name`
   (`o.name = v`, `o.instance_variable_set(:@name, v)`) since the types and
   the node table last moved? Those calls are the same for every class's
   ivar of the name, and share_lift_value reads only the types (each change
   of which comp_ty_edits counts), the nodes and the marks it sets, so a
   second walk at the same counts marks nothing. The marks are not counted
   (comp_mark_poly_strbuf_lift), so a walk that marks leaves the counts it
   was recorded at and the answer holds. A program of many classes with one
   attribute name walked all the writer calls once per class (#10546).
   Answers 0, and records the counts, when the walk is to run. */
static int sl_writers_lifted(Compiler *c, const char *name) {
  static const Compiler *mc; static const NodeTable *mnt;
  static char **key; static unsigned long *at; static unsigned *atv; static int cap, n;
  if (mc != c || mnt != c->nt) {
    for (int i = 0; i < cap; i++) free(key[i]);
    free(key); free(at); free(atv);
    key = NULL; at = NULL; atv = NULL; cap = n = 0; mc = c; mnt = c->nt;
  }
  if (n * 2 >= cap) {
    int ocap = cap; char **ok = key; unsigned long *oa = at; unsigned *ov = atv;
    cap = ocap ? ocap * 2 : 64;
    key = sp_xcalloc((size_t)cap, sizeof *key);
    at = sp_xcalloc((size_t)cap, sizeof *at);
    atv = sp_xcalloc((size_t)cap, sizeof *atv);
    for (int i = 0; i < ocap; i++) {
      if (!ok[i]) continue;
      unsigned j = sp_strhash(ok[i]) & (unsigned)(cap - 1);
      while (key[j]) j = (j + 1) & (unsigned)(cap - 1);
      key[j] = ok[i]; at[j] = oa[i]; atv[j] = ov[i];
    }
    free(ok); free(oa); free(ov);
  }
  unsigned j = sp_strhash(name) & (unsigned)(cap - 1);
  while (key[j] && !sp_streq(key[j], name)) j = (j + 1) & (unsigned)(cap - 1);
  if (key[j] && at[j] == comp_ty_edits && atv[j] == c->nt->version) return 1;
  if (!key[j]) {
    key[j] = sp_xstrdup(name);
    n++;
  }
  at[j] = comp_ty_edits; atv[j] = c->nt->version;
  return 0;
}
static int share_lift_poly_ivar_stores(Compiler *c, int cid, const char *name) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  /* its `=`, `||=` and `&&=` (the variable-site chains) */
  for (int e = comp_vsite_first(c, VS_STORE, NK_InstanceVariableReadNode, name, cid); e >= 0;
       e = comp_vsite_next(c, e)) {
    int w = comp_vsite_node(c, e);
    NodeKind wk = nt_kind(nt, w);
    const char *wn = nt_str(nt, w, "name");
    int v = nt_paren_single(nt, nt_ref(nt, w, "value"));
    if ((wk != NK_InstanceVariableWriteNode && wk != NK_InstanceVariableOrWriteNode &&
         wk != NK_InstanceVariableAndWriteNode) || !wn || !sp_streq(wn, name) || v < 0 || comp_ivar_owner(c, w) != cid)
      continue;
    changed |= share_lift_value(c, v);
  }
  /* the calls of the two names that can write it, not every call: this ran
     once per boxed ivar holder each round */
  size_t ln = strlen(name);
  char wname[256];
  snprintf(wname, sizeof wname, "%s=", name + 1);
  const char *writers[2] = { wname, "instance_variable_set" };
  for (int q = sl_writers_lifted(c, name) ? 2 : 0; q < 2; q++)
  for (int w = an_calls_named_first(c, writers[q]); w >= 0; w = an_calls_named_next(w)) {
    const char *cn = nt_str(nt, w, "name");
    int a = nt_ref(nt, w, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    if (!cn || nt_ref(nt, w, "receiver") < 0) continue;
    int v = -1;
    /* `o.name = v` (the attribute writer of the ivar) */
    if (an == 1 && strlen(cn) == ln && cn[ln - 1] == '=' && strncmp(cn, name + 1, ln - 1) == 0) v = av[0];
    /* `o.instance_variable_set(:@name, v)` */
    else if (an == 2 && is_ivar_set_name(cn) && nt_kind(nt, av[0]) == NK_SymbolNode &&
             nt_str(nt, av[0], "value") && sp_streq(nt_str(nt, av[0], "value"), name))
      v = av[1];
    if (v >= 0) changed |= share_lift_value(c, v);
  }
  /* a Struct member's: its constructor's argument, and a `[]=` that can
     reach it (struct_aset_receiver), as its writer's above */
  ClassInfo *ci = &c->classes[cid];
  int m = ci->is_struct && !ci->is_data ? comp_member_index(ci, name) : -1;
  if (m < 0) return changed;
  /* the calls of the three names that can write a member -- `new`, `[]`
     (is_struct_constructor) and `[]=` -- off the calls-by-name index, merged
     into node order; every call of the program was read for each member of
     each boxed Struct holder, every round. The rest of the body acts on no
     other name. */
  static const char *const member_writers[3] = { "new", "[]", "[]=" };
  int heads[3];
  for (int q = 0; q < 3; q++) heads[q] = an_calls_named_first(c, member_writers[q]);
  for (;;) {
    int q = -1;
    for (int k = 0; k < 3; k++) if (heads[k] >= 0 && (q < 0 || heads[k] < heads[q])) q = k;
    if (q < 0) break;
    int w = heads[q];
    heads[q] = an_calls_named_next(w);
    if (nt_kind(nt, w) != NK_CallNode) continue;
    const char *cn = nt_str(nt, w, "name");
    int r = nt_ref(nt, w, "receiver"), a = nt_ref(nt, w, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    if (!cn || r < 0) continue;
    if (is_struct_constructor(cn) && (nt_is_const_ref_kind(nt_kind(nt, r))) &&
        const_node_class_index(c, r) == cid) {
      if (an == 1 && nt_kind(nt, av[0]) == NK_KeywordHashNode) {
        int kn = 0; const int *ke = nt_arr(nt, av[0], "elements", &kn);
        for (int e = 0; e < kn; e++) {
          int key = nt_kind(nt, ke[e]) == NK_AssocNode ? nt_ref(nt, ke[e], "key") : -1;
          if (key >= 0 && nt_kind(nt, key) == NK_SymbolNode && sp_streq(nt_str(nt, key, "value"), name + 1))
            changed |= share_lift_value(c, nt_paren_single(nt, nt_ref(nt, ke[e], "value")));
        }
      }
      else if (m < an && nt_kind(nt, av[m]) != NK_SplatNode) changed |= share_lift_value(c, nt_paren_single(nt, av[m]));
      continue;
    }
    int one, how = struct_aset_receiver(c, w, &one), lo, hi, reach = how == 1 && one == cid;
    if (how == 2) {
      int nk = 0;
      const int *ks = poly_recv_classes(c, w, &nk);
      reach = !ks;
      for (int i = 0; ks && i < nk && !reach; i++) reach = ks[i] == cid;
    }
    if (reach && struct_aset_members(c, w, cid, &lo, &hi) && m >= lo && m < hi)
      changed |= share_lift_value(c, nt_paren_single(nt, av[1]));
  }
  return changed;
}

/* share_default_apply's global, constant or class variable container
   (holder kind `kind`, SHK_GVAR, SHK_CONST or SHK_CVAR, and name `name`):
   answers whether anything changed. */
static int share_static_container(Compiler *c, int kind, const char *name) {
  const NodeTable *nt = c->nt;
  NodeKind rk = kind == SHK_GVAR ? NK_GlobalVariableReadNode
              : kind == SHK_CVAR ? NK_ClassVariableReadNode : NK_ConstantReadNode;
  const char *grn = kind != SHK_GVAR ? name : comp_resolve_gvar(c, name[0] == '$' ? name + 1 : name);
  if (!grn) return 0;
  int changed = 0;
  if (kind == SHK_CVAR) {
    /* a class variable is every class's of the name, as the facts key it;
       a top-level one (CRuby raises RuntimeError on its access) is left to
       the seal's refusal */
    int any = 0, tl = c->toplevel_class;
    if (tl >= 0 && comp_cvar_index(&c->classes[tl], grn) >= 0) return 0;
    for (int k = 0; k < c->nclasses; k++) {
      ClassInfo *ci = &c->classes[k];
      int i = comp_cvar_index(ci, grn);
      if (i < 0 || (!ty_is_array(ci->cvar_types[i]) && !ty_is_hash(ci->cvar_types[i]))) continue;
      any = 1;
    }
    if (!any) return 0;
  }
  else {
    LocalVar *gv = kind == SHK_GVAR ? comp_gvar(c, grn) : comp_const(c, grn);
    if (!gv || (!ty_is_array(gv->type) && !ty_is_hash(gv->type))) return 0;
  }
  /* a global's `=` (VS_WRITE), a constant's and a class variable's `=`,
     `||=` and `&&=` (VS_STORE: the index keeps no VS_WRITE for them) */
  for (int e = comp_vsite_first(c, kind == SHK_GVAR ? VS_WRITE : VS_STORE, rk, grn, -1); e >= 0;
       e = comp_vsite_next(c, e))
    if (static_site_is(c, rk, e, grn))
      changed |= strbuf_container_source_walk(c, nt_ref(nt, comp_vsite_node(c, e), "value"), 1, SB_DEMAND);
  return changed | strbuf_static_store_walk(c, rk, grn, 1);
}
/* Collects into out[] the Array and Hash literals method value v can be:
   v itself, a `return`'s argument, the last statement of a list, the arms of
   an `if`, `unless` or `case`, and the body, rescues and else of a `begin`.
   Answers the new count, which counts what out[] (cap long) had no room for. */
typedef struct { const NodeTable *nt; int *out, n, cap; } RetLits;
static int share_ret_literals(const NodeTable *nt, int v, int *out, int n, int cap);
static int share_ret_lit_leaf(const VpLeaf *lf, void *ud) {
  RetLits *r = ud;
  if (lf->kind == VPK_NIL || lf->kind == VPK_GAVE_UP) return 0;
  const NodeTable *nt = r->nt;
  switch (nt_kind(nt, lf->node)) {
    case NK_ArrayNode: case NK_HashNode:
      if (r->n < r->cap) r->out[r->n] = lf->node;
      r->n++;
      return 0;
    /* a begin is a leaf of the walk: its body, its else and its rescues, in that order */
    case NK_BeginNode: {
      int v = lf->node;
      r->n = share_ret_literals(nt, nt_ref(nt, v, "statements"), r->out, r->n, r->cap);
      r->n = share_ret_literals(nt, nt_ref(nt, v, "else_clause"), r->out, r->n, r->cap);
      for (int rc = nt_ref(nt, v, "rescue_clause"); rc >= 0; rc = nt_ref(nt, rc, "subsequent"))
        r->n = share_ret_literals(nt, nt_ref(nt, rc, "statements"), r->out, r->n, r->cap);
      return 0;
    }
    default:
      return 0;
  }
}
static int share_ret_literals(const NodeTable *nt, int v, int *out, int n, int cap) {
  RetLits r = { nt, out, n, cap };
  for_each_value_position(nt, v, VP_FOLLOW_RETURN | VPS_IF | VPS_UNLESS | VPS_CASE | VPS_CASE_IN,
                          share_ret_lit_leaf, &r);
  return r.n;
}
/* The literals of typed Strings (`const char *` elements, which cannot hold
   the shared handle) method mi answers, as its last value or through a
   `return` (`return [@s] if ...`); none unless its value is a typed String
   Array or Hash. */
static int share_ret_typed_str_literals(Compiler *c, int mi, int *out, int cap) {
  TyKind t = c->scopes[mi].ret;
  if (!(ty_is_array(t) && ty_array_elem(t) == TY_STRING) && !(ty_is_hash(t) && ty_hash_val(t) == TY_STRING)) return 0;
  int n = share_ret_literals(c->nt, scope_body_value(c, mi), out, 0, cap);
  for (int u = comp_ret_first(c, mi); u >= 0; u = comp_ret_next(c, u))
    if (nt_kind(c->nt, u) == NK_ReturnNode && comp_scope_of(c, u) == &c->scopes[mi])
      n = share_ret_literals(c->nt, u, out, n, cap);
  return n;
}
static int share_ret_typed_str_literal(Compiler *c, int mi) {
  return share_ret_typed_str_literals(c, mi, NULL, 0) > 0;
}
/* The Strings of each such literal are demanded as handles: the walk of a
   method's value follows an `if`'s arms, and this reaches the literals under
   a `case` and a `begin` as well. Answers whether anything changed. */
static int share_ret_demand_literals(Compiler *c, int mi) {
  int changed = 0, n = share_ret_typed_str_literals(c, mi, NULL, 0);
  if (n <= 0) return 0;
  int *lits = sp_xmalloc(sizeof(int) * (size_t)n);
  share_ret_typed_str_literals(c, mi, lits, n);
  for (int k = 0; k < n; k++) changed |= strbuf_container_source_walk(c, lits[k], 1, SB_DEMAND);
  free(lits);
  return changed;
}
/* --share-strings: method mi answers a box whose class the rule shares:
   each String it answers (its last value, a `begin` body's arms, each
   `return`'s) is boxed as its handle, as a boxed local's stores are
   (share_lift_value), so a `<<` through the box its caller keeps appends
   to the String every name holds. */
static int share_lift_poly_returns(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  int last = scope_body_last(c, mi), changed = 0;
  /* a body with its own rescue is a begin, whose arms answer */
  if (last < 0 && m->body >= 0 && nt_kind(nt, m->body) == NK_BeginNode) last = m->body;
  if (last >= 0) changed |= share_lift_value(c, nt_paren_single(nt, last));
  for (int u = comp_ret_first(c, mi); u >= 0; u = comp_ret_next(c, u)) {
    if (nt_kind(nt, u) != NK_ReturnNode || comp_scope_of(c, u) != m) continue;
    int rn; const int *rv = nt_call_args(nt, u, &rn);
    if (rn == 1 && nt_paren_single(nt, rv[0]) >= 0) changed |= share_lift_value(c, nt_paren_single(nt, rv[0]));
  }
  return changed;
}
/* --share-strings: method mi answers Arrays whose elements the rule
   shares: each String a `return a, b` gathers into its new Array is boxed
   as its handle, as an element a literal stores is. */
static int share_lift_multi_returns(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  for (int u = comp_ret_first(c, mi); u >= 0; u = comp_ret_next(c, u)) {
    if (nt_kind(nt, u) != NK_ReturnNode || comp_scope_of(c, u) != &c->scopes[mi]) continue;
    int rn; const int *rv = nt_call_args(nt, u, &rn);
    /* a value in parentheses is their last statement's, which the Array
       holds; `()` and a jump hold nothing to lift */
    for (int i = 0, v; rn > 1 && i < rn; i++)
      if (nt_kind(nt, rv[i]) != NK_SplatNode && vp_one(nt, rv[i], VPS_NONE | VP_PARENS_ONLY, &v) == VP1_NODE)
        changed |= share_lift_value(c, v);
  }
  return changed;
}
/* an instance method a pattern calls to read an object's parts */
static int share_pattern_method(const Scope *m) {
  return m->class_id >= 0 && m->name && (sp_streq(m->name, "deconstruct") || sp_streq(m->name, "deconstruct_keys"));
}
/* A literal argument a user method's parameters name the elements of: the
   argument itself, the operand of `*`, or that of a `**` among keyword
   arguments. Its stores carry the handles where the rule shares them. */
static int share_demand_literal_arg(Compiler *c, int a) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, a);
  if (k == NK_KeywordHashNode) {
    int changed = 0, en = 0;
    const int *el = nt_arr(nt, a, "elements", &en);
    for (int e = 0; e < en; e++)
      if (nt_kind(nt, el[e]) == NK_AssocSplatNode)
        changed |= share_demand_literal_arg(c, nt_ref(nt, el[e], "value"));
    return changed;
  }
  if (k == NK_SplatNode) a = nt_ref(nt, a, "expression");
  a = nt_paren_single(c->nt, a);
  if (a < 0 || (nt_kind(nt, a) != NK_ArrayNode && nt_kind(nt, a) != NK_HashNode))
    return 0;
  return strbuf_container_source_walk(c, a, 0, SB_DEMAND);
}
/* The methods that read their rest parameter: a read of it, or a zsuper,
   which hands it on (per scope, 1 or 0). */
static unsigned char *rest_param_reads(Compiler *c) {
  const NodeTable *nt = c->nt;
  unsigned char *r = sp_xcalloc((size_t)(c->nscopes > 0 ? c->nscopes : 1), 1);
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, n) {
    Scope *s = comp_scope_of(c, n);
    const char *ln = nt_str(nt, n, "name");
    if (comp_scope_rest_param_is(s, ln)) r[s - c->scopes] = 1;
  }
  NT_FOREACH_KIND(nt, NK_ForwardingSuperNode, n) {
    Scope *s = comp_scope_of(c, n);
    if (s) r[s - c->scopes] = 1;
  }
  return r;
}
/* A user method's rest parameter holds its callers' arguments as its
   elements: where the method reads them, each argument the call's layout
   leaves to the rest (`def first(*items)`, `first(self.text)`) is stored as
   its handle, as a literal's element is. A splat's elements are the
   literal's (share_demand_literal_arg) or the run time's. */
static int share_demand_rest_args(Compiler *c, int mi, const int *argv, int argc, const unsigned char *rest_read) {
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  if (m->rest_idx < 0 || !m->pnames[m->rest_idx] || !rest_read[mi]) return 0;
  LocalVar *rv = scope_local(m, m->pnames[m->rest_idx]);
  if (!rv) return 0;
  int kwh = nt_argv_kwh(nt, argv, argc);
  int pos_argc = kwh >= 0 ? argc - 1 : argc;
  int plain_argc = pos_argc;
  for (int k = 0; k < pos_argc; k++) {
    if (nt_kind(nt, argv[k]) == NK_ForwardingArgumentsNode) return 0;
    if (nt_kind(nt, argv[k]) == NK_SplatNode && k < plain_argc) plain_argc = k;
  }
  if (plain_argc == 0) return 0;
  ArgLayout L;
  arg_layout(c, m, argv, pos_argc, kwh, 0, &L);
  int changed = 0;
  /* Demand the plain prefix; the splat and its tail keep their fallback.
     A gather binds its fixed leading parameters from that prefix, even
     though their layout entries are ARG_GATHERED rather than ARG_NODE.
     Its posts can take prefix sources too: ask which can reach the rest. */
  for (int k = 0; k < plain_argc; k++) {
    int bound = 0;
    if (L.gather) bound = !gather_reaches(c, m, argv, L.pos_argc, L.gather_kwh, k, m->rest_idx);
    else for (int j = 0; j < L.n && !bound; j++) bound = L.from[j] == ARG_NODE && L.arg[j] == k;
    if (!bound) changed |= strbuf_store_leaf(c, argv[k], 0, SB_DEMAND);
  }
  arg_layout_free(&L);
  return changed;
}
/* An element read can itself be the container whose String elements are
   shared: [[s]][0][0] must demand s at the inner store. The existing
   container-source walk carries the extra element depth back to it.
   A temporary map's elements likewise come from its block's tail. */
static int share_demand_nested_read(Compiler *c, int call, int recv) {
  if (nt_ref(c->nt, call, "block") >= 0 ||
      (!container_elem_read_p(c->nt, recv) && strbuf_map_block_tail(c, recv) < 0)) return 0;
  TyKind rt = comp_ntype(c, recv);
  if (rt == TY_POLY && container_elem_read_p(c->nt, call))
    return strbuf_container_source_walk(c, recv, 0, SB_DEMAND_NAMED);
  if (!ty_is_array(rt) && !ty_is_hash(rt)) return 0;
  int sh = bop_share_named(ty_is_array(rt) ? BOP_ANY_ARRAY : BOP_ANY_HASH,
                           nt_str(c->nt, call, "name"));
  if (sh != BSH_ELEM && sh != BSH_FETCH && sh != BSH_ELEM_N) return 0;
  return strbuf_container_source_walk(c, recv, 0, SB_DEMAND_NAMED);
}
/* A String Array ivar the rule boxes (its elements shared) is boxed in the
   whole family, as strbuf_promote_ivar promotes a String slot: an
   ancestor's methods reach the slot through their own struct, so it is
   boxed from the topmost ancestor holding it as a String Array through
   every descendant's copy, a passive one with no holder of its own
   included (an abstract class between them). A copy an --rbs seed pins
   to Array[String] is boxed too: the seed gives the Ruby type, not the
   C form. So is a Hash an --rbs seed pins to Hash[String, String]
   (`hash`: the family's slots are that Hash, boxed as the poly Hash). */
/* Set once the rule has widened a holder's type to the poly container
   (here and in one_reflect_widen): the stores written from such a holder
   join their slots again (an_phase_storage), as the locals do. */
static int g_share_widened_holder;
static int share_box_ivar_family(Compiler *c, int cid, const char *nm, int hash) {
  TyKind typed = hash ? TY_STR_STR_HASH : TY_STR_ARRAY, boxed = hash ? TY_STR_POLY_HASH : TY_POLY_ARRAY;
  int top = cid;
  for (int p = c->classes[cid].parent; p >= 0; p = c->classes[p].parent) {
    int pi = comp_ivar_index(&c->classes[p], nm);
    if (pi < 0 || (c->classes[p].ivar_types[pi] != typed && c->classes[p].ivar_types[pi] != boxed)) break;
    top = p;
  }
  int nk = 0, changed = 0;
  const int *ks = comp_descendants(c, top, &nk);
  for (int k = -1; k < nk; k++) {
    ClassInfo *kc = &c->classes[k < 0 ? top : ks[k]];
    int ki = comp_ivar_index(kc, nm);
    if (ki < 0 || kc->ivar_types[ki] != typed) continue;
    ivar_set_type(kc, ki, boxed);
    if (!hash) { kc->ivar_elems_shared[ki] |= ELEMS_POLY; comp_touch_class(kc->idx); }
    changed = g_share_widened_holder = 1;
  }
  return changed;
}
/* The names a program reaches by a name it computes or a block that rebinds
   self: an instance variable, a class variable or a
   constant named to instance_variable_get and its kin, or used inside an
   instance_eval, instance_exec, class_eval or module_eval block. A holder so
   reached has uses no read node stands for, so its class keeps the poly
   form. `all`: some name is not a literal, so every holder is reached. */
typedef struct { const char **n; int cnt, cap, all, locals; } StrhReflect;
static void strh_reflect_add(StrhReflect *r, const char *nm) {
  if (!nm) { r->all = 1; return; }
  SP_VEC_ENSURE(r->n, r->cap, r->cnt + 1, 16);
  r->n[r->cnt++] = nm;
}
/* the name a literal Symbol or String argument spells, or NULL */
static const char *strh_lit_name(const NodeTable *nt, int a) {
  if (a < 0) return NULL;
  NodeKind k = nt_kind(nt, a);
  if (k == NK_SymbolNode) return nt_str(nt, a, "value") ? nt_str(nt, a, "value") : nt_str(nt, a, "unescaped");
  if (k == NK_StringNode) return nt_str(nt, a, "content");
  return NULL;
}
/* every variable read, written or targeted in the subtree of node n */
static void strh_reflect_vars(const NodeTable *nt, int n, StrhReflect *r, int depth) {
  if (n < 0 || depth > 200) return;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_ivar_kind(k) || nt_is_cvar_kind(k)) {
    const char *nm = nt_str(nt, n, "name");
    if (nm) strh_reflect_add(r, nm);
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) strh_reflect_vars(nt, _ch, r, depth + 1); }
}
static void strh_reflect_scan(Compiler *c, StrhReflect *r) {
  const NodeTable *nt = c->nt;
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0; n = comp_kind_next(c, n)) {
    const char *nm = nt_str(nt, n, "name");
    if (!nm) continue;
    int ca = nt_ref(nt, n, "arguments"), argc = 0, blk = nt_ref(nt, n, "block");
    const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &argc) : NULL;
    int first = 0;
    if (is_send_family(nm)) {
      /* `send(:instance_variable_get, :@l)`: the name asked is the second */
      const char *m = call_sent_name(nt, n, &first);
      if (!m) { strh_reflect_add(r, NULL); continue; }
      nm = m;
    }
    if (is_reflective_access(nm)) {
      /* (a constant named by a path, `H::L` or `::L`, is no name this reads:
         every constant is reached) */
      const char *rn = argc > first ? strh_lit_name(nt, av[first]) : NULL;
      strh_reflect_add(r, rn && strstr(rn, "::") ? NULL : rn);
    }
    else if (is_reflective_listing(nm))
      strh_reflect_add(r, NULL);
    else if (is_local_reflection(nm)) {
      strh_reflect_add(r, NULL);
      r->locals = 1;
    }
    else if (is_eval_exec_family(nm)) {
      if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && !first) strh_reflect_vars(nt, blk, r, 0);
      else strh_reflect_add(r, NULL);
    }
  }
}
/* One-String mode: a container a reflective call reaches by its name
   (const_get, instance_variable_get, a send of either, a listing, eval)
   takes values no inference sees stored, so a String Array held there
   keeps the general form, as it did under the two representations (`Object.const_get("H::L") << 64`). Only a name the
   program spells is taken: a name it computes reaches every holder, and
   widening them all left each String Array of a program with a dynamic
   send boxed, where the bytes build kept them typed. Answers whether a
   type changed. */
static int one_reflect_named(const StrhReflect *r, const char *nm) {
  if (nm && nm[0] == ':' && nm[1] == ':') nm += 2;
  for (int i = 0; i < r->cnt; i++) if (sp_streq(r->n[i], nm)) return 1;
  return 0;
}
static int one_reflect_widen(Compiler *c) {
  StrhReflect rf; memset(&rf, 0, sizeof rf);
  strh_reflect_scan(c, &rf);
  int changed = 0;
  if (rf.cnt > 0) {
    for (int k = 0; k < c->nclasses; k++) {
      ClassInfo *kc = &c->classes[k];
      for (int i = 0; i < kc->nivars; i++)
        if (kc->ivar_types[i] == TY_STR_ARRAY && one_reflect_named(&rf, kc->ivars[i])) {
          ivar_set_type(kc, i, TY_POLY_ARRAY); changed = 1;
        }
      for (int i = 0; i < kc->ncvars; i++)
        if (kc->cvar_types[i] == TY_STR_ARRAY && one_reflect_named(&rf, kc->cvars[i])) {
          cvar_set_type(kc, i, TY_POLY_ARRAY); changed = 1;
        }
    }
    for (int i = 0; i < c->nconsts; i++)
      if (c->consts[i].type == TY_STR_ARRAY && !c->consts[i].rbs_seeded && one_reflect_named(&rf, c->consts[i].name)) {
        lv_set_type(&c->consts[i], TY_POLY_ARRAY); changed = 1;
      }
  }
  free(rf.n);
  if (changed) g_share_widened_holder = 1;
  return changed;
}
/* The places a String can be held, as the rule below asks them: every local
   and parameter, every instance variable of every class, each name of a
   class variable, every global and constant, and every method's value,
   whose type can hold a String (sh_may_hold). Under the one representation
   every String is shared, so each of them is one the rule shares. */
static ShareHolder *slot_holders(Compiler *c, int *out_n) {
  int cap = 64, n = 0;
  ShareHolder *hs = sp_xmalloc(sizeof *hs * (size_t)cap);
#define SLOT_PUSH(k, s_, l_, cid_, nm_) do { \
    if (n == cap) { cap *= 2; hs = sp_xrealloc(hs, sizeof *hs * (size_t)cap); \
 } \
    hs[n].kind = (unsigned char)(k); hs[n].scope = (s_); hs[n].local = (l_); \
    hs[n].cid = (cid_); hs[n].name = (nm_); n++; } while (0)
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    for (int i = 0; i < sc->nlocals; i++) {
      /* (the loop variable of a define_method an `each` over literals
         unrolls is no slot: collect_dm_each_unroll) */
      if (sc->dm_subst_name && sc->locals[i].name && sp_streq(sc->locals[i].name, sc->dm_subst_name)) continue;
      if (sh_may_hold(c, sc->locals[i].type)) SLOT_PUSH(SHK_LOCAL, s, i, -1, NULL);
    }
  }
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->nivars; i++)
      if (sh_may_hold(c, ci->ivar_types[i])) SLOT_PUSH(SHK_IVAR, -1, -1, k, ci->ivars[i]);
  }
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->ncvars; i++) {
      int seen = 0;
      for (int q = 0; q < n && !seen; q++) seen = hs[q].kind == SHK_CVAR && sp_streq(hs[q].name, ci->cvars[i]);
      if (!seen && sh_may_hold(c, ci->cvar_types[i])) SLOT_PUSH(SHK_CVAR, -1, -1, -1, ci->cvars[i]);
    }
  }
  for (int i = 0; i < c->ngvars; i++)
    if (sh_may_hold(c, c->gvars[i].type)) SLOT_PUSH(SHK_GVAR, -1, -1, -1, c->gvars[i].name);
  for (int i = 0; i < c->nconsts; i++)
    if (sh_may_hold(c, c->consts[i].type)) SLOT_PUSH(SHK_CONST, -1, -1, -1, c->consts[i].name);
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].def_node >= 0 && sh_may_hold(c, c->scopes[s].ret)) SLOT_PUSH(SHK_RET, s, -1, -1, NULL);
#undef SLOT_PUSH
  *out_n = n;
  return hs;
}

static int share_default_apply(Compiler *c) {
  share_rule_begin(c);
  int changed = one_reflect_widen(c), any = 0;
  sb_share_begin(&changed, &any);   /* (the walks below share their records; sb_share_end folds `any` back) */
  int nh = 0;
  ShareHolder *slots = slot_holders(c, &nh);
  for (int h = 0; h < nh; h++) {
    const ShareHolder *sh = &slots[h];
    if (sh->kind == SHK_LOCAL) {
      Scope *s = &c->scopes[sh->scope];
      LocalVar *lv = &s->locals[sh->local];
      if (ty_is_array(lv->type) || ty_is_hash(lv->type)) {
        changed |= strbuf_demand_container_stores(c, lv->name, s);
        continue;
      }
      /* a box holds the handle: each String written into it is boxed as
         its handle, as an ivar's are (share_lift_poly_ivar_stores) */
      if (lv->type == TY_POLY) changed |= share_lift_poly_local_stores(c, sh->scope, lv->name);
      /* (a String local, parameter or block parameter holds the handle
         already: slot_take_string_handle) */
    }
    else if (sh->kind == SHK_IVAR) {
      int iv = comp_ivar_index(&c->classes[sh->cid], sh->name);
      if (iv < 0) continue;
      TyKind it = c->classes[sh->cid].ivar_types[iv];
      if (ty_is_array(it) || ty_is_hash(it)) {
        changed |= strbuf_ivar_source_walk(c, sh->cid, sh->name, 0, SB_DEMAND);
        /* a poly Array holds its Strings as handles, as a local's does: a
           String Array written into it is wrapped element by element */
        ClassInfo *ci = &c->classes[sh->cid];
        if (it == TY_POLY_ARRAY && !(ci->ivar_elems_shared[iv] & ELEMS_POLY)) {
          { ci->ivar_elems_shared[iv] |= ELEMS_POLY; comp_touch_class(ci->idx); }
          changed = 1;
          changed |= share_box_ivar_family(c, sh->cid, sh->name, 0);
        }
        continue;
      }
      changed |= strbuf_promote_ivar(c, sh->cid, sh->name);
      if (it == TY_POLY) changed |= share_lift_poly_ivar_stores(c, sh->cid, sh->name);
    }
    /* a class variable, in each class with one of the name, as an ivar does */
    else if (sh->kind == SHK_CVAR) {
      for (int k = 0; k < c->nclasses; k++) {
        ClassInfo *ci = &c->classes[k];
        int i = sh->name ? comp_cvar_index(ci, sh->name) : -1;
        /* a box holds the handle: its Strings are stored as the handle */
        if (i >= 0 && ci->cvar_types[i] == TY_POLY) { changed |= share_lift_poly_static_stores(c, SHK_CVAR, sh->name); continue; }
        if (i < 0 || (!ty_is_string(ci->cvar_types[i]))) continue;
        if (repr_of_cvar(c, k, i).share) continue;
        cvar_set_type(ci, i, TY_STRBUF);
        ci->cvar_str_shared[i] = 1;
        changed = 1;
      }
      /* the facts key a class variable by name: a String one class holds
         and a container another holds of the same name are one holder, so
         the container's elements are converted here too */
      changed |= share_static_container(c, SHK_CVAR, sh->name);
    }
    /* a global's or a constant's Array or Hash whose elements the rule
       shares holds them as handles, as a local's does: a String Array
       settles in its poly form, and what its writes and stores give it is
       demanded into the handle */
    else if ((sh->kind == SHK_GVAR || sh->kind == SHK_CONST || sh->kind == SHK_CVAR) && share_static_container(c, sh->kind, sh->name)) {
      changed = 1;
    }
    /* a method's value whose elements the rule shares, when they would be
       copies otherwise: a typed String Array or Hash literal it answers
       (`def pair = [@a, @b]`, `t = o.pair[0]`), which the seal refuses
       (repr_share_seal), and a deconstruct's, whose parts a pattern binds
       (its boxes hold what each element boxes as). The containers it
       answers hold the handles, as a local's do. */
    /* An empty Hash factory return can follow its construction context into
       the boxed-value variant. Other return producer shapes keep their
       existing inferred layout and downstream sharing behavior. */
    else if (sh->kind == SHK_RET &&
             (share_ret_typed_str_literal(c, sh->scope) || share_pattern_method(&c->scopes[sh->scope])))
      changed |= strbuf_method_ret_source_walk(c, sh->scope, -1, 0, SB_DEMAND) | share_ret_demand_literals(c, sh->scope);
    /* a method answering a box the rule shares: the Strings it answers are
       boxed as handles (share_lift_poly_returns) */
    else if (sh->kind == SHK_RET && c->scopes[sh->scope].ret == TY_POLY)
      changed |= share_lift_poly_returns(c, sh->scope);
    /* and one whose Arrays' elements it shares: what a multiple return
       gathers (share_lift_multi_returns) */
    else if (sh->kind == SHK_RET)
      changed |= share_lift_multi_returns(c, sh->scope);
    /* a global or a constant holds the handle the way a top-level ivar's C
       global does */
    else if ((sh->kind == SHK_GVAR || sh->kind == SHK_CONST)) {
      LocalVar *gv = sh->kind == SHK_CONST ? comp_const(c, sh->name)
                                           : comp_gvar(c, sh->name[0] == '$' ? sh->name + 1 : sh->name);
      /* a box holds the handle: its Strings are stored as the handle */
      if (gv && gv->type == TY_POLY) { changed |= share_lift_poly_static_stores(c, sh->kind, sh->name); continue; }
      if (!gv || (!ty_is_string(gv->type))) continue;
      if (repr_of_slot(c, gv).share) continue;
      lv_set_type(gv, TY_STRBUF);
      { gv->str_shared = 1; comp_touch_scope(gv->owner); }
      changed = 1;
    }
  }
  free(slots);
  /* A retained literal can be nested in a box instead of named by a
     holder. Its recorded stores demand the same handles as a holder's
     stores; inference then selects the existing boxed-element form.
     Apply the holder decisions first, so their handles are visible to
     the store walk even while a block parameter still infers as String. */
  /* The block values a call stores (map's: its block's last value and
     each `next`'s) into a container: a String one is boxed as its handle,
     as a boxed local's stores are (share_lift_value). */
  NT_FOREACH_KIND(c->nt, NK_CallNode, n) {
    if (!share_call_stores_block(c, n) || !comp_scope_of(c, n)->reachable) continue;
    int body = nt_ref(c->nt, nt_ref(c->nt, n, "block"), "body"), bn = 0;
    const int *bb = body >= 0 && nt_kind(c->nt, body) == NK_StatementsNode ? nt_arr(c->nt, body, "body", &bn) : NULL;
    if (bn == 0) continue;
    changed |= share_lift_value(c, nt_paren_single(c->nt, bb[bn - 1]));
    changed |= share_lift_jumps(c, body, NK_NextNode);
  }
  /* The argument an Array.new fill stores is stored as its handle: what it
     is built of is demanded into the handle. */
  NT_FOREACH_KIND(c->nt, NK_CallNode, n) {
    int recv = nt_ref(c->nt, n, "receiver"), args = nt_ref(c->nt, n, "arguments"), argc = 0;
    const int *argv = args >= 0 ? nt_arr(c->nt, args, "arguments", &argc) : NULL;
    if (recv < 0 || argc < 2 || nt_kind(c->nt, argv[1]) == NK_SplatNode ||
        (!nt_is_const_ref_kind(nt_kind(c->nt, recv))) ||
        !is_array_new(key_name(c, recv), key_name(c, n)) || !comp_scope_of(c, n)->reachable)
      continue;
    changed |= strbuf_container_source_walk(c, n, 0, SB_DEMAND);
    infer_type(c, n);
  }
  /* a container literal no holder names, iterated in place by a block
     (`[+"a"].each { |x| x << y }`), whose elements the rule shares: its
     stores are the handles the block's parameters bind. An indexed
     literal hands on those same elements without a block: only the share
     row's element-reading answers extend this to calls without blocks,
     the iterators that answer one of the elements (`[a, b].max`) among
     them. That arm follows named elements of an unanchored literal: a fresh
     element has no earlier owner, and a retained container has its own
     store demand above.
     A pattern's subject carries the same handles into its bound locals. */
  static const NodeKind kinds[] = { NK_CallNode, NK_CaseMatchNode, NK_MatchRequiredNode, NK_MatchPredicateNode };
  for (size_t k = 0; k < sizeof kinds / sizeof *kinds; k++)
  NT_FOREACH_KIND(c->nt, kinds[k], n) {
    int r, blk = -1;
    if (kinds[k] == NK_CallNode) {
      blk = nt_ref(c->nt, n, "block");
      r = nt_ref(c->nt, n, "receiver");
    }
    else r = nt_ref(c->nt, n, kinds[k] == NK_CaseMatchNode ? "predicate" : "value");
    if (r < 0) continue;
    r = nt_paren_single(c->nt, r);
    if (kinds[k] == NK_CallNode) changed |= share_demand_nested_read(c, n, r);
    if (r < 0 || (nt_kind(c->nt, r) != NK_ArrayNode && nt_kind(c->nt, r) != NK_HashNode)) continue;
    /* (a blockless builtin that reads an element of the literal: the
       literal can be reached again, and its element is no store) */
    if (kinds[k] == NK_CallNode && (blk < 0 || nt_kind(c->nt, blk) != NK_BlockNode)) continue;
    changed |= strbuf_container_source_walk(c, r, 0, SB_DEMAND);
  }
  /* The same holds when a literal is passed to a user method, whole or
     spread with `*` or `**`, and for each argument a rest parameter
     gathers: the callee's parameters name those elements again. A literal
     handed to a builtin (`p [a, b]`), a proc or a block's value is left as
     before. The methods the call enters are the plan's (cplan_entries: a
     builtin `new`'s initialize), as the facts read them, and where it
     cannot list them each method of the names it bounds them by. */
  unsigned char *rest_read = rest_param_reads(c);
  NT_FOREACH_KIND(c->nt, NK_CallNode, n) {
    int an; const int *av = nt_call_args(c->nt, n, &an);
    if (an == 0) continue;
    int mis[CPT_MAX], cnt = cplan_entries(c, n, mis, CPT_MAX), any = cnt > 0;
    for (int t = 0; t < cnt; t++) changed |= share_demand_rest_args(c, mis[t], av, an, rest_read);
    const char *bn[2];
    int nb = cnt < 0 ? cplan_entries_bound_names(c, n, bn) : 0;
    for (int j = 0; j < nb; j++)
      for (int m = an_scopes_named_first(c, bn[j]); m >= 1; m = an_scopes_named_next(c, bn[j], m))
        if (c->scopes[m].def_node >= 0) { any = 1; changed |= share_demand_rest_args(c, m, av, an, rest_read); }
    for (int i = 0; any && i < an; i++) changed |= share_demand_literal_arg(c, av[i]);
  }
  free(rest_read);
  sb_share_end();
  return changed;
}

/* Does the block of `itn` over `recv` bind the VALUE of a Hash local or a
   Hash literal? It does for
   `h.each_value { |v| }`, `h.each { |k, v| }` / `each_pair`, and an element
   iterator over `h.values`. Answers the Hash's read in *hrecv and the
   value's parameter position in *vi. */

static int dyn_param_appended(Compiler *c, int mi, int j);
/* An element read handed to a parameter that is appended to (`m(h[:a])`,
   `m(a[0][1])`, `m(@a[0])`): the container's Strings have to become handles
   together, or the read stays a copy and the callee appends to it instead of
   the stored String. The same demand the container-store rules make when a
   shared String is put IN; here the evidence is what is done to what comes
   OUT. Answers -1 when `an` is no element read of a container, else whether
   it changed anything.

   The walk can come back to the same read: a container that stores an
   element of itself (`@m[to] = @m[from]`) has that read among its stores,
   and demanding a poly store starts a fresh demand of it, depth and all.
   That recursed until the stack ran out. A read whose walk is already under
   way answers 0 -- the walk on the stack covers it. */
static int *sb_elem_active, sb_elem_nactive, sb_elem_cap;
static int strbuf_demand_elem_arg(Compiler *c, int an) {
  const NodeTable *nt = c->nt;
  if (an < 0 || nt_kind(nt, an) != NK_CallNode || !container_elem_read_p(nt, an)) return -1;
  int rr = nt_ref(nt, an, "receiver");
  if (rr < 0) return -1;
  /* a container a variable holds, at the bottom of any element reads: an
     Array a call answers (`a.map { .. }[0]`) is a fresh one nothing else
     names, and demanding its sources only widened what they flow into */
  { int base = rr;
    for (int k = 0; k < 16 && nt_kind(nt, base) == NK_CallNode && container_elem_read_p(nt, base); k++)
      base = nt_ref(nt, base, "receiver");
    if (base < 0 || (nt_kind(nt, base) != NK_LocalVariableReadNode &&
                     nt_kind(nt, base) != NK_InstanceVariableReadNode)) return -1; }
  TyKind rt = infer_type(c, rr);
  const char *cn = NULL;
  Scope *cs = NULL;
  if (ty_is_array(rt) || ty_is_hash(rt)) {
    if (nt_kind(nt, rr) == NK_LocalVariableReadNode) {
      cn = nt_str(nt, rr, "name");
      cs = cn ? comp_scope_of(c, rr) : NULL;
      if (!cn || !cs) return 0;
    }
  }
  else if (!container_elem_read_p(nt, rr)) return -1;
  for (int k = 0; k < sb_elem_nactive; k++)
    if (sb_elem_active[k] == an) return 0;
  if (sb_elem_nactive == sb_elem_cap) {
    int ncap = sb_elem_cap ? sb_elem_cap * 2 : 16;
    int *na = realloc(sb_elem_active, (size_t)ncap * sizeof(int));
    if (!na) return 0;
    sb_elem_active = na; sb_elem_cap = ncap;
  }
  sb_elem_active[sb_elem_nactive++] = an;
  int r;
  if (cn) r = strbuf_demand_container_stores(c, cn, cs);
  /* an element of an ivar's container, of another element, of a method's
     result: the stores that reach it, as for a mutator through one */
  else r = strbuf_container_source_walk(c, rr, 0, SB_DEMAND);
  sb_elem_nactive--;
  return r;
}
/* A String builtin answering a new Array of new Strings nothing else holds
   (`s.split(",")`, `s.scan(re)`, `s.lines`, `s.chars`), or Dir's listing
   of a directory (`Dir.entries(d)`, `Dir.children(d)`, `Dir.glob(p)`), or
   such an Array sorted (`Dir.children(d).sort`): a new Array of the same
   Strings, whose first Array nothing reads again. */
static int sb_fresh_string_array_call(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  n = nt_paren_single(nt, n);
  if (n < 0 || nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "block") >= 0) return 0;
  const char *mn = nt_str(nt, n, "name");
  int r = nt_ref(nt, n, "receiver");
  if (!mn || r < 0) return 0;
  if (sp_streq(mn, "sort") && nt_ref(nt, n, "arguments") < 0 && !an_user_defines_method(c, mn))
    return infer_type(c, n) == TY_STR_ARRAY && sb_fresh_string_array_call(c, r);
  if (nt_kind(nt, r) == NK_ConstantReadNode && sp_streq(nt_str(nt, r, "name"), "Dir") &&
      comp_core_class(c, CORE_DIR) < 0 &&
      (sp_streq(mn, "entries") || sp_streq(mn, "children") || sp_streq(mn, "glob")))
    return infer_type(c, n) == TY_STR_ARRAY;
  if (!sp_streq(mn, "split") && !sp_streq(mn, "scan") && !sp_streq(mn, "lines") && !sp_streq(mn, "chars"))
    return 0;
  TyKind rt = infer_type(c, r);
  return (ty_is_string(rt)) && infer_type(c, n) == TY_STR_ARRAY;
}
/* Does the subtree at n hold a node that leaves a block iteration early
   (next, redo, retry) or writes local `pn`? */
static int sb_block_body_blocks_rewrite(const NodeTable *nt, int n, const char *pn) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_NextNode || k == NK_RedoNode || k == NK_RetryNode) return 1;
  if ((nt_is_lvar_write_kind(k)) && sp_streq(nt_str(nt, n, "name"), pn)) return 1;
  const SpNode *nd = &nt->nodes[n];
  for (int i = 0, _nr = nt_num_refs(nt, n); i < _nr; i++)
    if (sb_block_body_blocks_rewrite(nt, nt_ref_at(nt, n, i), pn)) return 1;
  for (int i = 0; i < nd->na; i++)
    for (int j = 0; j < nd->a[i].n; j++)
      if (sb_block_body_blocks_rewrite(nt, nd->a[i].ids[j], pn)) return 1;
  return 0;
}
/* `s.scan(re).each { |x| x.gsub!(...) }.join`: each answers the fresh Array
   it walked, and its answer is read, so the in-place mutation of each
   element must be seen there -- but a String Array's element binds the
   parameter as a copy. Nothing else holds that Array or its Strings, so
   storing the parameter's final value back over its element is the same
   program: the block becomes `{ |x| ...; x }` under map!, which answers the
   Array too. Only a block that runs to its end every time (no next, redo or
   retry) and never rebinds the parameter; a break answers the break value
   either way and leaves the Array unread. */
int desugar_fresh_array_each_writeback(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  for (int w = comp_kind_first(c, NK_CallNode); w >= 0 && w < n0; w = comp_kind_next(c, w)) {
    if (nt_kind(nt, w) != NK_CallNode || !sp_streq(nt_str(nt, w, "name"), "each")) continue;
    int blk = nt_ref(nt, w, "block"), recv = nt_ref(nt, w, "receiver");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, w, "arguments") >= 0) continue;
    if (comp_value_dropped(c, w) || !sb_fresh_string_array_call(c, recv)) continue;
    int bp = nt_ref(nt, blk, "parameters");
    if (bp < 0 || nt_kind(nt, bp) != NK_BlockParametersNode) continue;
    int pn = nt_ref(nt, bp, "parameters");
    if (pn < 0) continue;
    int nreq = 0, nopt = 0, npost = 0, nkw = 0;
    const int *req = nt_arr(nt, pn, "requireds", &nreq);
    nt_arr(nt, pn, "optionals", &nopt); nt_arr(nt, pn, "posts", &npost); nt_arr(nt, pn, "keywords", &nkw);
    if (nreq != 1 || nopt || npost || nkw || nt_ref(nt, pn, "rest") >= 0 ||
        nt_ref(nt, pn, "keyword_rest") >= 0 || nt_ref(nt, pn, "block") >= 0 ||
        nt_kind(nt, req[0]) != NK_RequiredParameterNode) continue;
    const char *pname = nt_str(nt, req[0], "name");
    Scope *bs = comp_scope_of(c, blk);
    int body = nt_ref(nt, blk, "body");
    if (!pname || !bs || body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
    if (strbuf_mut_kind(c, pname, bs) != 1 || sb_block_body_blocks_rewrite(nt, body, pname)) continue;
    int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
    int base = nt->count;
    int rd = nt_new_node(nt, "LocalVariableReadNode");
    if (rd < 0) continue;
    nt_node_set_str(nt, rd, "name", pname);
    nt_node_set_int(nt, rd, "depth", 0);
    int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
    memcpy(nb, bb, sizeof(int) * (size_t)bn);
    nb[bn] = rd;
    int st = nt_new_node(nt, "StatementsNode");
    if (st < 0) { free(nb); continue; }
    nt_node_set_arr(nt, st, "body", nb, bn + 1);
    free(nb);
    nt_node_set_ref(nt, blk, "body", st);
    nt_set_str(nt, w, "name", "map!");
    comp_stamp_scope_from(c, base, blk);
    changed = 1;
  }
  return changed;
}
/* Defined in analyze_pass.c. */
/* map!/collect! over an Array nothing else holds (a literal, or the fresh
   result of split, scan, map, ...) whose block answers another kind than the
   Array's elements: the loop stored each value back into the typed receiver
   (`sp_StrArray_set(a, i, <an Integer>)`) and the C did not build. No one can
   see the receiver change, so map, which builds an Array of the block's kind,
   is the same program. A local receiver widens instead
   (widen_arrays_from_map_bang). */
int desugar_fresh_array_map_bang(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  for (int w = comp_kind_first(c, NK_CallNode); w >= 0; w = comp_kind_next(c, w)) {
    if (nt_kind(nt, w) != NK_CallNode) continue;
    const char *nm = nt_str(nt, w, "name");
    if (!nm || (!sp_streq(nm, "map!") && !sp_streq(nm, "collect!"))) continue;
    int blk = nt_ref(nt, w, "block"), recv = nt_ref(nt, w, "receiver");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, w, "arguments") >= 0) continue;
    int body = nt_ref(nt, blk, "body");
    int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    if (bn <= 0 || !is_fresh_array(c, recv)) continue;
    TyKind rt = infer_type(c, recv), tt = infer_type(c, bb[bn - 1]);
    if (tt == TY_UNKNOWN || !ty_is_array(rt) || rt == TY_POLY_ARRAY || tt == ty_array_elem(rt)) continue;
    nt_set_str(nt, w, "name", sp_streq(nm, "map!") ? "map" : "collect");
    changed = 1;
  }
  return changed;
}

/* A parameter RETAINED in a shared-handle ivar (`def initialize(b) @bt = b end`,
   then `@bt << "x"` somewhere) has to arrive as the handle. A callee that
   merely stores the parameter and mutates it later, through the ivar, kept
   the caller's string as a value and the two holders drifted apart -- which
   docs/limitations.md promises they do not (#4363). Marking the parameter is
   all this rule does; pull_args_into_handle_params then pulls every call site's
   argument into the shared set, exactly as it does for any parameter that is
   a handle. */
/* Is this argument already a shared handle?

   Either by name -- an_arg_is_shared_handle reads the slot -- or through a
   reader over a shared slot (`K.new(obj.reader)`), where the handle reaches
   the argument by a call rather than a name and the slot-reading form cannot
   see it. */
static int an_arg_hands_handle(Compiler *c, int node) {
  if (node < 0) return 0;
  if (an_arg_is_shared_handle(c, node)) return 1;
  { char ivb[300]; int defc = -1;
    const char *ivn = an_reader_ivar_of(c, node, &defc, ivb, sizeof ivb);
    if (ivn && defc >= 0) {
      int ivx = comp_ivar_index(&c->classes[defc], ivn);
      if (ivx >= 0 && c->classes[defc].ivar_str_shared[ivx]) return 1;
    } }
  return 0;
}

/* The method scope after `i` that has the same name, or -1: a name group
   walked without a scan of every scope per call site. The table is built once
   per scope-index epoch, as an_any_scope_by_name's is; before the index is
   frozen, names can still change, so the answer is a scan. */
static int *asn_next, *asn_nextp, asn_stamp_n = -1;
static unsigned asn_stamp_gen;
static int an_same_name_next(Compiler *c, int i) {
  const char *nm = c->scopes[i].name;
  if (!nm) return -1;
  if (comp_scope_index_is_frozen()) {
    if (asn_stamp_n != c->nscopes || asn_stamp_gen != comp_scope_index_gen()) {
      free(asn_next); free(asn_nextp);
      size_t cnt = (size_t)(c->nscopes > 0 ? c->nscopes : 1);
      int *next = asn_next = (int *)sp_xmalloc(sizeof(int) * cnt);
      int *nextp = asn_nextp = (int *)sp_xmalloc(sizeof(int) * cnt);
      int *last = (int *)sp_xmalloc(sizeof(int) * cnt);
      ANameHash names; memset(&names, 0, sizeof names);
      /* -1 is the group's end: a missing table would cut every group short */
      if (!next || !nextp || !last) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
      for (int k = c->nscopes - 1; k >= 1; k--) {
        const char *sn = c->scopes[k].name;
        next[k] = -1;
        if (!sn) continue;
        int h = anh_find(&names, sn);
        if (h >= 0) { next[k] = last[h]; last[h] = k; }
        else { anh_add(&names, sn); last[names.n - 1] = k; }
      }
      /* the chain of the scopes that take a parameter (an_same_name_next_params):
         each link skips to the first of them after it, which is known, as
         the links run upward and these are made from the top down */
      for (int k = c->nscopes - 1; k >= 1; k--) {
        int nx = next[k];
        nextp[k] = nx < 0 ? -1 : c->scopes[nx].nparams > 0 ? nx : nextp[nx];
      }
      anh_free(&names); free(last);
      asn_stamp_n = c->nscopes; asn_stamp_gen = comp_scope_index_gen();
    }
    return asn_next[i];
  }
  for (int k = i + 1; k < c->nscopes; k++)
    if (c->scopes[k].name && sp_streq(c->scopes[k].name, nm)) return k;
  return -1;
}
/* The method scope after `i` of the same name that takes a parameter, or
   -1 (a consumer with ACallTargets.params_only set walks these). */
static int an_same_name_next_params(Compiler *c, int i) {
  if (comp_scope_index_is_frozen() && c->scopes[i].name) {
    (void)an_same_name_next(c, i);   /* (the tables, when the epoch moved) */
    return asn_nextp[i];
  }
  for (int k = an_same_name_next(c, i); k >= 0; k = an_same_name_next(c, k))
    if (c->scopes[k].nparams > 0) return k;
  return -1;
}

/* The call targets of one CallNode, as a list that grows. A call on a name
   more than one class defines can reach several scopes, and a receiver the
   analysis cannot pin can reach every one of them. With `want` set the list
   is not built: the walk only answers whether that one scope is a target
   (`hit`), which is what an_call_targets_scope asks for every scope of the
   name, and listing a wide group's overrides for each was quadratic. */
/* `params_only`: a consumer that reads only parameter chains (the handle
   argument table, the String argument index) asks for the targets that take
   a parameter; a poly receiver's call reaches every method of its name,
   most of them often taking none, and listing those for every such call
   was (calls x methods) on a large program (#10546). */

/* scope -> the list act_add last put it in, so a group of a thousand
   candidates is deduplicated without comparing each against the rest */
static unsigned *act_mark, act_stamp;
static int act_nmark;

static void act_reset(Compiler *c, ACallTargets *t) {
  t->n = 0; t->want = -1; t->hit = 0;
  if (act_nmark < c->nscopes) {
    unsigned *nm = (unsigned *)realloc(act_mark, sizeof(unsigned) * (size_t)c->nscopes);
    if (nm) {
      memset(nm + act_nmark, 0, sizeof(unsigned) * (size_t)(c->nscopes - act_nmark));
      act_mark = nm; act_nmark = c->nscopes;
    }
  }
  if (++act_stamp == 0) {
    memset(act_mark, 0, sizeof(unsigned) * (size_t)act_nmark);
    act_stamp = 1;
  }
}

static void act_add(ACallTargets *t, int mi) {
  if (mi < 0) return;
  if (t->want >= 0) { if (mi == t->want) t->hit = 1; return; }
  if (mi < act_nmark) {
    if (act_mark[mi] == act_stamp) return;
    act_mark[mi] = act_stamp;
  }
  else for (int k = 0; k < t->n; k++) if (t->v[k] == mi) return;
  SP_VEC_ENSURE(t->v, t->cap, t->n + 1, 8);
  t->v[t->n++] = mi;
}

/* Every override of `un` below class `cid` (class methods when `cm`): a
   dispatch on a receiver of that class can land on any of them, the way the
   binders bind a bare call's arguments to each descendant override. */
static void act_add_overrides(Compiler *c, ACallTargets *t, int cid, const char *un, int cm) {
  if (cid < 0) return;
  if (t->want >= 0) {
    Scope *w = &c->scopes[t->want];
    if (w->class_id >= 0 && w->class_id != cid && !w->is_cmethod == !cm &&
        cr_class_is_ancestor(c, cid, w->class_id) &&
        comp_name_responder(c, w->class_id, un, CT_OWN | (cm ? CT_CMETHOD : 0)) == t->want)
      t->hit = 1;
    return;
  }
  int nd = 0; const int *ds = comp_descendants(c, cid, &nd);
  for (int d = 0; d < nd && ds; d++)
    act_add(t, comp_name_responder(c, ds[d], un, CT_OWN | (cm ? CT_CMETHOD : 0)));
}

/* Does a class below `cid` define `un` (a class method when `cm`)? */
static int act_has_override(Compiler *c, int cid, const char *un, int cm) {
  int nd = 0; const int *ds = comp_descendants(c, cid, &nd);
  for (int d = 0; d < nd && ds; d++)
    if (comp_name_responder(c, ds[d], un, CT_OWN | (cm ? CT_CMETHOD : 0)) >= 0) return 1;
  return 0;
}

/* The classes that alias a method under `nm`, as a list in class order:
   the first entry, or -1, then al_next[e]; al_cls[e] is the class. Hashed
   once per alias table generation, since the question is asked for every
   call site, and a scan of every class's aliases per site was most of a
   large program's late passes. */
static ANameHash al_names;
static int *al_first, *al_last, *al_cls, *al_next, al_stamp_nc = -1;
static unsigned al_stamp_gen;
static int an_alias_first(Compiler *c, const char *nm) {
  if (al_stamp_nc != c->nclasses || al_stamp_gen != comp_table_gen) {
    anh_free(&al_names); memset(&al_names, 0, sizeof al_names);
    free(al_first); free(al_last); free(al_cls); free(al_next);
    al_first = al_last = al_cls = al_next = NULL;
    int ne = 0, cap = 0;
    for (int k = 0; k < c->nclasses; k++)
      for (int a = 0; a < c->classes[k].naliases; a++) {
        const char *an = c->classes[k].alias_new[a];
        int h = anh_find(&al_names, an);
        if (h >= 0 && al_cls[al_last[h]] == k) continue;   /* this class has it */
        if (ne == cap) {
          cap = cap ? cap * 2 : 64;
          al_first = sp_xrealloc(al_first, sizeof(int) * (size_t)cap); al_last = sp_xrealloc(al_last, sizeof(int) * (size_t)cap);
          al_cls = sp_xrealloc(al_cls, sizeof(int) * (size_t)cap); al_next = sp_xrealloc(al_next, sizeof(int) * (size_t)cap);
        }
        al_cls[ne] = k; al_next[ne] = -1;
        if (h >= 0) { al_next[al_last[h]] = ne; al_last[h] = ne; }
        else { h = al_names.n; anh_add(&al_names, an); al_first[h] = al_last[h] = ne; }
        ne++;
      }
    al_stamp_nc = c->nclasses; al_stamp_gen = comp_table_gen;
  }
  int h = nm && al_names.n > 0 ? anh_find(&al_names, nm) : -1;
  return h >= 0 ? al_first[h] : -1;
}

/* Is `nm` a name some class aliases a method under? */
int an_alias_name(Compiler *c, const char *nm) { return an_alias_first(c, nm) >= 0; }

/* The aliases of a method named `nm` (their old name), in class order: the
   first entry, or -1, then ao_next[e]; ao_new[e] is the entry's new name.
   The by-old-name twin of the list above, with its stamps, for the walk
   that follows a method's name to the names that call it. */
static ANameHash ao_names;
static int *ao_first, *ao_last, ao_stamp_nc = -1;
static unsigned ao_stamp_gen;
int an_alias_by_old_first(Compiler *c, const char *nm) {
  if (ao_stamp_nc != c->nclasses || ao_stamp_gen != comp_table_gen) {
    anh_free(&ao_names); memset(&ao_names, 0, sizeof ao_names);
    free(ao_first); free(ao_last); free(ao_next); free(ao_new);
    ao_first = ao_last = ao_next = NULL; ao_new = NULL;
    int ne = 0, cap = 0;
    for (int k = 0; k < c->nclasses; k++)
      for (int a = 0; a < c->classes[k].naliases; a++) {
        const char *an = c->classes[k].alias_new[a], *ao = c->classes[k].alias_old[a];
        if (!an || !ao) continue;
        int h = anh_find(&ao_names, ao);
        if (ne == cap) {
          cap = cap ? cap * 2 : 64;
          ao_first = sp_xrealloc(ao_first, sizeof(int) * (size_t)cap); ao_last = sp_xrealloc(ao_last, sizeof(int) * (size_t)cap);
          ao_next = sp_xrealloc(ao_next, sizeof(int) * (size_t)cap); ao_new = sp_xrealloc(ao_new, sizeof *ao_new * (size_t)cap);
        }
        ao_next[ne] = -1; ao_new[ne] = an;
        if (h >= 0) { ao_next[ao_last[h]] = ne; ao_last[h] = ne; }
        else { h = ao_names.n; anh_add(&ao_names, ao); ao_first[h] = ao_last[h] = ne; }
        ne++;
      }
    ao_stamp_nc = c->nclasses; ao_stamp_gen = comp_table_gen;
  }
  int h = nm && ao_names.n > 0 ? anh_find(&ao_names, nm) : -1;
  return h >= 0 ? ao_first[h] : -1;
}

/* The scopes a call on name `un`, defined by more than one method or reached
   under an alias, can reach.
   Resolved the way the binders resolve it: a class method on a constant
   receiver, a bare call or a call on `self` against the enclosing
   definition's chain, an instance call against its receiver's class, with the
   overrides below that class. A receiver the analysis cannot pin (a poly, a
   class value) can reach any method of the name, so it answers all of them:
   the caller then hands every candidate what the one that wants the most
   wants. */
/* Does call u's receiver hold a builtin value that reaches no user method
   of the name: a value of a builtin type (an Array constant, a String)
   whose builtin class, where the program reopens it, and Object do not
   define it? Such a call is no edge to a same-named user method: `LAST[0]
   = s` on an Array constant counted as a call of every `[]=`, and a
   Widget's String ivar was promoted to a shared handle (#8564). */
static int an_recv_builtin_without(Compiler *c, int u, const char *un) {
  const NodeTable *nt = c->nt;
  int rc = nt_ref(nt, u, "receiver");
  if (rc < 0) return 0;
  NodeKind rk = nt_kind(nt, rc);
  if (rk == NK_SelfNode) return 0;
  if ((nt_is_const_ref_kind(rk)) &&
      const_node_class_index(c, rc) >= 0) return 0;
  TyKind rt = infer_type(c, rc);
  if (rt == TY_POLY || rt == TY_UNKNOWN || rt == TY_CLASS || rt == TY_VOID || rt == TY_NIL || ty_is_object(rt)) return 0;
  int bc = core_of_type(rt);
  int bci = bc >= 0 && (bc == CORE_STRING || builtin_class_of_type(rt)) ? comp_core_class(c, bc) : -1;
  if (bci >= 0 && call_target(c, u, bci, un, 0, NULL) >= 0) return 0;
  int oci = comp_core_class(c, CORE_OBJECT);
  if (oci >= 0 && call_target(c, u, oci, un, 0, NULL) >= 0) return 0;
  return 1;
}

static void an_call_targets_nonunique(Compiler *c, int u, const char *un, ACallTargets *t, int ae) {
  const NodeTable *nt = c->nt;
  int first = an_any_scope_by_name(c, un);
  /* `ae`: the first class aliasing a method under the name (an_alias_first),
     resolved by the caller, which has asked it already: a hash of the name
     each, and a candidate walk asks this for every call of a name */
  int aliased = ae >= 0;
  if (first < 0 && !aliased) return;
  int rc = nt_ref(nt, u, "receiver");
  NodeKind rk = rc >= 0 ? nt_kind(nt, rc) : NK_SelfNode;
  int n0 = t->n;
  int cci = -1;
  if (nt_is_const_ref_kind(rk)) {
    cci = const_node_class_index(c, rc);
  }
  if (cci >= 0) { act_add(t, call_target(c, u, cci, un, CT_CMETHOD, NULL)); return; }
  /* (a constant that is not a class holds a value: typed below like any
     receiver, so `LAST[0] = s` on an Array constant reaches no user `[]=`
     and promotes none of its String ivars, #8564) */
  if (rk == NK_SelfNode) {
    int mi = comp_self_call_mi(c, u, un);
    if (mi < 0 && rc < 0) mi = comp_cbody_call_mi(c, u, un);
    MethodLookup ml = { .def_class = -1 };   /* (ML_BUILTIN: the plan binds the builtin's own method, so no method of the program's, an override below the receiver's class included, is a target) */
    if (mi < 0) mi = call_target(c, u, -1, un, CT_INCLUDED, &ml);
    if (mi < 0 && ml.kind == ML_BUILTIN) return;
    act_add(t, mi);
    Scope *self = comp_scope_of(c, u);
    int any = mi >= 0;
    if (self && self->class_id >= 0) {
      if (self->is_cmethod) act_add_overrides(c, t, self->class_id, un, 1);
      act_add_overrides(c, t, self->class_id, un, 0);
      /* only the overrides define it: resolved all the same */
      if (!any && t->want >= 0)
        any = act_has_override(c, self->class_id, un, self->is_cmethod) ||
              act_has_override(c, self->class_id, un, 0);
    }
    if (any || t->n > n0) return;
  }
  else {
    TyKind rt = infer_type(c, rc);
    if (ty_is_object(rt)) {
      int cid = ty_object_class(rt);
      MethodLookup ol = { .def_class = -1 };
      int om = call_target(c, u, cid, un, 0, &ol);
      if (om < 0 && ol.kind == ML_BUILTIN) return;
      act_add(t, om);
      act_add_overrides(c, t, cid, un, 0);
      return;
    }
    if (rt != TY_POLY && rt != TY_UNKNOWN && rt != TY_CLASS) return;
  }
  if (t->want >= 0 && c->scopes[t->want].name && sp_streq(c->scopes[t->want].name, un))
    t->hit = 1;
  else if (t->params_only) {
    int k = first;
    if (k >= 0 && c->scopes[k].nparams <= 0) k = an_same_name_next_params(c, k);
    for (; k >= 0 && t->want < 0; k = an_same_name_next_params(c, k)) act_add(t, k);
  }
  else
    for (int k = first; k >= 0 && t->want < 0; k = an_same_name_next(c, k)) act_add(t, k);
  /* and every method a class aliases under the name */
  for (int e = ae; e >= 0; e = al_next[e]) {
    act_add(t, call_target(c, u, al_cls[e], un, 0, NULL));
    act_add(t, call_target(c, u, al_cls[e], un, CT_CMETHOD, NULL));
  }
}

/* Which scopes does CallNode `u` statically call? The forward form of
   an_call_targets_scope, so one walk can fill a table for every scope at once
   instead of re-deciding per candidate. The two must agree; the order of the
   arms is the same (a unique user method named `new` wins over the
   constructor reading). */
void an_call_targets_of(Compiler *c, int u, ACallTargets *t) {
  const NodeTable *nt = c->nt;
  act_reset(c, t);
  const char *un = nt_str(nt, u, "name");
  if (!un) return;
  /* BOTH arms, because an_call_targets_scope answers for both and a call can
     satisfy each against a different scope: with a method named `new` in the
     program, `K.new(s)` matches that scope by name AND resolves to
     K#initialize as a constructor. Resolving to a single scope dropped one of
     them -- whichever arm ran second -- and the call site vanished from that
     scope's chain, which is how `Holder.new(s)` stopped being evidence and the
     copy came back. Under --share-strings a unique name still has to be this
     call's own target: StringIO.open must not pull File.open's path into its
     shared init. */
  int byname = an_unique_scope_by_name(c, un);
  if (byname >= 0 && c->scopes[byname].name &&
      sp_streq(c->scopes[byname].name, un) &&
      cplan_user_fresh(c, u).mi == byname &&
      !an_recv_builtin_without(c, u, un)) act_add(t, byname);
  /* A name more than one method defines resolves by the call itself, and
     so does an alias, which names no scope of its own. By unique name alone
     such a call had no target, so its site was missing from every chain: a
     callee whose parameter became a shared handle -- a POLY parameter's pull
     (#5957) reaching `Rooms.show_into` beside a `Users.show_into` -- never
     pulled the caller's local into the handle, and the call handed it a
     fresh copy that took every append (#6065). */
  if (!sp_streq(un, "new")) {
    int ae = an_alias_first(c, un);
    if (byname < 0 || ae >= 0) an_call_targets_nonunique(c, u, un, t, ae);
    return;
  }
  int rc = nt_ref(nt, u, "receiver");
  if (rc < 0 || nt_kind(nt, rc) != NK_ConstantReadNode) return;
  int cid = const_node_class_index(c, rc);
  if (cid < 0) return;
  /* asked of THIS class, not the whole program: a dynamic `new` elsewhere only
     matters where its shape could construct this one */
  if (an_class_dynamic_new_risk(c, cid)) return;
  int mi = cplan_hook_target(c, u, cid, "initialize", NULL);
  if (mi < 0 || mi >= c->nscopes) return;
  Scope *m2 = &c->scopes[mi];
  if (!m2->name || m2->class_id < 0 || m2->is_cmethod) return;
  act_add(t, mi);
}

/* Does any scope CallNode `u` statically calls (an_call_targets_of)
   answer `pred`? */
int an_call_target_any(Compiler *c, int u, int (*pred)(Compiler *, int)) {
  ACallTargets t = { NULL, 0, 0, -1, 0 };
  an_call_targets_of(c, u, &t);
  int hit = 0;
  for (int k = 0; k < t.n && !hit; k++) hit = pred(c, t.v[k]);
  free(t.v);
  return hit;
}

/* The targets of each candidate call, kept for one promote_shared_stored_strings
   pass as strbuf_scope_callers keeps each method's callers. The callers of
   every method of a name are asked of the same calls, and each call was
   resolved once per method of its name, an_call_targets_nonunique typing its
   receiver and walking the chain every time: on a Rails program 22% of a
   sampled window of the share pass. A call's targets are resolved once per
   pass through an_call_targets_of, which answers for every scope at once and
   agrees with an_call_targets_scope, and each method asks whether it is
   among them. Outside the pass nothing is kept. */
static int *sbc_off, *sbc_n, *sbc_pool, sbc_cap, sbc_pn, sbc_pcap, sbc_gen = -1;
static int sb_call_reaches(Compiler *c, int u, int mi, Scope *m) {
  if (!sb_targets_on || u < 0) return an_call_targets_scope(c, u, mi, m);
  if (sbc_gen != sb_targets_gen) {
    sbc_gen = sb_targets_gen; sbc_pn = 0;
    for (int i = 0; i < sbc_cap; i++) sbc_off[i] = -1;
  }
  if (u >= sbc_cap) {
    int cap = c->nt->count > u + 1 ? c->nt->count : u + 1;
    sbc_off = sp_xrealloc(sbc_off, sizeof(int) * (size_t)cap);
    sbc_n = sp_xrealloc(sbc_n, sizeof(int) * (size_t)cap);
    for (int i = sbc_cap; i < cap; i++) sbc_off[i] = -1;
    sbc_cap = cap;
  }
  if (sbc_off[u] < 0) {
    ACallTargets t = { NULL, 0, 0, -1, 0 };
    an_call_targets_of(c, u, &t);
    if (sbc_pn + t.n > sbc_pcap) {
      sbc_pcap = (sbc_pn + t.n) * 2 + 256;
      sbc_pool = sp_xrealloc(sbc_pool, sizeof(int) * (size_t)sbc_pcap);
    }
    sbc_off[u] = sbc_pn; sbc_n[u] = t.n;
    for (int k = 0; k < t.n; k++) sbc_pool[sbc_pn++] = t.v[k];
    free(t.v);
  }
  for (int k = 0; k < sbc_n[u]; k++) if (sbc_pool[sbc_off[u] + k] == mi) return 1;
  return 0;
}

static void strbuf_arg_index_edge(SbArgIndex *x, int h, int a, int scope, int p, int loose) {
  if (x->n == x->cap) {
    if (x->cap > INT_MAX / 2) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    x->cap = x->cap ? x->cap * 2 : 64;
    x->edges = sp_xrealloc(x->edges, sizeof *x->edges * (size_t)x->cap);
  }
  x->edges[x->n] = (SbArgEdge){ x->head[h], a, scope, p, loose };
  x->head[h] = x->n++;
}
static void strbuf_arg_index_call(Compiler *c, SbArgIndex *x, int u, int mi) {
  Scope *m = &c->scopes[mi];
  Scope *s = nt_kind(c->nt, u) == NK_ForwardingSuperNode ? comp_scope_of(c, u) : NULL;
  int *map = NULL;
  if (!s && m->nparams > 0) {
    int ac; const int *av = nt_call_args(c->nt, u, &ac);
    map = sp_xmalloc(sizeof *map * (size_t)m->nparams);
    arg_layout_param_map(c, m, av, ac, map);
  }
  for (int j = 0; j < m->nparams; j++) {
    int p = s ? zsuper_param_source(c, s, m, j) : -1;
    int a = map ? map[j] : -1;
    if (a < 0 && p < 0) continue;
    strbuf_arg_index_edge(x, x->off[mi] + j, a, s ? (int)(s - c->scopes) : -1, p, 0);
  }
  free(map);
}
/* The same for the arguments of call u from index `shift` on (`bind_call`
   takes its receiver first), bound through the method's own layout: an
   optional before a required one, a post and a keyword take the argument the
   call gives them, not the one at their position. `loose`: the call may not
   reach mi at all, so only the lift of the argument reads the edge. */
static void strbuf_arg_index_args(Compiler *c, SbArgIndex *x, int u, int mi, int shift, int loose) {
  const NodeTable *nt = c->nt;
  int ac; const int *av = nt_call_args(nt, u, &ac);
  int np = c->scopes[mi].nparams, n = ac - shift;
  if (n < 0 || np <= 0) return;
  int plain = n < SB_PLAIN_MAX &&
              !nt_argv_has(nt, av + shift, n, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING);
  int *map = NULL, **memo = NULL;
  if (plain) {
    if (!x->plain) {
      x->plain = sp_xcalloc((size_t)c->nscopes * SB_PLAIN_MAX,
                            sizeof *x->plain);
    }
    memo = &x->plain[mi * SB_PLAIN_MAX + n];
    map = *memo;
  }
  int fresh = !map;
  if (fresh) {
    map = sp_xmalloc(sizeof *map * (size_t)np);
    arg_layout_param_map(c, &c->scopes[mi], av + shift, n, map);
    /* a plain list is the same nodes at the same places for every call */
    if (plain)
      for (int j = 0; j < np; j++) {
        int at = -1;
        for (int k = 0; k < n && map[j] >= 0; k++) if (av[shift + k] == map[j]) at = k;
        map[j] = at;
      }
    if (memo) *memo = map;
  }
  for (int j = 0; j < np; j++) {
    int a = plain ? (map[j] >= 0 ? av[shift + map[j]] : -1) : map[j];
    if (a >= 0) strbuf_arg_index_edge(x, x->off[mi] + j, a, -1, -1, loose);
  }
  if (!memo) free(map);
}
/* A call through a Method object: `m.call(v)` (`m.(v)`, `m[v]`, `m === v`)
   on a Method, on the Proc its to_proc made, or on a curried one, and
   `bind_call(obj, v)` on an UnboundMethod. It is the only site of a method
   reached that way, so it binds each method the receiver may hold, as
   dyn_reach_method_node reads them (a bound builtin's wrapper takes its
   receiver first and is left alone). A typed receiver that names none (one
   handed in as an argument, kept in an instance variable; not a Proc built
   only from literal blocks, which holds none) may hold any
   method the program names with `method` or `instance_method`: they take
   the arguments too, for the lift alone, which only costs a lift where it
   was not needed. One kept in an Array or a Hash is a boxed receiver, whose
   dispatch publishes its arguments as the argument types state, not as
   lifted. */
static int dyn_is_proc_literal(Compiler *c, int n);
/* Is Proc-valued expression v built only from literal blocks and lambdas
   (through `curry` or `to_proc`, a local's every write)? Then it holds no method. */
int sb_proc_only_literal(Compiler *c, int v, int depth) {
  const NodeTable *nt = c->nt;
  if (v < 0 || depth > 4) return 0;
  NodeKind vk = nt_kind(nt, v);
  if (dyn_is_proc_literal(c, v) || vk == NK_BlockNode) return 1;
  if (vk == NK_CallNode) {
    const char *nm = nt_str(nt, v, "name");
    return is_proc_conversion_name(nm) && sb_proc_only_literal(c, nt_ref(nt, v, "receiver"), depth + 1);
  }
  if (vk != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, v, "name");
  Scope *vs = vn ? comp_scope_of(c, v) : NULL;
  int saw = 0;
  for (int w = vs ? comp_lvw_first_sc(c, (int)(vs - c->scopes), vn) : -1; w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (comp_scope_of(c, w) != vs || !nt_str(nt, w, "name") || !sp_streq(nt_str(nt, w, "name"), vn)) continue;
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode || !sb_proc_only_literal(c, nt_ref(nt, w, "value"), depth + 1)) return 0;
    saw = 1;
  }
  return saw;
}
static void strbuf_arg_index_method_call(Compiler *c, SbArgIndex *x, int u, int **all, int *nall) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, u, "receiver");
  const char *cn = nt_str(nt, u, "name");
  if (recv < 0 || !cn) return;
  TyKind rt = comp_ntype(c, recv);
  int bind = is_bind_call(cn);
  if (bind ? rt != TY_METHOD
           : !(is_method_invoke(cn) && (rt == TY_METHOD || rt == TY_PROC || rt == TY_CURRY)))
    return;
  int *mns = NULL, nmn = rt == TY_METHOD ? method_recv_nodes(c, recv, &mns)
                       : rt == TY_PROC ? proc_to_proc_method_nodes(c, recv, &mns) : 0;
  for (int i = 0; i < nmn; i++) {
    int tmi = method_obj_target_mi(c, mns[i]);
    if (tmi < 0 || method_call_param_shift(c, mns[i], tmi)) continue;
    if (bind) strbuf_arg_index_args(c, x, u, tmi, 1, 0);
    else strbuf_arg_index_call(c, x, u, tmi);
  }
  free(mns);
  if (nmn > 0 || (rt != TY_METHOD && sb_proc_only_literal(c, recv, 0))) return;
  if (!*all) {
    int cap = 0;
    *all = NULL;
    NT_FOREACH_KIND(nt, NK_CallNode, n) {
      int tmi = method_obj_target_mi(c, n), dup = 0;
      if (tmi < 0 || method_call_param_shift(c, n, tmi)) continue;
      for (int j = 0; j < *nall; j++) dup |= (*all)[j] == tmi;
      if (dup) continue;
      if (*nall == cap) {
        cap = cap ? cap * 2 : 8;
        *all = sp_xrealloc(*all, sizeof **all * (size_t)cap);
      }
      (*all)[(*nall)++] = tmi;
    }
    if (!*all) *all = sp_xmalloc(sizeof **all);
  }
  for (int i = 0; i < *nall; i++) strbuf_arg_index_args(c, x, u, (*all)[i], bind ? 1 : 0, 1);
}
/* Built once at storage, after desugaring and target inference. The later
   String representation changes leave these argument bindings intact.
   Ordinary calls use the forward twin of the old caller predicate; new
   and super add the targets their call plans resolve, without a name scan. */
void strbuf_arg_index_build(Compiler *c) {
  if (c->sb_args) return;
  SbArgIndex *x = sp_xcalloc(1, sizeof *x);
  x->off = sp_xmalloc(sizeof *x->off * ((size_t)c->nscopes + 1));
  x->off[0] = 0;
  for (int i = 0; i < c->nscopes; i++) {
    if (c->scopes[i].nparams > INT_MAX - x->off[i]) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    x->off[i + 1] = x->off[i] + c->scopes[i].nparams;
  }
  x->head = sp_xmalloc(sizeof *x->head * ((size_t)x->off[c->nscopes] + 1));
  for (int i = 0; i < x->off[c->nscopes]; i++) x->head[i] = -1;
  ACallTargets t = {0};
  t.params_only = 1;   /* (strbuf_arg_index_call records a parameter's edges and nothing of a method without) */
  int *allm = NULL, nallm = 0;
  const NodeTable *nt = c->nt;
  for (int u = nt->count - 1; u >= 0; u--) {
    NodeKind k = nt_kind(nt, u);
    if (k == NK_CallNode) {
      /* a builtin `new`: the initialize methods the plan says it enters (a
         program's `new` is a call of its name, below) */
      if (is_new_name(nt_str(nt, u, "name"))) {
        int mis[CPT_MAX], nmi = cplan_entries(c, u, mis, CPT_MAX);
        if (nmi > 0 && is_initialize_name(c->scopes[mis[0]].name)) {
          for (int i = 0; i < nmi; i++) strbuf_arg_index_call(c, x, u, mis[i]);
          continue;
        }
      }
      strbuf_arg_index_method_call(c, x, u, &allm, &nallm);
      an_call_targets_of(c, u, &t);
      for (int i = 0; i < t.n; i++) strbuf_arg_index_call(c, x, u, t.v[i]);
    }
    else if (nt_is_super_kind(k)) {
      int mi = cplan_user_fresh(c, u).mi;
      if (mi >= 0) strbuf_arg_index_call(c, x, u, mi);
    }
  }
  free(t.v);
  free(allm);
  if (x->plain)
    for (int i = 0; i < c->nscopes * SB_PLAIN_MAX; i++) free(x->plain[i]);
  free(x->plain);
  x->plain = NULL;
  c->sb_args = x;
}

/* (scope, parameter) -> "some call site hands that parameter a shared handle".

   Evidence from the CALLER, which the rules around it do not have. The
   propagation runs param -> argument: a parameter that is already a
   handle pulls its call sites' locals into the shared set. Nothing ran the
   other way, so a parameter that is only RETAINED -- never mutated, in a class
   that never mutates the slot -- stayed a value while the argument was a
   handle, and the call site handed it sp_str_concat(cstr, "") instead. The
   holder walked away with a snapshot and never saw a mutation made through any
   other alias:

       class Holder; def initialize(b) @b = b end; def at(i) @b.getbyte(i) end; end
       class Poker;  def initialize(b) @b = b end; def poke(i,v) @b.setbyte(i,v) end; end
       s = +"abcd"; h = Holder.new(s); pk = Poker.new(s)
       pk.poke(2, 7); h.at(2)   # 7 in Ruby, the old byte here

   Poker's parameter is a handle (its slot is mutated) and that made `s` one;
   Holder's had no evidence of its own. The argument being a handle IS the
   evidence -- what a handle is passed to is a handle, the call-site twin of
   the rule below.

   Built ONCE per pass, not per candidate. The question is asked for every ivar
   write that stores a parameter, and answering each by walking the call nodes
   made the pass O(writes x nodes): a 15k-line program whose classes mostly
   retain a string parameter took 3.1x as long to compile. One walk fills every
   slot, and the answers move only between passes anyway, as slots promote. */
enum { HA_HANDLE = 1 };

void handle_arg_tab_init(Compiler *c, HandleArgTab *t) {
  const NodeTable *nt = c->nt;
  t->off = NULL; t->bit = NULL; t->head = NULL; t->enext = NULL; t->enode = NULL;
  t->ok = 0;
  if (c->nscopes <= 0) return;
  size_t maxe = (size_t)(nt->count > 0 ? nt->count : 1) * 2;
  t->off = (int *)malloc(sizeof(int) * (size_t)c->nscopes);
  t->head = (int *)malloc(sizeof(int) * (size_t)c->nscopes);
  t->enext = (int *)malloc(sizeof(int) * maxe);
  t->enode = (int *)malloc(sizeof(int) * maxe);
  if (!t->off || !t->head || !t->enext || !t->enode) {
    free(t->off); free(t->head); free(t->enext); free(t->enode);
    t->off = NULL; t->head = NULL; t->enext = NULL; t->enode = NULL; return;
  }
  for (int i = 0; i < c->nscopes; i++) t->head[i] = -1;
  int total = 0;
  for (int i = 0; i < c->nscopes; i++) {
    int np = c->scopes[i].nparams;
    if (np <= 0) { t->off[i] = -1; continue; }
    t->off[i] = total; total += np;
  }
  t->bit = total > 0 ? (unsigned char *)sp_xcalloc((size_t)total, 1) : NULL;
  if (total > 0 && !t->bit) {
    free(t->off); free(t->head); free(t->enext); free(t->enode);
    t->off = NULL; t->head = NULL; t->enext = NULL; t->enode = NULL; return;
  }
  t->ok = 1;
  int ne = 0;
  ACallTargets tg = { NULL, 0, 0, -1, 0, 1 };   /* (only a parameter's chain is read: params_only) */
  NT_FOREACH_KIND(nt, NK_CallNode, u) {
    an_call_targets_of(c, u, &tg);
    /* (a poly receiver's call names the same argument for each of its targets: each is asked once) */
    int seen_a[16], seen_h[16], nseen = 0;
    for (int k = 0; k < tg.n; k++) {
      int mi = tg.v[k];
      /* only a parameter's chain is ever read, and a poly receiver's call
         reaches every method of its name, most of them often taking none */
      if (mi < 0 || mi >= c->nscopes || c->scopes[mi].nparams <= 0) continue;
      /* a call a poly receiver makes is an edge to every method of its
         name, so the edges can outnumber the two per node reserved above */
      if ((size_t)ne == maxe) {
        size_t nmax = maxe * 2;
        int *nn = (int *)realloc(t->enext, sizeof(int) * nmax);
        if (nn) t->enext = nn;
        int *nd = nn ? (int *)sp_xrealloc(t->enode, sizeof(int) * nmax) : NULL;
        if (nd) t->enode = nd;
        if (!nn || !nd) { t->ok = 0; free(tg.v); return; }
        maxe = nmax;
      }
      t->enode[ne] = u; t->enext[ne] = t->head[mi]; t->head[mi] = ne; ne++;
      if (t->off[mi] < 0 || !t->bit) continue;
      int np = c->scopes[mi].nparams;
      for (int pj = 0; pj < np; pj++) {
        int a = arg_layout_param_node(c, &c->scopes[mi], u, pj, NULL);
        if (a < 0) continue;
        int h = -1;
        for (int q = 0; q < nseen; q++) if (seen_a[q] == a) { h = seen_h[q]; break; }
        if (h < 0) {
          h = an_arg_hands_handle(c, a);
          if (nseen < 16) { seen_a[nseen] = a; seen_h[nseen] = h; nseen++; }
        }
        if (h) t->bit[t->off[mi] + pj] = HA_HANDLE;
      }
    }
  }
  free(tg.v);
}

void handle_arg_tab_free(HandleArgTab *t) {
  free(t->off); free(t->bit); free(t->head); free(t->enext); free(t->enode);
  t->off = NULL; t->bit = NULL; t->head = NULL;
  t->enext = NULL; t->enode = NULL; t->ok = 0;
}

static int handle_arg_tab_get(const HandleArgTab *t, int mi, int pj) {
  if (!t->ok || !t->bit || mi < 0 || pj < 0 || t->off[mi] < 0) return 0;
  return (t->bit[t->off[mi] + pj] & HA_HANDLE) != 0;
}

int promote_params_stored_in_shared_ivars(Compiler *c,
                                                 const HandleArgTab *hat) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  /* --share-strings: the one rule decides first (#6765). */
  changed |= share_default_apply(c);
  NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, w) {
    int wv = nt_ref(nt, w, "value");
    if (wv < 0 || nt_kind(nt, wv) != NK_LocalVariableReadNode) continue;
    const char *ivname = nt_str(nt, w, "name");
    const char *lname = nt_str(nt, wv, "name");
    if (!ivname || !lname) continue;
    Scope *ms = comp_scope_of(c, wv);
    if (!ms) continue;
    LocalVar *pp = scope_local(ms, lname);
    /* a parameter only: a plain local written from an ivar is the alias rule
       above, and a block parameter binds per iteration rather than per call */
    if (!pp || !pp->is_param || pp->is_block_param) continue;
    if (an_param_idx(ms, lname) < 0) continue;
    int icid = comp_ivar_owner(c, w);
    if (icid < 0) continue;
    /* The slot has to be one that is mutated in place; without that there is
       no aliasing to preserve and the value representation stays cheaper.
       Kind -1 is the AMBIGUOUS evidence -- `[]=`, `insert`, `slice!`,
       `setbyte` and the bang forms -- which names Array's and Hash's methods
       as much as String's, so on its own it proves nothing. Once the slot's
       own type says String the ambiguity is settled, and a splice is an
       in-place mutation like any other. */
    { int mk = strbuf_ivar_mut_kind(c, icid, ivname);
      int ivx0 = comp_ivar_index(&c->classes[icid], ivname);
      TyKind ivt0 = ivx0 >= 0 ? c->classes[icid].ivar_types[ivx0] : TY_UNKNOWN;
      /* A slot ANOTHER rule already promoted needs no evidence of its own:
         being a shared handle is the conclusion the evidence was for. The
         mutation census keys on calls whose receiver is an ivar read, so a
         slot mutated only from OUTSIDE its class -- `d.s << "x"` through the
         reader -- records nothing there, and the parameter written into it
         was left a value while the ivar itself was a handle (#4363). */
      int already = ivx0 >= 0 && c->classes[icid].ivar_str_shared[ivx0];
      /* And the converse: the SLOT BEING WRITTEN is evidence too, once what is
         written into it is already a handle. `def initialize(s) @one = s;
         @two = s end` with only @one mutated made the parameter a handle
         through @one, and @two -- having no mutator of its own -- kept a value
         copy, so the second name did not see the mutation and was not the same
         object. What a handle is assigned to is a handle (#4363). */
      int src_is_handle = pp->type == TY_STRBUF && pp->str_shared;
      /* And from the other side of the call: the ARGUMENT is already a handle.
         Without this the chain only ever ran outwards from a slot that could
         show its own mutation, so a retaining class that mutates nothing --
         the reader half of an aliased pair -- was handed a copy. */
      int arg_is_handle =
          handle_arg_tab_get(hat, (int)(ms - c->scopes),
                             an_param_idx(ms, lname));
      if (!already && !src_is_handle && !arg_is_handle &&
          mk != 1 && !(mk == -1 && (ty_is_string(ivt0))))
        continue; }
    if (pp->type != TY_UNKNOWN && pp->type != TY_STRBUF && pp->type != TY_POLY) continue;
    { ClassInfo *ci2 = &c->classes[icid];
      int iv2 = comp_ivar_index(ci2, ivname);
      if (iv2 < 0 || !ci2->ivar_str_shared[iv2]) continue; }
    if (pp->type != TY_POLY && (pp->type != TY_STRBUF || !pp->str_shared))
      {  lv_set_type(pp, TY_STRBUF); { pp->str_shared = 1; comp_touch_scope(pp->owner); } changed = 1;  }
  }
  return changed;
}

/* Does CallNode `u` statically call scope `mi2`? A callee resolved by
   program-unique name, which is exactly what a constructor is not:
   every class has an `initialize`, so the reported shape -- a string handed to
   `K.new` and retained in an ivar -- had no call site the propagation could
   find (#4363). `K.new(...)` resolves through the constant receiver instead.
   Guarded on the whole program rather than per class: if any `new` in the
   program goes through a receiver that is not a constant, some class is
   instantiated by a class object we cannot pin, and a parameter whose C type
   we are about to change could be reached through it. */
/* Could a `new` whose receiver cannot be pinned construct class `cid`?

   A dynamic `k.new(...)` is emitted as a switch over the receiver's class id
   with an arm for every class whose `initialize` accepts the call's shape, and
   that arm passes each argument in the parameter's own C type. A class the
   switch can land on therefore has to keep the C type the arm was written
   against, which is why promoting its parameter to a handle is refused.

   The question used to be asked of the whole PROGRAM: one `new` anywhere with
   a receiver that is not a constant switched constructor resolution off for
   every class at once. That is far wider than the hazard. `k.new` with no
   arguments cannot construct a class whose `initialize` requires one, so a
   single dynamic no-argument `new` -- of an unrelated class, in an unrelated
   file -- cost every retained string in the program its handle and silently
   brought back the copy this machinery exists to prevent.

   Asked per class, an arm can only reach a class whose initialize accepts the
   shape. An argument list the analyzer cannot count (a splat, or keywords)
   still puts every class at risk, as before. */
static int an_class_dynamic_new_risk(Compiler *c, int cid) {
  const NodeTable *nt = c->nt;
  static signed char *risk = NULL;
  static int risk_n = -1, risk_count = -1;
  if (cid < 0 || cid >= c->nclasses) return 1;
  if (!risk || risk_n != c->nclasses || risk_count != nt->count) {
    free(risk);
    risk = (signed char *)calloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
    if (!risk) { risk_n = -1; risk_count = -1; return 1; }
    risk_n = c->nclasses; risk_count = nt->count;
    /* The two walks are separate on purpose. Asking every class about every
       unpinnable `new` is O(calls x classes) with a method lookup inside, and
       a program with a thousand classes and a thousand such calls paid 1.2x
       the compile time for an answer that depends only on the SHAPES seen.
       Collect the shapes first -- there are a handful, whatever the program
       does -- then ask each class once. */
    unsigned long long seen = 0;   /* bit k: some unpinnable `new` passes k */
    int seen_any = 0;              /* a shape we cannot count, or one over 63 */
    /* A receiverless `new` inside `def self.m` is `self.new`. It constructs
       the enclosing class -- or a descendant, when the class method is
       inherited -- and never an unrelated one, so its shape does not belong
       in the free-floating census. Counted there, its ARITY alone cost every
       class that takes that many parameters: a five-argument `new(a, b, c, d,
       e)` in one class's own factory method put an unrelated five-parameter
       class out of reach of the handle-argument evidence, and a mutable
       String that class retained was then copied at the call, so the caller's
       later writes never reached it. Held per owner and folded into that
       owner's subtree below. */
    unsigned long long *selfseen = (unsigned long long *)sp_xcalloc(
        (size_t)(c->nclasses > 0 ? c->nclasses : 1), sizeof(unsigned long long));
    unsigned char *selfany = (unsigned char *)sp_xcalloc(
        (size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
    NT_FOREACH_KIND(nt, NK_CallNode, u) {
      const char *un = nt_str(nt, u, "name");
      if (!un || !sp_streq(un, "new")) continue;
      int rc = nt_ref(nt, u, "receiver");
      if (rc >= 0 && nt_kind(nt, rc) == NK_ConstantReadNode) continue;  /* pinned */
      int selfowner = -1;
      if (rc < 0 && selfseen && selfany) {
        Scope *csc = comp_scope_of(c, u);
        if (csc && csc->is_cmethod && csc->class_id >= 0) selfowner = csc->class_id;
      }
      int argc; const int *argv = nt_call_args(nt, u, &argc);
      int npos = 0, uncountable = 0;
      for (int a = 0; a < argc && argv; a++) {
        NodeKind ak = nt_kind(nt, argv[a]);
        if (ak == NK_SplatNode || ak == NK_KeywordHashNode) { uncountable = 1; break; }
        if (ak == NK_BlockArgumentNode) continue;
        npos++;
      }
      if (selfowner >= 0) {
        if (uncountable || npos >= 64) selfany[selfowner] = 1;
        else selfseen[selfowner] |= 1ULL << npos;
      }
      else if (uncountable || npos >= 64) seen_any = 1;
      else seen |= 1ULL << npos;
    }
    /* push each owner's `self.new` shapes down its subtree, once, so the
       per-class test below is a lookup rather than an ancestor walk */
    int self_any_seen = 0;
    if (selfseen && selfany) {
      for (int oc = 0; oc < c->nclasses; oc++) {
        if (!selfseen[oc] && !selfany[oc]) continue;
        self_any_seen = 1;
        int nd = 0; const int *ds = comp_descendants(c, oc, &nd);
        for (int d = 0; d < nd && ds; d++) {
          selfseen[ds[d]] |= selfseen[oc];
          selfany[ds[d]] |= selfany[oc];
        }
      }
    }
    if (seen_any || seen || self_any_seen) {
      for (int ci = 0; ci < c->nclasses; ci++) {
        if (seen_any || (selfany && selfany[ci])) { risk[ci] = 1; continue; }
        /* the initialize `new` runs: an inherited one for a class with none
           of its own, as an_call_targets_of ties it (a subclass passed
           MyFragment.new(h) beside an unpinnable Base::Fragment.new(doc)) */
        int mi = cplan_hook_target(c, -1, ci, "initialize", NULL);
        if (mi < 0) continue;        /* no initialize: no parameter to protect */
        int pn = (mi < c->nscopes && c->scopes[mi].def_node >= 0)
                     ? nt_ref(nt, c->scopes[mi].def_node, "parameters") : -1;
        int nreq = 0, nopt = 0, npost = 0, rest = -1;
        if (pn >= 0) {
          nt_arr(nt, pn, "requireds", &nreq);
          nt_arr(nt, pn, "optionals", &nopt);
          /* the required parameters AFTER the optionals -- `def initialize(n = 0, b)`
             takes 1..2, not 0..1. Counting only the leading requireds put the
             class out of reach of a two-argument `k.new`, the parameter was
             promoted, and the arm codegen then wanted no longer matched: the
             dynamic call fell through to the default and raised NoMethodError
             where it had merely been wrong before. emit_class_value_new_kw
             counts all three, and these two have to agree. */
          nt_arr(nt, pn, "posts", &npost);
          rest = nt_ref(nt, pn, "rest");
        }
        nreq += npost;
        if (nreq >= 64) continue;              /* no countable shape reaches it */
        unsigned long long accept;
        if (rest >= 0) accept = ~0ULL << nreq;  /* nreq or more */
        else {
          int hi = nreq + nopt; if (hi > 63) hi = 63;
          accept = (hi - nreq >= 63) ? (~0ULL << nreq)
                                     : (((1ULL << (hi - nreq + 1)) - 1) << nreq);
        }
        if ((seen | (selfseen ? selfseen[ci] : 0ULL)) & accept) risk[ci] = 1;
      }
    }
    free(selfseen); free(selfany);
  }
  return risk[cid] != 0;
}
int an_call_targets_scope(Compiler *c, int u, int mi2, Scope *m2) {
  const NodeTable *nt = c->nt;
  const char *un = nt_str(nt, u, "name");
  if (!un) return 0;
  int is_new = sp_streq(un, "new"), named = sp_streq(un, m2->name);
  /* only an alias reaches a scope under another name */
  int ae = is_new ? -1 : an_alias_first(c, un), aliased = ae >= 0;
  int byname = named ? an_unique_scope_by_name(c, un) : -1;
  if (named && byname == mi2 &&
      cplan_user_fresh(c, u).mi == mi2 &&
      !an_recv_builtin_without(c, u, un)) return 1;
  /* a name more than one method defines, or an alias: the targets the call
     itself resolves to, as an_call_targets_of lists them */
  if (!is_new && ((named && byname < 0) || aliased)) {
    ACallTargets tg = { NULL, 0, 0, mi2, 0 };
    an_call_targets_nonunique(c, u, un, &tg, ae);
    if (tg.hit) return 1;
  }
  if (!sp_streq(un, "new") || !sp_streq(m2->name, "initialize")) return 0;
  if (m2->class_id < 0 || m2->is_cmethod) return 0;
  int rc = nt_ref(nt, u, "receiver");
  if (rc < 0 || nt_kind(nt, rc) != NK_ConstantReadNode) return 0;
  int cid = const_node_class_index(c, rc);
  if (cid < 0) return 0;
  /* the same per-class question an_call_targets_of asks, at the same point:
     the two answer for the same set or the index and the predicate diverge */
  if (an_class_dynamic_new_risk(c, cid)) return 0;
  return cplan_hook_target(c, u, cid, "initialize", NULL) == mi2;
}

/* The parameter twin of narrow_locals_from_arrays.

   An array's element type is only known HERE, after the fixpoint: while it was
   still TY_POLY_ARRAY every read of it answered poly. narrow_locals_from_arrays
   repairs the local that took that answer -- `b = arr[i]` becomes the element
   type once `arr` narrows. A parameter handed the same expression,
   `f(arr[i])`, had no such repair: it bound the poly, the later narrowing never
   reached it, and the callee boxed every use of a value the caller holds
   unboxed. `@col[q]` passed to `write_column(wcol)` made `wcol * 4` an
   sp_poly_mul with a boxed argument and a GC root slot, beside a local holding
   that same element as a plain sp_int.

   Sound for the same reason the binding that produced the poly was: the
   parameter is re-derived from the arguments at the call sites
   infer_param_types itself binds from. The extra condition is that the
   parameter is not WRITTEN in the callee -- a write is a contribution only the
   fixpoint saw, and re-deriving from the arguments alone would drop it. Every
   argument must be an index read of an array that narrowed to the SAME element
   type, as the local rule insists of every write. */
int narrow_params_from_arrays(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (c->nscopes <= 0) return 0;
  int *off = (int *)malloc(sizeof(int) * (size_t)c->nscopes);
  if (!off) return 0;
  int total = 0;
  for (int i = 0; i < c->nscopes; i++) {
    int np = c->scopes[i].nparams;
    if (np <= 0) { off[i] = -1; continue; }
    off[i] = total; total += np;
  }
  if (total <= 0) { free(off); return 0; }
  TyKind *elem = (TyKind *)malloc(sizeof(TyKind) * (size_t)total);
  signed char *ok = (signed char *)malloc((size_t)total);
  signed char *saw = (signed char *)calloc((size_t)total, 1);
  if (!elem || !ok || !saw) { free(off); free(elem); free(ok); free(saw); return 0; }
  for (int i = 0; i < total; i++) { elem[i] = TY_UNKNOWN; ok[i] = 1; }

  /* Names reached by a route the call scan cannot see. `super` reaches the
     parent's method of the SAME name with no CallNode naming it, and the
     runtime protocols (and an extension entry) call with arguments no site in
     the program supplies. Narrowing such a parameter from the calls that ARE
     visible declares an ABI the other route does not honour -- and for
     `initialize`, which resolves through `K.new` rather than by unique name,
     that is reachable: a subclass whose `super(s)` passes a String to a
     parameter narrowed to sp_int from `Holder.new(@col[q])` does not compile.
     An alias is such a route too: a call by the alias's name finds no scope
     of that name below, so `alias on_b on_a` narrowed on_a's parameter to
     the class its own callers pass, and `on_b(other)` was refused. */
  ANameHash supern; memset(&supern, 0, sizeof supern);
  for (int u = 0; u < nt->count; u++) {
    NodeKind sk = nt_kind(nt, u);
    if (!nt_is_super_kind(sk)) continue;
    Scope *ss = comp_scope_of(c, u);
    if (ss && ss->name && !anh_has(&supern, ss->name)) anh_add(&supern, ss->name);
  }
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *cls = &c->classes[ci];
    for (int a = 0; a < cls->naliases; a++) {
      const char *ao = cls->alias_old[a];
      if (ao && !anh_has(&supern, ao)) anh_add(&supern, ao);
    }
  }

  /* The unique scope of each method name, hashed once: resolving it per call
     site scanned every scope, and a pass over every call site grew
     quadratically with the program (scale-test). */
  int nb = 1; while (nb < 2 * c->nscopes + 2) nb <<= 1;
  int *hs = (int *)malloc(sizeof(int) * (size_t)nb);   /* scope index, -1 empty */
  int *hv = (int *)malloc(sizeof(int) * (size_t)nb);   /* unique scope or -1 */
  if (!hs || !hv) { free(hs); free(hv); free(off); free(elem); free(ok); free(saw); return 0; }
  for (int i = 0; i < nb; i++) hs[i] = -1;
  for (int i = 1; i < c->nscopes; i++) {
    const char *sn = c->scopes[i].name;
    if (!sn) continue;
    unsigned h = sp_strhash(sn);
    for (unsigned k = h & (unsigned)(nb - 1);; k = (k + 1) & (unsigned)(nb - 1)) {
      if (hs[k] < 0) { hs[k] = i; hv[k] = i; break; }
      if (sp_streq(c->scopes[hs[k]].name, sn)) { hv[k] = -1; break; }
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, u) {
    int tgt[2], ntg = 0;
    { const char *un = nt_str(nt, u, "name");
      int byname = -1;
      if (un) {
        unsigned h = sp_strhash(un);
        for (unsigned k = h & (unsigned)(nb - 1); hs[k] >= 0; k = (k + 1) & (unsigned)(nb - 1))
          if (sp_streq(c->scopes[hs[k]].name, un)) { byname = hv[k]; break; }
      }
      /* the by-name arm here; a `K.new` call also takes the constructor arm
         an_call_targets_of resolves (only `new` calls reach its scan) */
      if (un && sp_streq(un, "new")) {
        static ACallTargets ctg;
        an_call_targets_of(c, u, &ctg);
        for (int k = 0; k < ctg.n && ntg < 2; k++) tgt[ntg++] = ctg.v[k];
      }
      else if (byname >= 0) tgt[ntg++] = byname;
    }
    for (int t = 0; t < ntg; t++) {
      int mi = tgt[t];
      if (mi < 0 || mi >= c->nscopes || off[mi] < 0) continue;
      int np = c->scopes[mi].nparams;
      int argc; const int *argv = nt_call_args(nt, u, &argc);
      ArgLayout L;
      call_layout(c, &c->scopes[mi], argv, argc, &L);
      for (int pj = 0; pj < np; pj++) {
        int slot = off[mi] + pj;
        if (!ok[slot]) continue;
        /* a call site that does not hand this parameter an argument as
           written says nothing this pass can read (a default, a splat, the
           gather, the keyword hash): give the slot up */
        int a = layout_plain_arg(c, &c->scopes[mi], argv, &L, pj);
        if (a < 0) { ok[slot] = 0; continue; }
        NodeKind ak = nt_kind(nt, a);
        /* A local holding the element is the same evidence one step on:
           narrow_locals_from_arrays has just given it the element type, and
           `w = arr[i]; f(w)` is how a caller's own repair reads. Taken from
           the slot rather than infer_type, whose node cache still answers the
           poly this pass exists to undo. */
        if (ak == NK_LocalVariableReadNode) {
          const char *ln = nt_str(nt, a, "name");
          Scope *ls = ln ? comp_scope_of(c, a) : NULL;
          LocalVar *lv = ls ? scope_local(ls, ln) : NULL;
          TyKind lt = lv ? lv->type : TY_UNKNOWN;
          /* only a type an ELEMENT READ can hand back -- the kinds `ec` above
             produces. Any concrete type is not enough: TY_STRBUF is a storage
             refinement a mutable-string local carries without coming from an
             element, and narrowing the parameter to it declares an sp_String *
             where the ordinary local read hands a const char *. */
          if (!lv || !(lt == TY_INT || lt == TY_FLOAT || lt == TY_STRING ||
                       ty_is_num_array(lt) || ty_is_object(lt)))
            { ok[slot] = 0; continue; }
          if (!saw[slot]) { elem[slot] = lt; saw[slot] = 1; }
          else if (elem[slot] != lt) ok[slot] = 0;
          continue;
        }
        if (ak != NK_CallNode) { ok[slot] = 0; continue; }
        const char *cn = nt_str(nt, a, "name");
        int crecv = nt_ref(nt, a, "receiver");
        int can = 0; { int ca = nt_ref(nt, a, "arguments"); if (ca >= 0) nt_arr(nt, ca, "arguments", &can); }
        int idx_op = cn && (is_element_at_alias(cn)) && can == 1;
        int end_op = cn && (is_endpoint_query(cn)) && can == 0;
        if ((!idx_op && !end_op) || crecv < 0) { ok[slot] = 0; continue; }
        TyKind rt = infer_type(c, crecv);
        TyKind ec = ty_is_obj_array(rt) ? ty_object(ty_obj_array_class(rt))
                  : (rt == TY_INT_ARRAY_ARRAY) ? TY_INT_ARRAY
                  : (rt == TY_FLOAT_ARRAY_ARRAY) ? TY_FLOAT_ARRAY
                  : (ty_is_prim_array(rt))
                    ? ty_array_elem(rt) : TY_UNKNOWN;
        if (ec == TY_UNKNOWN) { ok[slot] = 0; continue; }
        if (!saw[slot]) { elem[slot] = ec; saw[slot] = 1; }
        else if (elem[slot] != ec) ok[slot] = 0;
      }
      arg_layout_free(&L);
    }
  }

  int any = 0;
  for (int mi = 0; mi < c->nscopes; mi++) {
    if (off[mi] < 0) continue;
    Scope *m = &c->scopes[mi];
    for (int pj = 0; pj < m->nparams; pj++) {
      int slot = off[mi] + pj;
      if (!ok[slot] || !saw[slot] || elem[slot] == TY_UNKNOWN) continue;
      if (!m->pnames[pj]) continue;
      if (m->name && (method_name_implicitly_invoked(m->name) ||
                      anh_has(&supern, m->name))) continue;
      if (m->is_ext_entry || m->is_ext_method) continue;
      LocalVar *p = scope_local(m, m->pnames[pj]);
      if (!p || p->type != TY_POLY) continue;
      if (p->is_block_param || p->rbs_seeded || p->poly_dispatch_widened) continue;
      if (m->body >= 0 && blkp_name_written(c, m->body, p->name)) continue;
      lv_set_type(p, elem[slot]);
      p->oa_pin = elem[slot];
      any = 1;
    }
  }
  anh_free(&supern);
  free(off); free(elem); free(ok); free(saw); free(hs); free(hv);
  return any;
}

/* `obj.reader.equal?(x)` and `x.equal?(obj.reader)` ask whether two names are
   one object, and a reader that hands out a reading of the slot answers no for
   an object that IS shared. The in-fixpoint rule beside the container stores
   marks the argument side, but it cannot see a slot promoted after the
   fixpoint -- a parameter retained in an ivar becomes a handle below -- so the
   demand is made again once every promotion has settled.

   It goes in strbuf_handle_demand rather than strbuf_box because the two mean
   different things here: strbuf_box is read as the node's TYPE as well, and
   the emitters pick their arm from the receiver's type, so marking a receiver
   moves `equal?` off the String surface that answers it. This says only "hand
   out the handle" (#4363). */
/* A reader call whose result is only READ hands out the live handle.

   Runs after the handle promotion has converged, because it asks whether the
   backing slot ended up a shared handle -- it promotes nothing itself, so it
   changes no representation and no answer, only whether the read copies. */
int mark_reader_read_only_operands(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;

  /* External reader READ (`ctx.buf.getbyte(i)`): the shape above with a
     read-only accessor in place of the mutator. The unmarked read hands out a
     fresh copy of the WHOLE string to answer one byte, so a per-row scan is
     O(len) per row -- a 200 KB buffer read 20_000 times copied 4 GB to read
     20_000 bytes. The accessor reads through sp_String_cstr and keeps no
     pointer past the call, so the live handle serves it.

     This rule promotes NOTHING: it only applies where the backing slot is
     already a shared handle, so it changes no representation and no answer,
     only the copy. Where the slot is a plain value the read is already a
     direct one. */
  NT_FOREACH_KIND(nt, NK_CallNode, ru) {
    const char *run = nt_str(nt, ru, "name");
    if (!run || !an_str_read_only_accessor(run)) continue;
    int rrecv2 = nt_ref(nt, ru, "receiver");
    if (rrecv2 < 0 || nt_kind(nt, rrecv2) != NK_CallNode) continue;
    if (comp_strbuf_box_stored(c, rrecv2) || c->strbuf_read_raw[rrecv2]) continue;
    if (nt_ref(nt, rrecv2, "block") >= 0) continue;
    { int ra = nt_ref(nt, rrecv2, "arguments"); int rac = 0;
      if (ra >= 0) nt_arr(nt, ra, "arguments", &rac);
      if (rac != 0) continue; }
    int robj = nt_ref(nt, rrecv2, "receiver");
    if (robj < 0) continue;
    TyKind robt = infer_type(c, robj);
    if (!ty_is_object(robt)) continue;
    char ivb5[300]; int defc5 = ty_object_class(robt);
    const char *ivn5 = an_reader_ivar_of(c, rrecv2, &defc5, ivb5, sizeof ivb5);
    if (!ivn5 || defc5 < 0) continue;
    int iv5 = comp_ivar_index(&c->classes[defc5], ivn5);
    if (iv5 < 0 || !c->classes[defc5].ivar_str_shared[iv5]) continue;
    c->strbuf_read_raw[rrecv2] = 1; changed = 1;
  }

  /* The same reader, aliased into a local that is only READ (`bytes =
     ctx.bin_bytes`, then `bytes.getbyte(i)` in a loop). Nothing is mutated,
     so the carry-back rule does not fire, and the assignment took a full copy
     of the String -- O(len) once per call, which in a per-feature scan over a
     large buffer is most of the run.

     Held as the handle instead, every read of the local lowers to
     sp_String_cstr on the live buffer and costs nothing. Aliasing a reader's
     String is what CRuby does here anyway; the copy was the divergence. Like
     the rule above this promotes NOTHING -- it applies only where the slot is
     already a shared handle -- and it has to run HERE, after the promotion
     fixpoint, because that is when the slot's answer is known. */
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w7) {
    int v7 = nt_ref(nt, w7, "value");
    if (v7 < 0 || nt_kind(nt, v7) != NK_CallNode) continue;
    if (comp_strbuf_box_stored(c, v7) || comp_strbuf_handle_demand_stored(c, v7)) continue;
    if (nt_ref(nt, v7, "block") >= 0) continue;
    { int a7 = nt_ref(nt, v7, "arguments"); int ac7 = 0;
      if (a7 >= 0) nt_arr(nt, a7, "arguments", &ac7);
      if (ac7 != 0) continue; }
    int rr7 = nt_ref(nt, v7, "receiver");
    if (rr7 < 0) continue;
    TyKind rt7 = infer_type(c, rr7);
    if (!ty_is_object(rt7)) continue;
    const char *tn7 = nt_str(nt, w7, "name");
    Scope *ws7 = comp_scope_of(c, w7);
    if (!tn7 || !ws7) continue;
    char ivb7[300]; int defc7 = ty_object_class(rt7);
    const char *ivn7 = an_reader_ivar_of(c, v7, &defc7, ivb7, sizeof ivb7);
    if (!ivn7 || defc7 < 0) continue;
    { int iv7 = comp_ivar_index(&c->classes[defc7], ivn7);
      if (iv7 < 0 || !c->classes[defc7].ivar_str_shared[iv7]) continue; }
    LocalVar *tv7 = scope_local(ws7, tn7);
    if (!tv7 || tv7->is_param) continue;
    if (tv7->type != TY_STRING) continue;
    /* READ-only means read-only: a local this scope mutates belongs to the
       carry-back rule above, which asks what the mutator is before handing it
       a handle. A String-typed local settles the ambiguous kinds, so that
       rule claims every mutated alias reachable today -- but this rule must
       not be the one deciding, or tightening that rule later would silently
       hand a disqualified mutation the handle path. */
    if (strbuf_mut_kind(c, tn7, ws7) != 0) continue;
    if (!strbuf_slot_eligible_shape(c, tn7, ws7, tv7)) continue;
    /* the read now yields the handle, so the node says so: left a String,
       the local's write took the handle for a const char * and wrapped it in
       a fresh one (test/reader_alias_takes_handle) */
    comp_set_strbuf_box(c, v7, 1);
    comp_sn_retype(c, v7, TY_STRBUF);
    lv_set_type(tv7, TY_STRBUF); { tv7->str_shared = 1; comp_touch_scope(tv7->owner); } changed = 1;
  }
  return changed;
}

/* A user method's parameter that only reads a String for the length of the
   call takes the live buffer of a shared handle handed to it (#7482).

   The handle's read face is a full copy, made so that no `const char *` can
   outlive the bytes it points into: a growth reallocates them. A 31 MB byte
   matrix passed to a read-only method once per row was copied 62,710 times
   per pass. The copy is only needed where something could see the
   difference, and here nothing can:

   - the parameter keeps nothing: its every use is the receiver of an
     accessor that reads through the pointer and keeps none
     (an_str_read_only_accessor; a match would keep it in MatchData);
   - nothing changes the String while the callee runs: the callee is quiet
     (param_borrow_loud), and every other operand of the call is a plain
     read, so nothing between the borrow and the call runs either;
   - no Ruby code runs inside the callee that it does not call
     (an_ruby_runs_unseen): a program with a thread, a fiber, a signal
     handler or an ffi_callback borrows nothing;
   - the parameter is a `const char *` slot, so the borrowed pointer is read
     exactly as the copy would have been.

   This makes nothing shared that was not: it applies only where the slot is
   already a shared handle, and only changes whether its read copies, as
   mark_reader_read_only_operands does for a reader's builtin accessor. */

/* A type whose builtin methods run no user code and keep no String pointer
   they are handed: a scalar, a String, and the typed containers of those. */
static int param_borrow_plain_ty(TyKind t) {
  switch (t) {
  case TY_INT: case TY_BIGINT: case TY_FLOAT: case TY_BOOL: case TY_SYMBOL: case TY_NIL:
  case TY_VOID: case TY_STRING: case TY_STRBUF: case TY_RANGE: case TY_FLOAT_RANGE:
  case TY_STR_RANGE: case TY_INT_ARRAY: case TY_FLOAT_ARRAY: case TY_STR_ARRAY:
  case TY_INT_ARRAY_ARRAY: case TY_FLOAT_ARRAY_ARRAY: case TY_STR_INT_HASH: case TY_INT_INT_HASH:
  case TY_STR_STR_HASH: case TY_INT_STR_HASH: case TY_REGEX: case TY_MATCHDATA: case TY_TIME:
  case TY_COMPLEX: case TY_RATIONAL: case TY_IO:
    return 1;
  default:
    return 0;
  }
}

static int param_borrow_scalar_ty(TyKind t) {
  return t == TY_INT || t == TY_FLOAT || t == TY_BOOL || t == TY_SYMBOL || t == TY_NIL;
}

/* Is call n an attr_reader's read of an object's field (`node.off`)? It
   reads the slot and runs nothing, unless a class below the receiver's
   defines a method of the name, which the receiver may be. */
static int param_borrow_attr_read(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (nt_ref(nt, n, "block") >= 0) return 0;
  int args = nt_ref(nt, n, "arguments"), argc = 0;
  if (args >= 0) nt_arr(nt, args, "arguments", &argc);
  int recv = nt_ref(nt, n, "receiver");
  const char *name = nt_str(nt, n, "name");
  if (argc != 0 || recv < 0 || !name || !ty_is_object(comp_ntype(c, recv))) return 0;
  int cid = ty_object_class(comp_ntype(c, recv));
  MethodLookup ml = { .def_class = -1 };
  if (cid < 0 || cid >= c->nclasses || !call_attr_target(c, n, cid, name, 0, &ml)) return 0;
  int nd = 0; const int *ds = comp_descendants(c, cid, &nd);
  for (int d = 0; d < nd && ds; d++)
    if (call_target(c, n, ds[d], name, CT_OWN, NULL) >= 0) return 0;
  return 1;
}

/* Is call n an element read of a typed Array (`w[0]`, a row of an Array of
   objects)? It runs nothing and keeps no String pointer. */
static int param_borrow_elem_read(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, n, "name");
  int recv = nt_ref(nt, n, "receiver");
  if (!name || !sp_streq(name, "[]") || recv < 0 || nt_ref(nt, n, "block") >= 0) return 0;
  int argc; const int *argv = nt_call_args(nt, n, &argc);
  TyKind rt = comp_ntype(c, recv);
  if (argc != 1 || comp_ntype(c, argv[0]) != TY_INT) return 0;
  return rt == TY_INT_ARRAY || rt == TY_FLOAT_ARRAY || rt == TY_STR_ARRAY || rt == TY_INT_ARRAY_ARRAY ||
         rt == TY_FLOAT_ARRAY_ARRAY || ty_is_obj_array(rt);
}

/* Is call n `Array.new(...)` or `Hash.new(...)` of the builtin class (one
   the program gives no initialize of its own), with no block handed on as
   a value? A fresh container reaches no String the caller holds and runs no
   code but a literal block's, which the walk sees. */
static int param_borrow_builtin_new(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, n, "name");
  int recv = nt_ref(nt, n, "receiver"), blk = nt_ref(nt, n, "block");
  if (!name || !sp_streq(name, "new") || recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode) return 0;
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) return 0;
  const char *cn = key_name(c, recv);
  if (!cn || (!sp_streq(cn, "Array") && !sp_streq(cn, "Hash"))) return 0;
  int cid = comp_builtin_class_named(c, cn);
  return cid < 0 || call_target(c, -1, cid, "initialize", CT_OWN, NULL) < 0;
}

/* The user methods call n reaches (its plan's method and, for a switch,
   every member), into out; 0 for a builtin, -1 when the switch has more
   members than out can hold (none of them is checked). */
static int param_borrow_targets(Compiler *c, int n, int *out, int cap) {
  const CallPlan plan = cplan_user_fresh(c, n);
  if (plan.mi < 0 || plan.dispatch == CP_REFUSE) return 0;
  int k = 0;
  out[k++] = plan.mi;
  if (plan.dispatch >= CP_SWITCH) {
    const char *name = c->scopes[plan.mi].name;
    PolyBlockMembers blk;
    blk.state = 0;
    for (int s = 0; s < c->nscopes; s++)
      if (s != plan.mi && c->scopes[s].name && name && sp_streq(c->scopes[s].name, name) &&
          cplan_virtual_member(c, n, &plan, s, &blk)) {
        if (k == cap) return -1;   /* more targets than can be checked: no borrow */
        out[k++] = s;
      }
  }
  return k;
}

/* Could node n, run inside a callee, change a String, drop the last name of
   one, or run code this cannot see? A user call, a yield, a super, a proc, a
   reflective call, a builtin on or handed a value that can reach user code
   (an object's to_s, ==, hash), an in-place String change, a write of a
   variable that can hold a String. Deliberately coarse: a callee that does
   any of it keeps the copy. */
static int param_borrow_loud_ex(Compiler *c, int n, int *tg, int *ntg);

/* ... a user call is not loud by itself when its targets resolve: they go
   into tg (*ntg of them, at most 64), and the call is as loud as the
   loudest of them (settled over the call graph by the caller). */
static int param_borrow_loud_ex(Compiler *c, int n, int *tg, int *ntg) {
  const NodeTable *nt = c->nt;
  *ntg = 0;
  switch (nt_kind(nt, n)) {
  case NK_YieldNode: case NK_SuperNode: case NK_ForwardingSuperNode: case NK_LambdaNode:
  case NK_ClassVariableWriteNode: case NK_ClassVariableOrWriteNode:
  case NK_ClassVariableAndWriteNode: case NK_ClassVariableOperatorWriteNode:
  case NK_ClassVariableTargetNode: case NK_InstanceVariableTargetNode:
  case NK_GlobalVariableTargetNode:
    return 1;
  case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode:
  case NK_InstanceVariableAndWriteNode: case NK_InstanceVariableOperatorWriteNode: {
    const char *nm = nt_str(nt, n, "name");
    Scope *s = comp_scope_of(c, n);
    int cid = s && s->class_id >= 0 ? s->class_id : c->toplevel_class;
    int iv = nm && cid >= 0 ? comp_ivar_index(&c->classes[cid], nm) : -1;
    return iv < 0 || !param_borrow_scalar_ty(c->classes[cid].ivar_types[iv]);
  }
  case NK_GlobalVariableWriteNode: case NK_GlobalVariableOrWriteNode:
  case NK_GlobalVariableAndWriteNode: case NK_GlobalVariableOperatorWriteNode: {
    const char *nm = nt_str(nt, n, "name");
    LocalVar *gv = nm ? comp_gvar(c, nm[0] == '$' ? nm + 1 : nm) : NULL;
    return !gv || !param_borrow_scalar_ty(gv->type);
  }
  case NK_EmbeddedStatementsNode: {
    /* `#{x}` calls x.to_s */
    int st = nt_ref(nt, n, "statements");
    int bn = 0; const int *bv = st >= 0 ? nt_arr(nt, st, "body", &bn) : NULL;
    return bn > 0 && !param_borrow_plain_ty(comp_ntype(c, bv[bn - 1]));
  }
  case NK_CallNode: {
    const char *name = nt_str(nt, n, "name");
    if (!name) return 1;
    int k = param_borrow_targets(c, n, tg, 64);
    if (k < 0) return 1;
    *ntg = k;
    /* a builtin Array or Hash made fresh (its arguments still plain) */
    int fresh = k == 0 && param_borrow_builtin_new(c, n);
    if (is_opaque_reaching_call(name) && !fresh) return 1;
    int recv = nt_ref(nt, n, "receiver");
    TyKind rt = recv >= 0 ? comp_ntype(c, recv) : TY_VOID;
    if (k == 0 && (param_borrow_attr_read(c, n) || param_borrow_elem_read(c, n))) return 0;
    if (recv >= 0 && !param_borrow_plain_ty(rt) && rt != TY_CLASS) return 1;
    if ((ty_is_string(rt)) && sp_str_mutator(name, 0)) return 1;
    int blk = nt_ref(nt, n, "block");
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) return 1;
    int argc; const int *argv = nt_call_args(nt, n, &argc);
    /* IO#read(n, buf) and its kin fill the buffer in place */
    if (rt == TY_IO && argc >= 2) return 1;
    /* a user method's arguments are only bound: what it does with an
       object it is handed, its own walk sees (and its loudness is this
       call's) */
    for (int i = 0; i < argc && k == 0; i++)
      if (!param_borrow_plain_ty(comp_ntype(c, argv[i]))) return 1;
    return 0;
  }
  default:
    return 0;
  }
}

/* An operand evaluated beside the borrowed argument: a variable read, a
   literal, scalar arithmetic over those, an element read of a typed Array,
   or an attr_reader's read of a field. */
static int param_borrow_plain_operand(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0) return 1;
  switch (nt_kind(nt, n)) {
  case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode: case NK_GlobalVariableReadNode:
  case NK_ConstantReadNode: case NK_SelfNode: case NK_IntegerNode: case NK_FloatNode:
  case NK_StringNode: case NK_SymbolNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
    return 1;
  case NK_CallNode: {
    int recv = nt_ref(nt, n, "receiver");
    { int tg0[64];
      if ((param_borrow_elem_read(c, n) || param_borrow_attr_read(c, n)) &&
          param_borrow_targets(c, n, tg0, 64) == 0) {
        int ac0; const int *av0 = nt_call_args(nt, n, &ac0);
        return param_borrow_plain_operand(c, recv) && (ac0 == 0 || param_borrow_plain_operand(c, av0[0]));
      } }
    TyKind rt = recv >= 0 ? comp_ntype(c, recv) : TY_VOID;
    if ((!ty_is_int_or_float(rt)) || nt_ref(nt, n, "block") >= 0) return 0;
    int tg[64];
    if (param_borrow_targets(c, n, tg, 64) != 0 || !param_borrow_plain_operand(c, recv)) return 0;
    int argc; const int *argv = nt_call_args(nt, n, &argc);
    for (int i = 0; i < argc; i++)
      if (!param_borrow_plain_operand(c, argv[i])) return 0;
    return 1;
  }
  default:
    return 0;
  }
}

/* Is argument node a a read of a String slot held as the shared handle,
   which reads out through the copying face? */
static int param_borrow_handle_read(Compiler *c, int a) {
  const NodeTable *nt = c->nt;
  if (comp_strbuf_box_stored(c, a) || comp_strbuf_handle_demand_stored(c, a) || c->strbuf_read_raw[a]) return 0;
  if (nt_kind(nt, a) == NK_LocalVariableReadNode) {
    const char *ln = nt_str(nt, a, "name");
    LocalVar *lv = ln ? scope_local(comp_scope_of(c, a), ln) : NULL;
    return lv && lv->type == TY_STRBUF && lv->str_shared && repr_of_slot(c, lv).kind == RK_STRBUF;
  }
  if (nt_kind(nt, a) == NK_InstanceVariableReadNode) {
    const char *nm = nt_str(nt, a, "name");
    Scope *s = comp_scope_of(c, a);
    /* a class method's @x is the class's own ivar, another slot */
    if (!nm || !s || s->is_cmethod) return 0;
    int cid = s->class_id >= 0 ? s->class_id : c->toplevel_class;
    int iv = cid >= 0 ? comp_ivar_index(&c->classes[cid], nm) : -1;
    return iv >= 0 && c->classes[cid].ivar_types[iv] == TY_STRBUF && c->classes[cid].ivar_str_shared[iv];
  }
  return 0;
}

/* Can Ruby code run inside a method at a point where the method makes no
   call? Another thread's body can, while the method sleeps or waits on IO;
   so can the code that resumed a fiber the method yields, a Signal.trap
   handler (run inside the C signal handler, at any instruction) and an
   ffi_callback, which a C function may call back from one it was handed
   earlier (finalizers run through one). Any of them can grow a String the
   method holds the live buffer of, and the buffer is freed under it: a
   quiet method then reads freed memory. The program-wide answer is
   deliberately coarse: such programs keep the copy. */
int an_ruby_runs_unseen(Compiler *c) {
  if (c->n_ffi_callbacks > 0) return 1;
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    int recv = nt_ref(nt, n, "receiver");
    const char *rn = NULL;
    if (recv >= 0) {
      NodeKind rk = nt_kind(nt, recv);
      if (!nt_is_const_ref_kind(rk)) continue;
      if (!(rn = key_name(c, recv))) continue;
    }
    if (is_async_code_entry(rn, nt_str(nt, n, "name"))) return 1;
  }
  return 0;
}

/* Is local p of method m a parameter that may take a borrowed buffer, as
   far as its own slot goes? */
static int param_borrow_slot_ok(const LocalVar *p) {
  return p->is_param && !p->is_block_param && !p->is_cell && !p->cell_outlives &&
         !p->str_shared && !p->rbs_seeded && p->type == TY_STRING;
}

/* The parameter of target method m that argument a of call n binds, or NULL
   (a rest, a keyword rest, a spread or no parameter at all). */
static LocalVar *param_borrow_bound(Compiler *c, Scope *m, int n, int a) {
  int spread = -1, pj = -1;
  for (int j = 0; j < m->nparams && pj < 0; j++)
    if (arg_layout_param_node(c, m, n, j, &spread) == a) pj = j;
  return pj >= 0 && m->pnames[pj] && pj != m->rest_idx && pj != m->kwrest_idx
         ? scope_local(m, m->pnames[pj]) : NULL;
}

/* Does call n hand its arguments over with nothing evaluated beside them
   that could run code: no block, its targets known, every operand plain? */
static int param_borrow_plain_call(Compiler *c, int n, int *tg, int *ntg) {
  const NodeTable *nt = c->nt;
  *ntg = 0;
  if (nt_ref(nt, n, "block") >= 0) return 0;
  int k = param_borrow_targets(c, n, tg, 64);
  if (k <= 0 || !param_borrow_plain_operand(c, nt_ref(nt, n, "receiver"))) return 0;
  int argc; const int *argv = nt_call_args(nt, n, &argc);
  for (int i = 0; i < argc; i++)
    if (!param_borrow_handle_read(c, argv[i]) && !param_borrow_plain_operand(c, argv[i])) return 0;
  *ntg = k;
  return 1;
}

/* A method is loud when it does something loud itself or calls a method that
   is (a least fixpoint over the call graph: a quiet cycle stays quiet). A
   parameter takes a borrowed buffer when its slot can, its method is quiet,
   and its every use reads through it (an accessor's receiver) or hands it on
   to a parameter that takes one too (a greatest fixpoint: a cycle of
   hand-offs that reads nothing else keeps the borrow). #9229 */
int mark_param_read_only_operands(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (an_ruby_runs_unseen(c)) return 0;
  int ns = c->nscopes;
  unsigned char *loud = sp_xcalloc((size_t)(ns > 0 ? ns : 1), 1);
  int **other = sp_xcalloc((size_t)(ns > 0 ? ns : 1), sizeof(int *));
  unsigned char **safe = sp_xcalloc((size_t)(ns > 0 ? ns : 1), sizeof(unsigned char *));
  int marked = 0;
  /* the call graph's edges (caller scope, callee scope), and the hand-offs
     (scope, local, call, argument) */
  int ne = 0, ce = 0, *ef = NULL, *et = NULL;
  int nh = 0, chh = 0, *hs = NULL, *hl = NULL, *hn = NULL, *ha = NULL;
  for (int s = 0; s < ns; s++)
    if (c->scopes[s].def_node >= 0) {
      other[s] = sp_xcalloc((size_t)(c->scopes[s].nlocals + 1), sizeof(int));
      safe[s] = sp_xcalloc((size_t)(c->scopes[s].nlocals + 1), 1);
    }
  /* one pass: which methods are loud by themselves and whom they call, and
     how many uses of each local are anything but an accessor's receiver or
     a hand-off (a block shares its method's scope) */
  for (int n = 0; n < nt->count; n++) {
    int si = c->nscope[n];
    if (si < 0 || si >= ns || !other[si]) continue;
    if (!loud[si]) {
      int tg[64], ntg = 0;
      if (param_borrow_loud_ex(c, n, tg, &ntg)) loud[si] = 1;
      else
        for (int t = 0; t < ntg; t++) {
          if (ne == ce) {
            ce = ce ? ce * 2 : 64;
            ef = sp_xrealloc(ef, (size_t)ce * sizeof(int)); et = sp_xrealloc(et, (size_t)ce * sizeof(int));
          }
          ef[ne] = si; et[ne] = tg[t]; ne++;
        }
    }
    NodeKind k = nt_kind(nt, n);
    const char *ln = NULL;
    int weight = 0;
    if (k == NK_LocalVariableReadNode) { ln = nt_str(nt, n, "name"); weight = 1; }
    else if (comp_is_local_write(k)) { ln = nt_str(nt, n, "name"); weight = 1 << 20; }
    else if (k == NK_CallNode) {
      int recv = nt_ref(nt, n, "receiver");
      const char *nm = nt_str(nt, n, "name");
      if (recv >= 0 && nt_kind(nt, recv) == NK_LocalVariableReadNode && nm &&
          an_str_read_only_accessor(nm) && nt_ref(nt, n, "block") < 0) {
        ln = nt_str(nt, recv, "name"); weight = -1;
      }
      int tg[64], ntg = 0;
      if (param_borrow_plain_call(c, n, tg, &ntg)) {
        int args = nt_ref(nt, n, "arguments");
        int argc = 0; const int *argv = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
        for (int i = 0; i < argc; i++) {
          if (nt_kind(nt, argv[i]) != NK_LocalVariableReadNode) continue;
          LocalVar *a = scope_local(&c->scopes[si], nt_str(nt, argv[i], "name"));
          if (!a || !a->is_param || a->owner != si) continue;
          if (nh == chh) {
            chh = chh ? chh * 2 : 64;
            hs = sp_xrealloc(hs, (size_t)chh * sizeof(int)); hl = sp_xrealloc(hl, (size_t)chh * sizeof(int));
            hn = sp_xrealloc(hn, (size_t)chh * sizeof(int)); ha = sp_xrealloc(ha, (size_t)chh * sizeof(int));
          }
          int li = (int)(a - c->scopes[si].locals);
          hs[nh] = si; hl[nh] = li; hn[nh] = n; ha[nh] = argv[i]; nh++;
          other[si][li]--;
        }
      }
    }
    LocalVar *lv = ln ? scope_local(&c->scopes[si], ln) : NULL;
    if (lv && lv->owner == si) other[si][lv - c->scopes[si].locals] += weight;
    else if (lv) other[lv->owner][lv - c->scopes[lv->owner].locals] += weight;
  }
  for (int changed = 1; changed; ) {
    changed = 0;
    for (int e = 0; e < ne; e++)
      if (loud[et[e]] && !loud[ef[e]]) { loud[ef[e]] = 1; changed = 1; }
  }
  for (int s = 0; s < ns; s++) {
    if (!safe[s] || loud[s]) continue;
    Scope *m = &c->scopes[s];
    for (int j = 0; j < m->nlocals; j++)
      safe[s][j] = other[s][j] == 0 && param_borrow_slot_ok(&m->locals[j]);
  }
  for (int changed = 1; changed; ) {
    changed = 0;
    for (int h = 0; h < nh; h++) {
      if (!safe[hs[h]][hl[h]]) continue;
      int tg[64], ntg = param_borrow_targets(c, hn[h], tg, 64), ok = ntg > 0;
      for (int t = 0; t < ntg && ok; t++) {
        Scope *m = &c->scopes[tg[t]];
        LocalVar *p = safe[tg[t]] ? param_borrow_bound(c, m, hn[h], ha[h]) : NULL;
        ok = p && p->owner == m->idx && safe[tg[t]][p - m->locals];
      }
      if (!ok) { safe[hs[h]][hl[h]] = 0; changed = 1; }
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    int argc; const int *argv = nt_call_args(nt, n, &argc);
    int any = 0;
    for (int i = 0; i < argc && !any; i++) any = param_borrow_handle_read(c, argv[i]);
    if (!any) continue;
    int tg[64], ntg = 0;
    if (!param_borrow_plain_call(c, n, tg, &ntg)) continue;
    for (int i = 0; i < argc; i++) {
      if (!param_borrow_handle_read(c, argv[i])) continue;
      int ok = 1;
      for (int t = 0; t < ntg && ok; t++) {
        Scope *m = &c->scopes[tg[t]];
        LocalVar *p = safe[tg[t]] ? param_borrow_bound(c, m, n, argv[i]) : NULL;
        ok = p && p->owner == m->idx && safe[tg[t]][p - m->locals];
      }
      if (ok) { c->strbuf_read_raw[argv[i]] = 1; marked++; }
    }
  }
  for (int s = 0; s < ns; s++) { free(other[s]); free(safe[s]); }
  free(other); free(safe); free(loud);
  free(ef); free(et); free(hs); free(hl); free(hn); free(ha);
  return marked;
}

int mark_reader_identity_operands(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, w) {
    const char *nm = nt_str(nt, w, "name");
    if (!nm || !is_identity_query(nm)) continue;
    int pair = is_equality_name(nm);
    int recv = nt_ref(nt, w, "receiver");
    int a = nt_ref(nt, w, "arguments");
    int ac = 0; const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    if (recv < 0 || ac != pair) continue;
    for (int side = pair ? 0 : 1; side < 2; side++) {
      int opnd = side == 0 ? av[0] : recv;
      /* A call answering a handle uses the same demand as a reader. Its
         settled return fact is the one the return route picks up. Replace
         an earlier box mark too: its storage type lets operand ordering
         mistake the call for a fresh String to wrap. */
      if (opnd >= 0 && !comp_strbuf_handle_demand_stored(c, opnd) &&
          repr_call_returns_handle(c, opnd) && cplan_user_fresh(c, w).dispatch == CP_NONE) {
        comp_set_strbuf_box(c, opnd, 0);
        comp_sn_retype(c, opnd, TY_STRING);
        comp_set_strbuf_handle_demand(c, opnd, 1);
        /* Boxing a parenthesized operand reads its inner value directly. */
        int inner = nt_paren_single(c->nt, opnd);
        if (inner != opnd) {
          comp_set_strbuf_box(c, inner, 0);
          comp_sn_retype(c, inner, TY_STRING);
          comp_set_strbuf_handle_demand(c, inner, 1);
        }
        changed = 1;
        continue;
      }
      if (opnd < 0 || comp_strbuf_box_stored(c, opnd) || comp_strbuf_handle_demand_stored(c, opnd)) continue;
      /* a local the handle pass above made shared: its read is marked the
         way the in-fixpoint rule marks one shared by then */
      if (side == 0 && nt_kind(nt, opnd) == NK_LocalVariableReadNode) {
        const char *vn = nt_str(nt, opnd, "name");
        Scope *vs = vn ? comp_scope_of(c, opnd) : NULL;
        LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
        if (lv && lv->str_shared && lv->type == TY_STRBUF) {
          comp_set_strbuf_box(c, opnd, 1);
          comp_sn_retype(c, opnd, TY_STRBUF);
          changed = 1;
        }
        continue;
      }
      char ivb[300]; int defc = -1;
      /* A boxed reader's plan can give the same handle answer as a
         statically resolved field. Its demand takes the boxed handle. */
      if (repr_boxed_reader_handle(c, opnd)) {
        comp_set_strbuf_handle_demand(c, opnd, 1);
        changed = 1;
        continue;
      }
      const char *ivn = an_reader_ivar_of(c, opnd, &defc, ivb, sizeof ivb);
      if (!ivn || defc < 0) continue;
      int iv = comp_ivar_index(&c->classes[defc], ivn);
      if (iv < 0 || !c->classes[defc].ivar_str_shared[iv]) continue;
      /* (not where the receiver's class answers the name with a def of a
         class other than the reader's, a subclass's over the reader) */
      { int orv = nt_ref(nt, opnd, "receiver");
        MethodLookup ml = { .def_class = -1 };
        TyKind ort = orv >= 0 ? comp_ntype(c, orv) : TY_UNKNOWN;
        int ocid = ty_is_object(ort) ? ty_object_class(ort) : -1;
        if (ocid >= 0 && ocid < c->nclasses &&
            call_target(c, -1, ocid, nt_str(nt, opnd, "name"), 0, &ml) >= 0 && ml.def_class != defc)
          continue; }
      comp_set_strbuf_handle_demand(c, opnd, 1);
      changed = 1;
    }
  }
  return changed;
}

/* Can POLY variable `vn` of scope `vs` hold a String? Only then can lifting
   its read into the handle (poly_strbuf_lift) change anything, so a variable
   that only ever holds Arrays, Hashes or numbers -- an accumulator handed to
   a method that pushes onto it -- keeps its plain read and its C. Answers 1
   whenever the values cannot all be seen: a block's parameter, a captured
   local, a parameter whose callers the table does not list (hat NULL), a
   multiple assignment or an operator write, and a chain deeper than a few
   variables. */
static int poly_var_may_hold_string(Compiler *c, const HandleArgTab *hat,
                                    const char *vn, Scope *vs, int depth);
static int poly_value_may_be_string(Compiler *c, const HandleArgTab *hat, int v, int depth) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 1;
  TyKind t = comp_ntype(c, v);
  if (t == TY_UNKNOWN) t = infer_type(c, v);
  if (t == TY_STRING || t == TY_STRBUF || t == TY_UNKNOWN) return 1;
  if (t != TY_POLY) return 0;
  if (nt_kind(nt, v) != NK_LocalVariableReadNode) return 1;
  const char *rn = nt_str(nt, v, "name");
  Scope *rs = rn ? comp_scope_of(c, v) : NULL;
  return !rs || poly_var_may_hold_string(c, hat, rn, rs, depth + 1);
}
static int poly_var_may_hold_string(Compiler *c, const HandleArgTab *hat,
                                    const char *vn, Scope *vs, int depth) {
  const NodeTable *nt = c->nt;
  LocalVar *lv = vn && vs ? scope_local(vs, vn) : NULL;
  if (!lv || depth > 4 || lv->is_cell || lv->is_block_param) return 1;
  /* a variable already being asked about further up the chain (a method
     handing its parameter to itself) adds no value of its own */
  static LocalVar *asking[10];
  for (int k = 0; k < depth && k < 10; k++) if (asking[k] == lv) return 0;
  asking[depth] = lv;
  int si = (int)(vs - c->scopes);
  if (lv->is_param) {
    int pj = an_param_idx(vs, vn);
    if (pj < 0 || !hat || !hat->ok || !vs->name) return 1;
    if (vs->pdefault && vs->pdefault[pj] >= 0 &&
        poly_value_may_be_string(c, hat, vs->pdefault[pj], depth)) return 1;
    for (int e = hat->head[si]; e >= 0; e = hat->enext[e]) {
      int sp = -1;
      int a = arg_layout_param_node(c, vs, hat->enode[e], pj, &sp);
      if (a < 0 || sp >= 0 || poly_value_may_be_string(c, hat, a, depth)) return 1;
    }
  }
  for (int w = comp_lvw_first_sc(c, si, vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (comp_scope_of(c, w) != vs) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn)) continue;
    NodeKind wk = nt_kind(nt, w);
    if (wk != NK_LocalVariableWriteNode && wk != NK_LocalVariableOrWriteNode &&
        wk != NK_LocalVariableAndWriteNode) return 1;
    if (poly_value_may_be_string(c, hat, nt_ref(nt, w, "value"), depth)) return 1;
  }
  return 0;
}

/* Drop the rule's lifts of a variable that cannot hold a String: the final
   caller table answers once for all its reads, through the existing
   variable-site index. */
void strbuf_reconcile_lifted_reads(Compiler *c, const HandleArgTab *hat) {
  const NodeTable *nt = c->nt;
  for (int si = 0; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    for (int li = 0; li < s->nlocals; li++) {
      const char *vn = s->locals[li].name;
      int may_str = -1;
      for (int e = comp_vsite_first(c, VS_READ, NK_LocalVariableReadNode, vn, si);
           e >= 0; e = comp_vsite_next(c, e)) {
        int r = comp_vsite_var(c, e);
        if (nt_kind(nt, r) != NK_LocalVariableReadNode || comp_scope_of(c, r) != s ||
            !sp_streq(nt_str(nt, r, "name"), vn) || !comp_poly_strbuf_lift_stored(c, r)) continue;
        if (may_str < 0) may_str = poly_var_may_hold_string(c, hat, vn, s, 0);
        if (may_str) break;
        comp_mark_poly_strbuf_lift(c, r, 0);
      }
    }
  }
}

/* Is POLY variable `vn` of scope `vs` appended to in place: the receiver of
   a String mutator, or read where it is lifted into the handle for a
   parameter appended to (poly_strbuf_lift, the reads `lifted` collects)? */
static int poly_var_appended(Compiler *c, SbMutTab *lifted, const char *vn, Scope *vs) {
  if (strbuf_any_str_mut(c, vn, vs)) return 1;
  signed char *v = sb_mut_tab_slot(lifted, vn, (int)(vs - c->scopes), 0);
  return v && *v == 1;
}
/* Where an ivar, class or global variable node `id` named `nm` lives, as
   a key: an ivar is its class's, an instance's or (in a class method) the
   class object's; a class variable is its owner's, found as cvar_slot finds
   the class (a class body's own, else Toplevel) and up the chain to the
   class that declares it; a global is the one. -1 when there is none. */
static int poly_store_place(Compiler *c, int id, NodeKind rk, const char *nm) {
  if (rk == NK_GlobalVariableReadNode || rk == NK_GlobalVariableWriteNode) return 0;
  Scope *s = comp_scope_of(c, id);
  int cid = s ? s->class_id : -1;
  if (rk == NK_InstanceVariableReadNode || rk == NK_InstanceVariableWriteNode)
    return cid < 0 ? -1 : cid * 2 + (s->is_cmethod ? 1 : 0);
  return s ? holder_cvar_owner(c, id, nm, holder_cbody(c, id)) : -1;
}
/* The variables of read kind `rk` the program appends to in place -- a read
   of one is a String mutator's receiver, or is lifted for a parameter
   appended to (lift_poly_read) -- as (name, poly_store_place) pairs, found in
   one walk of the reads and one of the calls, not one per store. */
typedef struct { const char **nm; int *place; int n, cap; } PolyStoreApp;
static void poly_store_app_add(PolyStoreApp *t, const char *nm, int place) {
  while (*nm == '@') nm++;
  for (int i = 0; i < t->n; i++) if (t->place[i] == place && sp_streq(t->nm[i], nm)) return;
  if (t->n == t->cap) {
    t->cap = t->cap ? t->cap * 2 : 8;
    t->nm = sp_xrealloc(t->nm, sizeof(char *) * (size_t)t->cap);
    t->place = sp_xrealloc(t->place, sizeof(int) * (size_t)t->cap);
  }
  t->nm[t->n] = nm; t->place[t->n] = place; t->n++;
}
/* The poly_store_place of the ivar an attr_reader / attr_writer call (`box`,
   `self.box = v`, `o.box`) reaches, or -1: a call on the current instance or
   on a receiver of a known class, whose name is an attribute of it. */
static int poly_attr_place(Compiler *c, int call, const char *base, int want_write) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver"), cid = -1;
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    Scope *s = comp_scope_of(c, call);
    if (!s || s->is_cmethod) return -1;
    cid = s->class_id;
  }
  else {
    TyKind t = comp_ntype(c, recv);
    if (!ty_is_object(t)) return -1;
    cid = ty_object_class(t);
  }
  MethodLookup ml = { .def_class = -1 };
  if (cid < 0 || !call_attr_target(c, -1, cid, base, want_write ? CT_WRITER : 0, &ml) || ml.def_class < 0) return -1;
  return ml.def_class * 2;
}
static void poly_store_app_build(Compiler *c, NodeKind rk, PolyStoreApp *t) {
  const NodeTable *nt = c->nt;
  t->n = 0;
  NT_FOREACH_KIND(nt, rk, r) {
    const char *rn = nt_str(nt, r, "name");
    if (rn && comp_poly_strbuf_lift_stored(c, r) && comp_ntype(c, r) == TY_POLY)
      poly_store_app_add(t, rn, poly_store_place(c, r, rk, rn));
  }
  NT_FOREACH_KIND(nt, NK_CallNode, u) {
    int r = nt_ref(nt, u, "receiver");
    if (r < 0 || !an_str_mutator_name(nt_str(nt, u, "name"))) continue;
    const char *rn = nt_str(nt, r, "name");
    if (nt_kind(nt, r) == rk) {
      if (rn && comp_ntype(c, r) == TY_POLY) poly_store_app_add(t, rn, poly_store_place(c, r, rk, rn));
    }
    /* `box << y` through an attribute reader of the instance variable */
    else if (rk == NK_InstanceVariableReadNode && nt_kind(nt, r) == NK_CallNode && rn &&
             nt_ref(nt, r, "arguments") < 0 && nt_ref(nt, r, "block") < 0 && comp_ntype(c, r) == TY_POLY) {
      int pl = poly_attr_place(c, r, rn, 0);
      if (pl >= 0) poly_store_app_add(t, rn, pl);
    }
  }
}
static int poly_store_appended(const PolyStoreApp *t, const char *in, int wp) {
  while (*in == '@') in++;
  for (int i = 0; i < t->n; i++) if (t->place[i] == wp && sp_streq(t->nm[i], in)) return 1;
  return 0;
}
/* Lift read `a` of a POLY variable that can hold a String (poly_strbuf_lift);
   a method's own parameter read so is appended to as well, and its callers
   are pulled in on the next round (pull_args_into_handle_params). */
static int lift_poly_read(Compiler *c, const HandleArgTab *hat, SbMutTab *lifted, int a) {
  const NodeTable *nt = c->nt;
  if (a < 0 || comp_poly_strbuf_lift_stored(c, a)) return 0;
  /* A POLY ivar is lifted the same way, its slot stored back (emit_expr's
     ivar read); a value type's ivar is a field of a struct copy, with no
     slot the caller would see */
  if (nt_kind(nt, a) == NK_InstanceVariableReadNode) {
    Scope *as = comp_scope_of(c, a);
    if (!as || comp_ntype(c, a) != TY_POLY) return 0;
    if (as->class_id >= 0 && !as->is_cmethod && comp_ty_value_obj(c, ty_object(as->class_id))) return 0;
    comp_mark_poly_strbuf_lift(c, a, 1);
    return 1;
  }
  if (nt_kind(nt, a) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, a, "name");
  Scope *vs = vn ? comp_scope_of(c, a) : NULL;
  LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
  if (!lv || lv->type != TY_POLY || !poly_var_may_hold_string(c, hat, vn, vs, 0)) return 0;
  comp_mark_poly_strbuf_lift(c, a, 1);
  if (lifted) sb_mut_tab_note(lifted, vn, (int)(vs - c->scopes), 1);
  if (lv->is_param && !lv->is_block_param && an_param_idx(vs, vn) >= 0)
    lv->poly_lift |= POLY_LIFT_APPENDED;
  return 1;
}
/* lift_poly_read for a container store (strbuf_demand_store_leaf), which
   runs ahead of the call-site tables */
static int lift_poly_read_store(Compiler *c, int a) { return lift_poly_read(c, NULL, NULL, a); }
/* Is call `n` in yielding method `m` a call of the method's own `&b`
   (`b.call(v)`, `b.(v)`, `b[v]`, `b.yield(v)`), which is spliced as a
   yield? */
static int poly_spliced_block_call(Compiler *c, Scope *m, int n) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, n, "name");
  int r = nt_ref(nt, n, "receiver");
  if (!nm || r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode || !m->blk_param) return 0;
  if (!is_call_or_yield(nm))
    return 0;
  const char *rn = nt_str(nt, r, "name");
  return rn && m->blk_param[0] && sp_streq(rn, m->blk_param);
}
/* --share-strings: the String a boxed to_s answers is the one its receiver
   holds. For a parameter receiver every call site has to pass a String no
   other name holds, or one the lift can make a handle in the caller. A call
   answering its String argument (`b.itself`, a lambda's value), or a
   variable that was given such a value, is boxed as bytes, and the callee's
   lift would copy them. So the rule looks one level only: an argument is a
   value that cannot be a String, a fresh String (a literal, `+"lit"`), a
   reader over a shared slot, a local whose every write is one of those, or
   a poly ivar whose every write passes this rule. A parameter, or a local
   written from a call or another variable, keeps the refusal. The refusal
   and the lift ask the same question. */
static int boxed_to_s_fresh(Compiler *c, int a) {
  const NodeTable *nt = c->nt;
  a = nt_paren_single(nt, a);
  if (a < 0) return 0;
  NodeKind k = nt_kind(nt, a);
  if (k == NK_StringNode || k == NK_InterpolatedStringNode) return 1;
  return k == NK_CallNode && is_unary_plus(nt_str(nt, a, "name")) && nt_ref(nt, a, "arguments") < 0 &&
         nt_ref(nt, a, "block") < 0 && boxed_to_s_fresh(c, nt_ref(nt, a, "receiver"));
}
static int boxed_to_s_arg_ok(Compiler *c, const HandleArgTab *hat, int a, int ivar_depth);
/* A write's value: fresh, or no String */
static int boxed_to_s_value_ok(Compiler *c, const HandleArgTab *hat, int v) {
  return v >= 0 && (boxed_to_s_fresh(c, v) || !poly_value_may_be_string(c, hat, v, 0));
}
static int boxed_to_s_arg_ok(Compiler *c, const HandleArgTab *hat, int a, int ivar_depth) {
  const NodeTable *nt = c->nt;
  a = nt_paren_single(nt, a);
  if (a < 0) return 0;
  if (boxed_to_s_value_ok(c, hat, a)) return 1;
  NodeKind k = nt_kind(nt, a);
  if (k == NK_CallNode) return an_arg_hands_handle(c, a);
  if (k == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, a, "name");
    Scope *vs = vn ? comp_scope_of(c, a) : NULL;
    LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
    if (!lv || lv->is_param || lv->is_block_param) return 0;
    int writes = 0;
    for (int w = comp_lvw_first_sc(c, (int)(vs - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
      if (comp_scope_of(c, w) != vs || !sp_streq(nt_str(nt, w, "name"), vn)) continue;
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode || !boxed_to_s_value_ok(c, hat, nt_ref(nt, w, "value"))) return 0;
      writes++;
    }
    return writes > 0;
  }
  if (k == NK_InstanceVariableReadNode && !ivar_depth && comp_ntype(c, a) == TY_POLY) {
    const char *in = nt_str(nt, a, "name");
    int cid = in ? comp_ivar_owner(c, a) : -1, writes = 0;
    if (cid < 0) return 0;
    NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, w) {
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, in) || comp_ivar_owner(c, w) != cid) continue;
      if (!boxed_to_s_arg_ok(c, hat, nt_ref(nt, w, "value"), 1)) return 0;
      writes++;
    }
    /* any other kind of write (`@v ||= x`, `@v += x`) is not looked at */
    static const NodeKind other[] = { NK_InstanceVariableOrWriteNode, NK_InstanceVariableAndWriteNode,
                                       NK_InstanceVariableOperatorWriteNode, NK_InstanceVariableTargetNode };
    for (size_t i = 0; i < sizeof other / sizeof *other; i++)
      NT_FOREACH_KIND(nt, other[i], w) {
        const char *wn = nt_str(nt, w, "name");
        if (wn && sp_streq(wn, in)) return 0;
      }
    return writes > 0;
  }
  return 0;
}
static int boxed_to_s_recv_ok(Compiler *c, const HandleArgTab *hat, int r) {
  const NodeTable *nt = c->nt;
  const char *vn = nt_kind(nt, r) == NK_LocalVariableReadNode ? nt_str(nt, r, "name") : NULL;
  Scope *vs = vn ? comp_scope_of(c, r) : NULL;
  LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
  if (!lv) return 0;
  /* a local receiver is judged by its writes, as an argument is */
  if (!lv->is_param) return boxed_to_s_arg_ok(c, hat, r, 0);
  int pj = an_param_idx(vs, vn), si = (int)(vs - c->scopes);
  if (pj < 0 || lv->is_block_param || !hat || !hat->ok || hat->head[si] < 0) return 0;
  /* a parameter written from something else inside the method is no longer
     the caller's String; one rebound from a call on itself (`o = o.to_s`,
     `o = o.dup`) is read where it is rebound */
  for (int w = comp_lvw_first_sc(c, si, vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (comp_scope_of(c, w) != vs || !sp_streq(nt_str(nt, w, "name"), vn)) continue;
    int wv = nt_kind(nt, w) == NK_LocalVariableWriteNode ? nt_paren_single(nt, nt_ref(nt, w, "value")) : -1;
    int wr = wv >= 0 && nt_kind(nt, wv) == NK_CallNode ? nt_paren_single(nt, nt_ref(nt, wv, "receiver")) : -1;
    if (wr < 0 || nt_kind(nt, wr) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, wr, "name"), vn)) return 0;
  }
  if (vs->pdefault && vs->pdefault[pj] >= 0 && !boxed_to_s_arg_ok(c, hat, vs->pdefault[pj], 0)) return 0;
  for (int e = hat->head[si]; e >= 0; e = hat->enext[e]) {
    int sp = -1;
    int a = arg_layout_param_node(c, vs, hat->enode[e], pj, &sp);
    if (sp >= 0 || (a < 0 && !(vs->pdefault && vs->pdefault[pj] >= 0)) ||
        (a >= 0 && !boxed_to_s_arg_ok(c, hat, a, 0))) return 0;
  }
  return 1;
}
/* A POLY variable holds a plain String as a value, so a second name for it
   is a copy: `y = x` copied the box, and `sp_poly_shl` on either name
   answered a new String the other never saw, as did a callee's append
   through either. The same held for a String a yielding method's POLY
   parameter yields to a block that appends to it (#6475 lifted a POLY
   variable only where a call hands it to an appending parameter). The
   source of an alias write is lifted into the handle where either name is
   appended to in place, and so is the argument a yielding method binds to
   a parameter it yields to such a block, so that both names hold the one
   String. A lifted read makes its variable appended in turn, which carries
   the rule along a chain of aliases. */
int lift_poly_alias_reads(Compiler *c, const HandleArgTab *hat) {
  const NodeTable *nt = c->nt;
  int changed = 0, nr = 0;
  nt_nodes_of_kind(nt, NK_LocalVariableReadNode, &nr);
  SbMutTab lifted; sb_mut_tab_init(&lifted, nr);
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, r) {
    if (!comp_poly_strbuf_lift_stored(c, r)) continue;
    const char *rn = nt_str(nt, r, "name");
    Scope *rs = rn ? comp_scope_of(c, r) : NULL;
    if (rs) sb_mut_tab_note(&lifted, rn, (int)(rs - c->scopes), 1);
  }
  static const NodeKind wkinds[3] = { NK_LocalVariableWriteNode, NK_LocalVariableOrWriteNode,
                                       NK_LocalVariableAndWriteNode };
  for (int round = 1; round; ) {
    round = 0;
    /* `y = x`, `y ||= x`, and a chain `z = y = x`, whose every name holds
       the value of the innermost read */
    for (int wk = 0; wk < 3; wk++) NT_FOREACH_KIND(nt, wkinds[wk], w) {
      int v = w, app = 0, poly = 1;
      while (poly && v >= 0) {
        NodeKind vk = nt_kind(nt, v);
        if (vk == NK_ParenthesesNode) {
          int pb = nt_ref(nt, v, "body"), bn = 0;
          const int *bb = pb >= 0 ? nt_arr(nt, pb, "body", &bn) : NULL;
          v = bn == 1 ? bb[0] : -1;
          continue;
        }
        /* With the sharing rule, +x aliases a mutable String. The emitted
           sp_poly_uplus still copies a frozen receiver after it is lifted. */
        if (vk == NK_CallNode && nt_str(nt, v, "name") &&
            is_unary_plus(nt_str(nt, v, "name")) && nt_ref(nt, v, "arguments") < 0) {
          v = nt_ref(nt, v, "receiver");
          continue;
        }
        if (vk == NK_InstanceVariableReadNode && v != w) {
          poly = comp_ntype(c, v) == TY_POLY;
          break;
        }
        /* `y = id(x)`: a method that answers its argument as it is hands y
           the String x holds (a single such argument) */
        if (vk == NK_CallNode && v != w) {
          int ra[2];
          if (sa_returned_args_t(c, v, ra, 2, 1) == 1 && nt_kind(nt, ra[0]) == NK_LocalVariableReadNode) { v = ra[0]; continue; }
          v = -1; break;
        }
        if (vk != NK_LocalVariableReadNode && (v != w && vk != NK_LocalVariableWriteNode)) { v = -1; break; }
        const char *vn = nt_str(nt, v, "name");
        Scope *vs = vn ? comp_scope_of(c, v) : NULL;
        LocalVar *vl = vs ? scope_local(vs, vn) : NULL;
        poly = vl && vl->type == TY_POLY;
        if (poly && poly_var_appended(c, &lifted, vn, vs)) app = 1;
        if (vk == NK_LocalVariableReadNode) break;
        v = nt_ref(nt, v, "value");
      }
      if (!poly || !app || v < 0 || v == w) continue;
      if (lift_poly_read(c, hat, &lifted, v)) round = changed = 1;
    }
    /* `s = o.to_s` where the program appends to s in place: a boxed to_s
       answers the String in o's box as the handle (repr_boxed_to_s_operand),
       so o is lifted into the handle as `s = o` would lift it, and a
       parameter o pulls its callers in. A plain box would answer a copy. */
    NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
        int v = nt_paren_single(nt, nt_ref(nt, w, "value"));
        const char *wn = nt_str(nt, w, "name");
        int r = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_ref(nt, v, "receiver") : -1;
        if (r < 0 || !wn || nt_kind(nt, r) != NK_LocalVariableReadNode || !is_to_s_name(nt_str(nt, v, "name")) ||
            nt_ref(nt, v, "block") >= 0 || call_plain_argc(c, v) != 0 ||
            !strbuf_any_str_mut(c, wn, comp_scope_of(c, w)) || !boxed_to_s_recv_ok(c, hat, r)) continue;
        if (lift_poly_read(c, hat, &lifted, r)) round = changed = 1;
      }
    /* `@s = x` (or `@@s`, `$s`) where the program appends to that variable
       (`@s << y`, or a read of it lifted for a parameter appended to): the
       variable is another name for x's String, as `y = x` is, so x is
       lifted and a parameter x pulls its callers in. Left as a copy, the
       append landed in the variable's String only, the caller's never saw
       it, and nothing refused. */
    static const NodeKind skinds[3][2] = {
      { NK_InstanceVariableWriteNode, NK_InstanceVariableReadNode },
      { NK_ClassVariableWriteNode, NK_ClassVariableReadNode },
      { NK_GlobalVariableWriteNode, NK_GlobalVariableReadNode } };
    for (int sk = 0; sk < 3; sk++) {
      PolyStoreApp app_tab = { NULL, NULL, 0, 0 };
      int built = 0;
      NT_FOREACH_KIND(nt, skinds[sk][0], w) {
        int v = nt_ref(nt, w, "value");
        const char *in = nt_str(nt, w, "name");
        if (v < 0 || !in || nt_kind(nt, v) != NK_LocalVariableReadNode || comp_poly_strbuf_lift_stored(c, v)) continue;
        int wp = poly_store_place(c, w, skinds[sk][0], in);
        if (wp < 0) continue;
        if (!built) { poly_store_app_build(c, skinds[sk][1], &app_tab); built = 1; }
        if (!poly_store_appended(&app_tab, in, wp)) continue;
        if (lift_poly_read(c, hat, &lifted, v)) round = changed = 1;
      }
      free(app_tab.nm); free(app_tab.place);
    }
    /* `self.box = x` through an attr_writer, where the program appends to
       the attribute (`box << y`): the instance variable is another name for
       x's String, as in the stores above */
    {
      PolyStoreApp app_tab = { NULL, NULL, 0, 0 };
      int built = 0;
      NT_FOREACH_KIND(nt, NK_CallNode, w) {
        const char *wn = nt_str(nt, w, "name");
        char base[256];
        if (!setter_base_name(wn, base, sizeof base)) continue;
        int wc; const int *wv = nt_call_args(nt, w, &wc);
        if (wc != 1 || nt_kind(nt, wv[0]) != NK_LocalVariableReadNode || comp_poly_strbuf_lift_stored(c, wv[0])) continue;
        int wp = poly_attr_place(c, w, base, 1);
        if (wp < 0) continue;
        if (!built) { poly_store_app_build(c, NK_InstanceVariableReadNode, &app_tab); built = 1; }
        if (!poly_store_appended(&app_tab, base, wp)) continue;
        if (lift_poly_read(c, hat, &lifted, wv[0])) round = changed = 1;
      }
      free(app_tab.nm); free(app_tab.place);
    }
    /* `def yl(v) = yield(v)` called `yl(x) { |t| t << s }`: the block's
       parameter is another name for the caller's variable. A `b.call(v)` on
       the method's own `&b` is spliced as the yield is. */
    for (int pass = 0; pass < 2; pass++) NT_FOREACH_KIND(nt, pass ? NK_CallNode : NK_YieldNode, y) {
      Scope *m = comp_scope_of(c, y);
      if (!m || !m->name || !m->yields || !hat->ok) continue;
      if (pass && !poly_spliced_block_call(c, m, y)) continue;
      int mi = (int)(m - c->scopes);
      int ac; const int *av = nt_call_args(nt, y, &ac);
      for (int k = 0; k < ac; k++) {
        NodeKind ak = nt_kind(nt, av[k]);
        if (ak == NK_SplatNode || ak == NK_KeywordHashNode) break;
        if (ak != NK_LocalVariableReadNode) continue;
        int pj = an_param_idx(m, nt_str(nt, av[k], "name"));
        LocalVar *q = pj >= 0 ? scope_local(m, m->pnames[pj]) : NULL;
        if (!q || !q->is_param || q->is_block_param || q->type != TY_POLY) continue;
        for (int e = hat->head[mi]; e >= 0; e = hat->enext[e]) {
          int u = hat->enode[e], blk = nt_ref(nt, u, "block");
          if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
          const char *bp = block_param_name(c, blk, k);
          Scope *bs = bp ? comp_scope_of(c, blk) : NULL;
          LocalVar *t = bs ? scope_local(bs, bp) : NULL;
          if (!t || t->type != TY_POLY || !poly_var_appended(c, &lifted, bp, bs)) continue;
          if (lift_poly_read(c, hat, &lifted, arg_layout_param_node(c, m, u, pj, NULL)))
            round = changed = 1;
        }
      }
    }
  }
  sb_mut_tab_free(&lifted);
  return changed;
}

static int spread_string_reads(Compiler *c, Scope *m, int call, int pj, int *out, int *direct, int cap);
static int dyn_pull_arg(Compiler *c, int a, int mark_read);
static int fwd_poly_param_handed_on(Compiler *c, int mi, int pj, int depth);
/* Plain local `vn` of scope `vs` handed to a parameter that is the shared
   handle: the local takes the handle too, so the callee's appends are its
   String's. Answers 1 when it changed anything. */
static int pull_local_into_handle(Compiler *c, LocalVar *alv, const char *vn, Scope *vs) {
  /* already the handle: nothing below changes, and the shape check
     walks the scope's calls, once per call site and per round */
  if (!alv || (alv->type == TY_STRBUF && alv->str_shared)) return 0;
  if (!strbuf_slot_eligible_shape(c, vn, vs, alv)) return 0;
  if (alv->type != TY_UNKNOWN && alv->type != TY_STRING && alv->type != TY_STRBUF) return 0;
  lv_set_type(alv, TY_STRBUF); { alv->str_shared = 1; comp_touch_scope(alv->owner); }
  return 1;
}
/* An argument handed to a parameter that is the handle, or to a POLY one
   appended to in place, is lifted or marked to match: a parameter that is the
   handle pulls every call site's plain-local argument into the shared set (so
   its own caller still observes the mutation); a POLY one has its boxed
   arguments lifted into the handle. */
int pull_args_into_handle_params(Compiler *c,
                                        const HandleArgTab *hat) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  /* the call-site chain is what makes this pass affordable; with no table
     there is nothing to walk, and promoting nothing is the safe answer */
  if (!hat->ok) return 0;
  for (int mi2 = 1; mi2 < c->nscopes; mi2++) {
    Scope *m2 = &c->scopes[mi2];
    if (!m2->name || m2->nparams <= 0) continue;
    for (int pj = 0; pj < m2->nparams; pj++) {
      if (!m2->pnames[pj]) continue;
      LocalVar *pp = scope_local(m2, m2->pnames[pj]);
      if (!pp) continue;
      int is_handle = (pp->is_param && pp->type == TY_STRBUF && pp->str_shared);
      /* A POLY parameter the callee mutates in place takes the same pull: the
         call sites disagreed on the argument's shape (a reader here, a hash
         element there), so inference widened the parameter instead of making
         it a handle. A handle arriving at one call site still means every
         other call site has to hand one over -- boxed as a plain string, the
         plain local was copied and the caller never saw the append. */
      int poly_mut = (pp->is_param && pp->type == TY_POLY &&
                      ((pp->poly_lift & POLY_LIFT_APPENDED) || an_param_mutated_in_place(c, mi2, pj) ||
                       an_poly_param_yielded_lent(c, mi2, pj) ||
                       fwd_poly_param_handed_on(c, mi2, pj, 0)));
      if (poly_mut && !(pp->poly_lift & POLY_LIFT_APPENDED)) { pp->poly_lift |= POLY_LIFT_APPENDED; changed = 1; }
      if (!is_handle && !poly_mut) continue;
      /* pull the remaining plain-local args into the shared set */
      for (int e = hat->head[mi2]; e >= 0; e = hat->enext[e]) {
        int u = hat->enode[e];
        int an2 = arg_layout_param_node(c, m2, u, pj, NULL);
        if (an2 < 0) {
          int sr[32], sd[32];
          int ns = spread_string_reads(c, m2, u, pj, sr, sd, 32);
          for (int i = 0; i < ns; i++) if (dyn_pull_arg(c, sr[i], sd[i])) changed = 1;
          continue;
        }
        if (nt_kind(nt, an2) == NK_LocalVariableReadNode) {
          const char *vn2 = nt_str(nt, an2, "name");
          Scope *vs2 = vn2 ? comp_scope_of(c, an2) : NULL;
          LocalVar *alv = vs2 ? scope_local(vs2, vn2) : NULL;
          /* A POLY variable -- a local, a parameter, a block's parameter --
             holds a boxed value, and a plain String in the box is a copy: the
             callee appended to its own and the caller's variable kept the old
             String (#6179). Its read is lifted instead: a plain String it
             holds becomes the handle and is stored back before the call
             (sp_poly_strbuf_lift), so both sides hold the one String. A
             method's own POLY parameter handed on this way is appended to as
             much as one it appends to itself, so its callers are pulled in
             on the next round (poly_lift). */
          if (alv && alv->type == TY_POLY) {
            if (comp_poly_strbuf_lift_stored(c, an2) || !poly_var_may_hold_string(c, hat, vn2, vs2, 0)) continue;
            comp_mark_poly_strbuf_lift(c, an2, 1); changed = 1;
            if (alv->is_param && !alv->is_block_param && an_param_idx(vs2, vn2) >= 0 &&
                !(alv->poly_lift & POLY_LIFT_APPENDED)) {
              alv->poly_lift |= POLY_LIFT_APPENDED; changed = 1;
            }
            continue;
          }
          /* The argument is this method's OWN parameter, being passed on:
             `def via(k, y) k.take(y) end`. It has to become a handle for the
             same reason the callee's did, and then this loop's next round
             reaches via's own call sites, so the chain carries however deep it
             runs. strbuf_slot_eligible_shape turns parameters away -- that is
             what defers them to this pass -- so the shape check does not
             apply to them here (#4363). */
          if (alv && alv->is_param && !alv->is_block_param &&
              an_param_idx(vs2, vn2) >= 0 &&
              (alv->type == TY_UNKNOWN || alv->type == TY_STRBUF)) {
            if (alv->type == TY_UNKNOWN) {
              lv_set_type(alv, TY_STRBUF); { alv->str_shared = 1; comp_touch_scope(alv->owner); }
              changed = 1;
            }
            continue;
          }
          if (pull_local_into_handle(c, alv, vn2, vs2)) changed = 1;
        }
        else if (nt_kind(nt, an2) == NK_InstanceVariableReadNode && comp_ntype(c, an2) == TY_POLY) {
          /* a POLY ivar boxes a plain String as a copy too: its read is
             lifted as a POLY local's is */
          if (lift_poly_read(c, hat, NULL, an2)) changed = 1;
        }
        else if (nt_kind(nt, an2) == NK_InstanceVariableReadNode) {
          const char *vn2 = nt_str(nt, an2, "name");
          int cid2 = vn2 ? comp_ivar_owner(c, an2) : -1;
          if (cid2 >= 0 && strbuf_ivar_mut_kind(c, cid2, vn2) >= 0)
            if (strbuf_promote_ivar(c, cid2, vn2)) changed = 1;
          /* into a boxed parameter, or a handle one a gathering call binds
             out of an Array of boxes, the read boxes the handle itself (its
             mark, as a container store's); unmarked, the box held a copy */
          int iv4 = cid2 >= 0 ? comp_ivar_index(&c->classes[cid2], vn2) : -1;
          if ((pp->type == TY_POLY || (pp->type == TY_STRBUF && pp->str_shared)) &&
              iv4 >= 0 && c->classes[cid2].ivar_str_shared[iv4] && !comp_strbuf_box_stored(c, an2)) {
            comp_set_strbuf_box(c, an2, 1);
            comp_sn_retype(c, an2, TY_STRBUF);
            changed = 1;
          }
        }
        /* a global holding the handle (--share-strings) hands it over as an
           ivar's read does */
        else if (repr_static_read_kind(nt_kind(nt, an2)) &&
                 repr_static_share(c, an2) &&
                 (pp->type == TY_POLY || repr_of_slot(c, pp).share) && !comp_strbuf_box_stored(c, an2)) {
          comp_set_strbuf_box(c, an2, 1);
          comp_sn_retype(c, an2, TY_STRBUF);
          changed = 1;
        }
        /* `K.new(obj.reader)`: the reader has to hand out the HANDLE, or the
           new holder and `obj` walk away with two strings. The P5 rule makes
           exactly this mark, but only ever looked at a local write. Marking
           alone is not enough here: this pass runs after the node-type cache
           is finalized, and comp_ntype answers from the cache, so the caller
           would build a `const char *` temp out of an `sp_String *`. The
           cached type is corrected with the mark, which is what makes the two
           agree (#4363). */
        else if (nt_kind(nt, an2) == NK_CallNode) {
          char ivbuf2[300]; int defc2 = -1;
          const char *ivn2 = an_reader_ivar_of(c, an2, &defc2, ivbuf2, sizeof ivbuf2);
          if (ivn2 && defc2 >= 0 && strbuf_ivar_mut_kind(c, defc2, ivn2) >= 0) {
            if (strbuf_promote_ivar(c, defc2, ivn2)) changed = 1;
            int iv3 = comp_ivar_index(&c->classes[defc2], ivn2);
            if (iv3 >= 0 && c->classes[defc2].ivar_str_shared[iv3] &&
                !comp_strbuf_box_stored(c, an2)) {
              comp_set_strbuf_box(c, an2, 1);
              comp_sn_retype(c, an2, TY_STRBUF);
              changed = 1;
            }
          }
        }
      }
    }
  }
  /* A `super` is a call site the table does not list: what it hands the
     parent's parameter is pulled in as a call's argument is (a POLY
     variable lifted, a plain local joined to the handle). */
  for (int pass = 0; pass < 2; pass++) {
    NodeKind sk = pass ? NK_ForwardingSuperNode : NK_SuperNode;
    for (int q = comp_kind_first(c, sk); q >= 0; q = comp_kind_next(c, q)) {
      if (nt_kind(nt, q) != sk) continue;
      Scope *s = comp_scope_of(c, q);
      if (!s || !s->name || s->class_id < 0) continue;
      int mi = cplan_super_target(c, q, s, NULL);
      if (mi < 0) continue;
      Scope *pm = &c->scopes[mi];
      for (int j = 0; j < pm->nparams; j++) {
        int pi = -1, an = -1;
        if (pass) pi = zsuper_param_source(c, s, pm, j);
        else {
          an = arg_layout_param_node(c, pm, q, j, NULL);
          if (an >= 0 && nt_kind(nt, an) == NK_LocalVariableReadNode)
            pi = an_param_idx(s, nt_str(nt, an, "name"));
          else an = -1;
        }
        if (!pm->pnames[j]) continue;
        /* A POLY parent parameter appended to in place takes a POLY variable
           the super hands it the way a call's does: the read is lifted into
           the handle (a bare super lifts this method's parameter itself), and
           a parameter of this method handed on is appended to as well, so
           its callers are pulled in on the next round. */
        LocalVar *pdst = scope_local(pm, pm->pnames[j]);
        if (pdst && pdst->is_param && pdst->type == TY_POLY && (pdst->poly_lift & POLY_LIFT_APPENDED)) {
          const char *vn3 = pass ? (pi >= 0 ? s->pnames[pi] : NULL) : (an >= 0 ? nt_str(nt, an, "name") : NULL);
          Scope *vs3 = pass ? s : (an >= 0 ? comp_scope_of(c, an) : NULL);
          LocalVar *v3 = vn3 && vs3 ? scope_local(vs3, vn3) : NULL;
          if (v3 && v3->type == TY_POLY && poly_var_may_hold_string(c, hat, vn3, vs3, 0)) {
            if (!pass && !comp_poly_strbuf_lift_stored(c, an)) { comp_mark_poly_strbuf_lift(c, an, 1); changed = 1; }
            if (pass && v3->is_param && !(v3->poly_lift & POLY_LIFT_ZSUPER)) {
              v3->poly_lift |= POLY_LIFT_ZSUPER; changed = 1;
            }
            if (v3->is_param && !v3->is_block_param && an_param_idx(vs3, vn3) >= 0 &&
                !(v3->poly_lift & POLY_LIFT_APPENDED)) {
              v3->poly_lift |= POLY_LIFT_APPENDED; changed = 1;
            }
          }
        }
        /* a plain local `super(v)` hands the parent's handle parameter is
           pulled in as a call's argument is */
        if (pi < 0 && an >= 0 && pdst && pdst->is_param && pdst->type == TY_STRBUF && pdst->str_shared) {
          const char *vn3 = nt_str(nt, an, "name");
          Scope *vs3 = comp_scope_of(c, an);
          LocalVar *v3 = vs3 ? scope_local(vs3, vn3) : NULL;
          if (v3 && !v3->is_param && !v3->is_block_param && pull_local_into_handle(c, v3, vn3, vs3)) changed = 1;
        }
      }
    }
  }
  return changed;
}

/* ---- A String handed to a proc, a lambda or a Method (#6179) ----------

   `f.call(s)`, `f.(s)`, `f[s]`, `f === s` and `m.call(s)` go through one
   type-erased entry: the caller boxes each argument into _sp_proc_poly_args
   and lays its plain value beside it in the sp_int slot, and the target
   reads whichever its parameter's type wants. A plain String went over as
   its bytes either way, so a target that appended to it grew a copy, and
   the caller's String never changed where CRuby changes the one object both
   names hold.

   A String variable handed to such a call becomes the shared handle (#3227)
   when a target the call can reach appends to the parameter it binds; the
   call then boxes the handle, and the target's parameter reads the box and
   appends to it in place. The question is asked per target, not per
   program, as Matz ruled on #6179: a proc in a hot loop that only reads its
   String keeps the plain `const char *`, and so does every caller of it.

   A call's targets are what its receiver can hold:
   - a proc literal (`->`, `lambda {}`, `proc {}`, `Proc.new {}`) or a block
     a method keeps as `&blk`: the body appends to the parameter (`<<`,
     concat, insert, a `!` method, ...) or hands it on to a user method whose
     parameter there is lent, the handle, or appended to;
   - `method(:m)` / `obj.method(:m)` / `public_method`, and `to_proc` of
     one: the method it names;
   - a local: every value written to it; a method's `&blk`: the blocks its
     call sites pass.
   Anything else is unknown, and an unknown target counts as appending only
   when the program has some target that appends at all, so a program with
   none keeps its C. */

#define DYN_ARGS 16            /* the proc-call ABI's cap (sp_int[16]) */
#define DYN_DONE 0x80000000u   /* memo entry computed this pass */

/* Per pass, what each proc literal, kept block and method does with its
   positional parameters: bits 0-15 appended, bits 16-29 read for more than
   their bytes (kept, returned, handed on; a position past 13 always counts
   as kept). The answers depend on parameter
   types the fixpoint is still settling, so the memo is thrown away at the
   start of every pass; within one pass each body is walked once, however
   many call sites reach it. */
static struct {
  unsigned *lit;      /* per node: a proc literal or a block */
  unsigned *meth;     /* per scope: a method */
  unsigned *blk;      /* per scope: the blocks its call sites pass as `&blk` */
  int nlit, nscope;
  int any;            /* -1 not asked yet, else "some target appends" */
  ANameHash bnames;   /* call names that pass a block, and their calls */
  int *bhead, *bnext, bcap, bn, bbuilt;
  int *bnode;
  ANameHash snames;   /* method names, and the scopes of each (snext chains) */
  int *shead, *snext, sbuilt;
  int fresh;          /* 0 once analysis has changed types since the memo filled */
  unsigned *ctor;     /* per scope: an initialize's appended and kept parameters (ctor_append_bits) */
  int ctor_any;       /* -1 not asked yet, else "some initialize parameter is the handle" */
  int kw_any;         /* -1 not asked yet, else "some target appends to a keyword parameter" */
  /* dyn_may_callable's memos: 0 not asked, 1 never a proc, 2 may be, 3 being asked */
  unsigned char *callable; /* per node */
  unsigned char *pcall;    /* per scope and positional parameter */
  /* dyn_param_appended's memo, per scope and positional parameter: 0 not
     asked, 1 no, 2 yes, 3 being asked */
  unsigned char *papp;
  unsigned char *rcall;    /* per scope: what it returns */
  /* and its indexes, built once per pass: every call by name, every return
     by scope, the names a Symbol or String argument spells, and whether
     the program reaches methods by a name it computes */
  ANameHash cnames;
  int *chead, *cnext, *rhead, *rnext, ccap, ibuilt, icount, open_names, returns_open;
  ANameHash lnames;
  unsigned char *litpost; /* per node: 0 not asked, 1 no post appended, 2 a post appended (dyn_lit_post_app) */
  unsigned char *blkpost; /* per scope: the same for the blocks its call sites pass as `&blk` */
  /* dyn_call_target_mi's memo: per call, its method and the edit count it
     was asked at (+1, 0 for none), kept while the table and the scopes are
     the ones it was filled for */
  int *tgt;
  unsigned long *tgt_at;
  unsigned tgt_ver;
  int tgt_count, tgt_nscopes;
} g_dyn;

static void dyn_memo_reset(Compiler *c) {
  free(g_dyn.lit); free(g_dyn.meth); free(g_dyn.blk); free(g_dyn.ctor);
  free(g_dyn.callable); free(g_dyn.pcall); free(g_dyn.papp); free(g_dyn.rcall);
  anh_free(&g_dyn.cnames); anh_free(&g_dyn.lnames);
  free(g_dyn.chead); free(g_dyn.cnext); free(g_dyn.rhead); free(g_dyn.rnext);
  free(g_dyn.litpost); free(g_dyn.blkpost);
  anh_free(&g_dyn.bnames);
  free(g_dyn.bhead); free(g_dyn.bnext); free(g_dyn.bnode);
  anh_free(&g_dyn.snames); free(g_dyn.shead); free(g_dyn.snext);
  free(g_dyn.tgt); free(g_dyn.tgt_at); g_dyn.tgt = NULL; g_dyn.tgt_at = NULL;
  memset(&g_dyn, 0, sizeof g_dyn);
  g_dyn.nlit = c->nt->count;
  g_dyn.nscope = c->nscopes;
  g_dyn.lit = (unsigned *)sp_xcalloc((size_t)g_dyn.nlit + 1, sizeof(unsigned));
  g_dyn.meth = (unsigned *)sp_xcalloc((size_t)g_dyn.nscope + 1, sizeof(unsigned));
  g_dyn.blk = (unsigned *)sp_xcalloc((size_t)g_dyn.nscope + 1, sizeof(unsigned));
  g_dyn.ctor = (unsigned *)sp_xcalloc((size_t)g_dyn.nscope + 1, sizeof(unsigned));
  g_dyn.callable = (unsigned char *)sp_xcalloc((size_t)g_dyn.nlit + 1, 1);
  g_dyn.pcall = (unsigned char *)sp_xcalloc(((size_t)g_dyn.nscope + 1) * DYN_ARGS, 1);
  g_dyn.papp = (unsigned char *)sp_xcalloc(((size_t)g_dyn.nscope + 1) * DYN_ARGS, 1);
  g_dyn.rcall = (unsigned char *)sp_xcalloc((size_t)g_dyn.nscope + 1, 1);
  g_dyn.litpost = (unsigned char *)sp_xcalloc((size_t)g_dyn.nlit + 1, 1);
  g_dyn.blkpost = (unsigned char *)sp_xcalloc((size_t)g_dyn.nscope + 1, 1);
  if (!g_dyn.lit || !g_dyn.meth || !g_dyn.blk || !g_dyn.ctor || !g_dyn.callable || !g_dyn.pcall || !g_dyn.papp || !g_dyn.rcall ||
      !g_dyn.litpost || !g_dyn.blkpost) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  g_dyn.any = -1;
  g_dyn.ctor_any = -1;
  g_dyn.kw_any = -1;
  g_dyn.fresh = 1;
}

/* an_call_target_mi, kept per call: what it reads (the call's name and
   receiver, the receiver's type, the methods and scopes) stays while no
   type moved (comp_ty_edits), the table is the one it was asked of and no
   scope was added. A yield of a spliced method asks it of every call of the
   method's name, once per yield: at 400 classes each with its own yielding
   method and calls, a quarter of a million asks of 800 answers. */
static int dyn_call_target_mi(Compiler *c, int u) {
  const NodeTable *nt = c->nt;
  if (u < 0 || u >= nt->count) return an_call_target_mi(c, u);
  if (!g_dyn.tgt || g_dyn.tgt_count != nt->count || g_dyn.tgt_ver != nt->version || g_dyn.tgt_nscopes != c->nscopes) {
    free(g_dyn.tgt); free(g_dyn.tgt_at);
    g_dyn.tgt = sp_xmalloc(sizeof(int) * (size_t)nt->count);
    g_dyn.tgt_at = sp_xcalloc((size_t)nt->count, sizeof(unsigned long));
    g_dyn.tgt_count = nt->count; g_dyn.tgt_ver = nt->version; g_dyn.tgt_nscopes = c->nscopes;
  }
  if (g_dyn.tgt_at[u] == comp_ty_edits + 1) return g_dyn.tgt[u];
  int mi = an_call_target_mi(c, u);
  g_dyn.tgt[u] = mi; g_dyn.tgt_at[u] = comp_ty_edits + 1;
  return mi;
}

/* A proc-creating node: a lambda literal, or proc / lambda / Proc.new with
   a literal block. */
static int dyn_is_proc_literal(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_LambdaNode) return 1;
  if (k != NK_CallNode) return 0;
  const char *nm = nt_str(nt, n, "name");
  int b = nt_ref(nt, n, "block");
  if (!nm || b < 0 || nt_kind(nt, b) != NK_BlockNode) return 0;
  int r = nt_ref(nt, n, "receiver");
  if (r < 0) return is_proc_constructor(nm);
  return sp_streq(nm, "new") && nt_kind(nt, r) == NK_ConstantReadNode &&
         nt_str(nt, r, "name") && sp_streq(nt_str(nt, r, "name"), "Proc");
}

/* The lambda desugar_block_capture_wrap wraps an inlined block's body in,
   `{ |a| ->(__cap_a) { body }.call(a) }`, so a proc the body makes captures
   a fresh cell per iteration: Spinel's own, called where it is made, with
   the block's own parameter. It is no dynamic call of the program's and no
   target one can reach: a String in it binds as it did before the wrap
   (#6179 leaves it alone; sharing it is the block parameter's question). */
static int dyn_cap_wrapper(Compiler *c, int n) {
  return n >= 0 && nt_kind(c->nt, n) == NK_LambdaNode && nt_int(c->nt, n, "cap_iife", 0);
}

/* A String method that answers a new value and keeps nothing of its
   receiver: a parameter only ever the receiver of these (or printed, or
   interpolated) is read for its bytes alone, so the caller may hand it the
   live bytes of a handle rather than a copy. Anything not listed counts as
   keeping it (`to_s`, `itself` and `freeze` answer the receiver itself). With
   a Regexp argument (rx) all but `match?` leave the receiver's bytes in the
   match globals (`$~`, the captures), which read them after the String grows:
   such a call keeps its receiver. */
static int dyn_pure_read_name(const char *n, int rx) {
  static const char *const R[] = {
    "size", "length", "bytesize", "empty?", "==", "!=", "eql?", "<=>", "=~", "match?",
    "start_with?", "end_with?", "include?", "index", "rindex", "count", "getbyte", "ord",
    "upcase", "downcase", "capitalize", "swapcase", "reverse", "strip", "lstrip", "rstrip",
    "chomp", "chop", "chars", "bytes", "lines", "split", "to_i", "to_f", "to_sym", "hash",
    "inspect", "+", "*", "%", "[]", "slice", "center", "ljust", "rjust", "tr", "delete",
    "squeeze", "sub", "gsub", "scan", "unpack", "unpack1", "sum", "casecmp", "casecmp?",
    "ascii_only?", "valid_encoding?", "each_char", "each_byte", "hex", "oct", NULL };
  static const char *const NOGLOBALS[] = { "match?", NULL };
  for (int i = 0; n && R[i]; i++) {
    if (!sp_streq(n, R[i])) continue;
    for (int g = 0; rx && NOGLOBALS[g]; g++) if (sp_streq(n, NOGLOBALS[g])) rx = 0;
    return !rx;
  }
  return 0;
}

static int dyn_name_at(const char **pn, int np, const char *vn) {
  for (int k = 0; vn && k < np; k++) if (pn[k] && sp_streq(pn[k], vn)) return k;
  return -1;
}
/* Which of the names pn[0..np) a body appends to (*app) and reads for more
   than its bytes (*kept). A name handed on to a user method whose parameter
   there is lent or appended to (dyn_param_appended) counts as appended too:
   the method appends to the one String. */
static int dyn_scopes_named(Compiler *c, const char *nm);
static void dyn_body_scan(Compiler *c, int node, const char **pn, int np, unsigned *app, unsigned *kept);
static int dyn_method_nreq(Compiler *c, Scope *m);
/* Does the code under node hand the method's parameters on unnamed: a
   zsuper, or `...`? */
static int dyn_forwards_params(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_class_mod_def_kind(k)) return 0;
  if (k == NK_ForwardingSuperNode || k == NK_ForwardingArgumentsNode) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (dyn_forwards_params(c, _ch)) return 1; }
  return 0;
}
/* Is parameter j of method mi lent, the handle, or appended to? The share
   rule makes every String parameter the handle, so for a leading positional
   one the body decides: a parameter it only reads for its bytes (a pure
   reader's receiver, printed, interpolated) is not appended to. One it
   appends to, hands on, stores, returns or forwards unnamed is. */
static int dyn_param_appended(Compiler *c, int mi, int j) {
  Scope *m = &c->scopes[mi];
  LocalVar *q = j < m->nparams && m->pnames[j] ? scope_local(m, m->pnames[j]) : NULL;
  if (!q) return 0;
  if (an_param_mutated_in_place(c, mi, j) ||
      (q->type == TY_POLY && (q->poly_lift & POLY_LIFT_APPENDED)))
    return 1;
  if (q->type != TY_STRBUF || !q->str_shared) return 0;
  if (mi >= g_dyn.nscope || j >= DYN_ARGS || j >= dyn_method_nreq(c, m) || m->def_node < 0 || m->body < 0)
    return 1;
  unsigned char *p = &g_dyn.papp[(size_t)mi * DYN_ARGS + (size_t)j];
  if (*p) return *p != 1;
  /* a hand-on that comes back here is counted by the read that hands on */
  *p = 3;
  const char *pn[1] = { m->pnames[j] };
  unsigned app = 0, kept = 0;
  dyn_body_scan(c, m->body, pn, 1, &app, &kept);
  int r = app || kept || dyn_forwards_params(c, m->body);
  g_dyn.papp[(size_t)mi * DYN_ARGS + (size_t)j] = r ? 2 : 1;
  return r;
}
/* Does call `call` into method mi bind argument `arg` to a parameter the
   method appends to? The argument is placed by the call's own layout
   (arg_layout_param_node), so a splat or a keyword ahead of it does not
   shift it onto another parameter. An argument the layout cannot place (it
   rides a splat's positions) counts when any parameter of the method is
   appended to. */
static int dyn_scope_appends_arg(Compiler *c, int mi, int call, int arg) {
  Scope *m = &c->scopes[mi];
  int any = 0;
  for (int j = 0; j < m->nparams; j++) {
    int an = arg_layout_param_node(c, m, call, j, NULL);
    if (an == arg) return dyn_param_appended(c, mi, j);
    if (!any && dyn_param_appended(c, mi, j)) any = 1;
  }
  const NodeTable *nt = c->nt;
  int ac; const int *av = nt_call_args(nt, call, &ac);
  return nt_argv_has_splat(nt, av, ac) ? any : 0;
}
/* Does a call in a proc's or method's body hand the argument `arg` on to a
   user method that appends to the parameter it binds? The callee is the one
   the receiver names: self's class for a bare call, an object's class, a
   class constant's class method. A receiver the analysis cannot pin (a boxed
   value, a method's value) may be any method of the name, and counts when
   one of them appends to what the argument binds; a read-only method of the
   name does not. A typed builtin receiver is not a user method's. */
static int dyn_call_hands_on(Compiler *c, int call, const char *un, int ur, int arg) {
  const NodeTable *nt = c->nt;
  int mi = -1;
  if (ur < 0 || nt_kind(nt, ur) == NK_SelfNode) {
    Scope *encl = comp_scope_of(c, call);
    if (encl && encl->class_id >= 0)
      mi = call_target(c, call, encl->class_id, un, encl->is_cmethod ? CT_CMETHOD : 0, NULL);
  }
  else {
    NodeKind rk = nt_kind(nt, ur);
    TyKind rt = comp_ntype(c, ur);
    int ci = (nt_is_const_ref_kind(rk)) && key_name(c, ur)
               ? const_node_class_index(c, ur) : -1;
    if (ci >= 0) mi = call_target(c, call, ci, un, CT_CMETHOD, NULL);
    else if (ty_is_object(rt)) mi = call_target(c, call, ty_object_class(rt), un, 0, NULL);
    else if (!ty_is_untyped(rt)) return 0;
  }
  if (mi >= 0) return dyn_scope_appends_arg(c, mi, call, arg);
  for (int m = dyn_scopes_named(c, un); m >= 0; m = g_dyn.snext[m])
    if (dyn_scope_appends_arg(c, m, call, arg)) return 1;
  return 0;
}
/* An index assignment (`x[i] = v`) that cannot be a String's. `[]=` is on the
   String-mutator table because `s[0] = "a"` rewrites a String, but the name is
   every container's too, and a block parameter carries no type to ask: a
   kept block doing `acc[:k] = 1` on a Hash was counted as "appends to the
   String it is handed", and from then on every unresolved String `yield` in
   the program was refused -- including ones in the bundled net/http -- for a
   String nothing ever touched. String#[]= takes an Integer, Range, String or
   Regexp index and a String value, so a Symbol index, or a value that is
   written as a literal of another class, says the receiver is not a String. */
static int dyn_index_write_not_string(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  int a = nt_ref(nt, node, "arguments"), ac = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  if (ac < 2) return 0;
  for (int i = 0; i < ac - 1; i++)
    if (nt_kind(nt, av[i]) == NK_SymbolNode) return 1;
  switch (nt_kind(nt, av[ac - 1])) {
  case NK_IntegerNode: case NK_FloatNode: case NK_SymbolNode:
  case NK_TrueNode: case NK_FalseNode: case NK_NilNode:
  case NK_ArrayNode: case NK_HashNode:
    return 1;
  default:
    break;
  }
  /* a value the inference already settled as a non-String scalar */
  TyKind vt = comp_ntype(c, av[ac - 1]);
  if (vt == TY_INT || vt == TY_FLOAT || vt == TY_BOOL) return 1;
  /* the receiver itself, when the inference knows it for a container: the
     memo of `each_with_object({}) { |pair, result| result[k] = v }` is a
     Hash whatever `k` and `v` are */
  int ur = nt_ref(nt, node, "receiver");
  TyKind rt = ur >= 0 ? comp_ntype(c, ur) : TY_UNKNOWN;
  return ty_is_hash(rt) || ty_is_array(rt);
}

/* `recv.each_with_object(<memo>)` whose memo is spelled as a container: a
   Hash or Array literal, or `Hash.new` / `Array.new` (with or without
   arguments or a default block). */
static int dyn_memo_is_container(Compiler *c, int call, const char *nm) {
  const NodeTable *nt = c->nt;
  /* by the time this runs the call may already be the Enumerable desugar
     (`__enum_each_with_object__N(recv, memo)`); the memo is the last
     argument either way */
  if (!nm || (!sp_streq(nm, "each_with_object") && strncmp(nm, "__enum_each_with_object", 23) != 0)) return 0;
  int ac; const int *av = nt_call_args(nt, call, &ac);
  if (ac < 1) return 0;
  int memo = av[ac - 1];
  NodeKind k = nt_kind(nt, memo);
  if (k == NK_HashNode || k == NK_ArrayNode) return 1;
  if (k != NK_CallNode) return 0;
  const char *mn = nt_str(nt, memo, "name");
  int r = nt_ref(nt, memo, "receiver");
  if (!mn || !sp_streq(mn, "new") || r < 0 || nt_kind(nt, r) != NK_ConstantReadNode) return 0;
  const char *cn = nt_str(nt, r, "name");
  return cn && (sp_streq(cn, "Hash") || sp_streq(cn, "Array"));
}

static void dyn_body_scan(Compiler *c, int node, const char **pn, int np, unsigned *app, unsigned *kept) {
  const NodeTable *nt = c->nt;
  if (node < 0) return;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_class_mod_def_kind(k)) return;
  if (k == NK_LocalVariableReadNode) {
    int j = dyn_name_at(pn, np, nt_str(nt, node, "name"));
    if (j >= 0) *kept |= 1u << j;
    return;
  }
  /* `"#{t}"` copies the bytes */
  if (k == NK_EmbeddedStatementsNode) {
    int st = nt_ref(nt, node, "statements"), sn = 0;
    const int *sv = st >= 0 ? nt_arr(nt, st, "body", &sn) : NULL;
    if (sn == 1 && nt_kind(nt, sv[0]) == NK_LocalVariableReadNode &&
        dyn_name_at(pn, np, nt_str(nt, sv[0], "name")) >= 0) return;
  }
  int skip_recv = -1;
  if (k == NK_CallNode) {
    const char *un = nt_str(nt, node, "name");
    int ur = nt_ref(nt, node, "receiver");
    /* `(+t) << x` appends to t: unary plus answers the receiver itself unless frozen */
    int up = nt_paren_single(nt, ur);
    if (up >= 0 && up != ur && nt_kind(nt, up) == NK_CallNode && nt_str(nt, up, "name") &&
        sp_streq(nt_str(nt, up, "name"), "+@") && nt_ref(nt, up, "receiver") >= 0)
      ur = nt_ref(nt, up, "receiver");
    else if (ur >= 0 && nt_kind(nt, ur) == NK_CallNode && nt_str(nt, ur, "name") &&
             sp_streq(nt_str(nt, ur, "name"), "+@") && nt_ref(nt, ur, "receiver") >= 0)
      ur = nt_ref(nt, ur, "receiver");
    int j = ur >= 0 && nt_kind(nt, ur) == NK_LocalVariableReadNode
              ? dyn_name_at(pn, np, nt_str(nt, ur, "name")) : -1;
    if (j >= 0 && un && sp_streq(un, "[]=") && dyn_index_write_not_string(c, node)) skip_recv = ur;
    else if (j >= 0 && un && an_str_mutator_name(un)) { *app |= 1u << j; skip_recv = ur; }
    int a = nt_ref(nt, node, "arguments"), ac = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    int rx = 0;
    for (int i = 0; i < ac; i++)
      rx |= nt_kind(nt, av[i]) == NK_RegularExpressionNode || nt_kind(nt, av[i]) == NK_InterpolatedRegularExpressionNode ||
            comp_ntype(c, av[i]) == TY_REGEX;
    if (j >= 0 && dyn_pure_read_name(un, rx)) skip_recv = ur;
    for (int i = 0; i < ac; i++) {
      if (nt_kind(nt, av[i]) != NK_LocalVariableReadNode) continue;
      int ji = dyn_name_at(pn, np, nt_str(nt, av[i], "name"));
      if (ji < 0) continue;
      /* printed: the bytes are all that is read */
      if (ur < 0 && un && (is_text_print(un))) continue;
      *kept |= 1u << ji;
      if (un && dyn_call_hands_on(c, node, un, ur, av[i])) *app |= 1u << ji;
    }
    int nr = nt_num_refs(nt, node);
    for (int i = 0; i < nr; i++) {
      int ch = nt_ref_at(nt, node, i);
      if (ch == skip_recv || ch == a) continue;
      dyn_body_scan(c, ch, pn, np, app, kept);
    }
    /* the arguments, but for the ones settled above */
    for (int i = 0; i < ac; i++) {
      if (nt_kind(nt, av[i]) == NK_LocalVariableReadNode &&
          dyn_name_at(pn, np, nt_str(nt, av[i], "name")) >= 0) continue;
      dyn_body_scan(c, av[i], pn, np, app, kept);
    }
    return;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) dyn_body_scan(c, _ch, pn, np, app, kept); }
}


/* The locals of scope `sc` that a write under `node` makes another name for
   local `vn` (`t = vn`, `t = (vn << x)`), and that are never another String
   (an_local_pure_alias_of): up to `cap` into `out`. */
static int dyn_alias_writes(Compiler *c, int node, Scope *sc, const char *vn, const char **out, int cap, int n) {
  const NodeTable *nt = c->nt;
  if (node < 0 || n >= cap) return n;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_class_mod_def_kind(k)) return n;
  if (k == NK_LocalVariableWriteNode && comp_scope_of(c, node) == sc) {
    int sv = an_strbuf_alias_source(c, nt_ref(nt, node, "value"));
    const char *wn = nt_str(nt, node, "name");
    if (sv >= 0 && wn && nt_str(nt, sv, "name") && sp_streq(nt_str(nt, sv, "name"), vn) && !sp_streq(wn, vn) &&
        an_local_pure_alias_of(c, (int)(sc - c->scopes), wn, vn, 0))
      out[n++] = wn;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) n = dyn_alias_writes(c, _ch, sc, vn, out, cap, n); }
  return n;
}
static int dyn_lit_params(Compiler *c, int lit) {
  if (nt_kind(c->nt, lit) != NK_BlockNode) return a_proc_params_node(c, lit);
  int bp = nt_ref(c->nt, lit, "parameters");
  return bp >= 0 && nt_kind(c->nt, bp) == NK_BlockParametersNode ? nt_ref(c->nt, bp, "parameters") : -1;
}
/* The parameter call position k of a proc literal or a block binds whatever
   the count, or NULL: a required one, or an optional after them unless
   required parameters follow (as dyn_method_nreq counts a method's). The
   requireds alone left `proc { |t = nil| t << x }` appending to a copy. */
static const char *dyn_lit_param_name(Compiler *c, int lit, int k) {
  const char *pn = proc_param_name(c, lit, k);
  if (pn) return pn;
  const NodeTable *nt = c->nt;
  int pnode = dyn_lit_params(c, lit);
  int rn = 0, on = 0, sn = 0;
  if (pnode < 0) return NULL;
  nt_arr(nt, pnode, "requireds", &rn);
  const int *ov = nt_arr(nt, pnode, "optionals", &on);
  nt_arr(nt, pnode, "posts", &sn);
  return sn == 0 && k >= rn && k - rn < on ? nt_str(nt, ov[k - rn], "name") : NULL;
}
/* The memo entry of a proc literal or a block: its positional parameters
   that a position binds whatever the count (dyn_lit_param_name). */
static unsigned dyn_lit_bits(Compiler *c, int lit) {
  if (lit < 0 || lit >= g_dyn.nlit) return 0;
  if (g_dyn.lit[lit] & DYN_DONE) return g_dyn.lit[lit];
  const char *pn[DYN_ARGS]; int np = 0;
  while (np < DYN_ARGS && (pn[np] = dyn_lit_param_name(c, lit, np))) np++;
  unsigned app = 0, kept = 0;
  int body = nt_kind(c->nt, lit) == NK_BlockNode ? nt_ref(c->nt, lit, "body") : a_proc_body(c, lit);
  dyn_body_scan(c, body, pn, np, &app, &kept);
  /* An optional whose default is a required parameter (`->(x, y = x)`) is
     that parameter's String when the call omits it, so what the body does
     to it is done to the required one (promote_default_alias_params). */
  const NodeTable *nt = c->nt;
  int pnode = dyn_lit_params(c, lit);
  int on = 0; const int *ov = pnode >= 0 ? nt_arr(nt, pnode, "optionals", &on) : NULL;
  for (int o = 0; o < on; o++) {
    int dv = nt_ref(nt, ov[o], "value");
    int k = dv >= 0 && nt_kind(nt, dv) == NK_LocalVariableReadNode ? dyn_name_at(pn, np, nt_str(nt, dv, "name")) : -1;
    const char *on1[1] = { nt_str(nt, ov[o], "name") };
    if (k < 0 || !on1[0]) continue;
    unsigned oapp = 0, okept = 0;
    dyn_body_scan(c, body, on1, 1, &oapp, &okept);
    if (oapp) app |= 1u << k;
    if (okept) kept |= 1u << k;
  }
  /* A local that names a parameter (`t = x`, or a chain through one) is
     that parameter's String: an append through it is one to the parameter,
     as an_param_mutated_in_place counts it for a method's */
  for (int k = 0; k < np; k++) {
    if (app & (1u << k)) continue;
    const char *an[8]; int na = 0;
    an[na++] = pn[k];
    for (int i = 0; i < na && !(app & (1u << k)); i++) {
      const char *wn[8]; int nw = dyn_alias_writes(c, body, comp_scope_of(c, lit), an[i], wn, 8, 0);
      for (int j = 0; j < nw && na < 8; j++) {
        int seen = 0;
        for (int q = 0; q < na && !seen; q++) seen = sp_streq(an[q], wn[j]);
        if (seen) continue;
        an[na++] = wn[j];
        const char *on1[1] = { wn[j] };
        unsigned aapp = 0, akept = 0;
        dyn_body_scan(c, body, on1, 1, &aapp, &akept);
        if (aapp) { app |= 1u << k; break; }
      }
    }
  }
  g_dyn.lit[lit] = DYN_DONE | (app & 0xffffu) | ((kept & 0x3fffu) << 16);
  return g_dyn.lit[lit];
}
/* A post parameter of a proc literal or a block (`|*q, t|`, `|n = 0, t|`)
   binds by the call's count, not by a position of its own, so the entry
   above leaves it out. The post call position k binds in a call of n plain
   arguments (sp_proc_fill's distribution), or NULL. */
static const char *dyn_lit_post_name(Compiler *c, int lit, int k, int n) {
  const NodeTable *nt = c->nt;
  int pnode = dyn_lit_params(c, lit);
  if (pnode < 0 || k >= n) return NULL;
  int rn = 0, on = 0, sn = 0;
  nt_arr(nt, pnode, "requireds", &rn);
  nt_arr(nt, pnode, "optionals", &on);
  const int *sv = nt_arr(nt, pnode, "posts", &sn);
  if (sn == 0) return NULL;
  int ot, ps;
  block_fill(rn, on, sn, nt_ref(nt, pnode, "rest") >= 0, n, &ot, &ps);
  return k >= ps && k < ps + sn ? nt_str(nt, sv[k - ps], "name") : NULL;
}
/* Does the body of literal `lit` append to its parameter `pn`? */
static int dyn_lit_name_appended(Compiler *c, int lit, const char *pn) {
  const NodeTable *nt = c->nt;
  const char *on1[1] = { pn };
  unsigned app = 0, kept = 0;
  int body = nt_kind(nt, lit) == NK_BlockNode ? nt_ref(nt, lit, "body") : a_proc_body(c, lit);
  dyn_body_scan(c, body, on1, 1, &app, &kept);
  return app != 0;
}
/* Does literal `lit` append to any of its post parameters? Memoized per
   pass, as its entry is. */
static int dyn_lit_post_app(Compiler *c, int lit) {
  const NodeTable *nt = c->nt;
  if (lit < 0 || lit >= g_dyn.nlit) return 0;
  if (g_dyn.litpost[lit]) return g_dyn.litpost[lit] == 2;
  int pnode = dyn_lit_params(c, lit);
  int sn = 0; const int *sv = pnode >= 0 ? nt_arr(nt, pnode, "posts", &sn) : NULL;
  int app = 0;
  for (int i = 0; i < sn && !app; i++) {
    const char *pn = nt_str(nt, sv[i], "name");
    if (pn) app = dyn_lit_name_appended(c, lit, pn);
  }
  g_dyn.litpost[lit] = app ? 2 : 1;
  return app;
}

/* A method's leading positional parameters that call position k binds for
   k below this count, whatever the count: the required ones, and the
   optionals after them unless required parameters follow (`def f(a = 1, b)`
   or `def f(a = 1, *r, b)` hands the last argument to b first, so a short
   call moves the lead argument onto it). An optional counted only the
   required ones, and `def fill(s = nil)` reached through `method(:fill)`
   or `bind_call` appended to a copy (#6179). */
static int dyn_method_nreq(Compiler *c, Scope *m) {
  if (m->def_node < 0) return 0;
  const NodeTable *nt = c->nt;
  int pn = -1;
  if (nt_kind(nt, m->def_node) == NK_DefNode) pn = nt_ref(nt, m->def_node, "parameters");
  else {
    /* a define_method body's scope hangs off the call: its block's
       parameters, requireds then optionals (collect_scopes); any other
       scope counts its own required ones */
    int b = nt_ref(nt, m->def_node, "block");
    if (b < 0 || nt_kind(nt, b) != NK_BlockNode) return m->nrequired < m->nparams ? m->nrequired : m->nparams;
    int bp = nt_ref(nt, b, "parameters");
    int inner = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
    pn = inner >= 0 ? inner : bp;
  }
  int rn = 0, on = 0, sn = 0;
  if (pn >= 0) {
    nt_arr(nt, pn, "requireds", &rn);
    nt_arr(nt, pn, "optionals", &on);
    nt_arr(nt, pn, "posts", &sn);
  }
  int n = sn > 0 ? rn : rn + on;
  return n < m->nparams ? n : m->nparams;
}
static unsigned dyn_meth_bits(Compiler *c, int mi) {
  if (mi < 0 || mi >= g_dyn.nscope) return 0;
  if (g_dyn.meth[mi] & DYN_DONE) return g_dyn.meth[mi];
  Scope *m = &c->scopes[mi];
  int np = dyn_method_nreq(c, m);
  if (np > DYN_ARGS) np = DYN_ARGS;
  unsigned app = 0, kept = 0;
  const char *pn[DYN_ARGS];
  for (int j = 0; j < np; j++) {
    pn[j] = m->pnames[j];
    if (dyn_param_appended(c, mi, j)) app |= 1u << j;
  }
  dyn_body_scan(c, m->body, pn, np, &app, &kept);
  g_dyn.meth[mi] = DYN_DONE | (app & 0xffffu) | ((kept & 0x3fffu) << 16);
  return g_dyn.meth[mi];
}

/* Keyword arguments (`f.call(k1: s)`): the keyword parameter `key` names.
   A keyword matches by name, so a target's answer is the parameter of that
   name: appended (bit 0) and read for more than its bytes (bit 1), 0 when
   the target has no such keyword. A block's keyword may be a slot the shadow
   rename made (#3679); the key is the name the program wrote. */
static unsigned dyn_lit_kw_bits(Compiler *c, int lit, const char *key) {
  const NodeTable *nt = c->nt;
  int pnode = dyn_lit_params(c, lit);
  int kn = 0; const int *kv = pnode >= 0 ? nt_arr(nt, pnode, "keywords", &kn) : NULL;
  for (int i = 0; i < kn; i++) {
    const char *pn[1] = { nt_str(nt, kv[i], "name") };
    if (!pn[0] || !key || !sp_streq(nt_wname(nt, kv[i]), key)) continue;
    unsigned app = 0, kept = 0;
    int body = nt_kind(nt, lit) == NK_BlockNode ? nt_ref(nt, lit, "body") : a_proc_body(c, lit);
    dyn_body_scan(c, body, pn, 1, &app, &kept);
    return (app ? 1u : 0u) | (kept ? 2u : 0u);
  }
  return 0;
}
/* The same for method `mi`'s keyword parameter `key`; *j_out its index. */
static unsigned dyn_meth_kw_bits(Compiler *c, int mi, const char *key, int *j_out) {
  Scope *m = &c->scopes[mi];
  if (j_out) *j_out = -1;
  for (int j = 0; j < m->nparams; j++) {
    if (!m->pnames[j] || !sp_streq(m->pnames[j], key ? key : "") ||
        !callee_param_is_declared_kwarg(c, m, m->pnames[j])) continue;
    if (j_out) *j_out = j;
    unsigned app = 0, kept = 0;
    LocalVar *q = scope_local(m, m->pnames[j]);
    if (q && ((q->type == TY_STRBUF && q->str_shared) || an_param_mutated_in_place(c, mi, j)))
      app = 1;
    const char *pn[1] = { m->pnames[j] };
    dyn_body_scan(c, m->body, pn, 1, &app, &kept);
    return (app ? 1u : 0u) | (kept ? 2u : 0u);
  }
  return 0;
}
/* Does any proc literal, kept block or Method-named method append to a
   keyword parameter? What an unknown target answers for a keyword, as
   dyn_any_appender does for a position: a program with none keeps its C. */
static int dyn_lit_kw_any(Compiler *c, int lit) {
  const NodeTable *nt = c->nt;
  int pnode = dyn_lit_params(c, lit);
  int kn = 0; const int *kv = pnode >= 0 ? nt_arr(nt, pnode, "keywords", &kn) : NULL;
  for (int i = 0; i < kn; i++) {
    if (nt_str(nt, kv[i], "name") && dyn_lit_kw_bits(c, lit, nt_wname(nt, kv[i])) & 1u) return 1;
  }
  return 0;
}
static int dyn_block_targets(Compiler *c, int n, int *out);
static int dyn_any_kw_appender(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (g_dyn.kw_any >= 0) return g_dyn.kw_any;
  g_dyn.kw_any = 0;
  int *tg = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
  for (int n = comp_kind_first(c, NK_LambdaNode); n >= 0 && !g_dyn.kw_any; n = comp_kind_next(c, n))
    if (nt_kind(nt, n) == NK_LambdaNode && !dyn_cap_wrapper(c, n) && dyn_lit_kw_any(c, n)) g_dyn.kw_any = 1;
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0 && !g_dyn.kw_any; n = comp_kind_next(c, n)) {
    if (nt_kind(nt, n) != NK_CallNode) continue;
    const char *nm = nt_str(nt, n, "name");
    if (!nm) continue;
    int b = nt_ref(nt, n, "block");
    if (dyn_is_proc_literal(c, n)) { if (dyn_lit_kw_any(c, b)) g_dyn.kw_any = 1; continue; }
    if (b >= 0 && nt_kind(nt, b) == NK_BlockNode) {
      /* the methods the block reaches, `new`'s initialize included (as
         dyn_any_appender asks it) */
      if (!dyn_lit_kw_any(c, b)) continue;
      int nk = dyn_block_targets(c, n, tg);
      for (int e = 0; e < nk && !g_dyn.kw_any; e++) {
        Scope *m = &c->scopes[tg[e]];
        if (m->blk_param && m->blk_param[0] && !m->yields) g_dyn.kw_any = 1;
      }
      continue;
    }
    if (!sp_streq(nm, "method") && !sp_streq(nm, "public_method")) continue;
    for (int mi = dyn_scopes_named(c, method_sym_arg(c, n)); mi >= 0 && !g_dyn.kw_any; mi = g_dyn.snext[mi]) {
      Scope *m = &c->scopes[mi];
      for (int j = 0; j < m->nparams && !g_dyn.kw_any; j++)
        if (callee_param_is_declared_kwarg(c, m, m->pnames[j]) &&
            (dyn_meth_kw_bits(c, mi, m->pnames[j], NULL) & 1u)) g_dyn.kw_any = 1;
    }
  }
  free(tg);
  return g_dyn.kw_any;
}

/* The calls that pass a block, by name, built once per pass the first time a
   method's `&blk` is asked about. */
static void dyn_blk_index(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (g_dyn.bbuilt) return;
  g_dyn.bbuilt = 1;
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0; n = comp_kind_next(c, n)) {
    if (nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "block") < 0) continue;
    const char *nm = nt_str(nt, n, "name");
    if (!nm) continue;
    int h = anh_find(&g_dyn.bnames, nm);
    if (h < 0) {
      anh_add(&g_dyn.bnames, nm);
      h = g_dyn.bnames.n - 1;
      g_dyn.bhead = sp_xrealloc(g_dyn.bhead,
                                sizeof(int) * (size_t)g_dyn.bnames.n);
      g_dyn.bhead[h] = -1;
    }
    if (g_dyn.bn == g_dyn.bcap) {
      g_dyn.bcap = g_dyn.bcap ? g_dyn.bcap * 2 : 64;
      g_dyn.bnext = sp_xrealloc(g_dyn.bnext, sizeof(int) * (size_t)g_dyn.bcap);
      g_dyn.bnode = sp_xrealloc(g_dyn.bnode, sizeof(int) * (size_t)g_dyn.bcap);
    }
    g_dyn.bnode[g_dyn.bn] = n;
    g_dyn.bnext[g_dyn.bn] = g_dyn.bhead[h];
    g_dyn.bhead[h] = g_dyn.bn++;
  }
}
/* The methods call `n` hands its block to, into out[] (room for every
   scope and one more): the one its name names, and for a `new` the
   initialize methods it can reach (ctor_call_targets). Looked up by its
   name alone, a block `Agg.new { |t| t << x }` hands to an initialize
   that keeps it as `&b` found nothing and was never taken for a kept
   block: its parameter kept the value ABI, the program counted no
   appender, and `@b.call(s)` later appended to a copy. */
static int dyn_block_targets(Compiler *c, int n, int *out) {
  const char *nm = nt_str(c->nt, n, "name");
  if (!nm) return 0;
  int k = 0;
  if (sp_streq(nm, "new")) {
    int first, boxed;
    k = ctor_call_targets(c, n, &first, &boxed, out, c->nscopes);
  }
  /* the method the name names, a `def new(&b)` on an object included --
     none for a builtin value's call (an_call_recv_builtin) */
  int mi = an_call_recv_builtin(c, n) ? -1 : an_any_scope_by_name(c, nm);
  for (int e = 0; e < k && mi >= 0; e++) if (out[e] == mi) mi = -1;
  if (mi >= 0) out[k++] = mi;
  return k;
}
/* Is scope mi one of them? */
static int dyn_block_reaches(Compiler *c, int n, int mi) {
  const char *nm = nt_str(c->nt, n, "name");
  if (!nm || !c->scopes[mi].name) return 0;
  if (!sp_streq(nm, "new")) return sp_streq(nm, c->scopes[mi].name);
  int *tg = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
  int k = dyn_block_targets(c, n, tg), hit = 0;
  for (int e = 0; e < k && !hit; e++) hit = tg[e] == mi;
  free(tg);
  return hit;
}

/* The blocks a method's call sites pass as its `&blk`: the OR of their
   entries, with DYN_OPEN set when one passes something that is not a
   literal block, or none is found. An initialize's call sites are the
   `new` calls that reach it. */
#define DYN_OPEN 0x40000000u
static void dyn_reach_value(Compiler *c, int v, int k, int depth, DynReach *r);
static void dyn_callable_index(Compiler *c);
/* Can call `n` not reach method mi of a user class? Its receiver is an Array
   or a Hash, which has the method only if Array or Hash is reopened or a
   module adds it: `@parts.each(&blk)` inside `def each(&blk)` is Array#each,
   not a call site of the method, and its `&blk` is not a block it is passed. */
static int dyn_site_misses(Compiler *c, int n, int mi) {
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  int recv0 = nt_ref(nt, n, "receiver");
  NodeKind rk = recv0 >= 0 ? nt_kind(nt, recv0) : NK_SelfNode;
  int by_const = nt_is_const_ref_kind(rk);
  /* a receiver of a known class reaches only the method its class or a
     subclass answers with */
  if (rk != NK_SelfNode && !by_const && ty_is_object(comp_ntype(c, recv0))) {
    int rc = ty_object_class(comp_ntype(c, recv0));
    if (rc >= 0 && m->name) {
      if (m->is_cmethod) return 1;
      for (int k = 0; k < c->nclasses; k++)
        if (is_descendant(c, k, rc) && call_target(c, n, k, m->name, CT_METHODS, NULL) == mi) return 0;
      return 1;
    }
  }
  /* a class value never reaches an instance method of a class */
  if (by_const && comp_ntype(c, recv0) == TY_CLASS && !m->is_cmethod && m->class_id >= 0 &&
      class_def_is_class(nt, c->classes[m->class_id].def_node))
    return 1;
  if (m->is_cmethod || m->class_id < 0) return 0;
  ClassInfo *ci = &c->classes[m->class_id];
  if (!class_def_is_class(nt, ci->def_node) || is_builtin_class_name(ci->name))
    return 0;
  int recv = nt_ref(nt, n, "receiver");
  if (recv < 0) return 0;
  TyKind rt = comp_ntype(c, recv);
  return ty_is_array(rt) || ty_is_hash(rt);
}
/* Does a `method(:nm)` or `instance_method(:nm)` literal name the method?
   Its block then comes through `call`, `bind_call` or `to_proc`, which the
   by-name index of call sites does not see. */
static int dyn_named_by_method_obj(Compiler *c, const char *nm) {
  const NodeTable *nt = c->nt;
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0; n = comp_kind_next(c, n)) {
    if (nt_kind(nt, n) != NK_CallNode) continue;
    const char *cn = nt_str(nt, n, "name");
    if (!cn || !(sp_streq(cn, "method") || sp_streq(cn, "public_method") ||
                 sp_streq(cn, "instance_method") || sp_streq(cn, "public_instance_method")))
      continue;
    const char *sym = method_sym_arg(c, n);
    if (!sym || sp_streq(sym, nm)) return 1;
  }
  return 0;
}
static unsigned dyn_blk_bits(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  if (mi < 0 || mi >= g_dyn.nscope) return DYN_OPEN;
  if (g_dyn.blk[mi] & DYN_DONE) return g_dyn.blk[mi];
  /* a proc form (`m#pf`) is passed the blocks of the method it copies */
  if (c->scopes[mi].is_proc_form) {
    int si = proc_form_source(c, mi);
    g_dyn.blk[mi] = DYN_DONE | DYN_OPEN;
    if (si < 0) return g_dyn.blk[mi];
    g_dyn.blk[mi] = dyn_blk_bits(c, si);
    g_dyn.blkpost[mi] = g_dyn.blkpost[si];
    return g_dyn.blk[mi];
  }
  dyn_blk_index(c);
  unsigned bits = 0;
  int any = 0;
  const char *cn = c->scopes[mi].name;
  int ctor = cn && sp_streq(cn, "initialize") && !c->scopes[mi].is_cmethod;
  int h = cn ? anh_find(&g_dyn.bnames, ctor ? "new" : cn) : -1;
  /* open while the sites are walked: a `&blk` that leads back here stops */
  g_dyn.blk[mi] = DYN_DONE | DYN_OPEN;
  if (cn && dyn_named_by_method_obj(c, cn)) return g_dyn.blk[mi];
  for (int e = h >= 0 ? g_dyn.bhead[h] : -1; e >= 0; e = g_dyn.bnext[e]) {
    int b = nt_ref(nt, g_dyn.bnode[e], "block");
    if (ctor && !dyn_block_reaches(c, g_dyn.bnode[e], mi)) continue;
    if (!ctor && dyn_site_misses(c, g_dyn.bnode[e], mi)) continue;
    any = 1;
    /* `&pr`: what the procs it can hold do with each position */
    if (nt_kind(nt, b) == NK_BlockArgumentNode && nt_ref(nt, b, "expression") >= 0) {
      for (int k = 0; k < DYN_ARGS && !(bits & DYN_OPEN); k++) {
        DynReach r;
        memset(&r, 0, sizeof r);
        dyn_reach_value(c, nt_ref(nt, b, "expression"), k, 1, &r);
        if (r.unknown) bits |= DYN_OPEN;
        if (r.app) bits |= 1u << k;
        /* past 14 a position is kept anyway (dyn_fold) */
        if (r.keeps && k < 14) bits |= 1u << (16 + k);
      }
      continue;
    }
    if (nt_kind(nt, b) != NK_BlockNode) { bits |= DYN_OPEN; continue; }
    unsigned lb = dyn_lit_bits(c, b);
    bits |= lb & 0x3fffffffu;
    if (dyn_lit_post_app(c, b)) g_dyn.blkpost[mi] = 2;
  }
  /* a method nothing calls is passed no block */
  if (!any && c->scopes[mi].reachable) bits |= DYN_OPEN;
  g_dyn.blk[mi] = DYN_DONE | bits;
  return g_dyn.blk[mi];
}

/* The first scope named `nm` (the rest follow g_dyn.snext), or -1: the
   scopes a `method(:nm)` literal can name, indexed once per pass rather than
   scanned per literal. */
static int dyn_scopes_named(Compiler *c, const char *nm) {
  if (!nm) return -1;
  if (!g_dyn.sbuilt) {
    g_dyn.sbuilt = 1;
    g_dyn.snext = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
    g_dyn.shead = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
    for (int i = c->nscopes - 1; i >= 1; i--) {
      const char *sn = c->scopes[i].name;
      g_dyn.snext[i] = -1;
      if (!sn) continue;
      int h = anh_find(&g_dyn.snames, sn);
      if (h < 0) { anh_add(&g_dyn.snames, sn); h = g_dyn.snames.n - 1; g_dyn.shead[h] = -1; }
      g_dyn.snext[i] = g_dyn.shead[h];
      g_dyn.shead[h] = i;
    }
  }
  int h = anh_find(&g_dyn.snames, nm);
  return h >= 0 ? g_dyn.shead[h] : -1;
}

/* Is every method named nm one whose container return seed keeps the box and
   checks it (Scope.ret_rbs_cont), with no builtin and no attribute reader of
   the name? A call of it on any receiver then answers a Hash or an Array,
   or raises. */
static int dyn_rbs_cont_name(Compiler *c, const char *nm) {
  if (!nm || builtin_method_known_any(nm) || builtin_object_method_known(nm)) return 0;
  if (comp_name_reader_any(c, nm)) return 0;
  int any = 0;
  for (int mi = dyn_scopes_named(c, nm); mi >= 0; mi = g_dyn.snext[mi]) {
    if (!c->scopes[mi].ret_rbs_cont) return 0;
    any = 1;
  }
  return any;
}

/* Is there any target at all that appends to a String parameter: a proc
   literal, a block kept as `&blk`, a method a `method(:m)` names? What an
   unknown target answers (see above). */
static int dyn_lit_rest_takes(Compiler *c, int lit, int k);
static int dyn_any_appender(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (g_dyn.any >= 0) return g_dyn.any;
  g_dyn.any = 0;
  /* a proc literal or a block appending to its rest's elements */
  for (int n = comp_kind_first(c, NK_LambdaNode); n >= 0 && !g_dyn.any; n = comp_kind_next(c, n))
    if (nt_kind(nt, n) == NK_LambdaNode && !dyn_cap_wrapper(c, n) && dyn_lit_rest_takes(c, n, DYN_ARGS)) g_dyn.any = 1;
  for (int n = comp_kind_first(c, NK_BlockNode); n >= 0 && !g_dyn.any; n = comp_kind_next(c, n))
    if (nt_kind(nt, n) == NK_BlockNode && dyn_lit_rest_takes(c, n, DYN_ARGS)) g_dyn.any = 1;
  int *tg = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
  for (int n = comp_kind_first(c, NK_LambdaNode); n >= 0 && !g_dyn.any; n = comp_kind_next(c, n))
    if (nt_kind(nt, n) == NK_LambdaNode && !dyn_cap_wrapper(c, n) &&
        ((dyn_lit_bits(c, n) & 0xffffu) || dyn_lit_post_app(c, n))) g_dyn.any = 1;
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0 && !g_dyn.any; n = comp_kind_next(c, n)) {
    if (nt_kind(nt, n) != NK_CallNode) continue;
    const char *nm = nt_str(nt, n, "name");
    if (!nm) continue;
    int b = nt_ref(nt, n, "block");
    if (dyn_is_proc_literal(c, n)) { if ((dyn_lit_bits(c, b) & 0xffffu) || dyn_lit_post_app(c, b)) g_dyn.any = 1; continue; }
    if (b >= 0 && nt_kind(nt, b) == NK_BlockNode) {
      /* a block handed to a method that keeps it */
      unsigned bits = dyn_lit_bits(c, b) & 0xffffu;
      /* `each_with_object({}) { |x, memo| memo[k] = v }`: the block's second
         parameter IS the memo the call names, so when that is written as a
         Hash or Array it is no String, whatever `k` and `v` turn out to be.
         Only the builtin: a user method of the same name hands its second
         parameter whatever it likes (a String it yields), and clearing the
         bit for it would drop a real appender, so a copy would lose the
         append silently. The Enumerable desugar's own specialization
         (`__enum_each_with_object__N`, builtins/enumerable.rb) is a scope
         too, but it is the builtin: its memo is the call's last argument. */
      if (dyn_memo_is_container(c, n, nm) &&
          (strncmp(nm, "__enum_each_with_object", 23) == 0 || an_any_scope_by_name(c, nm) < 0)) bits &= ~2u;
      if (!bits && !dyn_lit_post_app(c, b)) continue;
      int nk = dyn_block_targets(c, n, tg);
      for (int e = 0; e < nk && !g_dyn.any; e++) {
        Scope *m = &c->scopes[tg[e]];
        if (m->blk_param && m->blk_param[0] && !m->yields) g_dyn.any = 1;
      }
      continue;
    }
    /* an UnboundMethod names its method too (`instance_method(:m).bind(o)`,
       then `to_proc.curry`, an open site) */
    if (!sp_streq(nm, "method") && !sp_streq(nm, "public_method") &&
        !sp_streq(nm, "instance_method") && !sp_streq(nm, "public_instance_method")) continue;
    for (int mi = dyn_scopes_named(c, method_sym_arg(c, n)); mi >= 0 && !g_dyn.any; mi = g_dyn.snext[mi])
      if (dyn_meth_bits(c, mi) & 0xffffu) g_dyn.any = 1;
  }
  free(tg);
  return g_dyn.any;
}

/* Fold one target's memo entry, position k, into the reach. `open` says a
   later position of the target depends on the count. `ptype` is the
   parameter's slot type, when the target is known well enough to have one:
   a boxed or handle parameter reads the box, never the sp_int slot. */
static void dyn_fold(DynReach *r, unsigned bits, int k, int bound, int open, TyKind ptype) {
  if (!bound) { if (open) r->unknown = 1; return; }
  if (bits & (1u << k)) r->app = 1;
  int reads_box = ptype == TY_POLY || ptype == TY_STRBUF;
  if (!reads_box && (k >= 14 || (bits & (1u << (16 + k))))) r->keeps = 1;
}

/* Is method mi the wrapper a Method of one of Kernel's printers was
   retargeted at (`method(:p)`, `method(:puts)`: its def's bam_sym), with
   no method of that name in the program and no String#inspect or #to_s of
   its own? Such a Method neither changes nor keeps the String it is
   handed (#9207). */
static int dyn_method_prints(Compiler *c, int mn, int mi) {
  int dn = mi >= 0 && mi < c->nscopes ? c->scopes[mi].def_node : -1;
  const char *sym = dn >= 0 ? nt_str(c->nt, dn, "bam_sym") : NULL;
  static const char *const printers[] = { "p", "pp", "puts", "print", "warn", NULL };
  int printer = 0;
  for (int i = 0; sym && printers[i]; i++) if (sp_streq(sym, printers[i])) printer = 1;
  if (!printer || call_target(c, mn, -1, sym, CT_TOP, NULL) >= 0) return 0;
  int si = comp_core_class(c, CORE_STRING);
  return si < 0 || (call_target(c, mn, si, "inspect", CT_METHODS, NULL) < 0 && call_target(c, mn, si, "to_s", CT_METHODS, NULL) < 0);
}

static void dyn_reach_method_node(Compiler *c, int mn, int k, DynReach *r) {
  /* an UnboundMethod (`instance_method(:m)`, bound later with `bind` or
     called with `bind_call`) names its method as a Method does */
  int mi = method_obj_target_mi(c, mn);
  if (mi < 0) { r->unknown = 1; return; }
  if (dyn_method_prints(c, mn, mi)) return;
  /* a bound builtin's wrapper (`"ab".method(:center)`, `a.method(:push)`)
     may keep what it is handed (push stores it) */
  if (method_call_param_shift(c, mn, mi)) { r->keeps = 1; return; }
  Scope *m = &c->scopes[mi];
  int nreq = dyn_method_nreq(c, m);
  LocalVar *q = k < nreq && m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
  dyn_fold(r, dyn_meth_bits(c, mi), k, k < nreq, m->nparams > nreq, q ? q->type : TY_UNKNOWN);
}

static int dyn_lit_rest_takes(Compiler *c, int lit, int k);
/* Does a block one of method mi's call sites passes as its `&blk` take
   position k into a rest it appends to the elements of? */
static int dyn_blk_rest_takes(Compiler *c, int mi, int k) {
  const NodeTable *nt = c->nt;
  const char *cn = c->scopes[mi].name;
  if (!cn) return 0;
  dyn_blk_index(c);
  int h = anh_find(&g_dyn.bnames, cn);
  for (int e = h >= 0 ? g_dyn.bhead[h] : -1; e >= 0; e = g_dyn.bnext[e]) {
    int b = nt_ref(nt, g_dyn.bnode[e], "block");
    if (nt_kind(nt, b) == NK_BlockNode && dyn_lit_rest_takes(c, b, k)) return 1;
  }
  return 0;
}
/* A rest whose elements the body of a proc literal or a block appends to
   (`proc { |*q| q[0] << x }`) gathers the arguments past its leading
   parameters into an Array of their boxes: a String variable there has to
   be the handle, which the call boxes as itself, or the append lands in a
   copy (#6179). The positions it may take are those past the leading
   requireds, whatever the count. */
int rest_elems_mutated_walk(Compiler *c, int node, const char *rn, int depth);
static int dyn_lit_rest_takes(Compiler *c, int lit, int k) {
  const NodeTable *nt = c->nt;
  const char *rn = proc_rest_name(c, lit);
  if (!rn || !rn[0]) return 0;
  int pnode = dyn_lit_params(c, lit);
  int rn_req = 0;
  if (pnode >= 0) nt_arr(nt, pnode, "requireds", &rn_req);
  if (k < rn_req) return 0;
  int body = nt_kind(nt, lit) == NK_BlockNode ? nt_ref(nt, lit, "body") : a_proc_body(c, lit);
  return rest_elems_mutated_walk(c, body, rn, 0);
}
/* ...for what a call's receiver `v` can hold: a literal, or a method's
   `&blk`, whose call sites pass the blocks. */
static int dyn_rest_takes(Compiler *c, int v, int k) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  NodeKind vk = nt_kind(nt, v);
  if (dyn_is_proc_literal(c, v) || vk == NK_BlockNode)
    return dyn_lit_rest_takes(c, vk == NK_CallNode ? nt_ref(nt, v, "block") : v, k);
  if (vk != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, v, "name");
  Scope *vs = vn ? comp_scope_of(c, v) : NULL;
  if (!vs || !vs->name || !vs->blk_param || !sp_streq(vs->blk_param, vn)) return 0;
  return dyn_blk_rest_takes(c, (int)(vs - c->scopes), k);
}

static int dyn_name_in(const char *s, const char *const *list) {
  for (int i = 0; list[i]; i++) if (sp_streq(s, list[i])) return 1;
  return 0;
}
/* A value position of an if, an unless or parentheses: a missing arm is
   nil, which nothing calls, and a walk that gave up may be anything. An arm
   is a smaller subtree, not a step through a name: no depth. */
typedef struct { Compiler *c; int k, depth; DynReach *r; } DynArms;
static int dyn_reach_arm(const VpLeaf *leaf, void *ud) {
  DynArms *a = ud;
  if (leaf->kind == VPK_GAVE_UP) a->r->unknown = 1;
  else if (leaf->kind != VPK_NIL) dyn_reach_value(a->c, leaf->node, a->k, a->depth, a->r);
  return 0;
}
/* What a call's one method can answer: the values its body's tail and its
   `return`s hand back, each followed as the receiver of the call is. A call
   the plan does not bind to one method whatever the receiver, or a method
   whose returns are not all seen, is unknown. */
static int dyn_reach_tail_leaf(const VpLeaf *leaf, void *ud) {
  DynArms *a = ud;
  if (leaf->kind == VPK_NIL) return 0;
  if (leaf->kind == VPK_GAVE_UP) { a->r->unknown = 1; return 0; }
  if (nt_kind(a->c->nt, leaf->node) == NK_ReturnNode) return 0;   /* with the returns */
  if (leaf->kind != VPK_EXPR) { a->r->unknown = 1; return 0; }
  dyn_reach_value(a->c, leaf->node, a->k, a->depth, a->r);
  return 0;
}
static void dyn_reach_returns(Compiler *c, int call, int k, int depth, DynReach *r) {
  const NodeTable *nt = c->nt;
  CallPlan p = cplan_user_fresh(c, call);
  if (p.dispatch != CP_DIRECT || p.mi < 0 || p.mi >= c->nscopes) { r->unknown = 1; return; }
  dyn_callable_index(c);
  Scope *m = &c->scopes[p.mi];
  if (m->body < 0 || m->cs_synth || m->is_lowered_yield || g_dyn.returns_open ||
      m->def_node < 0 || nt_kind(nt, m->def_node) != NK_DefNode || p.mi >= g_dyn.nscope) {
    r->unknown = 1;
    return;
  }
  DynArms a = { c, k, depth + 1, r };
  for_each_value_position(nt, m->body, VPS_IF | VPS_UNLESS | VPS_BEGIN, dyn_reach_tail_leaf, &a);
  for (int rn = g_dyn.rhead[p.mi]; rn >= 0; rn = g_dyn.rnext[rn]) {
    int ac; const int *av = nt_call_args(nt, rn, &ac);
    if (ac == 0) continue;
    if (ac != 1 || nt_kind(nt, av[0]) == NK_SplatNode) { r->unknown = 1; continue; }
    dyn_reach_value(c, av[0], k, depth + 1, r);
  }
}
/* What an instance variable can hold: every value written to an ivar of its
   name anywhere in the program, whatever object it is on. A write the scan
   cannot follow (an attribute writer the compiler makes, `||=` and the other
   write forms, a multiple write, instance_variable_set, a method named by a
   name the program computes), or none at all, is unknown. */
static void dyn_reach_ivar(Compiler *c, int v, int k, int depth, DynReach *r) {
  const NodeTable *nt = c->nt;
  const char *ivn = nt_str(nt, v, "name");
  if (!ivn || ivn[0] != '@' || ivn[1] == '@') { r->unknown = 1; return; }
  dyn_callable_index(c);
  if (g_dyn.open_names || anh_find(&g_dyn.lnames, "instance_variable_set") >= 0 ||
      anh_find(&g_dyn.cnames, "instance_variable_set") >= 0) { r->unknown = 1; return; }
  for (int ci = 0; ci < c->nclasses; ci++) {
    const ClassInfo *cl = &c->classes[ci];
    for (int w = 0; w < cl->nwriters; w++)
      if (cl->writers[w] && sp_streq(cl->writers[w], ivn + 1)) { r->unknown = 1; return; }
    for (int w = 0; w < cl->nsg_writers; w++)
      if (cl->sg_writers[w] && sp_streq(cl->sg_writers[w], ivn + 1)) { r->unknown = 1; return; }
  }
  static const NodeKind other[] = { NK_InstanceVariableOrWriteNode, NK_InstanceVariableAndWriteNode,
    NK_InstanceVariableOperatorWriteNode, NK_InstanceVariableTargetNode };
  for (size_t i = 0; i < sizeof other / sizeof other[0]; i++)
    for (int w = comp_kind_first(c, other[i]); w >= 0; w = comp_kind_next(c, w)) {
      if (nt_kind(nt, w) != other[i]) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || sp_streq(wn, ivn)) { r->unknown = 1; return; }
    }
  int saw = 0;
  for (int w = comp_kind_first(c, NK_InstanceVariableWriteNode); w >= 0; w = comp_kind_next(c, w)) {
    if (nt_kind(nt, w) != NK_InstanceVariableWriteNode) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, ivn)) continue;
    saw = 1;
    dyn_reach_value(c, nt_ref(nt, w, "value"), k, depth + 1, r);
  }
  if (!saw) r->unknown = 1;
}

static void dyn_reach_value(Compiler *c, int v, int k, int depth, DynReach *r) {
  const NodeTable *nt = c->nt;
  if (v < 0 || depth > 4) { r->unknown = 1; return; }
  NodeKind vk = nt_kind(nt, v);
  if (dyn_rest_takes(c, v, k)) r->app = 1;
  if (dyn_is_proc_literal(c, v) || vk == NK_BlockNode) {
    int lit = vk == NK_CallNode ? nt_ref(nt, v, "block") : v;
    const char *pn = dyn_lit_param_name(c, lit, k);
    /* a post the call's count binds there: it reads the boxed channel, so
       only whether the body appends to it matters */
    const char *qn = !pn && r->argc1 > 0 ? dyn_lit_post_name(c, lit, k, r->argc1 - 1) : NULL;
    if (qn) {
      if (dyn_lit_name_appended(c, lit, qn)) r->app = 1;
      return;
    }
    int open = proc_opt_count(c, v) > 0 || proc_has_rest(c, v) || proc_post_count(c, v) > 0;
    Scope *bs = comp_scope_of(c, v);
    LocalVar *q = pn && bs ? scope_local(bs, pn) : NULL;
    dyn_fold(r, dyn_lit_bits(c, vk == NK_CallNode ? nt_ref(nt, v, "block") : v), k, pn != NULL, open,
             q ? q->type : TY_UNKNOWN);
    return;
  }
  /* a value chosen at run time: each arm's */
  if (vk == NK_IfNode || vk == NK_UnlessNode || vk == NK_ParenthesesNode) {
    DynArms a = { c, k, depth, r };
    for_each_value_position(nt, v, VPS_IF | VPS_UNLESS, dyn_reach_arm, &a);
    return;
  }
  /* nil is never called; a Symbol is called as its to_proc, which sends
     the name to the argument: an append when the name is one of String's
     in-place methods, or a method of the program's own */
  if (vk == NK_NilNode) return;
  if (vk == NK_SymbolNode) {
    const char *sv = nt_str(nt, v, "value");
    static const char *const inplace[] = { "<<", "concat", "insert", "prepend", "replace",
      "clear", "[]=", "setbyte", "force_encoding", "encode!", NULL };
    size_t sl = sv ? strlen(sv) : 0;
    if (!sv || (sl > 0 && sv[sl - 1] == '!') || dyn_name_in(sv, inplace) ||
        call_target(c, v, -1, sv, CT_TOP, NULL) >= 0)
      r->app = 1;
    return;
  }
  TyKind vt = comp_ntype(c, v);
  if (vt == TY_METHOD) {
    int *mns = NULL;
    int n = method_recv_nodes(c, v, &mns);
    if (n <= 0) r->unknown = 1;
    for (int i = 0; i < n; i++) dyn_reach_method_node(c, mns[i], k, r);
    free(mns);
    return;
  }
  if (vk == NK_CallNode) {
    const char *nm = nt_str(nt, v, "name");
    if (nm && sp_streq(nm, "to_proc")) {
      int *mns = NULL;
      int n = proc_to_proc_method_nodes(c, v, &mns);
      if (n <= 0) dyn_reach_value(c, nt_ref(nt, v, "receiver"), k, depth + 1, r);
      for (int i = 0; i < n; i++) dyn_reach_method_node(c, mns[i], k, r);
      free(mns);
      return;
    }
    /* a reader (`Views.builder`): what its one method returns */
    dyn_reach_returns(c, v, k, depth, r);
    return;
  }
  if (vk == NK_InstanceVariableReadNode) { dyn_reach_ivar(c, v, k, depth, r); return; }
  if (vk == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, v, "name");
    Scope *vs = vn ? comp_scope_of(c, v) : NULL;
    if (!vs) { r->unknown = 1; return; }
    /* the method's own `&blk`: the blocks its call sites pass */
    if (vs->name && vs->blk_param && sp_streq(vs->blk_param, vn)) {
      int mi = (int)(vs - c->scopes);
      unsigned bits = dyn_blk_bits(c, mi);
      if (bits & DYN_OPEN) r->unknown = 1;
      /* a block's parameter types are its own; the conservative answer for
         the slot is that it may keep what it reads */
      dyn_fold(r, bits, k, 1, 0, TY_UNKNOWN);
      /* a post of one of the blocks may bind position k by the count */
      if (g_dyn.blkpost[mi] == 2) r->app = 1;
      return;
    }
    /* a parameter also holds what its caller handed it, which is not
       followed here, whether or not the body writes it too */
    LocalVar *lv = scope_local(vs, vn);
    if (!lv || lv->is_param || lv->is_block_param) r->unknown = 1;
    /* every value written to it (a Method-valued local was taken above, by
       method_recv_nodes; a `m.to_proc` written here is the call's arm) */
    int saw = 0;
    for (int w = comp_lvw_first_sc(c, (int)(vs - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
      if (comp_scope_of(c, w) != vs) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, vn)) continue;
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode) { r->unknown = 1; continue; }
      saw = 1;
      dyn_reach_value(c, nt_ref(nt, w, "value"), k, depth + 1, r);
    }
    if (!saw) r->unknown = 1;
    return;
  }
  r->unknown = 1;
}

/* The same resolution for a keyword argument, asked by name: what the
   targets receiver `v` can hold do with keyword `key`. A keyword travels in
   the boxed Hash, never the sp_int slot, so whether a target keeps it does
   not matter here. */
static void dyn_reach_kw_method(Compiler *c, int mn, const char *key, DynReach *r) {
  /* an UnboundMethod names its method as a Method does (dyn_reach_method_node) */
  int mi = method_obj_target_mi(c, mn);
  if (mi < 0 || method_call_param_shift(c, mn, mi)) { r->unknown = 1; return; }
  int j;
  unsigned bits = dyn_meth_kw_bits(c, mi, key, &j);
  if (j < 0) return;
  if (bits & 1u) r->app = 1;
}
static void dyn_reach_kw(Compiler *c, int v, const char *key, int depth, DynReach *r) {
  const NodeTable *nt = c->nt;
  if (v < 0 || depth > 4) { r->unknown = 1; return; }
  NodeKind vk = nt_kind(nt, v);
  if (dyn_is_proc_literal(c, v) || vk == NK_BlockNode) {
    if (dyn_lit_kw_bits(c, vk == NK_CallNode ? nt_ref(nt, v, "block") : v, key) & 1u) r->app = 1;
    return;
  }
  if (comp_ntype(c, v) == TY_METHOD) {
    int *mns = NULL;
    int n = method_recv_nodes(c, v, &mns);
    if (n <= 0) r->unknown = 1;
    for (int i = 0; i < n; i++) dyn_reach_kw_method(c, mns[i], key, r);
    free(mns);
    return;
  }
  if (vk == NK_CallNode) {
    const char *nm = nt_str(nt, v, "name");
    if (nm && sp_streq(nm, "to_proc")) {
      int *mns = NULL;
      int n = proc_to_proc_method_nodes(c, v, &mns);
      if (n <= 0) dyn_reach_kw(c, nt_ref(nt, v, "receiver"), key, depth + 1, r);
      for (int i = 0; i < n; i++) dyn_reach_kw_method(c, mns[i], key, r);
      free(mns);
      return;
    }
    if (nm && sp_streq(nm, "curry")) { r->unlifted = "curry"; return; }
    r->unknown = 1;
    return;
  }
  if (vk == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, v, "name");
    Scope *vs = vn ? comp_scope_of(c, v) : NULL;
    if (!vs) { r->unknown = 1; return; }
    /* the method's own `&blk`: the blocks its call sites pass */
    if (vs->name && vs->blk_param && sp_streq(vs->blk_param, vn)) {
      dyn_blk_index(c);
      int h = anh_find(&g_dyn.bnames, vs->name), any = 0;
      for (int e = h >= 0 ? g_dyn.bhead[h] : -1; e >= 0; e = g_dyn.bnext[e]) {
        int b = nt_ref(nt, g_dyn.bnode[e], "block");
        any = 1;
        if (nt_kind(nt, b) != NK_BlockNode) { r->unknown = 1; continue; }
        dyn_reach_kw(c, b, key, depth + 1, r);
      }
      if (!any) r->unknown = 1;
      return;
    }
    int saw = 0;
    for (int w = comp_lvw_first_sc(c, (int)(vs - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
      if (comp_scope_of(c, w) != vs) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, vn)) continue;
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode) { r->unknown = 1; continue; }
      saw = 1;
      dyn_reach_kw(c, nt_ref(nt, w, "value"), key, depth + 1, r);
    }
    if (!saw) r->unknown = 1;
    return;
  }
  r->unknown = 1;
}
/* The keyword a KeywordHashNode element binds by name: its Symbol key, when
   its value is a plain local read; NULL for anything else. */
static const char *dyn_kw_elem_key(Compiler *c, int el, int *val) {
  const NodeTable *nt = c->nt;
  *val = -1;
  if (nt_kind(nt, el) != NK_AssocNode) return NULL;
  int key = nt_ref(nt, el, "key");
  if (key < 0 || nt_kind(nt, key) != NK_SymbolNode) return NULL;
  *val = nt_ref(nt, el, "value");
  return nt_str(nt, key, "value");
}

/* A proc/Method call with the type-erased ABI: `.call`, `.()`, `[]`,
   `.yield`, `===` on a Proc or a Method value. A `&blk.call` in a method
   whose block is inlined at its call sites is a yield, and binds the block's
   parameter directly. In a method lowered to take its block as a proc
   (is_lowered_yield) it is a call on that proc like any other: `blk[x]` or
   `blk.yield(x)` beside a `yield` keeps the block out of line, and the
   String went over as a copy, neither pulled into the handle here nor
   refused, where a `yield` of it is (dyn_yield_site). */
int dyn_call_site(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0 || nt_kind(nt, n) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, n, "name");
  int r = nt_ref(nt, n, "receiver");
  if (!nm || r < 0) return 0;
  if (!is_proc_invoke(nm)) return 0;
  TyKind rt = comp_ntype(c, r);
  if (rt != TY_PROC && rt != TY_METHOD) return 0;
  if (dyn_cap_wrapper(c, r)) return 0;
  if (nt_kind(nt, r) == NK_LocalVariableReadNode) {
    Scope *rs = comp_scope_of(c, r);
    const char *rn = nt_str(nt, r, "name");
    if (rs && rs->blk_param && rn && sp_streq(rs->blk_param, rn) && rs->yields && !rs->is_lowered_yield)
      return 0;
  }
  return 1;
}

/* A call through a callable the analysis cannot name, or an UnboundMethod's
   bind_call: `.call`, `.()`, `[]`, `.yield` or `===` on a boxed value (a
   Method or proc read out of a slot that holds other values too) or on a
   curried proc, which collects the boxes it is handed and passes them on;
   and `um.bind_call(o, s)`, whose first argument is the receiver (*shift).
   The String rides the box either way, so it is shared as at a dynamic
   call. */
/* May a boxed value `v` be a Proc or a Method? Followed back through its
   locals, a method's parameters (to the arguments its callers pass), what a
   method returns, and branches. Anything not followed may be one. A cycle
   counts as may-be, so an answer is never decided from a guess. */
static int dyn_may_callable(Compiler *c, int v, int depth);

/* The indexes the walk reads, built once per pass. */
static void dyn_callable_index(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (g_dyn.ibuilt) return;
  g_dyn.ibuilt = 1;
  /* sized by the table as it is now: codegen adds nodes after the memo was
     sized, and one past what is indexed here makes the walk give up */
  g_dyn.icount = nt->count;
  g_dyn.cnext = sp_xmalloc(sizeof(int) * ((size_t)g_dyn.icount + 1));
  g_dyn.rnext = sp_xmalloc(sizeof(int) * ((size_t)g_dyn.icount + 1));
  g_dyn.rhead = sp_xmalloc(sizeof(int) * ((size_t)g_dyn.nscope + 1));
  for (int i = 0; i <= g_dyn.nscope; i++) g_dyn.rhead[i] = -1;
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0; n = comp_kind_next(c, n)) {
    if (n >= g_dyn.icount) { g_dyn.open_names = 1; continue; }
    if (nt_kind(nt, n) != NK_CallNode) continue;
    const char *nm = nt_str(nt, n, "name");
    if (!nm) continue;
    int h = anh_find(&g_dyn.cnames, nm);
    if (h < 0) {
      anh_add(&g_dyn.cnames, nm);
      h = g_dyn.cnames.n - 1;
      SP_VEC_ENSURE(g_dyn.chead, g_dyn.ccap, h + 1, 256);
      g_dyn.chead[h] = -1;
    }
    g_dyn.cnext[n] = g_dyn.chead[h];
    g_dyn.chead[h] = n;
    /* a method named by a Symbol or a String anywhere: send, method,
       define_method, alias_method, respond_to?... Every literal argument
       counts (`h["run"]` too): coarse, and safe */
    int a = nt_ref(nt, n, "arguments"), ac = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    for (int k = 0; k < ac; k++) {
      NodeKind ak = nt_kind(nt, av[k]);
      const char *lit = ak == NK_SymbolNode ? nt_str(nt, av[k], "value")
                      : ak == NK_StringNode ? nt_str(nt, av[k], "content") : NULL;
      if (lit && anh_find(&g_dyn.lnames, lit) < 0) anh_add(&g_dyn.lnames, lit);
    }
    /* ... or by a name it computes */
    static const char *const by_name[] = {
      "send", "__send__", "public_send", "method", "public_method", "instance_method",
      "public_instance_method", "define_method", "alias_method", "method_missing", NULL };
    for (int k = 0; by_name[k]; k++)
      if (sp_streq(nm, by_name[k]) && ac > 0 && nt_kind(nt, av[0]) != NK_SymbolNode &&
          nt_kind(nt, av[0]) != NK_StringNode) g_dyn.open_names = 1;
  }
  /* `super` hands its arguments to the method of the enclosing one's name,
     and an alias gives a method a second name: those names are open */
  for (int pass = 0; pass < 2; pass++) {
    NodeKind sk = pass ? NK_ForwardingSuperNode : NK_SuperNode;
    for (int n = comp_kind_first(c, sk); n >= 0; n = comp_kind_next(c, n)) {
      if (nt_kind(nt, n) != sk) continue;
      Scope *ss = comp_scope_of(c, n);
      if (!ss || !ss->name) { g_dyn.open_names = 1; continue; }
      if (anh_find(&g_dyn.lnames, ss->name) < 0) anh_add(&g_dyn.lnames, ss->name);
    }
  }
  for (int n = comp_kind_first(c, NK_AliasMethodNode); n >= 0; n = comp_kind_next(c, n)) {
    if (nt_kind(nt, n) != NK_AliasMethodNode) continue;
    const char *names[2] = { NULL, NULL };
    int nn = nt_ref(nt, n, "new_name"), on = nt_ref(nt, n, "old_name");
    if (nn >= 0 && nt_kind(nt, nn) == NK_SymbolNode) names[0] = nt_str(nt, nn, "value");
    if (on >= 0 && nt_kind(nt, on) == NK_SymbolNode) names[1] = nt_str(nt, on, "value");
    if (!names[0] || !names[1]) { g_dyn.open_names = 1; continue; }
    for (int i = 0; i < 2; i++) if (anh_find(&g_dyn.lnames, names[i]) < 0) anh_add(&g_dyn.lnames, names[i]);
  }
  for (int r = comp_kind_first(c, NK_ReturnNode); r >= 0; r = comp_kind_next(c, r)) {
    if (r >= g_dyn.icount) { g_dyn.returns_open = 1; continue; }
    if (nt_kind(nt, r) != NK_ReturnNode) continue;
    Scope *rs = comp_scope_of(c, r);
    if (!rs) continue;
    int si = (int)(rs - c->scopes);
    g_dyn.rnext[r] = g_dyn.rhead[si];
    g_dyn.rhead[si] = r;
  }
}

/* A value position of a method's tail: an absent arm or an empty body is
   nil, and a `return` is walked with the method's returns. A walk that gave
   up may be anything. */
typedef struct { Compiler *c; int depth; } DynTail;
static int dyn_tail_leaf(const VpLeaf *leaf, void *ud) {
  const DynTail *t = ud;
  if (leaf->kind == VPK_NIL) return 0;
  if (leaf->kind == VPK_GAVE_UP) return 1;
  if (nt_kind(t->c->nt, leaf->node) == NK_ReturnNode) return 0;
  return dyn_may_callable(t->c, leaf->node, t->depth + 1);
}
static int dyn_tail_may_callable(Compiler *c, int n, int depth) {
  DynTail t = { c, depth };
  return for_each_value_position(c->nt, n, VPS_IF | VPS_UNLESS | VPS_BEGIN, dyn_tail_leaf, &t);
}

/* What method mi returns: its body's last value and every `return`. */
static int dyn_returns_walk(Compiler *c, int mi, int depth) {
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  if (m->body < 0 || m->cs_synth || m->is_lowered_yield || g_dyn.returns_open) return 1;
  /* a define_method body, or one a method_missing could stand in for */
  if (m->def_node < 0 || nt_kind(nt, m->def_node) != NK_DefNode) return 1;
  if (dyn_tail_may_callable(c, m->body, depth)) return 1;
  for (int r = g_dyn.rhead[mi]; r >= 0; r = g_dyn.rnext[r]) {
    int ac; const int *av = nt_call_args(nt, r, &ac);
    if (ac == 1 && dyn_may_callable(c, av[0], depth + 1)) return 1;
  }
  return 0;
}
static int dyn_returns_may_callable(Compiler *c, int mi, int depth) {
  if (mi < 0 || mi >= g_dyn.nscope) return 1;
  /* a container seed's return is checked to be one when it returns */
  if (mi < c->nscopes && c->scopes[mi].ret_rbs_cont) return 0;
  unsigned char *m = &g_dyn.rcall[mi];
  if (*m == 3) return 1;
  if (*m) return *m == 2;
  *m = 3;
  int r = dyn_returns_walk(c, mi, depth);
  g_dyn.rcall[mi] = r ? 2 : 1;
  return r;
}

/* Can call `n` dispatch to method mi? Not when its receiver's type is one
   that does not have it: a builtin value, or an object whose class (or a
   subclass of it) has another. A method on Object, Kernel, a builtin class
   or a module can be anyone's. "Can" over-approximates on purpose: a
   subclass's method counts for a receiver typed as its parent. */
static int dyn_site_may_reach(Compiler *c, int n, int mi) {
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  if (m->is_cmethod || m->class_id < 0) return 1;
  ClassInfo *mc = &c->classes[m->class_id];
  if (!class_def_is_class(nt, mc->def_node)) return 1;
  if (is_builtin_class_name(mc->name) || sp_streq(mc->name, "Object") || sp_streq(mc->name, "BasicObject"))
    return 1;
  int recv = nt_ref(nt, n, "receiver");
  int cls = -1;
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    Scope *encl = comp_scope_of(c, n);
    /* a class method's self is the class, whose methods are not scopes here */
    if (!encl || encl->is_cmethod || encl->class_id < 0) return 1;
    cls = encl->class_id;
  }
  else {
    TyKind rt = comp_ntype(c, recv);
    if (ty_is_untyped(rt)) return 1;
    if (!ty_is_object(rt)) return 0;
    cls = ty_object_class(rt);
  }
  /* mi's class is cls or one below it */
  for (int k = m->class_id; k >= 0; k = c->classes[k].parent) if (k == cls) return 1;
  /* or cls inherits mi from a class above it */
  mtab_enter(c);   /* (the candidate owner of the scopes of the name: whether cls's chain holds scope mi, one of every scope of the name this survey walks) */
  int holds = comp_method_in_chain(c, cls, m->name, NULL) == mi;
  mtab_leave(c);
  return holds;
}

/* What parameter j of method mi can be handed: the argument each call
   that can reach it passes there. Only a method whose parameters are all
   plain required ones, in a program that names no method by a name it
   computes and nothing names this one by a literal. */
static int dyn_param_walk(Compiler *c, Scope *m, int j, int depth) {
  const NodeTable *nt = c->nt;
  int mi = (int)(m - c->scopes);
  if (!m->name || m->is_cmethod || sp_streq(m->name, "initialize")) return 1;
  if (m->nrequired != m->nparams || m->rest_idx >= 0 || m->kwrest_idx >= 0 || m->npost_rest) return 1;
  /* a method Ruby calls by itself has callers the source does not show:
     an operator (`case` calls ===, Comparable calls <=>), a setter (`||=`),
     and a few protocol names that take an argument */
  static const char *const implicit[] = {
    "eql?", "coerce", "each", "method_missing", "respond_to_missing?", NULL };
  if (!(isalpha((unsigned char)m->name[0]) || m->name[0] == '_') || name_is_plain_setter(m->name)) return 1;
  for (int i = 0; implicit[i]; i++) if (sp_streq(m->name, implicit[i])) return 1;
  if (g_dyn.open_names || anh_find(&g_dyn.lnames, m->name) >= 0) return 1;
  int h = anh_find(&g_dyn.cnames, m->name);
  for (int n = h >= 0 ? g_dyn.chead[h] : -1; n >= 0; n = g_dyn.cnext[n]) {
    if (!dyn_site_may_reach(c, n, mi)) continue;
    int ac; const int *av = nt_call_args(nt, n, &ac);
    for (int k = 0; k < ac; k++) {
      NodeKind ak = nt_kind(nt, av[k]);
      /* `...` has no NK_ kind of its own; its type name is the check */
      if (ak == NK_SplatNode || ak == NK_KeywordHashNode || ak == NK_ForwardingArgumentsNode) return 1;
    }
    if (ac != m->nparams) continue;   /* it raises ArgumentError instead */
    if (dyn_may_callable(c, av[j], depth + 1)) return 1;
  }
  return 0;
}
static int dyn_param_may_callable(Compiler *c, Scope *m, int j, int depth) {
  int mi = (int)(m - c->scopes);
  if (mi < 0 || mi >= g_dyn.nscope || j < 0 || j >= DYN_ARGS) return 1;
  unsigned char *p = &g_dyn.pcall[(size_t)mi * DYN_ARGS + (size_t)j];
  if (*p == 3) return 1;
  if (*p) return *p == 2;
  *p = 3;
  int r = dyn_param_walk(c, m, j, depth);
  g_dyn.pcall[(size_t)mi * DYN_ARGS + (size_t)j] = r ? 2 : 1;
  return r;
}

static int dyn_may_callable_walk(Compiler *c, int v, int depth) {
  const NodeTable *nt = c->nt;
  TyKind t = comp_ntype(c, v);
  if (t == TY_PROC || t == TY_METHOD || t == TY_CURRY) return 1;
  if (!ty_is_untyped(t)) return 0;
  switch (nt_kind(nt, v)) {
    case NK_NilNode: case NK_HashNode: case NK_ArrayNode: case NK_StringNode:
    case NK_InterpolatedStringNode: case NK_IntegerNode: case NK_SymbolNode:
    case NK_TrueNode: case NK_FalseNode:
      return 0;
    case NK_ParenthesesNode: case NK_StatementsNode: case NK_IfNode: case NK_UnlessNode:
    case NK_BeginNode:
      return dyn_tail_may_callable(c, v, depth);
    case NK_AndNode: case NK_OrNode:
      return dyn_may_callable(c, nt_ref(nt, v, "left"), depth + 1) ||
             dyn_may_callable(c, nt_ref(nt, v, "right"), depth + 1);
    case NK_LocalVariableReadNode: {
      const char *vn = nt_str(nt, v, "name");
      Scope *vs = vn ? comp_scope_of(c, v) : NULL;
      LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
      if (!lv || lv->is_block_param || lv->is_cell) return 1;
      if (vs->blk_param && sp_streq(vs->blk_param, vn)) return 1;
      int saw = 0;
      if (lv->is_param) {
        int j = an_param_idx(vs, vn);
        if (j < 0 || dyn_param_may_callable(c, vs, j, depth)) return 1;
        saw = 1;
      }
      for (int w = comp_lvw_first_sc(c, (int)(vs - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
        if (comp_scope_of(c, w) != vs) continue;
        const char *wn = nt_str(nt, w, "name");
        if (!wn || !sp_streq(wn, vn)) continue;
        if (nt_kind(nt, w) != NK_LocalVariableWriteNode) return 1;
        saw = 1;
        if (dyn_may_callable(c, nt_ref(nt, w, "value"), depth + 1)) return 1;
      }
      return !saw;
    }
    case NK_CallNode: {
      const char *nm = nt_str(nt, v, "name");
      if (!nm || nt_ref(nt, v, "block") >= 0) return 1;
      /* on a boxed or builtin receiver it may be the builtin's answer, unless
         no builtin has the name and every method of it is a container
         return seed's, checked at its return (Scope.ret_rbs_cont) */
      int recv = nt_ref(nt, v, "receiver");
      if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode && !ty_is_object(comp_ntype(c, recv)))
        return !dyn_rbs_cont_name(c, nm);
      /* self in a class method is the class: its methods (a `class << self`
         accessor) are not walked */
      if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
        Scope *encl = comp_scope_of(c, v);
        if (!encl || encl->is_cmethod) return 1;
      }
      /* an attribute reader is a slot, which may hold anything */
      if (comp_name_reader_any(c, nm)) return 1;
      /* a user method only a subclass defines leaves the receiver's own
         class with the builtin's */
      {
        int rcls = -1;
        if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) rcls = ty_object_class(comp_ntype(c, recv));
        else { Scope *encl = comp_scope_of(c, v); rcls = encl ? encl->class_id : -1; }
        if (rcls >= 0 && call_target(c, v, rcls, nm, 0, NULL) < 0) return 1;
        if (rcls < 0 && call_target(c, v, -1, nm, CT_TOP, NULL) < 0) return 1;
      }
      int any = 0;
      for (int mi = dyn_scopes_named(c, nm); mi >= 0; mi = g_dyn.snext[mi]) {
        if (!dyn_site_may_reach(c, v, mi)) continue;
        any = 1;
        if (dyn_returns_may_callable(c, mi, depth)) return 1;
      }
      return !any;
    }
    default: return 1;
  }
}
static int dyn_may_callable(Compiler *c, int v, int depth) {
  if (v < 0 || depth > 16) return 1;
  if (!g_dyn.fresh) dyn_memo_reset(c);
  dyn_callable_index(c);
  if (v >= g_dyn.nlit) return 1;   /* a node made after the memo was sized */
  unsigned char *m = &g_dyn.callable[v];
  if (*m == 3) return 1;
  if (*m) return *m == 2;
  *m = 3;
  int r = dyn_may_callable_walk(c, v, depth);
  g_dyn.callable[v] = r ? 2 : 1;
  return r;
}

static int dyn_open_site(Compiler *c, int n, int *shift) {
  const NodeTable *nt = c->nt;
  *shift = 0;
  if (n < 0 || nt_kind(nt, n) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, n, "name");
  int r = nt_ref(nt, n, "receiver");
  if (!nm || r < 0) return 0;
  TyKind rt = comp_ntype(c, r);
  if (sp_streq(nm, "bind_call")) { *shift = 1; return rt == TY_METHOD; }
  if (!is_proc_invoke(nm)) return 0;
  if (rt == TY_CURRY) return 1;
  return rt == TY_POLY && dyn_may_callable(c, r, 0);
}

/* What the targets of dynamic call `n` do with its argument at position k
   (see DynReach). Asked by the pass below and by the emitters, which run
   after the last pass: the memo is refilled once for them. */
void dyn_call_reach(Compiler *c, int n, int k, DynReach *r) {
  memset(r, 0, sizeof *r);
  if (!g_dyn.fresh) dyn_memo_reset(c);
  r->argc1 = call_plain_argc(c, n) + 1;
  dyn_reach_value(c, nt_ref(c->nt, n, "receiver"), k, 0, r);
  if (r->unknown && !r->app && dyn_any_appender(c)) r->app = 1;
}
/* A `yield` in a method whose block is a real proc: one lowered to take it
   (it keeps its block, calls itself, or yields from a lifted body), where
   the yield calls the proc with the type-erased ABI as `blk.call` does.
   Answers the method, whose call sites pass the blocks it reaches, or -1
   for a yield spliced into its call sites. */
int dyn_yield_site(Compiler *c, int y) {
  if (y < 0 || nt_kind(c->nt, y) != NK_YieldNode) return -1;
  Scope *s = comp_scope_of(c, y);
  return s && s->name && s->is_lowered_yield ? (int)(s - c->scopes) : -1;
}
/* The types position k's parameter has in the blocks method mi's call sites
   pass (mi a proc form: the method it copies), into out: the distinct ones,
   as many as DynParams holds; unknown when a call site that may be a call of
   mi passes no literal block or one without a plain parameter there, or when
   there are more types than that. app: a block appends to the parameter;
   keeps: one may keep what it reads.
   A boxed argument is handed to a pointer-typed parameter as that pointer
   (emit_proc_call_args). A call the plan does not resolve is of mi when its
   receiver is a builtin value of mi's class, and of another method of the
   name (a Hash's `pm` beside a String's) when it is of another class. */
void dyn_blk_params(Compiler *c, int mi, int k, DynParams *out) {
  const NodeTable *nt = c->nt;
  memset(out, 0, sizeof *out);
  if (mi >= 0 && mi < c->nscopes && c->scopes[mi].is_proc_form) mi = proc_form_source(c, mi);
  if (mi < 0 || mi >= c->nscopes || !c->scopes[mi].name || k < 0 || k >= DYN_ARGS) { out->unknown = 1; return; }
  if (!g_dyn.fresh) dyn_memo_reset(c);
  dyn_blk_index(c);
  int h = anh_find(&g_dyn.bnames, c->scopes[mi].name);
  for (int e = h >= 0 ? g_dyn.bhead[h] : -1; e >= 0; e = g_dyn.bnext[e]) {
    int n = g_dyn.bnode[e], b = nt_ref(nt, n, "block");
    const CallPlan p = cplan_user_fresh(c, n);
    if (p.mi >= 0 && p.mi != mi) continue;
    int hit = p.mi == mi;
    if (p.mi < 0) {
      int rv = nt_ref(nt, n, "receiver");
      const char *bn = rv >= 0 ? builtin_class_of_type(comp_ntype(c, rv)) : NULL;
      int ci = c->scopes[mi].class_id;
      if (bn && ci >= 0) { if (!sp_streq(bn, c->classes[ci].name)) continue; hit = 1; }
    }
    const char *pn = hit && nt_kind(nt, b) == NK_BlockNode ? dyn_lit_param_name(c, b, k) : NULL;
    Scope *bs = pn ? comp_scope_of(c, b) : NULL;
    LocalVar *q = bs ? scope_local(bs, pn) : NULL;
    if (!q) { out->unknown = 1; return; }
    if (dyn_lit_bits(c, b) & (1u << k)) out->app = 1;
    if (k >= 14 || (dyn_lit_bits(c, b) & (1u << (16 + k)))) out->keeps = 1;
    int seen = 0;
    for (int t = 0; t < out->n; t++) if (out->ty[t] == q->type) seen = 1;
    if (seen) continue;
    if (out->n == (int)(sizeof out->ty / sizeof out->ty[0])) { out->unknown = 1; return; }
    out->ty[out->n++] = q->type;
  }
}
/* What the blocks such a yield reaches do with its argument at position k. */
static void dyn_yield_reach(Compiler *c, int y, int k, DynReach *r) {
  memset(r, 0, sizeof *r);
  if (!g_dyn.fresh) dyn_memo_reset(c);
  int mi = dyn_yield_site(c, y);
  if (mi >= 0 && dyn_blk_rest_takes(c, mi, k)) r->app = 1;
  unsigned bits = mi >= 0 ? dyn_blk_bits(c, mi) : DYN_OPEN;
  if (bits & DYN_OPEN) r->unknown = 1;
  dyn_fold(r, bits, k, 1, 0, TY_UNKNOWN);
  /* a post of one of the blocks may bind position k by the count */
  if (mi >= 0 && g_dyn.blkpost[mi] == 2) r->app = 1;
  if (r->unknown && !r->app && dyn_any_appender(c)) r->app = 1;
}
/* May a lowered method's yield at position k hand the targets the shared
   handle's live bytes in the plain slot, as a call does when every target
   reads the box or only reads the parameter (emit_proc_call_args)? The
   blocks its call sites pass are the targets; a copy is taken otherwise,
   per yield, which an appending loop would pay for the whole String each
   time. */
int dyn_yield_live(Compiler *c, int mi, int k) {
  if (!g_dyn.fresh) dyn_memo_reset(c);
  if (mi < 0 || mi >= c->nscopes || !c->scopes[mi].is_lowered_yield || k < 0 || k >= 14) return 0;
  unsigned bits = dyn_blk_bits(c, mi);
  return !(bits & DYN_OPEN) && !(bits & (1u << (16 + k)));
}
/* The emitters' memo is filled from the settled types; the analysis marks it
   stale whenever a pass may change them. */
static void dyn_memo_stale(void) { g_dyn.fresh = 0; }

void dyn_value_reach(Compiler *c, int v, int k, DynReach *r) {
  memset(r, 0, sizeof *r);
  if (!g_dyn.fresh) dyn_memo_reset(c);
  if (v < 0) r->unknown = 1;
  else dyn_reach_value(c, v, k, 0, r);
  if (r->unknown && !r->app && dyn_any_appender(c)) r->app = 1;
}

/* Pull a String variable at a dynamic call into the shared handle: its read
   is marked strbuf_box, so the argument is the handle and the call boxes it
   as one. Answers 1 when it changed anything. A variable this cannot pull --
   a block parameter, a captured local, an ivar -- is left as it is. An element of a local Array literal splatted into the call
   (`s = [v]; f.call(*s)`) leaves its read unmarked (`mark_read` 0): the
   container rule (promote_shared_stored_strings) widens the Array to hold
   the handle and marks the read itself, and a read marked here first kept
   the Array a StrArray the handle could not go into. */
static int dyn_pull_arg(Compiler *c, int a, int mark_read) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, a) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, a, "name");
  Scope *vs = vn ? comp_scope_of(c, a) : NULL;
  LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
  if (!lv || lv->is_cell) return 0;
  if (!ty_is_string(lv->type)) return 0;
  int changed = 0;
  /* --share-strings: a block's parameter the rule made the handle hands it
     over as a handle local does: only the read is left to mark */
  if (lv->is_block_param && repr_of_slot(c, lv).share) {
    if (!mark_read || comp_strbuf_box_stored(c, a)) return 0;
    comp_set_strbuf_box(c, a, 1); comp_sn_retype(c, a, TY_STRBUF);
    return 1;
  }
  /* the method's own parameter, handed on (`def via(s, f) = f.call(s)`): it
     takes the handle, and pull_args_into_handle_params pulls via's callers in
     on its next run */
  if (lv->is_param) {
    if (lv->is_block_param || an_param_idx(vs, vn) < 0) return 0;
    if (lv->type != TY_STRBUF || !lv->str_shared) {
      lv_set_type(lv, TY_STRBUF); { lv->str_shared = 1; comp_touch_scope(lv->owner); } changed = 1;
    }
    if (mark_read && !comp_strbuf_box_stored(c, a)) { comp_set_strbuf_box(c, a, 1); comp_sn_retype(c, a, TY_STRBUF); changed = 1; }
    return changed;
  }
  if (lv->is_block_param) return 0;
  /* already the handle: only this read is left to mark (the shape walk below
     scans the scope's calls, and a pass asks at every call site) */
  if (lv->type == TY_STRBUF && lv->str_shared) {
    if (!mark_read || comp_strbuf_box_stored(c, a)) return 0;
    comp_set_strbuf_box(c, a, 1); comp_sn_retype(c, a, TY_STRBUF);
    return 1;
  }
  if (!strbuf_slot_eligible_shape(c, vn, vs, lv)) return changed;
  if (lv->type != TY_STRBUF || !lv->str_shared) { lv_set_type(lv, TY_STRBUF); { lv->str_shared = 1; comp_touch_scope(lv->owner); } changed = 1; }
  if (mark_read && !comp_strbuf_box_stored(c, a)) { comp_set_strbuf_box(c, a, 1); comp_sn_retype(c, a, TY_STRBUF); changed = 1; }
  return changed;
}

/* ---- A String an `initialize` appends to: `new`, `raise C, s` (#6179) --

   A constructor is reached through sp_C_new, which about two dozen emitters
   call: a constant's `new`, a class value's, `self.new` in a class method,
   `raise`, a Struct's and a Data's, the poly `new` dispatch. So its
   parameters kept the value ABI, and an initialize that appended to its
   String appended to a copy. A String parameter the initialize appends to, or hands on to
   a method or a `super` that does, takes the shared handle instead: one C
   type every binder can hand over (emit_arg_or_default's handle arm, and
   the class-value arms through the box). The caller's String variable at
   every `new` and `raise` that can reach it is pulled into the handle.

   Only such an initialize changes. One that reads its String, stores it or
   ignores it keeps `const char *`, and so does every caller of it, so a
   program without one emits the C it did. */

/* Which of initialize `mi`'s parameters are appended to: by the body, by a
   method the body hands one to, or by the parent initialize a `super`
   hands one to (whose parameter this pass made the handle already). Every
   parameter, keywords and optionals too: a constructor binds them all
   through the static layout. */
static unsigned ctor_append_scan(Compiler *c, int mi, unsigned *kept_out) {
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  const char *pn[DYN_ARGS];
  int np = m->nparams < DYN_ARGS ? m->nparams : DYN_ARGS;
  unsigned app = 0, kept = 0;
  for (int k = 0; k < np; k++) {
    pn[k] = m->pnames[k];
    if (an_param_mutated_in_place(c, mi, k)) app |= 1u << k;
  }
  dyn_body_scan(c, m->body, pn, np, &app, &kept);
  if (kept_out) *kept_out = kept;
  /* a parameter the body yields, where a `new(..., &pr)` hands the
     initialize a proc that appends at that position: the constructor runs
     its clone, whose yield boxes what the parameter holds (#6179) */
  if (m->yields) {
    dyn_blk_index(c);
    int h = anh_find(&g_dyn.bnames, "new");
    for (int y = comp_kind_first(c, NK_YieldNode); h >= 0 && y >= 0; y = comp_kind_next(c, y)) {
      if (nt_kind(nt, y) != NK_YieldNode || comp_scope_of(c, y) != m) continue;
      int yc; const int *yv = nt_call_args(nt, y, &yc);
      for (int k = 0; k < yc && k < DYN_ARGS; k++) {
        NodeKind yk = nt_kind(nt, yv[k]);
        if (yk == NK_SplatNode || yk == NK_KeywordHashNode) break;
        int j = yk == NK_LocalVariableReadNode ? an_param_idx(m, nt_str(nt, yv[k], "name")) : -1;
        if (j < 0 || j >= DYN_ARGS || (app & (1u << j))) continue;
        for (int e = g_dyn.bhead[h]; e >= 0; e = g_dyn.bnext[e]) {
          int u = g_dyn.bnode[e], ba = nt_ref(nt, u, "block");
          if (nt_kind(nt, ba) != NK_BlockArgumentNode || dyn_call_target_mi(c, u) != mi) continue;
          DynReach r; memset(&r, 0, sizeof r);
          dyn_reach_value(c, nt_ref(nt, ba, "expression"), k, 0, &r);
          if (!r.unlifted && (r.app || (r.unknown && dyn_any_appender(c)))) { app |= 1u << j; break; }
        }
      }
    }
  }
  int pi = m->class_id >= 0 ? cplan_super_target(c, -1, m, NULL) : -1;
  if (pi < 0 || !c->scopes[pi].name || !is_initialize_name(c->scopes[pi].name)) return app;
  Scope *pm = &c->scopes[pi];
  int ph = 0;
  for (int pj = 0; pj < pm->nparams && !ph; pj++) {
    LocalVar *d = pm->pnames[pj] ? scope_local(pm, pm->pnames[pj]) : NULL;
    ph = d && d->dyn_handle;
  }
  for (int pass = 0; ph && pass < 2; pass++) {
    NodeKind sk = pass ? NK_ForwardingSuperNode : NK_SuperNode;
    for (int q = comp_kind_first(c, sk); q >= 0; q = comp_kind_next(c, q)) {
      if (nt_kind(nt, q) != sk || comp_scope_of(c, q) != m) continue;
      for (int pj = 0; pj < pm->nparams; pj++) {
        LocalVar *d = pm->pnames[pj] ? scope_local(pm, pm->pnames[pj]) : NULL;
        if (!d || !d->dyn_handle) continue;
        int src = -1;
        if (pass) src = zsuper_param_source(c, m, pm, pj);
        else {
          int an = arg_layout_param_node(c, pm, q, pj, NULL);
          if (an >= 0 && nt_kind(nt, an) == NK_LocalVariableReadNode)
            src = an_param_idx(m, nt_str(nt, an, "name"));
        }
        if (src >= 0 && src < DYN_ARGS) app |= 1u << src;
      }
    }
  }
  return app;
}

/* ...memoized for the readers that ask after the last pass. The pass itself
   scans: converting a parent moves a child's answer within it. */
static unsigned ctor_append_bits(Compiler *c, int mi) {
  if (mi < 0 || mi >= g_dyn.nscope) return 0;
  if (!(g_dyn.ctor[mi] & DYN_DONE)) {
    unsigned kept = 0, app = ctor_append_scan(c, mi, &kept);
    g_dyn.ctor[mi] = DYN_DONE | (app & 0xffffu) | ((kept & 0x3fffu) << 16);
  }
  return g_dyn.ctor[mi];
}
/* For the binders: does initialize `mi` only read its parameter j's bytes
   (the receiver of a String method that answers a new value, printed,
   interpolated), in a program where some initialize appends to one? A
   String that is the shared handle can then go over as its live bytes: the
   copy a handle's plain read takes is for a callee that may keep it. A
   program with no appending initialize keeps its C. */
int ctor_param_reads_only(Compiler *c, int mi, int j) {
  if (!g_dyn.fresh) dyn_memo_reset(c);
  if (mi < 0 || mi >= c->nscopes || j < 0 || j >= 14) return 0;
  if (g_dyn.ctor_any < 0) {
    g_dyn.ctor_any = 0;
    for (int k = dyn_scopes_named(c, "initialize"); k >= 0 && !g_dyn.ctor_any; k = g_dyn.snext[k])
      for (int q = 0; q < c->scopes[k].nparams && !g_dyn.ctor_any; q++) {
        LocalVar *v = c->scopes[k].pnames[q] ? scope_local(&c->scopes[k], c->scopes[k].pnames[q]) : NULL;
        g_dyn.ctor_any = v && v->dyn_handle;
      }
  }
  if (!g_dyn.ctor_any) return 0;
  unsigned bits = ctor_append_bits(c, mi);
  return !((bits >> j) & 1u) && !((bits >> (16 + j)) & 1u);
}

/* Does initialize `mi` pass its local `vn` to a yield? */
static int ctor_yields_name(Compiler *c, int mi, const char *vn) {
  const NodeTable *nt = c->nt;
  for (int y = comp_kind_first(c, NK_YieldNode); y >= 0; y = comp_kind_next(c, y)) {
    if (nt_kind(nt, y) != NK_YieldNode || comp_scope_of(c, y) != &c->scopes[mi]) continue;
    int ac; const int *av = nt_call_args(nt, y, &ac);
    for (int k = 0; k < ac; k++)
      if (nt_kind(nt, av[k]) == NK_LocalVariableReadNode && nt_str(nt, av[k], "name") &&
          sp_streq(nt_str(nt, av[k], "name"), vn)) return 1;
  }
  return 0;
}

static int ctor_convert_params(Compiler *c) {
  int changed = 0;
  for (int mi = dyn_scopes_named(c, "initialize"); mi >= 0; mi = g_dyn.snext[mi]) {
    Scope *m = &c->scopes[mi];
    if (m->is_cmethod || m->class_id < 0 || m->def_node < 0) continue;
    unsigned app = ctor_append_scan(c, mi, NULL);
    for (int j = 0; app && j < m->nparams && j < DYN_ARGS; j++) {
      if (!(app & (1u << j))) continue;
      LocalVar *q = m->pnames[j] ? scope_local(m, m->pnames[j]) : NULL;
      if (!q || !q->is_param || q->is_block_param || q->is_cell || q->dyn_handle) continue;
      /* TY_STRBUF: retained in a shared ivar (#4363), or typed from a
         handle argument */
      if (q->type != TY_STRBUF) continue;
      q->dyn_handle = 1; comp_touch_scope(q->owner); changed = 1;
    }
  }
  return changed;
}

/* The initialize methods `new` or `raise` call `u` can reach, into out[]
   (at most cap; a cap of c->nscopes holds any set, each target being a
   scope of its own, and the callers pass that: a set cut short would leave
   an arm the pull never sees), with *first the index of the call's first argument the
   initialize binds (1 for `raise C, s`) and *boxed set when the call
   dispatches on a class value and so hands its arguments over boxed. `C.new`
   reaches C's; `new` or `self.new` in a class method, the class's and its
   subclasses'; a class value, the classes its switch has an arm for (for
   its `[]`, the Struct and Data classes, whose `[]` is `new`: cplan_as_new). A
   class with a `new` of its own is not constructed by the call. */
int ctor_call_targets(Compiler *c, int u, int *first, int *boxed, int *out, int cap) {
  const NodeTable *nt = c->nt;
  *first = 0; *boxed = 0;
  if (!g_dyn.fresh) dyn_memo_reset(c);
  const char *un = nt_str(nt, u, "name");
  if (!un) return 0;
  int recv = nt_ref(nt, u, "receiver"), cls = -1, sub = 0, any = 0;
  if (cplan_as_new(c, u, -1)) {
    NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
    Scope *es = comp_scope_of(c, u);
    if (nt_is_const_ref_kind(rk)) {
      cls = const_node_class_index(c, recv);
      if (cls < 0) return 0;
    }
    else if (rk == NK_SelfNode) {
      if (!es || !es->is_cmethod || es->class_id < 0) return 0;
      cls = es->class_id; sub = 1; *boxed = recv >= 0;
    }
    else {
      TyKind rt = comp_ntype(c, recv);
      if (ty_is_object(rt)) return 0;   /* an object's own `new` */
      any = 2; *boxed = 1;
    }
  }
  else if (sp_streq(un, "raise") && recv < 0) {
    int a = nt_ref(nt, u, "arguments"), ac = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    if (ac < 2 || nt_kind(nt, av[1]) == NK_SplatNode || nt_kind(nt, av[0]) == NK_SplatNode) return 0;
    *first = 1;
    NodeKind rk = nt_kind(nt, av[0]);
    if (nt_is_const_ref_kind(rk)) {
      cls = const_node_class_index(c, av[0]);
      if (cls < 0) return 0;
    }
    else { any = 1; *boxed = 1; }
  }
  else return 0;
  int n = 0;
  /* a class value: the classes its `new` switch has an arm for -- the ones
     the call can reach (dynamic_new_may_reach), and for `raise k, s` every
     exception class (emit_raise_class_value) */
  if (any) {
    for (int k = 0; k < c->nclasses && n < cap; k++) {
      if (any == 2 ? !cplan_as_new(c, u, k) || !dynamic_new_may_reach(c, u, k) : !class_is_exc_subclass(c, k)) continue;
      int mi = cplan_new_arm_initialize(c, u, k);
      if (mi < 0 || c->scopes[mi].is_cmethod) continue;
      int dup = 0;
      for (int e = 0; e < n && !dup; e++) dup = out[e] == mi;
      if (!dup) out[n++] = mi;
    }
    return n;
  }
  int nd = 0; const int *ds = sub ? comp_descendants(c, cls, &nd) : NULL;
  for (int d = -1; d < nd && n < cap; d++) {
    int k = d < 0 ? cls : ds[d];
    if (cplan_user_new(c, sub ? -1 : u, k) >= 0) continue;
    /* (a `new` in a class method builds self, which may be a subclass: the
       constructor's switch, whose arms run the table's) */
    int mi = cplan_hook_target(c, sub ? -1 : u, k, "initialize", NULL);
    if (mi < 0 || c->scopes[mi].is_cmethod) continue;
    int dup = 0;
    for (int e = 0; e < n && !dup; e++) dup = out[e] == mi;
    if (!dup) out[n++] = mi;
  }
  return n;
}

/* The argument node call `u` binds parameter j of initialize `m` to, or -1:
   by the call's layout, or for `raise C, s` the one message argument. */
static int ctor_param_arg(Compiler *c, Scope *m, int u, int first, int j) {
  if (!first) return arg_layout_param_node(c, m, u, j, NULL);
  int ac; const int *av = nt_call_args(c->nt, u, &ac);
  if (ac != 2) return -1;
  ArgLayout L;
  arg_layout(c, m, av + 1, 1, -1, 0, &L);
  int r = j < m->nparams && L.from[j] == ARG_NODE ? av[1 + L.arg[j]] : -1;
  arg_layout_free(&L);
  return r;
}

/* The splatted Array literal call `u` holds argument node `a` in, or -1. */
static int ctor_arg_in_splat(Compiler *c, int u, int a) {
  const NodeTable *nt = c->nt;
  int ac; const int *av = nt_call_args(nt, u, &ac);
  for (int k = 0; k < ac; k++) {
    if (nt_kind(nt, av[k]) != NK_SplatNode) continue;
    int x = nt_ref(nt, av[k], "expression");
    int en = 0; const int *el = x >= 0 && nt_kind(nt, x) == NK_ArrayNode ? nt_arr(nt, x, "elements", &en) : NULL;
    for (int e = 0; e < en; e++) if (el[e] == a) return x;
  }
  return -1;
}

/* Can initialize parameter q take the handle? A String one can, unless a
   block captures it or the initialize yields it (see ctor_convert_params). */
static int ctor_param_can_share(Compiler *c, int mi, LocalVar *q) {
  Scope *m = &c->scopes[mi];
  if (!q || !q->is_param || q->is_block_param || q->is_cell) return 0;
  if (!ty_is_string(q->type)) return 0;
  return !((m->yields || m->is_lowered_yield) && ctor_yields_name(c, mi, q->name));
}

/* The caller side: the String variable each such call binds to a handle
   parameter becomes the handle. A static call binds it through the handle
   arm, which takes the local's handle. A call on a class value boxes its
   arguments once for every arm of its switch, so its read is marked to box
   the handle, and every initialize the switch can reach takes the handle
   at that argument, not only the ones that append: a class it reaches that
   keeps the String (`@s = s`) then keeps the caller's own, as in CRuby,
   where an arm reading a plain String would have taken the handle's live
   bytes. When one of them cannot take it, the read is left as it is, and so
   is what cannot be pulled -- a block's parameter, a captured local, a
   global. */
static int ctor_pull_args(Compiler *c) {
  const NodeTable *nt = c->nt;
  int any = 0;
  for (int mi = dyn_scopes_named(c, "initialize"); mi >= 0 && !any; mi = g_dyn.snext[mi])
    for (int j = 0; j < c->scopes[mi].nparams && !any; j++) {
      LocalVar *q = c->scopes[mi].pnames[j] ? scope_local(&c->scopes[mi], c->scopes[mi].pnames[j]) : NULL;
      any = q && q->dyn_handle;
    }
  if (!any) return 0;
  int changed = 0;
  int *tg = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes > 0 ? c->nscopes : 1));
  /* `super(t)` in an initialize, into the parent's handle parameter: a
     parameter of its own the super hands on is converted with the parent's
     (pull_args_into_handle_params), a local is pulled here */
  for (int q = comp_kind_first(c, NK_SuperNode); q >= 0; q = comp_kind_next(c, q)) {
    if (nt_kind(nt, q) != NK_SuperNode) continue;
    Scope *s = comp_scope_of(c, q);
    int pi = s && s->name && is_initialize_name(s->name) && s->class_id >= 0 ? cplan_super_target(c, q, s, NULL) : -1;
    if (pi < 0) continue;
    Scope *pm = &c->scopes[pi];
    for (int j = 0; j < pm->nparams && j < DYN_ARGS; j++) {
      LocalVar *d = pm->pnames[j] ? scope_local(pm, pm->pnames[j]) : NULL;
      if (!d || !d->dyn_handle) continue;
      int a = arg_layout_param_node(c, pm, q, j, NULL);
      if (a >= 0 && nt_kind(nt, a) == NK_LocalVariableReadNode) changed |= dyn_pull_arg(c, a, 0);
    }
  }
  /* `super` in a class's own `def self.new` is Class#new: it constructs
     through the class's initialize (and a subclass's, when the method is
     inherited), so the String it hands on is pulled as a `new` call's is,
     and `self.new`'s callers follow its parameter (pull_args_into_handle_params) */
  for (int pass = 0; pass < 2; pass++) {
    NodeKind sk = pass ? NK_ForwardingSuperNode : NK_SuperNode;
    for (int q = comp_kind_first(c, sk); q >= 0; q = comp_kind_next(c, q)) {
      if (nt_kind(nt, q) != sk) continue;
      Scope *s = comp_scope_of(c, q);
      if (!s || !s->is_cmethod || s->class_id < 0 || !s->name || !sp_streq(s->name, "new")) continue;
      int nd = 0; const int *ds = comp_descendants(c, s->class_id, &nd);
      for (int d = -1; d < nd; d++) {
        int k = d < 0 ? s->class_id : ds[d];
        int mi = cplan_hook_target(c, -1, k, "initialize", NULL);
        if (mi < 0) continue;
        Scope *m = &c->scopes[mi];
        for (int j = 0; j < m->nparams && j < DYN_ARGS; j++) {
          LocalVar *d2 = m->pnames[j] ? scope_local(m, m->pnames[j]) : NULL;
          if (!d2 || !d2->dyn_handle) continue;
          if (!pass) {
            int a = arg_layout_param_node(c, m, q, j, NULL);
            if (a >= 0 && nt_kind(nt, a) == NK_LocalVariableReadNode) changed |= dyn_pull_arg(c, a, 0);
            continue;
          }
          int pi = zsuper_param_source(c, s, m, j);
          LocalVar *src = pi >= 0 && s->pnames[pi] ? scope_local(s, s->pnames[pi]) : NULL;
          if (!src || !src->is_param || src->is_block_param || src->is_cell) continue;
          if (!ty_is_string(src->type)) continue;
          if (src->type != TY_STRBUF || !src->str_shared) {
            lv_set_type(src, TY_STRBUF); { src->str_shared = 1; comp_touch_scope(src->owner); } changed = 1;
          }
        }
      }
    }
  }
  for (int u = comp_kind_first(c, NK_CallNode); u >= 0; u = comp_kind_next(c, u)) {
    if (nt_kind(nt, u) != NK_CallNode) continue;
    int first, boxed;
    int n = ctor_call_targets(c, u, &first, &boxed, tg, c->nscopes);
    for (int t = 0; t < n; t++) {
      Scope *m = &c->scopes[tg[t]];
      for (int j = 0; j < m->nparams && j < DYN_ARGS; j++) {
        LocalVar *q = m->pnames[j] ? scope_local(m, m->pnames[j]) : NULL;
        if (!q || !q->dyn_handle) continue;
        int a = ctor_param_arg(c, m, u, first, j);
        if (a < 0) continue;
        NodeKind ak = nt_kind(nt, a);
        if (!boxed) {
          /* An element of a splatted Array literal (`C.new(*[s, 1])`) rides
             the Array the splat builds: a boxed one holds the handle once the
             read is marked, as a dynamic call's splat does (#5957's container
             rule). A String-only Array holds bytes until
             promote_spread_string_args marks the element a parameter that
             appends is placed on; what is left is left as it is. */
          int sx = ak == NK_LocalVariableReadNode ? ctor_arg_in_splat(c, u, a) : -1;
          if (sx >= 0) {
            if (comp_ntype(c, sx) == TY_POLY_ARRAY) changed |= dyn_pull_arg(c, a, 1);
            continue;
          }
          if (ak == NK_LocalVariableReadNode) changed |= dyn_pull_arg(c, a, 0);
          else if (ak == NK_InstanceVariableReadNode) {
            const char *vn = nt_str(nt, a, "name");
            int cid = vn ? comp_ivar_owner(c, a) : -1;
            if (cid >= 0 && strbuf_ivar_mut_kind(c, cid, vn) >= 0 && strbuf_promote_ivar(c, cid, vn)) changed = 1;
          }
          continue;
        }
        if (ak != NK_LocalVariableReadNode || comp_strbuf_box_stored(c, a)) continue;
        /* every arm's parameter this argument binds takes the handle, or
           none does */
        int ok = 1;
        for (int t2 = 0; t2 < n && ok; t2++) {
          Scope *m2 = &c->scopes[tg[t2]];
          for (int j2 = 0; j2 < m2->nparams && ok; j2++) {
            LocalVar *q2 = m2->pnames[j2] ? scope_local(m2, m2->pnames[j2]) : NULL;
            if (!q2 || q2->dyn_handle || ctor_param_arg(c, m2, u, first, j2) != a) continue;
            if ((ty_is_string(q2->type)) && !ctor_param_can_share(c, tg[t2], q2)) ok = 0;
          }
        }
        if (!ok) continue;
        for (int t2 = 0; t2 < n; t2++) {
          Scope *m2 = &c->scopes[tg[t2]];
          for (int j2 = 0; j2 < m2->nparams; j2++) {
            LocalVar *q2 = m2->pnames[j2] ? scope_local(m2, m2->pnames[j2]) : NULL;
            if (!q2 || q2->dyn_handle || (!ty_is_string(q2->type))) continue;
            if (ctor_param_arg(c, m2, u, first, j2) != a) continue;
            lv_set_type(q2, TY_STRBUF); { q2->str_shared = 1; comp_touch_scope(q2->owner); } q2->dyn_handle = 1; changed = 1;
          }
        }
        changed |= dyn_pull_arg(c, a, 1);
      }
    }
  }
  free(tg);
  return changed;
}

/* A POLY variable handed as argument k of dynamic call n: when a target the
   call can reach appends to the parameter it binds, its read is lifted
   (poly_strbuf_lift), and a method's own POLY parameter handed on this way
   pulls its callers in (poly_lift), as at a static call. */
static int dyn_lift_poly_arg(Compiler *c, int n, int k, int a) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, a) == NK_InstanceVariableReadNode) {
    if (comp_poly_strbuf_lift_stored(c, a)) return 0;
    DynReach r; memset(&r, 0, sizeof r);
    dyn_reach_value(c, nt_ref(nt, n, "receiver"), k, 0, &r);
    if (r.unlifted || (!r.app && !(r.unknown && dyn_any_appender(c)))) return 0;
    return lift_poly_read(c, NULL, NULL, a);
  }
  const char *vn = nt_str(nt, a, "name");
  Scope *vs = vn ? comp_scope_of(c, a) : NULL;
  LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
  if (!lv || lv->type != TY_POLY || comp_poly_strbuf_lift_stored(c, a)) return 0;
  if (!poly_var_may_hold_string(c, NULL, vn, vs, 0)) return 0;
  DynReach r; memset(&r, 0, sizeof r);
  dyn_reach_value(c, nt_ref(nt, n, "receiver"), k, 0, &r);
  if (r.unlifted) return 0;
  if (!r.app && !(r.unknown && dyn_any_appender(c))) return 0;
  comp_mark_poly_strbuf_lift(c, a, 1);
  if (lv->is_param && !lv->is_block_param && an_param_idx(vs, vn) >= 0) lv->poly_lift |= POLY_LIFT_APPENDED;
  return 1;
}

/* Run in the fixpoint beside promote_shared_stored_strings (so a container
   holding the String widens with it) and again after it beside
   pull_args_into_handle_params (so the parameters have settled). */
/* What the target of dynamic site `n` -- a call, or a yield into a real
   proc -- does with its argument at position k. */
static void dyn_site_reach(Compiler *c, int n, int k, DynReach *r) {
  if (nt_kind(c->nt, n) == NK_YieldNode) { dyn_yield_reach(c, n, k, r); return; }
  memset(r, 0, sizeof *r);
  dyn_reach_value(c, nt_ref(c->nt, n, "receiver"), k, 0, r);
}

/* Pull the String variables dynamic site `n` hands a target that appends to
   them into the shared handle. */
static int spread_demand_changed_local(Compiler *c, int splat);
/* The keyword arm of a site's reach (dyn_site_reach): a dynamic call's
   receiver, a lowered method's yield into the blocks its call sites pass
   (literal blocks, and a proc or Method passed with `&`), or an open site
   (a boxed callable or a curried proc, whose targets are unknown, and
   bind_call, whose UnboundMethod names its method). */
static void dyn_site_kw_reach(Compiler *c, int n, const char *key, DynReach *r) {
  const NodeTable *nt = c->nt;
  memset(r, 0, sizeof *r);
  if (!g_dyn.fresh) dyn_memo_reset(c);
  int shift = 0;
  if (nt_kind(nt, n) == NK_YieldNode) {
    int mi = dyn_yield_site(c, n);
    const char *mn = mi >= 0 ? c->scopes[mi].name : NULL;
    dyn_blk_index(c);
    int h = mn ? anh_find(&g_dyn.bnames, sp_streq(mn, "initialize") ? "new" : mn) : -1, any = 0;
    for (int e = h >= 0 ? g_dyn.bhead[h] : -1; e >= 0; e = g_dyn.bnext[e]) {
      int b = nt_ref(nt, g_dyn.bnode[e], "block");
      any = 1;
      if (nt_kind(nt, b) == NK_BlockNode) dyn_reach_kw(c, b, key, 0, r);
      else if (nt_kind(nt, b) == NK_BlockArgumentNode) dyn_reach_kw(c, nt_ref(nt, b, "expression"), key, 0, r);
      else r->unknown = 1;
    }
    if (!any) r->unknown = 1;
  }
  else if (dyn_open_site(c, n, &shift)) {
    /* a curried proc does not pass keywords on as keywords (CRuby counts
       them as a position and raises), so it is no keyword site */
    if (!shift && comp_ntype(c, nt_ref(nt, n, "receiver")) == TY_CURRY) { r->unlifted = "curry"; return; }
    if (shift) dyn_reach_kw(c, nt_ref(nt, n, "receiver"), key, 0, r);
    else r->unknown = 1;
  }
  else dyn_reach_kw(c, nt_ref(nt, n, "receiver"), key, 0, r);
  if (r->unknown && !r->app && dyn_any_kw_appender(c)) r->app = 1;
}
/* The keywords of site `n` (`f.call(k: s)`, `yield(k: s)` into a proc, an
   open site's): each value is bound by name to the target's keyword
   parameter of that name, through the boxed Hash the call builds, and a
   target that appends to it appended to a copy. The same pull as a
   position's: the Hash then holds the handle. */
static int dyn_pull_site_kw_args(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  int ac; const int *av = nt_call_args(nt, n, &ac);
  for (int k = 0; k < ac; k++) {
    if (nt_kind(nt, av[k]) != NK_KeywordHashNode) continue;
    int en = 0; const int *el = nt_arr(nt, av[k], "elements", &en);
    for (int e = 0; e < en; e++) {
      int v;
      const char *key = dyn_kw_elem_key(c, el[e], &v);
      if (!key || v < 0 || nt_kind(nt, v) != NK_LocalVariableReadNode) continue;
      TyKind vt = comp_ntype(c, v);
      if (!ty_is_string(vt)) continue;
      if (!local_is_handle(c, v)) {
        DynReach r;
        dyn_site_kw_reach(c, n, key, &r);
        if (r.unlifted || !r.app) continue;
      }
      changed |= dyn_pull_arg(c, v, 1);
    }
  }
  return changed;
}

static int dyn_pull_site_args(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  int a = nt_ref(nt, n, "arguments"), ac = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  for (int k = 0; k < ac && k < DYN_ARGS; k++) {
    NodeKind ak = nt_kind(nt, av[k]);
    /* A splat of an Array literal, or of a local every write of which is
       one: its String elements are the arguments (#5957's container rule,
       at a dynamic call). The parser folds `f.call(s, *e)` into one splat
       of `[s, *e]`, so this is also how a plain argument ahead of a splat
       arrives. */
    if (ak == NK_SplatNode) {
      int x = nt_ref(nt, av[k], "expression");
      int any = 0;
      for (int j = k; j < DYN_ARGS && !any; j++) {
        DynReach r;
        dyn_site_reach(c, n, j, &r);
        any = !r.unlifted && (r.app || (r.unknown && dyn_any_appender(c)));
      }
      if (!any || x < 0) break;
      changed |= spread_demand_changed_local(c, av[k]);
      int lits[64];
      int nl = comp_collect_array_lits(c, x, lits, 64, 0, NULL);
      for (int l = 0; l < nl; l++) {
        int en = 0; const int *ev = nt_arr(nt, lits[l], "elements", &en);
        for (int e = 0; e < en; e++) {
          TyKind et = comp_ntype(c, ev[e]);
          if (nt_kind(nt, ev[e]) == NK_LocalVariableReadNode && (ty_is_string(et)))
            changed |= dyn_pull_arg(c, ev[e], nt_kind(nt, x) == NK_ArrayNode);
        }
      }
      break;   /* the positions after a splat depend on its length */
    }
    if (ak == NK_InstanceVariableReadNode && comp_ntype(c, av[k]) == TY_POLY && nt_kind(nt, n) == NK_CallNode) {
      changed |= dyn_lift_poly_arg(c, n, k, av[k]);
      continue;
    }
    /* A String ivar goes over as its slot's handle once the slot is one:
       a target that appends to it makes it one (strbuf_promote_ivar) */
    if (ak == NK_InstanceVariableReadNode) {
      TyKind it = comp_ntype(c, av[k]);
      Scope *is = comp_scope_of(c, av[k]);
      if ((!ty_is_string(it)) || !is || is->class_id < 0 || is->is_cmethod) continue;
      DynReach r;
      dyn_site_reach(c, n, k, &r);
      if (r.unlifted) continue;
      if (!r.app && !(r.unknown && dyn_any_appender(c))) continue;
      changed |= strbuf_promote_ivar(c, is->class_id, nt_str(nt, av[k], "name"));
      continue;
    }
    if (ak != NK_LocalVariableReadNode) continue;
    TyKind at = comp_ntype(c, av[k]);
    /* A POLY variable boxes whatever it holds, and a plain String boxed
       is a copy: a target that appends to it gets its read lifted into
       the handle (pull_args_into_handle_params' rule, at a dynamic call) */
    if (at == TY_POLY) {
      if (nt_kind(nt, n) == NK_CallNode) changed |= dyn_lift_poly_arg(c, n, k, av[k]);
      continue;
    }
    if (!ty_is_string(at)) continue;
    /* A local that is the handle already goes over as the handle at every
       dynamic call, appending target or not: demoted, a read-only call
       would copy the whole String per call. */
    int already = local_is_handle(c, av[k]);
    if (!already) {
      DynReach r;
      dyn_site_reach(c, n, k, &r);
      if (r.unlifted) continue;   /* left as it is */
      if (!r.app && !(r.unknown && dyn_any_appender(c))) continue;
    }
    changed |= dyn_pull_arg(c, av[k], 1);
  }
  /* the keywords, by name, at a call and at a lowered yield alike */
  changed |= dyn_pull_site_kw_args(c, n);
  return changed;
}

/* ---- A String yielded into a spliced block (#6179) ---------------------

   A yielding method is spliced into its call sites, and so is the literal
   block. A block parameter that is the shared handle takes a String that
   is the handle yielded to it, and every variable bound to such a
   parameter is pulled in (dyn_pull_arg a yield's variables,
   pull_args_into_handle_params a method's callers). A program that yields
   no handle into an appending block keeps its C. */
/* The keywords of a spliced yield (`yield(k: x)`): a block keyword a
   handle is yielded to, and that the block lends, takes the handle, and
   then every variable yielded to it is pulled in; a proc a call site passes
   with `&` that appends to the keyword pulls the variable, whose handle the
   yield's Hash then carries. */
static int yield_splice_kw_handles(Compiler *c, int mi, int h, int kwh, int pass) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    int v;
    const char *key = dyn_kw_elem_key(c, el[e], &v);
    if (!key || v < 0 || nt_kind(nt, v) != NK_LocalVariableReadNode) continue;
    TyKind at = comp_ntype(c, v);
    if (!ty_is_string(at)) continue;
    int is_h = local_is_handle(c, v), into_h = 0;
    for (int ei = h >= 0 ? g_dyn.bhead[h] : -1; ei >= 0; ei = g_dyn.bnext[ei]) {
      int u = g_dyn.bnode[ei], blk = nt_ref(nt, u, "block");
      if (nt_kind(nt, blk) != NK_BlockNode || dyn_call_target_mi(c, u) != mi) continue;
      const char *kp = an_block_kw_param(c, blk, key);
      Scope *bs = kp ? comp_scope_of(c, blk) : NULL;
      LocalVar *t = bs ? scope_local(bs, kp) : NULL;
      if (!t || t->is_cell) continue;
      if (t->type == TY_STRBUF && t->str_shared) into_h = 1;
    }
    if (pass && into_h && !is_h) changed |= dyn_pull_arg(c, v, 0);
    for (int ei = !pass && h >= 0 ? g_dyn.bhead[h] : -1; ei >= 0; ei = g_dyn.bnext[ei]) {
      int u = g_dyn.bnode[ei], ba = nt_ref(nt, u, "block");
      if (nt_kind(nt, ba) != NK_BlockArgumentNode || dyn_call_target_mi(c, u) != mi) continue;
      int x = nt_ref(nt, ba, "expression");
      if (x < 0) continue;
      DynReach r; memset(&r, 0, sizeof r);
      dyn_reach_kw(c, x, key, 0, &r);
      if (r.unlifted || !(r.app || (r.unknown && dyn_any_kw_appender(c)))) continue;
      changed |= dyn_pull_arg(c, v, 1);
      break;
    }
  }
  return changed;
}
/* One yield of a spliced method (or a `blk.call` the splice expands as
   one): a spliced block's parameter a handle is yielded to, and then every
   variable yielded to it. */
static int yield_splice_site(Compiler *c, int y, int pass, ALocalAliases *aliases) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  Scope *ms = comp_scope_of(c, y);
  if (!ms || !ms->name || !ms->yields) return 0;
  int mi = (int)(ms - c->scopes);
  int ac; const int *av = nt_call_args(nt, y, &ac);
  /* an initialize is called by `new` */
  int h = anh_find(&g_dyn.bnames, sp_streq(ms->name, "initialize") ? "new" : ms->name);
  for (int k = 0; k < ac && k < DYN_ARGS; k++) {
    NodeKind ak = nt_kind(nt, av[k]);
    if (ak == NK_SplatNode) break;
    /* by keyword, to the blocks' keyword of that name */
    if (ak == NK_KeywordHashNode) { changed |= yield_splice_kw_handles(c, mi, h, av[k], pass); break; }
    /* a block parameter a String value is yielded to, appended to
       through a local that names it: it takes the handle the alias
       shares, wrapped around the value (a yielded variable is pulled in
       below) */
    TyKind at = comp_ntype(c, av[k]);
    if (!pass && (ty_is_string(at)))
      for (int e = h >= 0 ? g_dyn.bhead[h] : -1; e >= 0; e = g_dyn.bnext[e]) {
        int u = g_dyn.bnode[e], blk = nt_ref(nt, u, "block");
        if (nt_kind(nt, blk) != NK_BlockNode || dyn_call_target_mi(c, u) != mi) continue;
        const char *bp = block_param_at(c, blk, k, call_plain_argc(c, y));
        Scope *bs = bp ? comp_scope_of(c, blk) : NULL;
        LocalVar *t = bs ? scope_local(bs, bp) : NULL;
        if (!t || t->is_cell || t->type != TY_STRING || !an_block_param_alias_mutated(c, aliases, bs, bp))
          continue;
        lv_set_type(t, TY_STRBUF); { t->str_shared = 1; comp_touch_scope(t->owner); } changed = 1;
      }
    if (ak != NK_LocalVariableReadNode) continue;
    /* A parameter a nil or other argument widened to POLY boxes what it
       is bound to: yielded to a proc a call site passes that appends to
       it, that call site's String variable is pulled in, as for a POLY
       parameter the method appends to itself (pull_args_into_handle_params).
       Left as a plain String, the box the proc appended to was a copy. */
    if (at == TY_POLY) {
      /* the parameter yielded, or a local written from it (`z = x;
         yield z`, through a chain too): that local may hold the
         parameter's String, and the block appends to whatever it holds */
      const char *yn = nt_str(nt, av[k], "name");
      int pj = an_param_idx(ms, yn);
      for (int j = 0; pj < 0 && yn && j < ms->nparams; j++)
        if (ms->pnames[j] && an_local_aliases_reach(aliases, mi, ms->pnames[j], yn)) pj = j;
      for (int e = !pass && pj >= 0 && h >= 0 ? g_dyn.bhead[h] : -1; e >= 0; e = g_dyn.bnext[e]) {
        int u = g_dyn.bnode[e], ba = nt_ref(nt, u, "block");
        if (dyn_call_target_mi(c, u) != mi) continue;
        /* a literal block the method is spliced with appends to the
           parameter its position binds, directly or through an alias
           (dyn_lit_bits): the boxed value it reaches is the caller's,
           so the caller's String goes over as the handle */
        if (nt_kind(nt, ba) == NK_BlockNode) {
          if (k >= 16 || !(dyn_lit_bits(c, ba) & (1u << k))) continue;
        }
        else {
          if (nt_kind(nt, ba) != NK_BlockArgumentNode) continue;
          int v = nt_ref(nt, ba, "expression");
          if (v < 0) continue;
          DynReach r; memset(&r, 0, sizeof r);
          dyn_reach_value(c, v, k, 0, &r);
          if (r.unlifted || !(r.app || (r.unknown && dyn_any_appender(c)))) continue;
        }
        int ua = arg_layout_param_node(c, ms, u, pj, NULL);
        if (ua < 0) continue;
        /* a POLY variable there is lifted into the handle, as at a call
           appending to it (lift_poly_alias_reads), and a POLY ivar too */
        if (nt_kind(nt, ua) == NK_LocalVariableReadNode) changed |= dyn_pull_arg(c, ua, 1) | lift_poly_read(c, NULL, NULL, ua);
        else if (lift_poly_read(c, NULL, NULL, ua)) changed = 1;
        /* a String value written in the call (`w(+"s") { ... }`) is boxed
           as a fresh handle, so the block's append grows the value the
           method goes on to read */
        else if (!comp_strbuf_box_stored(c, ua) && infer_type(c, ua) == TY_STRING) { comp_set_strbuf_box(c, ua, 1); changed = 1; }
      }
      continue;
    }
    if (!ty_is_string(at)) continue;
    int into_h = 0;
    for (int e = h >= 0 ? g_dyn.bhead[h] : -1; e >= 0; e = g_dyn.bnext[e]) {
      int u = g_dyn.bnode[e], blk = nt_ref(nt, u, "block");
      if (nt_kind(nt, blk) != NK_BlockNode || dyn_call_target_mi(c, u) != mi) continue;
      const char *bp = block_param_at(c, blk, k, call_plain_argc(c, y));
      Scope *bs = bp ? comp_scope_of(c, blk) : NULL;
      LocalVar *t = bs ? scope_local(bs, bp) : NULL;
      if (!t || t->is_cell) continue;
      if (t->type == TY_STRBUF && t->str_shared) { into_h = 1; continue; }
      /* a boxed parameter the block appends to in place appends through
         a box that holds the handle (#5957): the yielded variable has
         to be the handle, which the binding boxes as itself. Not for a
         method that is lowered to call its named block as a proc (it
         keeps it, or calls itself: the lowering's own test), where the
         yield boxes what it hands; one that only calls it (`b.call(1)`)
         is spliced like any yielder. */
      if (t->type == TY_POLY && !yield_lowers_block(c, mi) &&
          an_subtree_lends_local(c, nt_ref(nt, blk, "body"), bp, 0)) into_h = 1;
    }
    if (pass && into_h && !local_is_handle(c, av[k])) changed |= dyn_pull_arg(c, av[k], 0);
    /* a call site handing the method a proc (`run(s, &pr)`,
       `&method(:m)`): the spliced yield calls it, boxing what it yields,
       which carries the handle into a proc that appends to it */
    for (int e = !pass && h >= 0 ? g_dyn.bhead[h] : -1; e >= 0; e = g_dyn.bnext[e]) {
      int u = g_dyn.bnode[e], ba = nt_ref(nt, u, "block");
      if (nt_kind(nt, ba) != NK_BlockArgumentNode || dyn_call_target_mi(c, u) != mi) continue;
      int v = nt_ref(nt, ba, "expression");
      if (v < 0) continue;
      DynReach r; memset(&r, 0, sizeof r);
      dyn_reach_value(c, v, k, 0, &r);
      if (r.unlifted || !(r.app || (r.unknown && dyn_any_appender(c)))) continue;
      /* the read stays unmarked: the literal blocks the same yield binds
         take the plain String, and the proc call boxes the handle
         (emit_proc_yield) */
      changed |= dyn_pull_arg(c, av[k], 0);
      break;
    }
  }
  return changed;
}
static int yield_splice_handles(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  dyn_blk_index(c);
  ALocalAliases aliases;
  an_local_aliases_build(c, &aliases);
  /* instance_exec binds its arguments to its block's parameters as a yield
     does: a parameter that is the handle takes the caller's variable pulled
     in */
  for (int u = comp_kind_first(c, NK_CallNode); u >= 0; u = comp_kind_next(c, u)) {
    if (nt_kind(nt, u) != NK_CallNode || !nt_str(nt, u, "name") || !sp_streq(nt_str(nt, u, "name"), "instance_exec"))
      continue;
    int blk = nt_ref(nt, u, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    int ac; const int *av = nt_call_args(nt, u, &ac);
    for (int k = 0; k < ac && k < DYN_ARGS; k++) {
      NodeKind ak = nt_kind(nt, av[k]);
      if (ak == NK_SplatNode || ak == NK_KeywordHashNode) break;
      if (ak != NK_LocalVariableReadNode) continue;
      TyKind at = comp_ntype(c, av[k]);
      if (!ty_is_string(at)) continue;
      const char *bp = block_param_at(c, blk, k, call_plain_argc(c, u));
      Scope *bs = bp ? comp_scope_of(c, blk) : NULL;
      LocalVar *t = bs ? scope_local(bs, bp) : NULL;
      if (!t || t->is_cell) continue;
      if (!local_is_handle(c, av[k]) && t->type == TY_STRBUF && t->str_shared) changed |= dyn_pull_arg(c, av[k], 0);
    }
  }
  /* a spliced block's parameter a handle is yielded to, and then every
     variable yielded to it: through a `yield`, and through a `blk.call` on
     the method's own &block, which the splice expands as one */
  for (int pass = 0; pass < 2; pass++) {
    for (int y = comp_kind_first(c, NK_YieldNode); y >= 0; y = comp_kind_next(c, y))
      if (nt_kind(nt, y) == NK_YieldNode) changed |= yield_splice_site(c, y, pass, &aliases);
    for (int y = comp_kind_first(c, NK_CallNode); y >= 0; y = comp_kind_next(c, y)) {
      Scope *ys = nt_kind(nt, y) == NK_CallNode ? comp_scope_of(c, y) : NULL;
      if (ys && ys->yields && an_yield_like(c, y, ys)) changed |= yield_splice_site(c, y, pass, &aliases);
    }
  }
  an_local_aliases_free(&aliases);
  return changed;
}

/* ---- A String a yield gathers into a block's rest (#6179) ---------------

   A spliced yield, and instance_exec, gather the arguments past a block's
   leading and optional parameters into a fresh Array for its rest
   (emit_block_binds). The Array held a copy of a plain String, so a block
   appending to the rest's element (`{ |*q| q[0] << x }`) grew the copy,
   where CRuby grows the caller's String, as a method's gather did before
   promote_spread_string_args. Such a String variable becomes the shared
   handle, and the Array holds the handle. */
/* Pull the String variables among the n arguments av[] that literal block
   `blk` gathers into its rest, when it appends to the rest's elements. A
   parameter of the yielding method `ms` a nil or another kind widened to a
   box pulls the String variable call `u` binds to it instead: the box then
   holds the handle (as yield_splice_handles does for a boxed parameter). */
static int block_rest_pull_args(Compiler *c, int blk, const int *av, int n, Scope *ms, int u) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  for (int k = 0; k < n; k++) {
    if (!block_rest_position(c, blk, av, n, k)) continue;
    if (nt_kind(nt, av[k]) != NK_LocalVariableReadNode) continue;
    TyKind at = comp_ntype(c, av[k]);
    if (ty_is_string(at)) changed |= dyn_pull_arg(c, av[k], 1);
    else if (at == TY_POLY && ms) {
      int pj = an_param_idx(ms, nt_str(nt, av[k], "name"));
      int ua = pj >= 0 ? arg_layout_param_node(c, ms, u, pj, NULL) : -1;
      if (ua >= 0) changed |= dyn_pull_arg(c, ua, 1);
    }
  }
  return changed;
}
static int yield_block_handles(Compiler *c, int splat);

/* ---- A String a yield hands on through a splat (#6179) -----------------

   A spliced yield, and instance_exec, with a splat gather every positional
   value into one Array and bind the block's parameters from it by a
   distribution only the run time knows (emit_block_binds). A parameter
   the block appends to was bound to a copy of the String it got. Such a
   parameter takes the handle, and every String variable the Array holds
   is pulled in: the Array then holds the handle, which the parameter
   unboxes as itself. */
static int an_local_array_changed(Compiler *c, const char *xn, Scope *xs);
/* Pull the String variables among the n positional items iv[] a gathered
   Array holds: one written there, and the elements of each splatted Array
   literal, or of a local every write of which is one (a desugared yield
   nests them: `yield(*s, 2)` is `yield(*[*s, 2])`). An element of a local
   leaves its read to the container rule (inl 0), as dyn_pull_arg says. */
static int splat_pull_items(Compiler *c, const int *iv, int n, int inl, int depth) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  if (depth > 4) return 0;
  for (int k = 0; k < n; k++) {
    NodeKind ak = nt_kind(nt, iv[k]);
    if (ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode) break;
    if (ak != NK_SplatNode) {
      TyKind at = ak == NK_LocalVariableReadNode ? comp_ntype(c, iv[k]) : TY_UNKNOWN;
      if (ty_is_string(at)) changed |= dyn_pull_arg(c, iv[k], inl);
      /* a POLY one is lifted, and a parameter pulls its callers in */
      else if (at == TY_POLY) changed |= lift_poly_read(c, NULL, NULL, iv[k]);
      continue;
    }
    int x = nt_ref(nt, iv[k], "expression");
    if (x >= 0 && nt_kind(nt, x) == NK_ArrayNode) {
      int en = 0; const int *ev = nt_arr(nt, x, "elements", &en);
      changed |= splat_pull_items(c, ev, en, inl, depth + 1);
      /* a literal that holds a handle now is an Array of boxes, also when
         the handle came after its type settled */
      for (int e = 0; inl && e < en; e++)
        if (comp_strbuf_box_stored(c, ev[e]) && comp_ntype(c, x) != TY_POLY_ARRAY) {
          comp_sn_retype(c, x, TY_POLY_ARRAY); changed = 1;
        }
      continue;
    }
    if (x < 0 || nt_kind(nt, x) != NK_LocalVariableReadNode) continue;
    const char *xn = nt_str(nt, x, "name");
    Scope *xs = xn ? comp_scope_of(c, x) : NULL;
    int lits[16];
    int nl = comp_collect_array_lits(c, x, lits, 16, 1, NULL);
    int param = 0;
    for (int l = 0; l < nl; l++) {
      int en = 0; const int *ev = nt_arr(nt, lits[l], "elements", &en);
      changed |= splat_pull_items(c, ev, en, 0, depth + 1);
      for (int e = 0; e < en && !param; e++) {
        const char *en2 = nt_kind(nt, ev[e]) == NK_LocalVariableReadNode ? nt_str(nt, ev[e], "name") : NULL;
        LocalVar *ev2 = en2 ? scope_local(xs, en2) : NULL;
        param = ev2 && ev2->is_param && !ev2->is_block_param && ev2->type == TY_STRBUF && ev2->str_shared;
      }
    }
    /* an Array the program changes holds what was stored, and so does one
       that holds a parameter, which the container rule leaves alone */
    if (xs && (param || an_local_array_changed(c, xn, xs))) changed |= strbuf_demand_container_stores(c, xn, xs);
  }
  return changed;
}
/* Does a call under `node` hand local `vn` as a plain argument to a method
   parameter the method appends to? */
static int subtree_hands_to_appender(Compiler *c, int node, const char *vn, int depth) {
  const NodeTable *nt = c->nt;
  if (node < 0 || node >= nt->count || depth > 300) return 0;
  if (nt_kind(nt, node) == NK_CallNode) {
    int a = nt_ref(nt, node, "arguments"), ac = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    int mi = ac > 0 ? dyn_call_target_mi(c, node) : -1;
    for (int k = 0; mi >= 0 && k < ac && k < c->scopes[mi].nparams; k++) {
      NodeKind ak = nt_kind(nt, av[k]);
      if (nt_is_nonpos_arg_kind(ak)) break;
      if (ak == NK_LocalVariableReadNode && sp_streq(nt_str(nt, av[k], "name"), vn) &&
          an_param_mutated_in_place(c, mi, k)) return 1;
    }
  }
  const SpNode *nd = &nt->nodes[node];
  for (int i = 0, _nr = nt_num_refs(nt, node); i < _nr; i++)
    if (subtree_hands_to_appender(c, nt_ref_at(nt, node, i), vn, depth + 1)) return 1;
  for (int i = 0; i < nd->na; i++)
    for (int j = 0; j < nd->a[i].n; j++)
      if (subtree_hands_to_appender(c, nd->a[i].ids[j], vn, depth + 1)) return 1;
  return 0;
}
/* Does literal block `blk` append to its boxed parameter `bp`: in place, by
   lending it, or by handing it to a parameter that appends to it? */
static int block_poly_param_appended(Compiler *c, int blk, const char *bp) {
  int body = nt_ref(c->nt, blk, "body");
  Scope *bs = comp_scope_of(c, blk);
  return an_subtree_lends_local(c, body, bp, 0) || (bs && strbuf_any_str_mut(c, bp, bs)) ||
         subtree_hands_to_appender(c, body, bp, 0);
}
/* Is one of the n positional arguments av[] a splat? */
static int args_have_splat(const NodeTable *nt, const int *av, int n) {
  for (int k = 0; k < n; k++) {
    NodeKind ak = nt_kind(nt, av[k]);
    if (ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode) return 0;
    if (ak == NK_SplatNode) return 1;
  }
  return 0;
}
static int block_splat_pull_args(Compiler *c, int blk, const int *av, int n) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  if (!args_have_splat(nt, av, n)) return 0;
  Scope *bs = comp_scope_of(c, blk);
  int lent = 0;
  for (int kind = 0; kind < 3 && bs; kind++)
    for (int i = 0; i < 64; i++) {
      const char *bp = kind == 0 ? block_param_name(c, blk, i) : kind == 1 ? block_opt_name(c, blk, i)
                                                                : block_post_name(c, blk, i);
      if (!bp) break;
      LocalVar *t = scope_local(bs, bp);
      if (!t) continue;
      /* a boxed one appends through the handle its box holds */
      if ((t->type == TY_STRBUF && t->str_shared) || (t->type == TY_POLY && block_poly_param_appended(c, blk, bp)))
        lent = 1;
    }
  /* the rest gathers boxes, which hold the handle (block_rest_position) */
  const char *rn = block_rest_name(c, blk);
  if (rn && rn[0] && rest_elems_mutated_walk(c, nt_ref(nt, blk, "body"), rn, 0)) lent = 1;
  if (!lent) return changed;
  return changed | splat_pull_items(c, av, n, 1, 0);
}

static int yield_block_handles(Compiler *c, int splat) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  dyn_blk_index(c);
  for (int y = comp_kind_first(c, NK_YieldNode); y >= 0; y = comp_kind_next(c, y)) {
    if (nt_kind(nt, y) != NK_YieldNode) continue;
    Scope *ms = comp_scope_of(c, y);
    if (!ms || !ms->name || !ms->yields) continue;
    int mi = (int)(ms - c->scopes);
    int aa = nt_ref(nt, y, "arguments"), ac = 0;
    const int *av = aa >= 0 ? nt_arr(nt, aa, "arguments", &ac) : NULL;
    if (ac == 0) continue;
    int h = anh_find(&g_dyn.bnames, sp_streq(ms->name, "initialize") ? "new" : ms->name);
    for (int e = h >= 0 ? g_dyn.bhead[h] : -1; e >= 0; e = g_dyn.bnext[e]) {
      int u = g_dyn.bnode[e], blk = nt_ref(nt, u, "block");
      if (dyn_call_target_mi(c, u) != mi) continue;
      if (nt_kind(nt, blk) == NK_BlockNode) {
        changed |= splat ? block_splat_pull_args(c, blk, av, ac)
                         : block_rest_pull_args(c, blk, av, ac, ms, u);
        continue;
      }
      if (!splat) continue;
      /* a proc a call site passes with `&` (`y(s, &pr)`): the yield boxes
         the gathered values, so a String one there goes over as the handle
         when the proc appends at a position the splat can reach */
      int x = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode && args_have_splat(nt, av, ac)
                ? nt_ref(nt, blk, "expression") : -1;
      int app = 0;
      for (int k = 0; x >= 0 && k < DYN_ARGS && !app; k++) {
        DynReach r; memset(&r, 0, sizeof r);
        dyn_reach_value(c, x, k, 0, &r);
        app = !r.unlifted && (r.app || (r.unknown && dyn_any_appender(c)));
      }
      if (app) changed |= splat_pull_items(c, av, ac, 1, 0);
    }
  }
  for (int u = comp_kind_first(c, NK_CallNode); u >= 0; u = comp_kind_next(c, u)) {
    if (nt_kind(nt, u) != NK_CallNode || !nt_str(nt, u, "name") || !sp_streq(nt_str(nt, u, "name"), "instance_exec"))
      continue;
    int blk = nt_ref(nt, u, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    int aa = nt_ref(nt, u, "arguments"), ac = 0;
    const int *av = aa >= 0 ? nt_arr(nt, aa, "arguments", &ac) : NULL;
    changed |= splat ? block_splat_pull_args(c, blk, av, ac)
                     : block_rest_pull_args(c, blk, av, ac, NULL, u);
  }
  return changed;
}

/* The literal block call `n` hands its arguments to as its parameters:
   `Thread.new(a) { |x| }`, and a `resume` of a Fiber
   made with one, `Fiber.new { |x| }.resume(a)` or through a local only ever
   written so; -1 for another call. */
static int an_fiber_new_block(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode || !sp_streq(nt_str(nt, v, "name"), "new")) return -1;
  int r = nt_ref(nt, v, "receiver"), b = nt_ref(nt, v, "block");
  if (r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || !sp_streq(nt_str(nt, r, "name"), "Fiber")) return -1;
  return b >= 0 && nt_kind(nt, b) == NK_BlockNode ? b : -1;
}
static int an_thread_arg_block(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, n, "name");
  int r = nt_ref(nt, n, "receiver");
  if (!nm || r < 0) return -1;
  if (sp_streq(nm, "new")) {
    int b = nt_ref(nt, n, "block");
    return nt_kind(nt, r) == NK_ConstantReadNode && sp_streq(key_name(c, r), "Thread") &&
           b >= 0 && nt_kind(nt, b) == NK_BlockNode ? b : -1;
  }
  if (!sp_streq(nm, "resume")) return -1;
  if (nt_kind(nt, r) != NK_LocalVariableReadNode) return an_fiber_new_block(c, r);
  const char *vn = nt_str(nt, r, "name");
  Scope *vs = vn ? comp_scope_of(c, r) : NULL;
  int si = vs ? (int)(vs - c->scopes) : -1, blk = -1;
  for (int w = si >= 0 ? comp_lvw_first_sc(c, si, vn) : -1; w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (comp_scope_of(c, w) != vs || !sp_streq(nt_str(nt, w, "name"), vn)) continue;
    int b = nt_kind(nt, w) == NK_LocalVariableWriteNode ? an_fiber_new_block(c, nt_ref(nt, w, "value")) : -1;
    if (b < 0 || (blk >= 0 && blk != b)) return -1;
    blk = b;
  }
  return blk;
}
int promote_dyncall_string_args(Compiler *c) {
  const NodeTable *nt = c->nt;
  dyn_memo_reset(c);
  int yh = yield_splice_handles(c);
  yh |= yield_block_handles(c, 0);
  yh |= yield_block_handles(c, 1);
  int changed = ctor_convert_params(c);
  changed |= ctor_pull_args(c);
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0; n = comp_kind_next(c, n))
    if (dyn_call_site(c, n)) changed |= dyn_pull_site_args(c, n);
  /* --share-strings: a capture wrapper's call (`->(__cap_a) { .. }.call(a)`,
     desugar_block_capture_wrap) hands its parameter a variable holding the
     handle as the handle */
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0; n = comp_kind_next(c, n)) {
      int r = nt_ref(nt, n, "receiver");
      if (nt_kind(nt, n) != NK_CallNode || r < 0 || nt_kind(nt, r) != NK_LambdaNode || !nt_int(nt, r, "cap_iife", 0))
        continue;
      int a = nt_ref(nt, n, "arguments"), ac = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
      for (int k = 0; k < ac; k++)
        if (local_is_handle(c, av[k])) changed |= dyn_pull_arg(c, av[k], 1);
    }
  /* --share-strings: a Thread's or a Fiber's argument that reads an ivar, a
     global, a constant or a class variable holding the handle hands it to
     a block parameter that is one, or boxes it (an_thread_arg_block) */
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0; n = comp_kind_next(c, n)) {
      int blk = nt_kind(nt, n) == NK_CallNode ? an_thread_arg_block(c, n) : -1;
      if (blk < 0) continue;
      int a = nt_ref(nt, n, "arguments"), ac = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
      for (int k = 0; k < ac; k++) {
        const char *bp = block_param_name(c, blk, k);
        LocalVar *pv = bp ? scope_local(comp_scope_of(c, blk), bp) : NULL;
        if (!pv || (!repr_of_slot(c, pv).handle && pv->type != TY_POLY) || comp_strbuf_box_stored(c, av[k])) continue;
        int handle = repr_static_share(c, av[k]);
        if (!handle && nt_kind(nt, av[k]) == NK_InstanceVariableReadNode) {
          const char *ivn = nt_str(nt, av[k], "name");
          int cid = ivn ? comp_ivar_owner(c, av[k]) : -1;
          int iv = cid >= 0 ? comp_ivar_index(&c->classes[cid], ivn) : -1;
          handle = iv >= 0 && repr_of_ivar(c, cid, iv).share;
        }
        if (!handle) continue;
        comp_set_strbuf_box(c, av[k], 1);
        comp_sn_retype(c, av[k], TY_STRBUF);
        changed = 1;
      }
    }
  /* a yield into a real proc is the same call (dyn_yield_site) */
  for (int n = comp_kind_first(c, NK_YieldNode); n >= 0; n = comp_kind_next(c, n))
    if (nt_kind(nt, n) == NK_YieldNode && dyn_yield_site(c, n) >= 0) changed |= dyn_pull_site_args(c, n);
  /* the open sites: a boxed callable, a curried proc, bind_call */
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0; n = comp_kind_next(c, n)) {
    int shift;
    if (!dyn_open_site(c, n, &shift)) continue;
    changed |= dyn_pull_site_kw_args(c, n);
    int ac; const int *av = nt_call_args(nt, n, &ac);
    for (int k = shift; k < ac && k < DYN_ARGS; k++) {
      if (nt_kind(nt, av[k]) == NK_SplatNode) break;
      if (nt_kind(nt, av[k]) != NK_LocalVariableReadNode) continue;
      TyKind at = comp_ntype(c, av[k]);
      if (!ty_is_string(at)) continue;
      if (!local_is_handle(c, av[k])) {
        DynReach r; memset(&r, 0, sizeof r);
        if (shift) dyn_reach_value(c, nt_ref(nt, n, "receiver"), k - shift, 0, &r);
        else r.unknown = 1;
        if (!r.app && !(r.unknown && dyn_any_appender(c))) continue;
      }
      changed |= dyn_pull_arg(c, av[k], 1);
    }
  }
  dyn_memo_stale();
  return changed | yh;
}

/* A default that is an earlier parameter (`def m(x, y = x)`) binds the one
   String the caller passed for x: CRuby's y IS x, so an append through
   either is the caller's, and the other sees it. Filled at the call site,
   the default read x's bytes into a second slot -- a lent temp, or a fresh
   handle -- and the append landed in a copy the caller never saw, in every
   call form. When either parameter is appended to (or lent, or already the
   handle), both take the shared handle: the omitted default then binds x's
   handle itself (emit_arg_or_default_fill), and the callers are pulled in
   as a handle method's are (pull_args_into_handle_params). A default that
   only starts from x (`y = x.dup`, `y = x + ""`) is a String of its own and
   is left alone. Answers 1 when it changed anything. */
static int default_param_mutated(Compiler *c, int mi, int j) {
  LocalVar *q = c->scopes[mi].pnames[j] ? scope_local(&c->scopes[mi], c->scopes[mi].pnames[j]) : NULL;
  return q && ((q->type == TY_STRBUF && q->str_shared) || an_param_mutated_in_place(c, mi, j));
}
int promote_default_alias_params(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  for (int mi = 1; mi < c->nscopes; mi++) {
    Scope *m = &c->scopes[mi];
    if (!m->name || !m->pdefault) continue;
    for (int j = 1; j < m->nparams; j++) {
      int dv = m->pdefault[j];
      if (dv < 0 || nt_kind(nt, dv) != NK_LocalVariableReadNode) continue;
      int i = an_param_idx(m, nt_str(nt, dv, "name"));
      if (i < 0 || i >= j) continue;
      LocalVar *px = scope_local(m, m->pnames[i]), *py = scope_local(m, m->pnames[j]);
      if (!px || !py || px->is_block_param || py->is_block_param) continue;
      if ((!ty_is_string(px->type)) || (!ty_is_string(py->type)))
        continue;
      if (!default_param_mutated(c, mi, i) && !default_param_mutated(c, mi, j)) continue;
      LocalVar *both[2] = { px, py };
      for (int b = 0; b < 2; b++) {
        LocalVar *q = both[b];
        if (q->type == TY_STRBUF && q->str_shared) continue;
        lv_set_type(q, TY_STRBUF); { q->str_shared = 1; comp_touch_scope(q->owner); } { q->is_cell = 0; comp_touch_scope(q->owner); }
        changed = 1;
      }
    }
  }
  return changed;
}

/* ---- A String bound through a splat or a gather (#6179, PR 3) ----------

   A parameter a call fills from a splat's elements (`m(*e, v)`, `m(*s)`
   over `s = [v]`) or gathers into a rest (`def g(*r)` called `g(v)`) has
   no argument of its own to lend: the call builds an Array of the values
   and the method reads its parameter back out of it. The Array held a copy
   of a plain String, and a method appending to the parameter (or to the
   rest's element) grew the copy, where CRuby grows the caller's String.
   Such a String variable becomes the shared handle, so the Array holds the
   handle and the method appends through it in place
   (pull_args_into_handle_params). Only a call with a splat or a
   gather into such a parameter is touched. */

/* Does method mi append to the elements of its rest parameter: `r[i] << x`,
   `r.first.concat(x)`, or a mutator on the element an iterator over `r`
   binds (`r.each { |x| x << y }`)? */
int rest_elems_mutated_walk(Compiler *c, int node, const char *rn, int depth) {
  const NodeTable *nt = c->nt;
  if (node < 0 || depth > 200) return 0;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_class_mod_def_kind(k)) return 0;
  if (k == NK_CallNode) {
    const char *un = nt_str(nt, node, "name");
    int ur = nt_ref(nt, node, "receiver");
    if (un && an_str_mutator_name(un) && ur >= 0 && nt_kind(nt, ur) == NK_CallNode) {
      const char *en = nt_str(nt, ur, "name");
      int er = nt_ref(nt, ur, "receiver");
      if (en && (sp_streq(en, "[]") || sp_streq(en, "first") || sp_streq(en, "last") || sp_streq(en, "fetch")) &&
          er >= 0 && nt_kind(nt, er) == NK_LocalVariableReadNode && nt_str(nt, er, "name") &&
          sp_streq(nt_str(nt, er, "name"), rn)) return 1;
    }
    int blk = nt_ref(nt, node, "block");
    if (un && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && strbuf_elem_first_iterator(un) &&
        ur >= 0 && nt_kind(nt, ur) == NK_LocalVariableReadNode && nt_str(nt, ur, "name") &&
        sp_streq(nt_str(nt, ur, "name"), rn)) {
      const char *bp = block_param_name(c, blk, 0);
      if (bp && strbuf_mut_kind(c, bp, comp_scope_of(c, blk)) == 1) return 1;
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (rest_elems_mutated_walk(c, _ch, rn, depth + 1)) return 1; }
  return 0;
}
static int rest_elems_mutated(Compiler *c, int mi) {
  Scope *m = &c->scopes[mi];
  if (m->rest_idx < 0 || !m->pnames[m->rest_idx] || m->body < 0) return 0;
  return rest_elems_mutated_walk(c, m->body, m->pnames[m->rest_idx], 0);
}

/* The String variable reads call `call` can bind to parameter pj of m where
   its layout places none: pj is filled from a splat's elements, or pj is
   the rest a gather fills. They are the positional arguments from the
   first splat on (or the ones the rest gathers), and the elements of each
   splatted Array literal or local every write of which is one. direct[i] is
   1 for an argument written in the call, which the call boxes itself, and 0
   for an element of a local Array, which the container rule turns into the
   handle (promote_shared_stored_strings). Answers the count. */
static int spread_string_reads(Compiler *c, Scope *m, int call, int pj, int *out, int *direct, int cap) {
  const NodeTable *nt = c->nt;
  int a = nt_ref(nt, call, "arguments"), ac = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  int pos = ac, fs = -1;
  if (nt_argv_kwh(nt, av, pos) >= 0) pos--;
  for (int k = 0; k < pos; k++) {
    if (nt_kind(nt, av[k]) == NK_ForwardingArgumentsNode) return 0;
    if (nt_kind(nt, av[k]) == NK_SplatNode && fs < 0) fs = k;
  }
  int lo, hi;
  if (fs >= 0) {
    int an = arg_layout_param_node(c, m, call, pj, NULL);
    /* A required parameter ahead of the first splat is filled by the
       argument at its own position, but the gather funds it when a later
       argument rebinds that variable (gather_lead_arg): the layout then
       names no node, and the String the argument read first is the one in
       the gathered Array (`gath(s, *xs, (s = +"v"; 9))`). When that String
       is the shared handle it is the read to follow: a lent parameter takes
       the handle, or the append lands in the slot's copy and the String's
       other name misses it. Any other String there stays lent as before,
       so a call that hands over no shared String keeps its slots. An
       optional parameter there is filled the same way when the arguments
       written outside the splats leave no splat length that moves the lead
       argument onto a later parameter (gather_lead_placed: `def g4(a =
       nil, *r, z)` called `g4(s, *e, 1)`, but not `g4(s, *e)`). */
    if (an < 0 && pj < fs && pj < m->nparams && pj != m->rest_idx) {
      if (!gather_lead_placed(c, m, av, ac, pj)) return 0;
      if (cap < 1 || !an_arg_is_shared_handle(c, av[pj])) return 0;
      out[0] = av[pj]; direct[0] = 1;
      return 1;
    }
    if (an >= 0) {
      /* A splat of Array literals alone has a layout, and it places the
         parameter on an element: the literal the call builds holds that
         element, so it has to hold the handle (`new(*[t, t])`). An argument
         written in the call is the static binders' own. */
      for (int k = fs; k < pos; k++) {
        if (nt_kind(nt, av[k]) != NK_SplatNode) continue;
        int op = nt_ref(nt, av[k], "expression"), en = 0;
        const int *ev = op >= 0 && nt_kind(nt, op) == NK_ArrayNode ? nt_arr(nt, op, "elements", &en) : NULL;
        for (int e = 0; e < en; e++) {
          if (ev[e] != an || nt_kind(nt, an) != NK_LocalVariableReadNode || cap < 1) continue;
          TyKind et = comp_ntype(c, an);
          if (!ty_is_string(et)) return 0;
          out[0] = an; direct[0] = 1;
          return 1;
        }
      }
      return 0;
    }
    lo = fs; hi = pos;
  }
  else {
    if (pj != m->rest_idx) return 0;
    lo = m->rest_idx; hi = pos - m->npost_rest;
  }
  int n = 0;
  for (int k = lo; k < hi && n < cap; k++) {
    int x = av[k];
    if (nt_kind(nt, x) == NK_SplatNode) {
      int op = nt_ref(nt, x, "expression");
      int lits[16], inline_lit = 0;
      int nl = comp_collect_array_lits(c, op, lits, 16, 2, &inline_lit);
      for (int l = 0; l < nl; l++) {
        int en = 0; const int *ev = nt_arr(nt, lits[l], "elements", &en);
        for (int e = 0; e < en && n < cap; e++) {
          if (nt_kind(nt, ev[e]) != NK_LocalVariableReadNode) continue;
          TyKind et = comp_ntype(c, ev[e]);
          if (et != TY_STRING && et != TY_STRBUF && et != TY_UNKNOWN) continue;
          out[n] = ev[e]; direct[n] = inline_lit; n++;
        }
      }
      continue;
    }
    if (nt_kind(nt, x) != NK_LocalVariableReadNode) continue;
    TyKind xt = comp_ntype(c, x);
    if (!ty_is_string(xt)) continue;
    out[n] = x; direct[n] = 1; n++;
  }
  return n;
}

/* Does method mi append to parameter pj, or (for its rest) to the rest's
   elements? The dynamic-call analysis's answer for a required positional
   (it follows a hand-on), the syntactic one otherwise. */
static int spread_param_appended(Compiler *c, int mi, int pj) {
  Scope *m = &c->scopes[mi];
  if (pj == m->rest_idx) return rest_elems_mutated(c, mi);
  LocalVar *q = m->pnames[pj] ? scope_local(m, m->pnames[pj]) : NULL;
  if (q && q->type == TY_STRBUF && q->str_shared) return 1;
  if (pj < dyn_method_nreq(c, m) && pj < DYN_ARGS) return (dyn_meth_bits(c, mi) >> pj) & 1u;
  return an_param_mutated_in_place(c, mi, pj);
}

/* Run in the fixpoint beside promote_dyncall_string_args, so the container
   rule widens a splatted local Array with the handle it now holds, and
   after it beside pull_args_into_handle_params. The targets are every
   method of the call's name (a splat's positions are the run time's, and a
   group member that only reads pulls nothing), and a class's initialize
   for its `new`: bound by value. A
   `super` with a splat binds the one method it calls from an Array of
   boxes, an argument written after the splat among them: each String
   variable there is pulled, and the parent's parameter, POLY, appends
   through the handle its box holds. */
/* Is local Array `xn` changed after the literal it is written from: a call
   on it that mutates an Array (`s << w`, `s.clear`, `s.replace(t)`), or
   handed to a call that may? Its layout is then the run time's, not the
   literal's, and what it holds is whatever was stored into it. */
/* an_local_array_changed's answers by (scope, name), kept while the node
   table and the scopes hold still: the answer reads only the calls'
   names and arguments. The spread pass asked it per splat site, every
   round, and each ask walked every call of the scope; on a Rails program
   late in its fixpoint that walk was 17% of a sampled window. */
typedef struct { int sidx; const char *name; signed char ans; } LacEntry;
static LacEntry *lac_tab; static int lac_cap, lac_n;
static const NodeTable *lac_nt; static unsigned lac_ver, lac_gen; static int lac_count, lac_nscopes = -1;
static LacEntry *lac_slot(int sidx, const char *name) {
  unsigned h = (sp_strhash(name) ^ ((unsigned)sidx * 2654435761u)) & (unsigned)(lac_cap - 1);
  while (lac_tab[h].name && !(lac_tab[h].sidx == sidx && sp_streq(lac_tab[h].name, name))) h = (h + 1) & (unsigned)(lac_cap - 1);
  return &lac_tab[h];
}
static LacEntry *lac_find(Compiler *c, int sidx, const char *name) {
  const NodeTable *nt = c->nt;
  if (lac_nt != nt || lac_ver != nt->version || lac_count != nt->count || lac_gen != comp_scope_index_gen() || lac_nscopes != c->nscopes) {
    free(lac_tab); lac_cap = 1024; lac_n = 0;
    lac_tab = sp_xcalloc((size_t)lac_cap, sizeof *lac_tab);
    lac_nt = nt; lac_ver = nt->version; lac_count = nt->count; lac_gen = comp_scope_index_gen(); lac_nscopes = c->nscopes;
  }
  if (lac_n * 2 >= lac_cap) {
    LacEntry *old = lac_tab; int ocap = lac_cap;
    lac_cap *= 2;
    lac_tab = sp_xcalloc((size_t)lac_cap, sizeof *lac_tab);
    for (int i = 0; i < ocap; i++) if (old[i].name) *lac_slot(old[i].sidx, old[i].name) = old[i];
    free(old);
  }
  return lac_slot(sidx, name);
}
static int an_local_array_changed_scan(Compiler *c, const char *xn, Scope *xs);
static int an_local_array_changed(Compiler *c, const char *xn, Scope *xs) {
  if (!xn || !xs) return 1;
  LacEntry *e = lac_find(c, (int)(xs - c->scopes), xn);
  if (e->name) return e->ans;
  int ans = an_local_array_changed_scan(c, xn, xs);
  e->sidx = (int)(xs - c->scopes); e->name = xn; e->ans = (signed char)ans; lac_n++;
  return ans;
}
static int an_local_array_changed_scan(Compiler *c, const char *xn, Scope *xs) {
  static const char *const MUT[] = { "<<", "push", "append", "concat", "insert", "unshift", "prepend",
    "replace", "clear", "[]=", "pop", "shift", "delete", "delete_at", "delete_if", "keep_if", "fill",
    "slice!", NULL };
  const NodeTable *nt = c->nt;
  if (!xn || !xs) return 1;
  for (int u = comp_scall_first(c, (int)(xs - c->scopes)); u >= 0; u = comp_scall_next(c, u)) {
    if (nt_kind(nt, u) != NK_CallNode) continue;
    const char *un = nt_str(nt, u, "name");
    int r = nt_ref(nt, u, "receiver");
    if (r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode && nt_str(nt, r, "name") &&
        sp_streq(nt_str(nt, r, "name"), xn) && comp_scope_of(c, r) == xs && un) {
      if (un[0] && un[strlen(un) - 1] == '!') return 1;
      for (int i = 0; MUT[i]; i++) if (sp_streq(un, MUT[i])) return 1;
    }
    int ac; const int *av = nt_call_args(nt, u, &ac);
    for (int k = 0; k < ac; k++)
      if (nt_kind(nt, av[k]) == NK_LocalVariableReadNode && nt_str(nt, av[k], "name") &&
          sp_streq(nt_str(nt, av[k], "name"), xn)) return 1;
  }
  return 0;
}

/* A splat of a local Array the program changes after its literal, into a
   parameter that appends: the container rule makes the Array hold the
   handle of every String stored into it (promote_shared_stored_strings), so
   the splat hands over the caller's Strings whatever they are by then.
   Answers 1 when it changed anything. */
static int spread_demand_changed_local(Compiler *c, int splat) {
  const NodeTable *nt = c->nt;
  int x = nt_ref(nt, splat, "expression");
  if (x < 0 || nt_kind(nt, x) != NK_LocalVariableReadNode) return 0;
  const char *xn = nt_str(nt, x, "name");
  Scope *xs = xn ? comp_scope_of(c, x) : NULL;
  if (!xs || !an_local_array_changed(c, xn, xs)) return 0;
  return strbuf_demand_container_stores(c, xn, xs);
}

/* The first scope from mi on along its name's chain that has a rest, or -1,
   memoized in rf (-2: not asked): each chain is walked once a pass. */
static int spread_rest_from(Compiler *c, int *rf, int mi) {
  if (mi < 0) return -1;
  if (rf[mi] != -2) return rf[mi];
  int r = c->scopes[mi].rest_idx >= 0 ? mi : -1;
  if (r < 0) {
    /* walk to the first answered or rest scope, then fill the stretch */
    int k = g_dyn.snext[mi];
    while (k >= 0 && rf[k] == -2 && c->scopes[k].rest_idx < 0) k = g_dyn.snext[k];
    r = k < 0 ? -1 : rf[k] != -2 ? rf[k] : k;
    for (int j = mi; j >= 0 && j != k; j = g_dyn.snext[j]) rf[j] = r;
  }
  rf[mi] = r;
  return r;
}

/* An ivar among the elements a splat hands on (of an Array literal, or of
   any Array literal written to the local it splats), or written after the
   splat: its slot takes the handle, as a container store's does
   (strbuf_demand_store_leaf), so the gathered Array holds it. Another
   write of the local does not clear a literal one, which the local may
   still hold at the call. */
static int spread_demand_ivar(Compiler *c, int r) {
  if (nt_kind(c->nt, r) != NK_InstanceVariableReadNode || comp_strbuf_box_stored(c, r)) return 0;
  TyKind it = infer_type(c, r);
  return ty_is_string(it) ? strbuf_demand_store_leaf(c, r, 0) : 0;
}
static int spread_demand_ivar_elems(Compiler *c, const int *av, int ac) {
  const NodeTable *nt = c->nt;
  int changed = 0, fs = 0;
  for (int i = 0; i < ac; i++) {
    NodeKind ak = nt_kind(nt, av[i]);
    if (ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode) break;
    /* one written after the splat is boxed into the same Array */
    if (ak != NK_SplatNode) { if (fs) changed |= spread_demand_ivar(c, av[i]); continue; }
    fs = 1;
    int x = nt_ref(nt, av[i], "expression"), lits[16];
    int nl = comp_collect_array_lits(c, x, lits, 16, 0, NULL);
    for (int l = 0; l < nl; l++) {
      int en = 0; const int *ev = nt_arr(nt, lits[l], "elements", &en);
      for (int e = 0; e < en; e++) changed |= spread_demand_ivar(c, ev[e]);
    }
  }
  return changed;
}

/* A parameter that is an element of a splatted local Array (`r = [x];
   m(*r)`): the container rule (promote_shared_stored_strings) takes locals
   only, so the Array a parameter is stored into is demanded to hold the
   handle here, or it stayed a StrArray of copies and the append missed the
   caller's String. */
static int spread_demand_param_elem(Compiler *c, const int *av, int ac, int el) {
  const NodeTable *nt = c->nt;
  const char *en = nt_str(nt, el, "name");
  Scope *es = en ? comp_scope_of(c, el) : NULL;
  LocalVar *elv = es ? scope_local(es, en) : NULL;
  if (!elv || !elv->is_param || elv->is_block_param) return 0;
  int changed = 0;
  for (int i = 0; i < ac; i++) {
    if (nt_kind(nt, av[i]) != NK_SplatNode) continue;
    int x = nt_ref(nt, av[i], "expression");
    if (x < 0 || nt_kind(nt, x) != NK_LocalVariableReadNode) continue;
    const char *xn = nt_str(nt, x, "name");
    Scope *xs = xn ? comp_scope_of(c, x) : NULL;
    int holds = 0;
    for (int w = xs ? comp_lvw_first_sc(c, (int)(xs - c->scopes), xn) : -1; w >= 0 && !holds;
         w = comp_lvw_next_sc(c, w)) {
      if (comp_scope_of(c, w) != xs || nt_kind(nt, w) != NK_LocalVariableWriteNode ||
          !sp_streq(nt_str(nt, w, "name"), xn)) continue;
      int wv = nt_ref(nt, w, "value"), wn = 0;
      const int *ev = wv >= 0 && nt_kind(nt, wv) == NK_ArrayNode ? nt_arr(nt, wv, "elements", &wn) : NULL;
      for (int e = 0; e < wn && !holds; e++) holds = ev[e] == el;
    }
    if (holds) changed |= strbuf_demand_container_stores(c, xn, xs);
  }
  return changed;
}

/* A block parameter read `a` handed to a parameter that appends. */
static int spread_demand_block_param(Compiler *c, int a) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, a) != NK_LocalVariableReadNode || comp_strbuf_box_stored(c, a)) return 0;
  const char *vn = nt_str(nt, a, "name");
  Scope *vs = vn ? comp_scope_of(c, a) : NULL;
  LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
  if (!lv || !lv->is_block_param || (!ty_is_string(lv->type))) return 0;
  return strbuf_demand_store_leaf(c, a, 0);
}

/* Mark POLY parameter `pn` of scope `vs` appended to (poly_lift). */
static int spread_lift_poly_param(Compiler *c, Scope *vs, const char *pn) {
  LocalVar *pv = pn ? scope_local(vs, pn) : NULL;
  if (!pv || !pv->is_param || pv->is_block_param || pv->type != TY_POLY || an_param_idx(vs, pn) < 0 ||
      (pv->poly_lift & POLY_LIFT_APPENDED)) return 0;
  pv->poly_lift |= POLY_LIFT_APPENDED;
  return 1;
}

/* A POLY variable among the elements a splat hands on (of an Array literal,
   or of a local every write of which is one), or written past the splat
   when `past` is set: its read is lifted, so a plain String it holds goes
   over as the handle, and a method's own POLY parameter pulls its callers
   in (poly_lift), as at a static call. */
static int spread_lift_poly_elems(Compiler *c, const int *av, int ac, int past) {
  const NodeTable *nt = c->nt;
  int changed = 0, fs = 0;
  for (int i = 0; i < ac; i++) {
    int reads[64], nr = 0;
    if (nt_kind(nt, av[i]) != NK_SplatNode) {
      if (fs && past) reads[nr++] = av[i];
    }
    else {
      fs = 1;
      int x = nt_ref(nt, av[i], "expression"), lits[16];
      int nl = comp_collect_array_lits(c, x, lits, 16, 1, NULL);
      for (int l = 0; l < nl; l++) {
        int en = 0; const int *ev = nt_arr(nt, lits[l], "elements", &en);
        for (int e = 0; e < en && nr < 64; e++) reads[nr++] = ev[e];
      }
    }
    for (int r = 0; r < nr; r++) {
      int a = reads[r];
      if (nt_kind(nt, a) != NK_LocalVariableReadNode) continue;
      const char *vn = nt_str(nt, a, "name");
      Scope *vs = vn ? comp_scope_of(c, a) : NULL;
      LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
      if (!lv || lv->type != TY_POLY || lv->is_block_param || !poly_var_may_hold_string(c, NULL, vn, vs, 0)) continue;
      if (!comp_poly_strbuf_lift_stored(c, a)) { comp_mark_poly_strbuf_lift(c, a, 1); changed = 1; }
      /* the method's own POLY parameter, or one a local is written from
         (`v = x`): its box is the caller's, so it pulls its callers in */
      if (lv->is_param) changed |= spread_lift_poly_param(c, vs, vn);
      else {
        for (int w = comp_lvw_first_sc(c, (int)(vs - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
          if (comp_scope_of(c, w) != vs || nt_kind(nt, w) != NK_LocalVariableWriteNode ||
              !sp_streq(nt_str(nt, w, "name"), vn)) continue;
          int wv = nt_ref(nt, w, "value");
          if (wv >= 0 && nt_kind(nt, wv) == NK_LocalVariableReadNode)
            changed |= spread_lift_poly_param(c, vs, nt_str(nt, wv, "name"));
        }
      }
    }
  }
  return changed;
}

/* Is `an` one of the n arguments av[] written at or past the first splat? */
static int an_arg_after_splat(const NodeTable *nt, const int *av, int n, int an) {
  int fs = 0;
  for (int k = 0; k < n; k++) {
    if (nt_kind(nt, av[k]) == NK_SplatNode) fs = 1;
    else if (fs && av[k] == an) return 1;
  }
  return 0;
}

int promote_spread_string_args(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  dyn_memo_reset(c);
  /* per scope, the parameters it appends to (bit 31: answered), asked once
     a pass: every call of a name visits every method of it */
  unsigned *app = sp_xcalloc((size_t)c->nscopes + 1, sizeof(unsigned));
  /* per scope, the first scope of its name, itself or later, that has a
     rest (-1 none): a call without a splat follows only those */
  int *rest_from = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
  for (int i = 0; i <= c->nscopes; i++) rest_from[i] = -2;
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0; n = comp_kind_next(c, n)) {
    if (nt_kind(nt, n) != NK_CallNode) continue;
    const char *nm = nt_str(nt, n, "name");
    int a = nt_ref(nt, n, "arguments");
    if (!nm || a < 0) continue;
    /* without a splat, only a rest gathers the call's arguments */
    int ac = 0;
    const int *av = nt_arr(nt, a, "arguments", &ac);
    int splat = nt_argv_has_splat(nt, av, ac);
    /* `C.new(*s)` binds C's initialize */
    int ctor = -1, r = nt_ref(nt, n, "receiver");
    if (sp_streq(nm, "new") && r >= 0 && (nt_is_const_ref_kind(nt_kind(nt, r)))) {
      int ci = key_name(c, r) ? const_node_class_index(c, r) : -1;
      ctor = ci >= 0 ? cplan_hook_target(c, n, ci, "initialize", NULL) : -1;
    }
    int first = ctor >= 0 ? ctor : dyn_scopes_named(c, nm);
    if (!splat && ctor < 0) first = spread_rest_from(c, rest_from, first);
    for (int mi = first; mi >= 0;
         mi = ctor >= 0 ? -1 : splat ? g_dyn.snext[mi] : spread_rest_from(c, rest_from, g_dyn.snext[mi])) {
      Scope *m = &c->scopes[mi];
      if (!splat && m->rest_idx < 0) continue;
      if (!(app[mi] & 0x80000000u)) {
        app[mi] = 0x80000000u;
        for (int pj = 0; pj < m->nparams && pj < 31; pj++)
          if (spread_param_appended(c, mi, pj)) app[mi] |= 1u << pj;
      }
      /* without a splat, only the rest */
      for (int pj = splat ? 0 : m->rest_idx; pj < (splat ? m->nparams : m->rest_idx + 1) && pj < 31; pj++) {
        if (!(app[mi] & (1u << pj))) continue;
        int out[32], direct[32];
        int k = spread_string_reads(c, m, n, pj, out, direct, 32);
        for (int i = 0; i < k; i++) {
          changed |= dyn_pull_arg(c, out[i], direct[i]);
          if (!direct[i]) changed |= spread_demand_param_elem(c, av, ac, out[i]);
        }
        /* an element read the rest gathers (`m(h[:a])` into `def m(*r)`),
           written ahead of any splat: its container's Strings */
        if (pj == m->rest_idx)
          for (int i = pj; i < ac && i - pj < 31; i++) {
            NodeKind ik = nt_kind(nt, av[i]);
            if (nt_is_nonpos_arg_kind(ik)) break;
            int d = strbuf_demand_elem_arg(c, av[i]);
            if (d > 0) changed = 1;
          }
        if (splat) changed |= spread_lift_poly_elems(c, av, ac, 0);
        if (splat) changed |= spread_demand_ivar_elems(c, av, ac);
        /* a splatted local Array the program changes holds what was stored */
        for (int i = 0; splat && i < ac; i++)
          if (nt_kind(nt, av[i]) == NK_SplatNode) changed |= spread_demand_changed_local(c, av[i]);
      }
    }
  }
  /* `super(*s)`, `super(*e, v)`: the one method the super calls */
  for (int n = comp_kind_first(c, NK_SuperNode); n >= 0; n = comp_kind_next(c, n)) {
    if (nt_kind(nt, n) != NK_SuperNode) continue;
    int a = nt_ref(nt, n, "arguments"), ac = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    int splat = nt_argv_has_splat(nt, av, ac);
    Scope *ss = splat ? comp_scope_of(c, n) : NULL;
    int mi = ss && ss->class_id >= 0 && ss->name ? cplan_super_target(c, n, ss, NULL) : -1;
    if (mi < 0) continue;
    Scope *m = &c->scopes[mi];
    for (int pj = 0; pj < m->nparams && pj < 31; pj++) {
      if (!spread_param_appended(c, mi, pj)) continue;
      int out[32], direct[32];
      int k = spread_string_reads(c, m, n, pj, out, direct, 32);
      /* an argument written past the splat, which a call's binder lends:
         super boxes it into the Array it binds from */
      int an = k == 0 ? arg_layout_param_node(c, m, n, pj, NULL) : -1;
      if (an >= 0 && an_arg_after_splat(nt, av, ac, an)) { out[0] = an; direct[0] = 1; k = 1; }
      for (int i = 0; i < k; i++) {
        changed |= dyn_pull_arg(c, out[i], direct[i]);
        if (!direct[i]) changed |= spread_demand_param_elem(c, av, ac, out[i]);
        /* a block's parameter holds what its iterator hands it: those
           Strings are the ones demanded (strbuf_block_param_source_walk) */
        else changed |= spread_demand_block_param(c, out[i]);
      }
      changed |= spread_lift_poly_elems(c, av, ac, 1);
      for (int i = 0; i < ac; i++)
        if (nt_kind(nt, av[i]) == NK_SplatNode) changed |= spread_demand_changed_local(c, av[i]);
    }
  }
  free(app);
  free(rest_from);
  dyn_memo_stale();
  return changed;
}

/* Whether a `super` in scope `m` passes m's own block on: a bare `super`, one
   with arguments but no block (implicit), or `super(&blk)` naming m's block. */
int a_scope_super_passes_block(Compiler *c, Scope *m) {
  const NodeTable *nt = c->nt;
  for (int q = 0; q < nt->count; q++) {
    NodeKind k = nt_kind(nt, q);
    if (!nt_is_super_kind(k)) continue;
    if (comp_scope_of(c, q) != m) continue;
    int b = nt_ref(nt, q, "block");
    if (b < 0) return 1;
    if (nt_kind(nt, b) != NK_BlockArgumentNode) continue;
    int e = nt_ref(nt, b, "expression");
    if (e >= 0 && nt_kind(nt, e) == NK_LocalVariableReadNode &&
        sp_streq(nt_str(nt, e, "name"), m->blk_param)) return 1;
  }
  return 0;
}

/* ---- A String forwarded by `super`, `*`, `...` (#6179) -------------------

   A parameter a method only hands on appends to the caller's String when
   the parameter it lands on does: `def m(p, k:) = super` into a parent
   that appends to its `p`, and `def w(*a) = m(*a)`, `def w(*) = m(*)`,
   `def w(...) = m(...)` or `def m(*) = super` into a method that appends
   to the parameter an element of the rest lands on. A call with a `**h`
   types such a parameter POLY, and a rest is an Array of boxes: either way
   the caller boxed a copy of its String, which the target appended to. A
   POLY parameter handed on this way pulls its callers' Strings into the
   handle as one the method appends to itself does
   (pull_args_into_handle_params), and a rest whose elements are forwarded
   pulls the Strings its callers gather into it (promote_forwarded_rest_args),
   so the box carries the handle, which the target appends through. */

/* The method a call names when it names one: self or none (a unique name),
   a constant's `new` (its initialize), an object's class. */
static int fwd_call_target(Compiler *c, int u) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, u, "name");
  if (!nm) return -1;
  int recv = nt_ref(nt, u, "receiver");
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
  if (sp_streq(nm, "new") && (nt_is_const_ref_kind(rk))) {
    TyKind ct = comp_ntype(c, u);
    return ty_is_object(ct) ? cplan_hook_target(c, u, ty_object_class(ct), "initialize", NULL) : -1;
  }
  if (rk == NK_SelfNode) {
    Scope *es = comp_scope_of(c, u);
    /* `new` in a class method builds the class */
    if (sp_streq(nm, "new") && es && es->is_cmethod && es->class_id >= 0)
      return cplan_hook_target(c, -1, es->class_id, "initialize", NULL);
    int mi = es && es->class_id >= 0 && !es->is_cmethod ? call_target(c, u, es->class_id, nm, 0, NULL) : -1;
    return mi >= 0 ? mi : an_any_scope_by_name(c, nm);
  }
  TyKind rt = comp_ntype(c, recv);
  if (ty_is_object(rt)) return call_target(c, u, ty_object_class(rt), nm, 0, NULL);
  if (nt_is_const_ref_kind(rk)) {
    int ci = key_name(c, recv) ? const_node_class_index(c, recv) : -1;
    return ci >= 0 ? call_target(c, u, ci, nm, CT_CMETHOD, NULL) : -1;
  }
  return -1;
}

static unsigned fwd_rest_bits(Compiler *c, int mi);
/* Set when an answer below was cut short, so it is not kept as final: 1 a
   method still being asked (a cycle of forwarders), 2 the depth bound. */
static int g_fwd_taint;
/* How deep the POLY hand-ons one query follows, in steps (two a hand-on):
   a chain longer than that is cut off rather than followed on down the C
   stack. Inside a rest forwarder being asked, where nothing is remembered,
   the walk stops after two hand-ons, as before. */
#define FWD_POLY_DEPTH 512
#define FWD_POLY_DEPTH_REST 4
/* fwd_rest_bits beside the elements' bits 0-15: an element at offset 16 or
   more, past what the bits and the dynamic masks hold, reaches a parameter
   that appends; and an answer below was cut at the bound. Either way the
   caller's String is not pulled in. */
#define FWD_REST_PAST 0x10000u
#define FWD_REST_OPEN 0x20000u
static int g_fwd_rest_depth;   /* forwarders being asked, nested */
/* The POLY hand-ons one query asks, remembered for that query: a parameter
   handed to many methods, each handing it on to many, reaches the same
   (method, parameter) by many paths, and asking each afresh made the walk
   the number of paths. Each is asked once a query: it is entered as no
   append while it is being asked, so a chain that comes back to it (a cycle
   of hand-ons) adds nothing, and the parameters that chain passes on are
   asked by the outer ask all the same. The query's own answer is then the
   whole reach of its parameter, however deep, where a bound of two hand-ons
   refused a String RDoc hands four methods down (`cross_reference(name)`
   into `link`, `resolve`, `resolve_local_symbol`) though none appends. An
   entry holds the taint its ask left, so a remembered answer leaves exactly
   what asking again would. Only outside a rest forwarder being asked: there
   an answer leans on that forwarder's partial bits. A query is one ask from
   outside (depth 0); the passes between queries change the types the
   answers read, so each query starts empty. */
typedef struct { unsigned gen; int mi, j; signed char r, taint; } FwdMemo;
static FwdMemo *g_fwd_memo;
static unsigned g_fwd_memo_cap, g_fwd_memo_n, g_fwd_memo_gen;
static void fwd_memo_query(void) {
  if (++g_fwd_memo_gen == 0) {   /* wrapped: forget every stamp */
    if (g_fwd_memo) memset(g_fwd_memo, 0, sizeof(FwdMemo) * g_fwd_memo_cap);
    g_fwd_memo_gen = 1;
  }
  g_fwd_memo_n = 0;
}
static unsigned fwd_memo_slot(int mi, int j) {
  unsigned h = (unsigned)mi * 2654435761u ^ (unsigned)j * 40503u;
  unsigned k = h & (g_fwd_memo_cap - 1);
  while (g_fwd_memo[k].gen == g_fwd_memo_gen && (g_fwd_memo[k].mi != mi || g_fwd_memo[k].j != j))
    k = (k + 1) & (g_fwd_memo_cap - 1);
  return k;
}
static FwdMemo *fwd_memo_find(int mi, int j) {
  if (!g_fwd_memo) return NULL;
  FwdMemo *e = &g_fwd_memo[fwd_memo_slot(mi, j)];
  return e->gen == g_fwd_memo_gen ? e : NULL;
}
static void fwd_memo_put(int mi, int j, int r, int taint) {
  FwdMemo *e = g_fwd_memo ? fwd_memo_find(mi, j) : NULL;
  if (e) { e->r = (signed char)r; e->taint = (signed char)taint; return; }
  if ((g_fwd_memo_n + 1) * 2 > g_fwd_memo_cap) {
    FwdMemo *old = g_fwd_memo;
    unsigned ocap = g_fwd_memo_cap;
    g_fwd_memo_cap = ocap ? ocap * 2 : 1024;
    g_fwd_memo = sp_xcalloc(g_fwd_memo_cap, sizeof(FwdMemo));
    for (unsigned k = 0; k < ocap; k++)
      if (old[k].gen == g_fwd_memo_gen) g_fwd_memo[fwd_memo_slot(old[k].mi, old[k].j)] = old[k];
    free(old);
  }
  e = &g_fwd_memo[fwd_memo_slot(mi, j)];
  e->gen = g_fwd_memo_gen; e->mi = mi; e->j = j;
  e->r = (signed char)r; e->taint = (signed char)taint;
  g_fwd_memo_n++;
}

/* Does method mi append to what its parameter j is bound to: in place, lent,
   the handle, or a POLY parameter or a rest element it hands on? */
static int fwd_param_appends(Compiler *c, int mi, int j, int depth) {
  Scope *m = &c->scopes[mi];
  if (j < 0) return 0;
  if (depth == 0 && g_fwd_rest_depth == 0) fwd_memo_query();
  /* a rest takes the arguments from its position on; a chain of them is
     memoized per method (fwd_rest_bits), so it does not count toward the
     depth, which bounds the POLY hand-ons below */
  if (m->rest_idx >= 0 && j >= m->rest_idx) {
    unsigned rb = fwd_rest_bits(c, mi);
    if (rb & FWD_REST_OPEN) g_fwd_taint |= 2;
    return j - m->rest_idx < 16 ? (int)((rb >> (j - m->rest_idx)) & 1u) : (rb & FWD_REST_PAST) != 0;
  }
  if (j >= m->nparams || !m->pnames[j]) return 0;
  LocalVar *q = scope_local(m, m->pnames[j]);
  if (!q || !q->is_param || q->is_block_param) return 0;
  if (q->type == TY_STRBUF && q->str_shared) return 1;
  if (q->type != TY_POLY) return 0;
  int memo = g_fwd_rest_depth == 0;
  FwdMemo *e = memo ? fwd_memo_find(mi, j) : NULL;
  if (e) { g_fwd_taint |= e->taint; return e->r; }
  int outer = g_fwd_taint, r;
  g_fwd_taint = 0;
  /* being asked: a hand-on that comes back to it answers no append */
  if (memo) fwd_memo_put(mi, j, 0, 1);
  if (an_param_mutated_in_place(c, mi, j)) r = 1;
  else if (depth > (memo ? FWD_POLY_DEPTH : FWD_POLY_DEPTH_REST)) { g_fwd_taint |= 2; r = 0; }
  else r = fwd_poly_param_handed_on(c, mi, j, depth + 1);
  if (memo) fwd_memo_put(mi, j, r, g_fwd_taint);
  g_fwd_taint |= outer;
  return r;
}

/* The position a call or `super`'s splat of local `rn` starts at among the
   target's parameters (the plain arguments ahead of it), or -1. */
static int fwd_splat_start(Compiler *c, int u, const char *rn) {
  const NodeTable *nt = c->nt;
  int ac; const int *av = nt_call_args(nt, u, &ac);
  for (int k = 0; k < ac; k++) {
    NodeKind ak = nt_kind(nt, av[k]);
    if (ak == NK_SplatNode) {
      int x = nt_ref(nt, av[k], "expression");
      return x >= 0 && nt_kind(nt, x) == NK_LocalVariableReadNode && nt_str(nt, x, "name") &&
             sp_streq(nt_str(nt, x, "name"), rn) ? k : -1;
    }
    if (ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode) return -1;
  }
  return -1;
}

/* Per pass: which elements of each method's rest (bits 0-15, and the two
   flags above) it forwards to a parameter that appends; bit 30 answered, bit
   29 being asked (with the bits found so far). An answer that leaned on a cut-short one is not kept:
   the outermost query of a cycle of forwarders asks again with what it found
   until that stops growing, and a forwarder a deeper query reached is asked
   afresh by its own. */
static unsigned *g_fwd_rest;
static int g_fwd_n;
static unsigned fwd_rest_bits_once(Compiler *c, int mi, const char *rn);
static unsigned fwd_rest_bits(Compiler *c, int mi) {
  if (mi < 0 || mi >= g_fwd_n) return 0;
  if (g_fwd_rest[mi] & 0x40000000u) return g_fwd_rest[mi] & 0x3ffffu;
  if (g_fwd_rest[mi] & 0x20000000u) { g_fwd_taint |= 1; return g_fwd_rest[mi] & 0x3ffffu; }
  if (g_fwd_rest_depth > 64) { g_fwd_taint |= 2; return FWD_REST_OPEN; }
  Scope *m = &c->scopes[mi];
  const char *rn = m->rest_idx >= 0 ? m->pnames[m->rest_idx] : NULL;
  if (!rn) { g_fwd_rest[mi] = 0x40000000u; return 0; }
  int outer = g_fwd_taint, top = g_fwd_rest_depth == 0;
  unsigned bits = 0;
  int tainted;
  g_fwd_rest_depth++;
  for (int round = 0; ; round++) {
    g_fwd_rest[mi] = 0x20000000u | bits;
    g_fwd_taint = 0;
    unsigned got = bits | fwd_rest_bits_once(c, mi, rn);
    tainted = g_fwd_taint;
    if (got == bits || !top || round >= 16) { bits = got; break; }
    bits = got;
  }
  g_fwd_rest_depth--;
  /* the top of a cycle has its answer; one cut at the bound says so */
  if (tainted & 2) bits |= FWD_REST_OPEN;
  g_fwd_taint = outer | (top ? 0 : tainted);
  g_fwd_rest[mi] = !top && tainted ? 0 : 0x40000000u | bits;
  return bits;
}
/* Does target t, its parameters laid from position p on, append to one at
   offset 16 or more: one of its own, or (a rest) one it forwards that far? */
static unsigned fwd_rest_past(Compiler *c, int t, int p) {
  Scope *tm = &c->scopes[t];
  int end = tm->rest_idx >= 0 ? tm->rest_idx + 17 : tm->nparams;
  for (int j = p + 16; j < end && j < p + 64; j++)
    if (fwd_param_appends(c, t, j, 0)) return FWD_REST_PAST;
  return 0;
}
static unsigned fwd_rest_bits_once(Compiler *c, int mi, const char *rn) {
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  unsigned bits = 0;
  for (int u = comp_scall_first(c, mi); u >= 0; u = comp_scall_next(c, u)) {
    if (nt_kind(nt, u) != NK_CallNode) continue;
    int p = fwd_splat_start(c, u, rn);
    int t = p >= 0 ? fwd_call_target(c, u) : -1;
    for (int i = 0; t >= 0 && i < 16; i++)
      if (fwd_param_appends(c, t, p + i, 0)) bits |= 1u << i;
    if (t >= 0) bits |= fwd_rest_past(c, t, p);
  }
  /* `super(*a)`, and a zsuper handing on the rest at its own position */
  for (int pass = 0; pass < 2 && m->class_id >= 0; pass++) {
    NodeKind sk = pass ? NK_ForwardingSuperNode : NK_SuperNode;
    for (int q = comp_kind_first(c, sk); q >= 0; q = comp_kind_next(c, q)) {
      if (nt_kind(nt, q) != sk || comp_scope_of(c, q) != m) continue;
      int p = pass ? m->rest_idx : fwd_splat_start(c, q, rn);
      int t = p >= 0 ? cplan_super_target(c, q, m, NULL) : -1;
      for (int i = 0; t >= 0 && i < 16; i++)
        if (fwd_param_appends(c, t, p + i, 0)) bits |= 1u << i;
      if (t >= 0) bits |= fwd_rest_past(c, t, p);
    }
  }
  return bits;
}

/* Does POLY parameter pj of method mi reach a parameter that appends, by a
   `super` or a call it is handed to? */
static int fwd_poly_param_handed_on(Compiler *c, int mi, int pj, int depth) {
  const NodeTable *nt = c->nt;
  if (depth > (g_fwd_rest_depth == 0 ? FWD_POLY_DEPTH : FWD_POLY_DEPTH_REST)) { g_fwd_taint |= 2; return 0; }
  if (depth == 0 && g_fwd_rest_depth == 0) fwd_memo_query();
  if (mi < 0 || mi >= c->nscopes) return 0;
  Scope *m = &c->scopes[mi];
  if (pj < 0 || pj >= m->nparams || !m->pnames[pj]) return 0;
  const char *pn = m->pnames[pj];
  int t = m->class_id >= 0 ? cplan_super_target(c, -1, m, NULL) : -1;
  if (t >= 0) {
    Scope *tm = &c->scopes[t];
    for (int q = comp_kind_first(c, NK_ForwardingSuperNode); q >= 0; q = comp_kind_next(c, q)) {
      if (nt_kind(nt, q) != NK_ForwardingSuperNode || comp_scope_of(c, q) != m) continue;
      for (int j = 0; j < tm->nparams; j++)
        if (zsuper_param_source(c, m, tm, j) == pj && fwd_param_appends(c, t, j, depth + 1)) return 1;
    }
    for (int q = comp_kind_first(c, NK_SuperNode); q >= 0; q = comp_kind_next(c, q)) {
      if (nt_kind(nt, q) != NK_SuperNode || comp_scope_of(c, q) != m) continue;
      for (int j = 0; j < tm->nparams; j++) {
        int an = arg_layout_param_node(c, tm, q, j, NULL);
        if (an >= 0 && nt_kind(nt, an) == NK_LocalVariableReadNode && nt_str(nt, an, "name") &&
            sp_streq(nt_str(nt, an, "name"), pn) && fwd_param_appends(c, t, j, depth + 1)) return 1;
      }
    }
  }
  for (int u = comp_scall_first(c, mi); u >= 0; u = comp_scall_next(c, u)) {
    if (nt_kind(nt, u) != NK_CallNode) continue;
    int ct = fwd_call_target(c, u);
    if (ct < 0) continue;
    Scope *cm = &c->scopes[ct];
    for (int j = 0; j < cm->nparams; j++) {
      int an = arg_layout_param_node(c, cm, u, j, NULL);
      if (an >= 0 && nt_kind(nt, an) == NK_LocalVariableReadNode && nt_str(nt, an, "name") &&
          sp_streq(nt_str(nt, an, "name"), pn) && fwd_param_appends(c, ct, j, depth + 1)) return 1;
    }
    /* laid into the callee's rest (`def relay(*r) = pair(*r)` called `relay(other, value)`):
       the parameter is element k - rest_idx of that rest, and the rest hands it on to one
       that appends. The positions before the rest are the loop above's. */
    if (cm->rest_idx >= 0) {
      int ac; const int *av = nt_call_args(nt, u, &ac);
      for (int k = cm->rest_idx; k < ac; k++) {
        NodeKind ak = nt_kind(nt, av[k]);
        if (nt_is_nonpos_arg_kind(ak)) break;
        if (ak != NK_LocalVariableReadNode || !nt_str(nt, av[k], "name") || !sp_streq(nt_str(nt, av[k], "name"), pn)) continue;
        unsigned rb = fwd_rest_bits(c, ct);
        int i = k - cm->rest_idx;
        if (i < 16 ? (rb >> i) & 1u : (rb & FWD_REST_PAST) != 0) return 1;
        if (rb & FWD_REST_OPEN) g_fwd_taint |= 2;
      }
    }
  }
  return 0;
}

/* The per-scope rest memo of promote_forwarded_rest_args, emptied for each
   run of it. */
static void fwd_memo_fresh(Compiler *c) {
  free(g_fwd_rest);
  g_fwd_n = c->nscopes;
  g_fwd_rest = sp_xcalloc((size_t)g_fwd_n + 1, sizeof(unsigned));
}

/* A String parameter a `super` hands on to a parameter that appends: one
   an included module's copy takes boxed, which no override family widens
   the child's to (the zsuper gathers it, a child's `**o` beside it). Such a
   parameter takes the handle, which the gather boxes, and its callers are
   pulled in as a handle method's are. Answers 1 when it changed anything. */
static int fwd_super_string_params(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  for (int pass = 0; pass < 2; pass++) {
    NodeKind sk = pass ? NK_ForwardingSuperNode : NK_SuperNode;
    for (int q = comp_kind_first(c, sk); q >= 0; q = comp_kind_next(c, q)) {
      if (nt_kind(nt, q) != sk) continue;
      Scope *m = comp_scope_of(c, q);
      int t = m && m->name && m->class_id >= 0 ? cplan_super_target(c, q, m, NULL) : -1;
      if (t < 0) continue;
      Scope *tm = &c->scopes[t];
      for (int j = 0; j < tm->nparams && j < 32; j++) {
        LocalVar *d = tm->pnames[j] ? scope_local(tm, tm->pnames[j]) : NULL;
        if (!d || !d->is_param || d->is_block_param || !fwd_param_appends(c, t, j, 0)) continue;
        int src = -1;
        if (pass) src = zsuper_param_source(c, m, tm, j);
        else {
          int an = arg_layout_param_node(c, tm, q, j, NULL);
          if (an >= 0 && nt_kind(nt, an) == NK_LocalVariableReadNode) src = an_param_idx(m, nt_str(nt, an, "name"));
        }
        LocalVar *p = src >= 0 && src < m->nparams && m->pnames[src] ? scope_local(m, m->pnames[src]) : NULL;
        if (!p || !p->is_param || p->is_block_param) continue;
        /* a String into a boxed parameter: the child's takes the handle */
        if (d->type == TY_POLY && p->type == TY_STRING && !p->is_cell) {
          lv_set_type(p, TY_STRBUF); { p->str_shared = 1; comp_touch_scope(p->owner); } changed = 1;
        }
      }
    }
  }
  return changed;
}

/* The String variables a call's splat of an Array literal, or of a local
   every write of which is one, lays at positions from `p` on: out[i] the
   read, at[i] its position, direct[i] 1 for an element of a literal written
   in the call (the call boxes it) and 0 for one of a local's (the container
   rule makes the local Array hold the handle). Answers the count. */
static int fwd_splat_lit_reads(Compiler *c, int splat, int p, int *out, int *at, int *direct, int cap) {
  const NodeTable *nt = c->nt;
  int x = nt_ref(nt, splat, "expression"), lits[16], inl = 0;
  int nl = comp_collect_array_lits(c, x, lits, 16, 2, &inl);
  int n = 0;
  for (int l = 0; l < nl; l++) {
    int en = 0; const int *ev = nt_arr(nt, lits[l], "elements", &en);
    for (int e = 0; e < en && n < cap; e++) {
      if (nt_kind(nt, ev[e]) == NK_SplatNode) break;
      if (nt_kind(nt, ev[e]) != NK_LocalVariableReadNode) continue;
      TyKind et = comp_ntype(c, ev[e]);
      if (!ty_is_string(et)) continue;
      out[n] = ev[e]; at[n] = p + e; direct[n] = inl; n++;
    }
  }
  return n;
}

/* The member `a` of class `ci` a generated Struct or Data constructor call
   `u` stores: its positional argument, or the keyword naming it. -1 when
   the call hands it no value of its own (a splat, a `**`, a keyword_init:
   false Struct's keywords, which are one Hash). */
static int struct_new_member_arg(Compiler *c, int u, int ci, int a) {
  const NodeTable *nt = c->nt;
  const ClassInfo *k = &c->classes[ci];
  int argc; const int *argv = nt_call_args(nt, u, &argc);
  if (nt_argv_has_splat(nt, argv, argc)) return -1;
  if (argc == 1 && nt_kind(nt, argv[0]) == NK_KeywordHashNode) {
    if (k->kw_init == -1) return -1;
    int n = 0; const int *el = nt_arr(nt, argv[0], "elements", &n);
    for (int i = 0; i < n; i++) {
      if (nt_kind(nt, el[i]) != NK_AssocNode) return -1;
      int key = nt_ref(nt, el[i], "key");
      const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
      if (kn && sp_streq(kn, k->ivars[a] + 1)) return nt_ref(nt, el[i], "value");
    }
    return -1;
  }
  return a < argc && nt_kind(nt, argv[a]) != NK_KeywordHashNode ? argv[a] : -1;
}
/* The values stored into a String ivar that is the shared handle without
   an `@iv = v` of the program's own: a generated Struct or Data
   constructor's member arguments (`S.new(s)`), and an attribute writer's
   (`o.name = s`). Each String variable handed over takes the handle
   (dyn_pull_arg), as a handle parameter's callers do; left a plain String,
   the slot held a copy, and the constructor's sp_String * parameter did not
   build. Answers 1 when it changed anything. */
int promote_ivar_handle_stores(Compiler *c) {
  int any_shared = 0;
  for (int ci = 0; ci < c->nclasses && !any_shared; ci++)
    for (int iv = 0; iv < c->classes[ci].nivars; iv++)
      if (c->classes[ci].ivar_types[iv] == TY_STRBUF && c->classes[ci].ivar_str_shared[iv]) { any_shared = 1; break; }
  if (!any_shared) return 0;
  const NodeTable *nt = c->nt;
  int changed = 0;
  MtabMark mt_pass = mtab_mark(c);
  NT_FOREACH_KIND(nt, NK_CallNode, u) {
    const char *nm = nt_str(nt, u, "name");
    if (!nm) continue;
    int is_set = name_is_plain_setter(nm), is_sc = !is_set && is_struct_constructor(nm);
    if (!is_set && !is_sc) continue;
    int recv = nt_ref(nt, u, "receiver");
    if (recv < 0 || nt_ref(nt, u, "block") >= 0) continue;
    mtab_push_in(c, u);   /* (what the call's name asks of the tables is the call's) */
    TyKind rt = infer_type(c, recv);
    if (is_set && ty_is_object(rt)) {
      int argc; const int *argv = nt_call_args(nt, u, &argc);
      char base[256], ivn[258];
      if (argc != 1 || !setter_base_name(nm, base, sizeof base)) continue;
      MethodLookup wml = { .def_class = -1 };
      if (!call_attr_target(c, -1, ty_object_class(rt), base, CT_WRITER, &wml) || wml.def_class < 0) continue;
      int defc = wml.def_class;
      snprintf(ivn, sizeof ivn, "@%s", comp_resolve_alias(c, defc, base));
      int iv = comp_ivar_index(&c->classes[defc], ivn);
      if (iv >= 0 && c->classes[defc].ivar_types[iv] == TY_STRBUF && c->classes[defc].ivar_str_shared[iv])
        changed |= dyn_pull_arg(c, argv[0], 1);
      continue;
    }
    if (!is_sc || rt != TY_CLASS) continue;
    TyKind ut = infer_type(c, u);
    int ci = ty_is_object(ut) ? ty_object_class(ut) : -1;
    if (ci < 0 || !(c->classes[ci].is_struct || c->classes[ci].is_data) ||
        cplan_hook_target(c, u, ci, "initialize", NULL) >= 0) continue;
    for (int a = 0; a < c->classes[ci].nmembers; a++) {
      if (c->classes[ci].ivar_types[a] != TY_STRBUF || !c->classes[ci].ivar_str_shared[a]) continue;
      int v = struct_new_member_arg(c, u, ci, a);
      if (v >= 0) changed |= dyn_pull_arg(c, v, 1);
    }
  }
  mtab_pop(c, mt_pass);
  return changed;
}
/* Pull the String variables a call gathers into a rest whose elements the
   method forwards to a parameter that appends. Answers 1 when it changed
   anything. */
int promote_forwarded_rest_args(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  fwd_memo_fresh(c);
  changed |= fwd_super_string_params(c);
  ANameHash rest_names; memset(&rest_names, 0, sizeof rest_names);
  for (int s = 0; s < c->nscopes; s++) {
    if (c->scopes[s].rest_idx < 0 || !fwd_rest_bits(c, s)) continue;
    const char *sn = c->scopes[s].name;
    if (sn) {
      if (!anh_has(&rest_names, sn)) anh_add(&rest_names, sn);
      if (is_initialize_name(sn) && !anh_has(&rest_names, "new")) anh_add(&rest_names, "new");
    }
    if (c->scopes[s].shadow_user && !anh_has(&rest_names, c->scopes[s].shadow_user))
      anh_add(&rest_names, c->scopes[s].shadow_user);
  }
  if (!rest_names.n) { dyn_memo_stale(); return changed; }
  for (int k = 0; k < c->nclasses; k++)
    for (int a = 0; a < c->classes[k].naliases; a++)
      if (c->classes[k].alias_new[a] && !anh_has(&rest_names, c->classes[k].alias_new[a]))
        anh_add(&rest_names, c->classes[k].alias_new[a]);
  for (int ri = 0; ri < rest_names.n; ri++)
  for (int u = an_calls_named_first(c, rest_names.key[ri]); u >= 0; u = an_calls_named_next(u)) {
    if (nt_kind(nt, u) != NK_CallNode) continue;
    const char *un = nt_str(nt, u, "name");
    if (!un || !sp_streq(un, rest_names.key[ri])) continue;
    int a = nt_ref(nt, u, "arguments");
    if (a < 0) continue;
    int t = fwd_call_target(c, u);
    if (t < 0 || c->scopes[t].rest_idx < 0) continue;
    unsigned bits = fwd_rest_bits(c, t);
    if (!bits) continue;
    Scope *m = &c->scopes[t];
    int ac = 0; const int *av = nt_arr(nt, a, "arguments", &ac);
    int pos = ac;
    if (pos > 0 && (nt_kind(nt, av[pos - 1]) == NK_KeywordHashNode || nt_kind(nt, av[pos - 1]) == NK_BlockArgumentNode)) pos--;
    if (nt_argv_kwh(nt, av, pos) >= 0) pos--;
    for (int k = m->rest_idx; k < pos - m->npost_rest && k - m->rest_idx < 16; k++) {
      /* a splat of an Array literal, or of a local every write of which is
         one, lays its elements from here on (`w(*s)` with `s = [v]`) */
      if (nt_kind(nt, av[k]) == NK_SplatNode) {
        int out[16], at[16], direct[16];
        int ne = fwd_splat_lit_reads(c, av[k], k - m->rest_idx, out, at, direct, 16);
        for (int e = 0; e < ne; e++)
          if (at[e] < 16 && ((bits >> at[e]) & 1u)) changed |= dyn_pull_arg(c, out[e], direct[e]);
        break;
      }
      if (!((bits >> (k - m->rest_idx)) & 1u)) continue;
      /* an element read gathered into the rest: its container's Strings */
      { int d = strbuf_demand_elem_arg(c, av[k]);
        if (d >= 0) { changed |= d; continue; } }
      if (nt_kind(nt, av[k]) != NK_LocalVariableReadNode) continue;
      TyKind at = comp_ntype(c, av[k]);
      if (!ty_is_string(at)) continue;
      changed |= dyn_pull_arg(c, av[k], 1);
    }
  }
  anh_free(&rest_names);
  dyn_memo_stale();
  return changed;
}


int an_alias_by_old_next(int e) { return ao_next[e]; }
const char *an_alias_by_old_new(int e) { return ao_new[e]; }
void an_share_widened_reset(void) { g_share_widened_holder = 0; }
int an_share_widened_holder(void) { return g_share_widened_holder; }

void analyze_strbuf_reset(Compiler *c) {
  strbuf_arg_index_free(c);
  free(sb_memo); sb_memo = NULL; sb_memo_cap = sb_memo_n = 0; sb_memo_gen = 1;
  anh_free(&g_cst_names); memset(&g_cst_names, 0, sizeof g_cst_names);
  free(g_cst_first); free(g_cst_next); free(g_cst_sc_head); free(g_cst_sc_next);
  g_cst_first = g_cst_next = g_cst_sc_head = g_cst_sc_next = NULL;
  g_cst_cap = g_cst_sc_nb = 0; g_cst_cnt = -1; g_cst_nt = NULL; g_cst_ver = 0;
  anh_free(&g_ivc_names); memset(&g_ivc_names, 0, sizeof g_ivc_names);
  free(g_ivc_first); free(g_ivc_last); free(g_ivc_next);
  g_ivc_first = g_ivc_last = g_ivc_next = NULL;
  g_ivc_cap = g_ivc_cnt = 0; g_ivc_nt = NULL; g_ivc_ver = 0;
  sb_store_clear();
  free(sb_store_tab); sb_store_tab = NULL; sb_store_nb = 0;
  sb_store_nt = NULL; sb_store_count = -1;
  free(svc_pool); svc_pool = NULL; svc_pool_n = svc_pool_cap = 0;
  svc_nt = NULL; svc_ver = 0; svc_edits = 0;
  free(sb_param_seen); sb_param_seen = NULL; sb_param_seen_n = sb_param_seen_cap = 0;
  for (int i = 0; i < sb_targets_cap; i++) free(sb_targets[i].ids);
  free(sb_targets); sb_targets = NULL; sb_targets_cap = 0;
  free(rcm_tab); free(rcm_ids); rcm_tab = NULL; rcm_ids = NULL;
  rcm_cap = rcm_n = rcm_ids_n = rcm_ids_cap = 0; rcm_nt = NULL; rcm_nscopes = -1;
  free(smc_head); free(smc_next); smc_head = smc_next = NULL;
  smc_nscopes = smc_count = smc_built = 0; smc_nt = NULL;
  free(sbd_memo); sbd_memo = NULL; sbd_memo_cap = sbd_memo_n = 0; sbd_gen = 1;
  free(sb_elem_active); sb_elem_active = NULL; sb_elem_nactive = sb_elem_cap = 0;
  free(asn_next); free(asn_nextp); asn_next = asn_nextp = NULL; asn_stamp_n = -1;
  free(act_mark); act_mark = NULL; act_nmark = 0; act_stamp = 0;
  anh_free(&al_names); memset(&al_names, 0, sizeof al_names);
  free(al_first); free(al_last); free(al_cls); free(al_next);
  al_first = al_last = al_cls = al_next = NULL; al_stamp_nc = -1;
  anh_free(&ao_names); memset(&ao_names, 0, sizeof ao_names);
  free(ao_first); free(ao_last); free(ao_next); free(ao_new);
  ao_first = ao_last = ao_next = NULL; ao_new = NULL; ao_stamp_nc = -1;
  free(sbc_off); free(sbc_n); free(sbc_pool); sbc_off = sbc_n = sbc_pool = NULL;
  sbc_cap = sbc_pn = sbc_pcap = 0; sbc_gen = -1;
  free(lac_tab); lac_tab = NULL; lac_cap = lac_n = 0; lac_nt = NULL; lac_nscopes = -1;
  free(g_fwd_memo); g_fwd_memo = NULL; g_fwd_memo_cap = g_fwd_memo_n = g_fwd_memo_gen = 0;
  free(g_fwd_rest); g_fwd_rest = NULL; g_fwd_n = 0;
}
