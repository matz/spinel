/* analyze_cls.c -- the user classes a value can hold (#8530).

   One fact, decided once by the analysis before the type fixpoint, for
   every node and every slot: the set of user classes an object the value
   holds, or reaches through a container, a Proc or a method value, can be
   an instance of. A call on a boxed receiver can then bind and dispatch to
   the methods of the classes in the receiver's set instead of every class
   with the name: `[History.new, Empty.new][0].output` need not box
   Seq#output's parameters.

   The fact is a may-hold over-approximation computed without types, so it
   is the same whatever the fixpoint later decides: a Steensgaard-style
   unification. Every node and every slot (a local, a parameter, an ivar by
   class family and name, a global, a constant, a class variable, a method's
   value, a method's yield arguments and its blocks' values) is an element
   of a union-find; a flow unifies two elements (an assignment, a read, an
   argument with a parameter, a call with a method's value, a yield with a
   block parameter), and a constructor (`X.new`, `X.allocate`, a Struct's
   `X[...]`, `self` in an instance method, a rescue binding) adds classes
   to its element's set. A container is not told from its elements (the set
   of `[a, b]` is a's and b's; an element read or an iteration keeps the
   container's set), so a store through any name of the container grows
   every name's set, as a mutation through an alias needs. A builtin call
   the analysis does not model answers the union of its receiver, its
   arguments, its block's parameters and its block's value, which is also
   where any of them may end up stored.

   Where the analysis cannot see what reaches an element it holds every
   class (CF_ALL): a call named by a send, a method or a define_method, a
   value a Marshal, an ObjectSpace, a Fiber or a Thread hands out, a
   parameter of a method the runtime calls back (a protocol method: to_s,
   <=>, each, call, ...), a lambda's or a define_method block's parameter,
   a pattern's binding, a multiple assignment's target, a loop's value, a
   `new` on a class value.

   Rounds: the unifications a call makes depend on the receiver's set
   (which classes' methods it names), and that set grows as elements
   unify, so the node walk repeats until a round changes nothing. Each
   round only unifies and only adds classes, so it stops.

   Only the node facts are kept (c->cls_fact, read through cls_fact_node):
   a consumer asks about a call's receiver. Nodes made after the pass (a
   desugar's) have no fact and hold every class. */

#include "analyze_internal.h"
#include "cext_bridge.h"
#include <limits.h>
#include "builtin_names.h"
#include "call_plan.h"
#include "holder.h"
#include "method_table_check.h"
#include "sp_strtab.h"
#include "value_pos.h"


#define CF_ALL   0      /* the pool index of the set of every class */
#define CF_EMPTY 1      /* ... and of no class */
#define CF_UNIFIED_MAX 16   /* the unified walk's bound on a set (cf_pool) */
#define CF_YARGS 8      /* yield positions a method's blocks are bound by */
#define CF_ROUNDS 64
#define CF_SUPER_BEHIND 16  /* the hidden copies a super reaches (cf_super_behind) */
#define CF_SUPER_CHAIN 64   /* the classes a super's chain holds where it is narrowed to them (cf_super_chain) */
#define CF_WHY_CAP (-1)

typedef struct { int cls; unsigned hash; const char *name; int el; } CFEntry;
typedef struct {
  const char *name;
  int *mi; int n;
  int *cmi; int ncm;
  int *rd; int nrd;
  int *wr; int nwr;
  int *sg; int nsg;
  int *inst_mi; int *inst_rep; int ninst;
  int *cm_rep;
  int *mod_mi; int *mod_rep; int nmod;
  unsigned char any_inst_fall;
  unsigned char any_data_fall;
  unsigned char any_data_over;
  unsigned char any_each_fall;
  unsigned char any_each_over;
  unsigned char versioned;
  unsigned char has_tl;
  unsigned char built;
  unsigned char open_built;
  unsigned char open_ver;
  unsigned char open_has_tl;
  unsigned short nflags;
  int hits;
  unsigned char *k_flags; /* per class k: bit 0=inst/rd, 1=cm, 2=wr, 3=sg */
  int *k_mi;              /* !versioned: per class k: scope >=0, -1 none, -2 ML_ATTR, -3 fallback to call_target */
  int *k_cm;              /* !versioned && !elab_method_versions: per class k: cmethod scope >=0, -1 none */
  int *open_cls; int *open_mi; int nopen_cls;
  int *ro_k; int nro;     /* the builtin classes the program reopens and the modules that define the name, one per method */
  unsigned char ro_top;   /* a def outside every class does */
} CFByName;

enum {
  CF_NF_OPAQUE    = 1u << 0,
  CF_NF_SCALAR    = 1u << 1,
  CF_NF_ELEM      = 1u << 2,
  CF_NF_BOP       = 1u << 3,
  CF_NF_SELFLESS  = 1u << 4,
  CF_NF_DROPS_BLK = 1u << 5,
  CF_NF_KCONV     = 1u << 6,
  CF_NF_SETTER    = 1u << 7,
  CF_NF_TIME      = 1u << 8,
};

/* Immutable program-level tables shared across all three cf_solve walks in an_cls_facts */
typedef struct CFShared {
  Compiler *c;
  int *par;
  unsigned char *mod, *poison, *has_native;
  int *fam, *each_mi, *mm_mi;
  int *aref_cls, naref_cls, *exc_cls, nexc_cls, *mm_cls, nmm_cls, *nat_cls, nnat_cls;
  int *poison_cls, npoison_cls, *data_cls, ndata_cls, *struct_cls, nstruct_cls, *each_cls, neach_cls;
  int *open, nopen;       /* the runtime's classes and modules the program reopens (cf_open_self_cls) */
  int *kid_first, *kid_next, *sg_first, *sg_next, *inc_first, *inc_cls, *inc_next;
  SpStrSet ver_names;     /* method names with versions, guards, pins, undefs, removes, or explicit vis */
  /* (each record allocated by itself: a record stays where it is when the
     table grows, so a caller may hold one across a call that asks another name) */
  CFByName **bn; int bn_cap, bn_n;
  int *new_cm;            /* per class k: cached comp_cmethod_in_chain(c, k, "new", NULL), -2 uncomputed */
  int *init_n;            /* per class k: cached cf_inits count, -1 uncomputed */
  int (*init_mi)[VER_MAX_ARMS];
  /* per class k: its to_a (comp_method_in_chain), whether a reader answers
     it, and per Class object its class method to_a; made at the first
     splat (cf_splat_to_a): a splat of a value of thousands of classes asked
     each class's chain three times in every round */
  int *to_a_mi, *to_a_cm; unsigned char *to_a_rd; int to_a_made;   /* (to_a_made: the class count + 1 they were made for) */
} CFShared;
/* per method, what binding a call's arguments asks at every call of its
   name in every round: which parameters are keywords, and each parameter's
   element (-2 before the first ask); made at the first bind (cf_params) */
typedef struct { unsigned char *kw; int *el; } CFParams;
/* per name, whether a builtin answers it and whether one fills its
   arguments' containers (cf_kbuiltin_name, cf_kfills): 0 not asked, 1 no,
   2 yes. Both read tables the solve does not write. */
/* a call cf_call_known binds (its node, receiver element, name, arguments
   and block): the receiver's set it bound last, whether a class of that set
   took the builtin answer, and whether it must bind every class again (cf_site) */
typedef struct { int v, recv_el, argc, blk; char *nm; int *argv; int pidx; unsigned char builtin, stale, unanswered, bdone, open_done; } CFSite;

typedef struct CF {
  Compiler *c; const NodeTable *nt; CFShared *sh; int *par; int nnodes;
  CFParams *pm;                         /* per scope (cf_params) */
  int nel, cel; int *uf; int *set;      /* union-find: parent, and the root's pool index */
  ClsSet *pool; unsigned *pool_hash; int npool, cpool; int *ph; int phcap;
  int nwu;                              /* the words a set may span (classes, then Class objects) */
  struct { unsigned long long *d; int *t; int nt; } tb[4];   /* scratch sets: dense words, the ones touched */
  unsigned long long *sw; int *swi;     /* a sparse scratch set (cf_union, cf_kmeet, cf_pool_tb) */
  /* (directed) the runtime, as one object (#8837, Averroes-style): rtc,
     its contents, holds every value code the walk does not see may hold:
     the builtin values, and each value handed to such code (cf_escape).
     An object such code may reach has its contents joined with rtc both
     ways: the code may store what it holds there, and read what is there. */
  int rt_obj, rtc;
  signed char spells_maker;   /* cf_spells_method_maker's answer: 0 not asked, 1 no, 2 yes */
  int time_set;               /* cf_time_set's answer, 0 not made */
  int modfn_any;              /* some scope is a module_function (cf_modfn_bind) */
  int nanon;                  /* anonymous Struct/Data classes (cf_anon_struct_value) */
  int pr_built, pr_n[24], *pr_mi[24], *pr_disp[24];   /* cf_protocol_returns by name (cf_proto_ret_build) */
  const char **bn_names; int nbn_names;   /* the names cf_modfn_bind binds, sorted */
  int *proto_pend, nproto_pend, cproto_pend;   /* protocol methods the runtime has not yet seen an object of (cf_proto_wake) */
  unsigned char *byname;      /* per scope: bound from every call of its name (cf_modfn_bind) */
  SpStrIntMap okey;           /* (the closed walk) the objects by allocation kind (cf_obj_by_kind) */
  int every;                  /* (directed, closed world) a value from anywhere: every class, Class object and builtin kind (-1: TOP is CF_ALL) */
  int dynarg;                 /* (directed) what a Method's or Proc's call, or a send of a computed name, hands on */
  int throw_el;               /* (directed) the values every throw hands its catch */
  int fwd_el;                 /* (directed) every class once an opaque call forwards `...`, whose values dynarg does not carry */
  /* the scalar helpers desugar_builtin_scalar_defs makes (`__int_gcd__1`),
     sorted by the name of the call desugar_builtin_scalar_calls rewrites
     into them (`gcd`), and per scope whether it is one */
  struct { const char *base; int mi; } *scal; int nscal; unsigned char *scal_mi;
  int (*umemo)[3];            /* cf_union's answers, direct-mapped: (a, b, a | b) */
  CFSite *site; int site_n, site_cap; int *site_h; int site_hcap;   /* cf_call_known's calls, hashed */
  int cur_site;               /* the call cf_call_known is binding, -1 outside */
  int **ysite; int *nysite, *cysite;    /* per scope while its yval_used is unset: the calls that bound a block to it */
  int rvis;                   /* (directed) every value the runtime may see: what it may hand a callback */
  int nerr_name;              /* what a NameError may be made with as its name (cf_nerr_names) */
  int **lv_el; int *nlv;                /* per scope, per local index */
  int *ret_el, *yval_el, *self_el, **yarg_el;
  unsigned char *dm_open;               /* per class, and past them for any (cf_open_defines) */
  int *ret_n, **ret_pos;                /* per scope: the arity every return of it has, 0 if none, -1 if they differ (cf_ret_arity); the values at each position */
  int *def_mi;                         /* DefNode -> scope */
  int *shd_head, *shd_next; unsigned shd_mask;   /* the hidden copies (Scope.shadow_user), which only a super reaches, by class and name (cf_shd_slot) */
  CFEntry *ent; int ent_cap, ent_n;     /* (key, name) slots */
  int *own, *desc, *fam;                /* per class: {k + its singleton classes}, its subtree, its family key */
  unsigned char *mod;                   /* per class: a module */
  unsigned char *fills;                 /* (directed) per class: self in its methods may hold elements (cf_self_fills) */
  unsigned char *has_super;             /* per scope: a super in it, which hands the block on */
  unsigned char *protocol;              /* per scope: the runtime may call it with its own arguments */
  unsigned char *dead;                  /* per scope: a protocol method of a runtime module the program never names (cf_mark_dead_protocols) */
  /* what a splat of a value of each set spreads beside the value itself (cf_splat_plan): per pool index, 1 + where
     its steps start in spl_ops (0: not made); a step is a kind (CF_SPL_*) and an element. A set is a pool entry no
     load changes, and what the classes' to_a answer is fixed for the solve, so a splat met again in each round, and
     another of the same set, takes the steps instead of asking each class of the set again */
  int *spl_at, cspl_at;
  int *spl_ops, nspl_ops, cspl_ops;
  unsigned *spl_seen, spl_stamp; int cspl_seen;
  const char **dyn; int ndyn, cdyn;     /* method names a send, a method(:m) or a define_method names */
  ANameHash dyn_names;                  /* ...as a set: each method asks its name of them, and a scan per ask grew as the names times the methods */
  int dyn_all, all_ivars, has_mm;
  unsigned char *ivr_cls;               /* per class: a computed ivar reflection on self in an instance method of it */
  int *dsend, ndsend, cdsend;   /* (directed) the sends of a computed name, whose receivers' methods they reach (cf_dsend_wake) */
  int *dsend_pend, ndsend_pend, cdsend_pend;   /* the methods only such a send calls, not yet reached by one */
  int exc_set;                          /* every user exception class */
  int fiber_ch;                         /* what a Fiber.yield answers: a resume's arguments */
  unsigned char *yval_used;             /* per scope: a yield's value is read (else the blocks' values go nowhere) */
  unsigned char *has_native;            /* borrowed from sh->has_native */
  int changed, round;
  int phase;              /* 0: only what the receivers' classes decide; 1: the builtin answers too; 2: also those of a call nothing answers */
  int *open; int nopen;   /* the runtime's classes and modules the program reopens (cf_open_self) */
  int *why;                   /* SPINEL_CLS_FACTS=why: per root, the rule (its source line) that made it
                                 every class, CF_WHY_CAP when a union outgrew the old bound (no longer) */
  int *why_el;                /* ... and the element the rule named (a node: the call, the argument) */
  int *usz;                   /* ... per root, its element count */
  int (*uev)[3]; int nuev, cuev;  /* ... each union of two classes: the rule's line, the root, the smaller count */
  unsigned char *exec_esc;    /* per scope: its block parameter may run under another self */
  unsigned char *blk_local;   /* per scope: its block parameter is only called (cf_collect_blk_local) */
  unsigned char *exec_blk;    /* per node: a block or lambda that may run under another self */
  int pending;            /* calls round 0 left to phase 1 */
  /* directed mode (#8837, SPINEL_CLS_FLOW): a flow is an edge from the
     element it reads to the element it writes, and a set reaches along the
     edges; no two elements are made one */
  int directed;
  int closed;                 /* the closed world's walk (cf_solve's mode 1); mode 3 is the directed walk with TOP */
  int **succ; int *nsucc, *csucc;       /* per element: the elements it flows into */
  int *wl, nwl, cwl; unsigned char *inwl; int dcap;
  unsigned long long *eh; size_t ehcap, ehn;   /* the edges made, (src << 32 | dst) + 1 */
  /* the contents (directed mode): elements a flow connects share one
     contents class (a union-find over the elements), and a class's contents
     element, made on first use, holds what any container they hold holds.
     A contents element is in its own class, so a container's contents'
     contents are its contents (one level, as in Das's one-level flow). */
  int **pts, *npts, *cpts;              /* per element: the objects it may hold, sorted */
  int *sent; unsigned char *sentp;      /* per element: (last-sent set ^ CF_EMPTY) so 0 == CF_EMPTY, and whether ptop was sent */
  int **pdel, *npdel, *cpdel;           /* per element: the objects added since it was last sent on */
  int **ld, *nld, *cld, **st, *nst, *cst;   /* per element: the loads out of it, the stores into it */
  unsigned long long *oe_out, *oe_in;   /* per element: bit o (< 64), edge x -> obj_cont[o] (out) or obj_cont[o] -> x (in) exists (bypasses f->eh) */
  unsigned long long *pts_mask;         /* per element: bit o (< 64) present in pts[x] */
  unsigned char *cont_obj;              /* per element: o + 1 if this element is obj_cont[o] for o < 64, else 0 */
  unsigned char *ptop, *esc;            /* may hold an untracked container; its objects escaped */
  unsigned char *smc;                   /* a summary object's contents element: past the cap it gives up */
  int *elobj;                           /* per element: object index + 1 (0 = none) */
  int *summ;                            /* per element: summary object index + 1 (0 = none) */
  int *obj_cont, nobj, cobj;            /* per object: its contents element */
  unsigned char *obj_str;               /* (directed) per object: a String, whose contents are bytes (cf_string_node) */
  unsigned char *obj_gsum;              /* (directed) per object: already bidirectionally linked with gsum */
  int draining;
  int gsum;                             /* the one summary a summary's own contents join past the cap, -1 */
  long st_edges, st_pts, st_drain, st_rounds;
  int *fs, nfs, cfs;                   /* new edges whose source's objects are yet to be sent: (src, dst, kind) */
  int *orig;                  /* (directed, SPINEL_CLS_FLOW=why) per element, the rule line that made it every class */
  int want_orig;              /* 1 when SPINEL_CLS_FLOW=why is set (gates f->orig allocation and updates) */
  int pts_max;                /* objects an element holds before it joins the summary (CF_PTS_MAX) */
  unsigned char *exc_kw;   /* per node, made when first needed: cf_exc_ctor_kw */
  int own_runner[2];       /* (cf_own_runner) per runner name: 0 not asked, 1 no, 2 yes */
  int *xself;              /* per node, made when first needed: the receiver of the instance_exec
                              that runs a block body handed to it as `&b`, -2 for several (cf_exec_self_recv) */
  /* Lazy hubs for Data/Struct members and each-yields (#13377): avoids
     O(calls * classes * members) edge/store blowup on wide/unbounded receivers. */
  int *data_hub;          /* per class k: aggregates Data/Struct members of k (-1 before first use) */
  int *each_hub;          /* per scope mi: aggregates yarg_el[mi][0..CF_YARGS-1] (-1 before first use) */
  int all_data_hub;       /* (directed) aggregates data_hub[k] for all Data/Struct classes (-1) */
  int all_each_hub;       /* (directed) aggregates each_hub[mi] for all classes' each (-1) */
  int all_user_each_hub;  /* (directed) aggregates each_hub[mi] for all non-prelude each (-1) */
  int *pool_dh, *pool_eh, *pool_pr, *pool_pr_e; int pool_hcap; /* (directed) per-pidx hubs for large non-every receiver sets */
  /* Prebuilt class subsets for O(responders) cf_call_every on unbounded receivers */
  int *aref_cls, naref_cls;
  int *exc_cls, nexc_cls;
  int *mm_cls, nmm_cls;
  int *nat_cls, nnat_cls;
  int *poison_cls, npoison_cls;
  int *data_cls, ndata_cls;
  int *struct_cls, nstruct_cls;
  int *each_cls, neach_cls;
  int *each_mi;           /* per class k: comp_method_in_chain(c, k, "each", NULL), -1 if none */
  int *mm_mi;             /* per class k: comp_method_in_chain(c, k, "method_missing", NULL), -1 if none */
  unsigned char *poison;  /* per class k: cf_poison_const(c->classes[k].name) */
} CF;
static int cf_ivars_reflected(CF *f, int cls);
static int cf_ivars_reflected_at(CF *f, int v);
/* the class walk of the closed world (#8837): the directed walk */
#define CF_CLOSED(f) ((f)->closed)

static void cf_load_at(CF *f, int c, int v, int line);

/* ---- the pool of sets ---- */

/* Does set s hold any builtin class's Class object, not one named (the
   set of a builtin's answer, cf_bv_set)? */
static int cls_set_any_builtin_class(const ClsSet *s) {
  return s->bc && cls_bk_has(s, CLS_BK_OTHER);
}

static unsigned cf_set_hash(const ClsSet *s) {
  unsigned h = ((((2166136261u ^ (unsigned)s->all) * 16777619u ^ (unsigned)s->bv) * 16777619u ^ (unsigned)s->os) * 16777619u ^ (unsigned)s->pr) * 16777619u ^ (unsigned)s->bc;
  for (int i = 0; i < s->nw; i++) {
    unsigned long long x = s->w[i];
    h = (h ^ (unsigned)s->wi[i]) * 16777619u;
    h = (h ^ (unsigned)x) * 16777619u;
    h = (h ^ (unsigned)(x >> 32)) * 16777619u;
  }
  for (int i = 0; i < CLS_BK_WORDS; i++) {
    h = (h ^ (unsigned)s->bk[i]) * 16777619u;
    h = (h ^ (unsigned)(s->bk[i] >> 32)) * 16777619u;
  }
  if (s->ec) h = (h ^ 0x9e3779b9u) * 16777619u;
  return h;
}
static int cf_set_eq(const ClsSet *a, const ClsSet *b) {
  if (a->all != b->all || a->n != b->n || a->bv != b->bv || a->os != b->os || a->pr != b->pr || a->bc != b->bc || a->ec != b->ec || a->nw != b->nw) return 0;
  if (memcmp(a->bk, b->bk, sizeof a->bk)) return 0;
  return !a->nw || (!memcmp(a->wi, b->wi, sizeof *a->wi * (size_t)a->nw) && !memcmp(a->w, b->w, sizeof *a->w * (size_t)a->nw));
}
/* s's words, copied into one block of their own (w first, wi after it) */
static void cf_words_own(ClsSet *s) {
  size_t nw = (size_t)s->nw;
  unsigned long long *b = sp_xmalloc(nw ? nw * (sizeof *b + sizeof *s->wi) : 1);
  if (nw) { memcpy(b, s->w, nw * sizeof *b); memcpy(b + nw, s->wi, nw * sizeof *s->wi); }
  s->w = b; s->wi = (int *)(b + nw);
}
/* the builtin part (bk): no class, one, every class (any builtin) */
#define CF_BK_NONE (-1)
#define CF_BK_ANY (-2)
static void cf_bk_bit(unsigned long long *bk, int k) {
  if (k >= 0 && k <= CLS_BK_OTHER) bk[k >> 6] |= 1ULL << (k & 63);
}

/* See compiler.h. */
void cls_pool_free(ClsSet *pool, int n) {
  if (!pool) return;
  for (int i = 0; i < n; i++) free(pool[i].w);
  free(pool);
}
/* scratch set i (0 for the pool's own functions, 1..3 for a caller building
   one), cleared: only the words it touched, so building a set costs what it
   holds, not the classes of the program */
static int cf_tb(CF *f, int i) {
  for (int j = 0; j < f->tb[i].nt; j++) f->tb[i].d[f->tb[i].t[j]] = 0;
  f->tb[i].nt = 0;
  return i;
}
static void cf_tb_bit(CF *f, int b, int k) {
  if (k < 0 || (k >> 6) >= f->nwu) return;
  int q = k >> 6;
  if (!f->tb[b].d[q]) f->tb[b].t[f->tb[b].nt++] = q;
  f->tb[b].d[q] |= 1ULL << (k & 63);
}
/* the pool index of set s, normalized (its member count; every class and
   no class are the sentinels); its words are copied in when it is new */
static int cf_pool(CF *f, ClsSet *s) {
  if (s->all) return CF_ALL;
  int n = 0;
  for (int i = 0; i < s->nw; i++) n += __builtin_popcountll(s->w[i]);
  s->n = n;
  if (n == 0 && !s->bv && !s->os && !cls_bk_any(s)) return CF_EMPTY;
  /* The unified walk keeps its old bound: a set past CF_UNIFIED_MAX is
     every class. It is the coarse second bound the facts meet with, whose
     classes join whole equivalence classes; unbounded, a program's every
     subclass of one base filled most of its receivers, and each such call
     bound every class's method (the walk's time grew with the square of the
     program). The directed walk, the closed-world one, has no bound. */
  if (!f->directed && n > CF_UNIFIED_MAX) return CF_ALL;
  if (f->npool * 3 >= f->phcap) {
    int ncap = f->phcap ? f->phcap * 2 : 1024;
    int *nh = sp_xmalloc(sizeof *nh * (size_t)ncap);
    for (int i = 0; i < ncap; i++) nh[i] = -1;
    unsigned nmask = (unsigned)(ncap - 1);
    for (int i = 0; i < f->npool; i++) {
      unsigned j = f->pool_hash[i] & nmask;
      while (nh[j] >= 0) j = (j + 1) & nmask;
      nh[j] = i;
    }
    free(f->ph); f->ph = nh; f->phcap = ncap;
  }
  unsigned h = cf_set_hash(s);
  unsigned mask = (unsigned)(f->phcap - 1);
  unsigned j = h & mask;
  while (f->ph[j] >= 0) {
    int pi = f->ph[j];
    if (f->pool_hash[pi] == h && cf_set_eq(&f->pool[pi], s)) return pi;
    j = (j + 1) & mask;
  }
  if (f->npool == f->cpool) {
    f->cpool = f->cpool ? f->cpool * 2 : 256;
    f->pool = sp_xrealloc(f->pool, sizeof *f->pool * (size_t)f->cpool);
    f->pool_hash = sp_xrealloc(f->pool_hash, sizeof *f->pool_hash * (size_t)f->cpool);
  }
  f->pool[f->npool] = *s;
  cf_words_own(&f->pool[f->npool]);
  f->pool_hash[f->npool] = h;
  f->ph[j] = f->npool;
  return f->npool++;
}
/* the pool index of scratch set b with the two flags */
static int cf_pool_tb(CF *f, int b, int bv, int os) {
  if (f->tb[b].nt > 1) qsort(f->tb[b].t, (size_t)f->tb[b].nt, sizeof *f->tb[b].t, sp_int_cmp);
  ClsSet s; memset(&s, 0, sizeof s);
  s.bv = (unsigned char)bv; s.os = (unsigned char)os; s.w = f->sw; s.wi = f->swi;
  for (int j = 0; j < f->tb[b].nt; j++) { s.wi[s.nw] = f->tb[b].t[j]; s.w[s.nw++] = f->tb[b].d[f->tb[b].t[j]]; }
  return cf_pool(f, &s);
}
static int cf_union_set(CF *f, int a, int b);
#define CF_UMEMO (1 << 17)
static int cf_union(CF *f, int a, int b) {
  if (a == b || b == CF_EMPTY) return a;
  if (a == CF_EMPTY) return b;
  if (a == CF_ALL || b == CF_ALL) return CF_ALL;
  if (a > b) { int t = a; a = b; b = t; }
  /* the walk asks the same two sets again along many edges and rounds:
     the pool's sets are interned, so their union is remembered */
  if (!f->umemo) f->umemo = sp_xcalloc(CF_UMEMO, sizeof *f->umemo);
  unsigned h = (unsigned)a * 2654435761u ^ (unsigned)b * 2246822519u;
  h = (h ^ (h >> 16)) & (CF_UMEMO - 1);
  if (f->umemo[h][2] && f->umemo[h][0] == a && f->umemo[h][1] == b) return f->umemo[h][2] - 1;
  int u = cf_union_set(f, a, b);
  f->umemo[h][0] = a; f->umemo[h][1] = b; f->umemo[h][2] = u + 1;
  return u;
}
static inline int cf_set_has_word(const ClsSet *s, int wi, unsigned long long w) {
  int n = s->nw;
  if (n <= 4) {
    for (int i = 0; i < n; i++)
      if (s->wi[i] == wi) return (s->w[i] & w) == w;
    return 0;
  }
  int lo = 0, hi = n;
  while (lo < hi) {
    int m = (lo + hi) >> 1;
    if (s->wi[m] < wi) lo = m + 1; else hi = m;
  }
  return lo < n && s->wi[lo] == wi && (s->w[lo] & w) == w;
}
static int cf_union_set(CF *f, int a, int b) {
  const ClsSet *x = &f->pool[a], *y = &f->pool[b];
  /* the merge, noting whether it is one of the two (as it is along most
     edges once a set has grown: no lookup then) */
  int x_has_y = (x->bv | !y->bv) & (x->os | !y->os) & (x->pr | !y->pr) & (x->bc | !y->bc) & (x->ec | !y->ec),
      y_has_x = (y->bv | !x->bv) & (y->os | !x->os) & (y->pr | !x->pr) & (y->bc | !x->bc) & (y->ec | !x->ec);
  ClsSet s; memset(&s, 0, sizeof s);
  for (int q = 0; q < CLS_BK_WORDS; q++) {
    s.bk[q] = x->bk[q] | y->bk[q];
    if (s.bk[q] != x->bk[q]) x_has_y = 0;
    if (s.bk[q] != y->bk[q]) y_has_x = 0;
  }
  if (y->nw == 0 && x_has_y) return a;
  if (x->nw == 0 && y_has_x) return b;
  if (y->nw == 1 && x_has_y && cf_set_has_word(x, y->wi[0], y->w[0])) return a;
  if (x->nw == 1 && y_has_x && cf_set_has_word(y, x->wi[0], x->w[0])) return b;
  int i = 0, j = 0, n = 0;
  while (i < x->nw || j < y->nw) {
    if (j >= y->nw || (i < x->nw && x->wi[i] < y->wi[j])) { f->swi[n] = x->wi[i]; f->sw[n++] = x->w[i++]; y_has_x = 0; }
    else if (i >= x->nw || y->wi[j] < x->wi[i]) { f->swi[n] = y->wi[j]; f->sw[n++] = y->w[j++]; x_has_y = 0; }
    else {
      unsigned long long u = x->w[i] | y->w[j];
      if (u != x->w[i]) x_has_y = 0;
      if (u != y->w[j]) y_has_x = 0;
      f->swi[n] = x->wi[i]; f->sw[n++] = u; i++; j++;
    }
  }
  if (x_has_y) return a;
  if (y_has_x) return b;
  s.bv = (unsigned char)(x->bv | y->bv); s.os = (unsigned char)(x->os | y->os); s.pr = (unsigned char)(x->pr | y->pr);
  s.bc = (unsigned char)(x->bc | y->bc); s.ec = (unsigned char)(x->ec | y->ec);
  s.nw = n; s.w = f->sw; s.wi = f->swi;
  return cf_pool(f, &s);
}
static int cf_single(CF *f, int cls) {
  unsigned long long w = 1ULL << (cls & 63);
  int wi = cls >> 6;
  ClsSet s; memset(&s, 0, sizeof s);
  s.nw = cls >= 0; s.w = &w; s.wi = &wi;
  return cf_pool(f, &s);
}
/* the set of a builtin value: bv and bc as given, and the builtin classes bk
   (a mask, or cf_bset's one class or every class) */
static int cf_bset_mask(CF *f, int bv, int bc, int pr, const unsigned long long *bk) {
  ClsSet s; memset(&s, 0, sizeof s);
  s.bv = (unsigned char)bv; s.bc = (unsigned char)bc; s.pr = (unsigned char)pr;
  if (bk) memcpy(s.bk, bk, sizeof s.bk);
  return cf_pool(f, &s);
}
static int cf_bset(CF *f, int bv, int bc, int pr, int core) {
  unsigned long long bk[CLS_BK_WORDS];
  memset(bk, core == CF_BK_ANY ? 0xff : 0, sizeof bk);
  cf_bk_bit(bk, core);
  return cf_bset_mask(f, bv, bc, pr, bk);
}
/* the set of a builtin value with no class of the program's: one that may
   be a builtin Class object too (bc), as any builtin's answer may, of any
   builtin class */
static int cf_bv_set(CF *f) { return cf_bset(f, 1, 1, 0, CF_BK_ANY); }
/* the set of a value that is any builtin class and nothing else: a source
   the walk does not model (cf_bk_own) */
static int cf_bk_any(CF *f) { return cf_bset(f, 0, 0, 0, CF_BK_ANY); }
/* the same for a builtin value that is no Class object: a container of
   class `core`, or the nil an element read answers past the end (#11154,
   CF_BK_NONE). A `new` on a receiver whose builtin part is only this does
   not reach the builtin classes. */
static int cf_bv_nil_set(CF *f, int core) { return cf_bset(f, 1, 0, 0, core); }
/* the set of what builtin `nm`, an operator or a scalar's conversion
   (cf_builtin_operator, cf_scalar_answer), answers: any builtin value, but
   no Class object where the name is one that never answers one. Read as one
   that may be (cf_bv_set), a Hash keyed by `"a" + b` or
   `x.object_id.to_s` read back as possibly any class
   (cls_fact_excludes_class_value). Any other name may: an Enumerator's
   `size` is what its size callable answers, `<=>`, `<` and the rest of a
   number's hand an operand with a coerce to the program's own, as the
   arithmetic does in a program that defines a coerce, `=~` hands a String's
   to its argument's, and `===` runs a Proc. */
static CFByName *cf_byname(CF *f, const char *name);
static int cf_op_set(CF *f, const char *nm) {
  static const char *const arith[] = { "+", "-", "*", "/", "%", "**", "&", "|", "^", "<<", ">>", NULL };
  static const char *const own[] = { "==", "!=", "!", "eql?", "equal?", "to_s", "to_str", "to_sym", "to_i", "to_f",
    "inspect", "hash", "length", "bytesize", NULL };
  int none = 0;
  for (int i = 0; own[i] && !none; i++) none = sp_streq(nm, own[i]);
  for (int i = 0; arith[i] && !none; i++) none = sp_streq(nm, arith[i]) && !cf_byname(f, "coerce")->n;
  return none ? cf_bset(f, 1, 0, 0, CF_BK_ANY) : cf_bv_set(f);
}
/* the builtin part an element read adds: the nil past the end, no Class
   object, where the receiver's contents are the walk's own (a literal, a
   modeled answer: a builtin part with bc 0); any builtin value where a
   builtin made the receiver and its contents are unknown (`k.subclasses`) */
static int cf_set_of(CF *f, int x);
static int cf_elem_nil_set(CF *f, int recv_el) {
  int rs = recv_el >= 0 ? cf_set_of(f, recv_el) : CF_ALL;
  if (rs == CF_ALL || (rs != CF_EMPTY && f->pool[rs].bv && f->pool[rs].bc)) return cf_bv_set(f);
  /* (a Class object makes any builtin, but no Class object: `Time.at`, `Array[1]`) */
  if (cls_set_next(&f->pool[rs], f->c->nclasses - 1) >= 0) return cf_bset(f, 1, 0, 0, CF_BK_ANY);
  /* (and a read that is no one element answers a run of them, which is an
     Array, a String's slice, an Integer's bits) */
  unsigned long long bk[CLS_BK_WORDS] = { 0 };
  cf_bk_bit(bk, CORE_ARRAY); cf_bk_bit(bk, CORE_STRING); cf_bk_bit(bk, CORE_INTEGER);
  return cf_bset_mask(f, 1, 0, 0, bk);
}
/* the set of a Proc: a builtin whose `[]` is its call, or a Method, which a
   method value is called by the same */
static int cf_proc_set(CF *f) {
  unsigned long long bk[CLS_BK_WORDS] = { 0 };
  cf_bk_bit(bk, CORE_PROC); cf_bk_bit(bk, CORE_METHOD);
  return cf_bset_mask(f, 1, 0, 1, bk);
}
/* the set of an OpenStruct (OpenStruct.new): a class the core table lacks */
static int cf_os_set(CF *f) {
  ClsSet s; memset(&s, 0, sizeof s);
  s.os = 1; cf_bk_bit(s.bk, CLS_BK_OTHER);
  return cf_pool(f, &s);
}
/* the mask of builtin class `core` (CORE_*) and the builtin classes below
   it, and the classes the core table lacks, which may be below it: made on
   first ask, kept for the compile */
static const unsigned long long *cls_bk_subtree(Compiler *c, int core) {
  if (!c->cls_bk_sub) {
    c->cls_bk_sub = sp_xcalloc(CORE_N, sizeof *c->cls_bk_sub);
    c->cls_bk_sub_ok = sp_xcalloc(CORE_N, 1);
  }
  if (!c->cls_bk_sub_ok[core]) {
    for (int j = 0; j < CORE_N; j++) if (builtin_core_is_a(j, core)) cf_bk_bit(c->cls_bk_sub[core], j);
    cf_bk_bit(c->cls_bk_sub[core], CLS_BK_OTHER);
    c->cls_bk_sub_ok[core] = 1;
  }
  return c->cls_bk_sub[core];
}
/* has set pidx no class of the program's and no builtin part the class walk
   reads (n, bv, os)? A literal's set holds only builtin classes (bk), so
   it is not CF_EMPTY, but it is classless */
static int cf_set_classless(CF *f, int pidx) {
  return pidx != CF_ALL && f->pool[pidx].n == 0 && !f->pool[pidx].bv && !f->pool[pidx].os;
}
/* the Class object of k: a member past the classes */
static int cf_classval(CF *f, int k) { return cf_single(f, k + f->c->nclasses); }
/* the Class objects of the instance classes of set pidx (an object with methods
   of its own answers the class it was made of) */
static int cf_classvals_of(CF *f, int pidx) {
  if (pidx == CF_ALL) return CF_ALL;
  const ClsSet *x = &f->pool[pidx];
  int b = cf_tb(f, 0);
  for (int k = cls_set_next(x, -1); k >= 0 && k < f->c->nclasses; k = cls_set_next(x, k))
    cf_tb_bit(f, b, singleton_visible_ci(f->c, k) + f->c->nclasses);
  return cf_pool_tb(f, b, 0, 0);
}


/* ---- the union-find ---- */

static void cf_grow_directed(CF *f);
static int cf_new_el(CF *f) {
  if (f->nel == f->cel) {
    f->cel = f->cel ? f->cel * 2 : 1024;
    f->uf = sp_xrealloc(f->uf, sizeof *f->uf * (size_t)f->cel);
    f->set = sp_xrealloc(f->set, sizeof *f->set * (size_t)f->cel);
    if (f->why) f->why = sp_xrealloc(f->why, sizeof *f->why * (size_t)f->cel);
    if (f->usz) f->usz = sp_xrealloc(f->usz, sizeof *f->usz * (size_t)f->cel);
    if (f->why_el) f->why_el = sp_xrealloc(f->why_el, sizeof *f->why_el * (size_t)f->cel);
  }
  if (f->directed && f->nel >= f->dcap) cf_grow_directed(f);
  f->uf[f->nel] = f->nel; f->set[f->nel] = CF_EMPTY;
  if (f->why) { f->why[f->nel] = 0; f->why_el[f->nel] = -1; f->usz[f->nel] = 1; }
  return f->nel++;
}

static int cf_yarg_el(CF *f, int mi, int y) {
  if (!f->yarg_el[mi]) {
    f->yarg_el[mi] = sp_xmalloc(sizeof(int) * CF_YARGS);
    for (int i = 0; i < CF_YARGS; i++) f->yarg_el[mi][i] = cf_new_el(f);
  }
  return f->yarg_el[mi][y];
}

/* ---- directed mode ---- */

/* A container's contents are an object's (Andersen-style points-to, one
   object per allocation: a literal, a builtin's result, a rest parameter's
   Array): an element holds a set of objects, which reaches along the
   edges as the classes do, and a store into an element or a load out of it
   goes to the contents of every object it holds, those it comes to hold
   later included. An element that may hold a container the walk does not
   track (ptop: every element whose classes are every class) loads every
   class; one stored into such a container, or handed to code the walk does
   not see, escapes: its objects' contents may be anything. A share (`a`'s
   and `b`'s containers may be one another's) is a pair of edges that carry
   only the objects. */
static void cf_grow_directed(CF *f) {
  int old = f->dcap;
  int ncap = old ? old * 2 : (f->cel > 1024 ? f->cel : 1024);
  while (ncap <= f->nel) ncap *= 2;
  /* All directed-mode element arrays use zero as their initial value
     (sent stores pidx ^ CF_EMPTY; elobj and summ store idx + 1; cont_obj
     stores o + 1), so initial allocation uses demand-zero calloc pages and
     growth uses bulk memset instead of a per-element scalar init loop. */
#define CF_GROW_ZERO(p) do { \
    if (!old) (p) = sp_xcalloc((size_t)ncap, sizeof *(p)); \
    else { (p) = sp_xrealloc((p), sizeof *(p) * (size_t)ncap); \
           memset((p) + old, 0, sizeof *(p) * (size_t)(ncap - old)); } \
  } while (0)
  CF_GROW_ZERO(f->succ); CF_GROW_ZERO(f->nsucc); CF_GROW_ZERO(f->csucc);
  CF_GROW_ZERO(f->inwl);
  if (f->want_orig) CF_GROW_ZERO(f->orig);
  CF_GROW_ZERO(f->pts); CF_GROW_ZERO(f->npts); CF_GROW_ZERO(f->cpts);
  CF_GROW_ZERO(f->sent); CF_GROW_ZERO(f->sentp);
  CF_GROW_ZERO(f->pdel); CF_GROW_ZERO(f->npdel); CF_GROW_ZERO(f->cpdel);
  CF_GROW_ZERO(f->ld); CF_GROW_ZERO(f->nld); CF_GROW_ZERO(f->cld);
  CF_GROW_ZERO(f->st); CF_GROW_ZERO(f->nst); CF_GROW_ZERO(f->cst);
  CF_GROW_ZERO(f->oe_out); CF_GROW_ZERO(f->oe_in); CF_GROW_ZERO(f->pts_mask);
  CF_GROW_ZERO(f->cont_obj);
  CF_GROW_ZERO(f->ptop); CF_GROW_ZERO(f->esc); CF_GROW_ZERO(f->elobj); CF_GROW_ZERO(f->summ); CF_GROW_ZERO(f->smc);
#undef CF_GROW_ZERO
  f->dcap = ncap;
}
static void cf_wl_push(CF *f, int x) {
  if (f->inwl[x]) return;
  SP_VEC_ENSURE(f->wl, f->cwl, f->nwl + 1, 1024);
  f->inwl[x] = 1; f->wl[f->nwl++] = x;
}
/* a key not seen before: 1 (an edge, a pts edge, a load or a store) */
static inline size_t cf_eh_hash(unsigned long long key, size_t mask) {
  key ^= key >> 33;
  key *= 0xff51afd7ed558ccdULL;
  key ^= key >> 33;
  return (size_t)key & mask;
}
static int cf_mark(CF *f, unsigned long long key) {
  if (f->ehn * 3 >= f->ehcap * 2) {
    size_t ncap = f->ehcap ? f->ehcap * 2 : ((size_t)1 << 16);
    unsigned long long *nh = sp_xcalloc(ncap, sizeof *nh);
    size_t nmask = ncap - 1;
    for (size_t i = 0; i < f->ehcap; i++)
      if (f->eh[i]) {
        size_t h = cf_eh_hash(f->eh[i], nmask);
        while (nh[h]) h = (h + 1) & nmask;
        nh[h] = f->eh[i];
      }
    free(f->eh); f->eh = nh; f->ehcap = ncap;
  }
  size_t mask = f->ehcap - 1;
  size_t h = cf_eh_hash(key, mask);
  while (f->eh[h]) { if (f->eh[h] == key) return 0; h = (h + 1) & mask; }
  f->eh[h] = key; f->ehn++;
  return 1;
}
#define CF_KEY(a, b, kind) ((((unsigned long long)(unsigned)(a) << 32) | (unsigned)(b)) + 1 + ((unsigned long long)(kind) << 62))
/* Small-adjacency fast path: nodes with <= 16 outgoing edges/loads/stores check
   their inline list in L1 cache and only spill to f->eh when crossing 16. */
#define CF_SMALL_ADJ 16
static inline int cf_mark_adj(CF *f, int a, int b, int kind, const int *list, int n) {
  if (n < CF_SMALL_ADJ) {
    for (int i = 0; i < n; i++) if (list[i] == b) return 0;
    return 1;
  }
  if (n == CF_SMALL_ADJ) {
    for (int i = 0; i < n; i++) if (list[i] == b) return 0;
    for (int i = 0; i < n; i++) cf_mark(f, CF_KEY(a, list[i], kind));
    return cf_mark(f, CF_KEY(a, b, kind));
  }
  return cf_mark(f, CF_KEY(a, b, kind));
}
static void cf_push_int(int **v, int *n, int *cap, int x) {
  SP_VEC_ENSURE(*v, *cap, *n + 1, 4);
  (*v)[(*n)++] = x;
}
static void cf_drain(CF *f);
static void cf_add_set_at(CF *f, int x, int pidx, int line);
static int cf_new_el(CF *f);
/* x may hold a container the walk does not track */
static void cf_escape(CF *f, int e);
#define cf_ptop_set(f, x) cf_ptop_set_at((f), (x), __LINE__)
static void cf_ptop_set_at(CF *f, int x, int line) {
  if (x < 0 || f->ptop[x]) return;
  f->ptop[x] = 1; f->changed = 1;
  /* (why: a load out of it is every class because the container is; the
     container's own origin is the rule to name) */
  for (int i = 0; i < f->nld[x]; i++) cf_add_set_at(f, f->ld[x][i], CF_ALL, f->orig && f->orig[x] > 0 ? f->orig[x] : __LINE__);
  for (int i = 0; i < f->nst[x]; i++) cf_escape(f, f->st[x][i]);
  cf_wl_push(f, x);
}
static void cf_edge(CF *f, int src, int dst);
static void cf_obj_edge(CF *f, int x, int o, int out);
/* x holds object o */
#define CF_PTS_MAX 64
static int cf_new_obj(CF *f);
static void cf_pts_add(CF *f, int x, int o) {
  if (x < 0 || o < 0) return;
  if (o < 64 && (f->pts_mask[x] & (1ULL << o))) return;
  /* past the cap, x holds one object whose contents are those of all it
     was handed, joined both ways (Steensgaard over just those contents) */
  if (f->summ[x]) {
    if (f->obj_gsum[o]) return;
    f->obj_gsum[o] = 1;
    int ks = f->obj_cont[f->summ[x] - 1], ko = f->obj_cont[o];
    cf_edge(f, ko, ks); cf_edge(f, ks, ko);
    return;
  }
  int n = f->npts[x], lo;
  const int *p = f->pts[x];
  if (n == 0) lo = 0;
  else if (o >= p[n - 1]) { if (o == p[n - 1]) return; lo = n; }
  else if (o <= p[0]) { if (o == p[0]) return; lo = 0; }
  else {
    int hi = n - 1; lo = 1;
    while (lo < hi) { int m = (lo + hi) >> 1; if (p[m] < o) lo = m + 1; else hi = m; }
    if (p[lo] == o) return;
  }
  if (n >= f->pts_max) {
    /* a summary's own contents past the cap join the one global summary
       (no summary of summaries); its own past the cap give up */
    if (f->smc[x] == 2) { cf_ptop_set(f, x); return; }
    if (f->gsum < 0) { f->gsum = cf_new_obj(f); f->smc[f->obj_cont[f->gsum]] = 2; }
    int sm = f->gsum;
    f->summ[x] = sm + 1;
    int ks = f->obj_cont[sm];
    for (int i = 0; i < f->npts[x]; i++) {
      int oi = f->pts[x][i];
      if (!f->obj_gsum[oi]) { f->obj_gsum[oi] = 1; int ko = f->obj_cont[oi]; cf_edge(f, ko, ks); cf_edge(f, ks, ko); }
    }
    if (!f->obj_gsum[o]) { f->obj_gsum[o] = 1; int ko = f->obj_cont[o]; cf_edge(f, ko, ks); cf_edge(f, ks, ko); }
    o = sm;     /* the summary is added like any object: it reaches on, loads and stores apply to it */
    if (o < 64 && (f->pts_mask[x] & (1ULL << o))) return;
    lo = 0; int hi = f->npts[x]; p = f->pts[x];
    while (lo < hi) { int m = (lo + hi) >> 1; if (p[m] < o) lo = m + 1; else hi = m; }
    if (lo < f->npts[x] && p[lo] == o) return;
  }
  cf_push_int(&f->pts[x], &f->npts[x], &f->cpts[x], o);
  if (lo < f->npts[x] - 1) {
    memmove(&f->pts[x][lo + 1], &f->pts[x][lo], sizeof(int) * (size_t)(f->npts[x] - 1 - lo));
    f->pts[x][lo] = o;
  }
  if (o < 64) f->pts_mask[x] |= 1ULL << o;
  f->st_pts++;
  f->changed = 1;
  int k = f->obj_cont[o];
  for (int i = 0; i < f->nld[x]; i++) cf_obj_edge(f, f->ld[x][i], o, 0);
  for (int i = 0; i < f->nst[x]; i++) cf_obj_edge(f, f->st[x][i], o, 1);
  if (f->esc[x] && f->rtc >= 0) { cf_edge(f, f->rtc, k); cf_edge(f, k, f->rtc); }
  if (x == f->rvis) cf_edge(f, k, f->rvis);   /* (the runtime reads what an object it sees holds) */
  cf_push_int(&f->pdel[x], &f->npdel[x], &f->cpdel[x], o);
  cf_wl_push(f, x);
}
static void cf_escape(CF *f, int e) {
  if (e < 0 || f->esc[e]) return;
  f->esc[e] = 1; f->changed = 1;
  /* e's values are the runtime's from now on, and so are the objects they
     hold (rtc is escaped: cf_pts_add joins each object's contents with it) */
  cf_edge(f, e, f->rtc);
}
/* the object x stands for, made on first use (a literal's, a result's) */
static int cf_new_obj(CF *f) {
  int k = cf_new_el(f);
  if (f->nobj == f->cobj) {
    f->cobj = f->cobj ? f->cobj * 2 : 1024;
    f->obj_cont = sp_xrealloc(f->obj_cont, sizeof(int) * (size_t)f->cobj);
    f->obj_str = sp_xrealloc(f->obj_str, (size_t)f->cobj);
    f->obj_gsum = sp_xrealloc(f->obj_gsum, (size_t)f->cobj);
  }
  int o = f->nobj++;
  f->obj_cont[o] = k;
  f->obj_str[o] = 0;
  f->obj_gsum[o] = 0;
  if (o < 64) f->cont_obj[k] = (unsigned char)(o + 1);
  return o;
}
/* Is node x a String: a literal, an interpolation, or a builtin's answer
   that is a String on every receiver (to_s, join, upcase, a unary plus or
   a dup of one)? Its object holds bytes, not values: a store into it
   (`out << x`) keeps no class, and a read out of it (`s[i]`, `s[a, n]`)
   is a String. The walk told no container from its elements, so a builder
   String fed from a block's parameters held every class, and every slice
   of it, and every value that slice reached, did too (#8837: the blog's
   base64 decoder). */
static int cf_string_node(CF *f, int x) {
  const NodeTable *nt = f->nt;
  for (int d = 0; x >= 0 && x < f->nnodes && d < 4; d++) {
    NodeKind k = nt_kind(nt, x);
    if (k == NK_StringNode || k == NK_InterpolatedStringNode || k == NK_XStringNode || k == NK_InterpolatedXStringNode) return 1;
    if (k != NK_CallNode) return 0;
    const char *nm = nt_str(nt, x, "name");
    if (!nm) return 0;
    static const char *const always[] = { "to_s", "to_str", "inspect", "join", "format", "sprintf", NULL };
    for (int i = 0; always[i]; i++) if (sp_streq(nm, always[i])) return 1;
    int r = nt_ref(nt, x, "receiver");
    if (sp_streq(nm, "new") && r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode && nt_name_is(nt, r, SYM_STRING)) return 1;
    static const char *const of_string[] = { "+@", "-@", "dup", "clone", "freeze", "itself", "upcase", "downcase", "capitalize", "swapcase",
      "strip", "lstrip", "rstrip", "chomp", "chop", "squeeze", "tr", "tr_s", "gsub", "sub", "center", "ljust", "rjust", "succ", "next",
      "encode", "force_encoding", "unicode_normalize", "b", "scrub", "delete_prefix", "delete_suffix", "*", "+", "%", NULL };
    int of = 0;
    for (int i = 0; of_string[i] && !of; i++) of = sp_streq(nm, of_string[i]);
    if (!of || r < 0) return 0;
    x = r;
  }
  return 0;
}
/* (the closed walk) the abstract object of node x: one per allocation
   kind -- the node's kind and whether it makes a String -- not one per
   site (#8837, D; a finer key, a call's name, named no more arms and cost
   twice the time on a Rails application). The runtime's values (rvis) and a protocol
   method's parameters, which it calls back with any of them, would hold
   every object of the program each; objects this coarse need no cap and
   no summary, which would merge the contents of all an element holds. The
   directed walk with an object per site (cf_solve's mode 3) keeps a
   container's own elements apart, and the facts are the meet of the two. */
static int cf_obj_by_kind(CF *f, int x) {
  char key[160];
  if (x < f->nnodes) snprintf(key, sizeof key, "%s/%d", nt_type(f->nt, x) ? nt_type(f->nt, x) : "?", cf_string_node(f, x));
  else snprintf(key, sizeof key, "slot");
  int existing = sp_strint_get(&f->okey, key, -1);
  if (existing >= 0) return existing;
  int o = cf_new_obj(f);
  sp_strint_put_copy(&f->okey, key, o, 1024);
  return o;
}
static int cf_el_obj(CF *f, int x) {
  if (x < 0) return -1;
  if (f->elobj[x]) return f->elobj[x] - 1;
  /* (the closed walk) every object is its allocation kind's (cf_obj_by_kind):
     few enough that a set of them needs no cap and no summary, which would
     merge the contents of all it holds */
  if (CF_CLOSED(f)) {
    int ko = cf_obj_by_kind(f, x);
    f->elobj[x] = ko + 1; if (cf_string_node(f, x)) f->obj_str[ko] = 1; cf_pts_add(f, x, ko); return ko;
  }
  int o = cf_new_obj(f);
  f->elobj[x] = o + 1;
  if (cf_string_node(f, x)) f->obj_str[o] = 1;
  cf_pts_add(f, x, o);
  return o;
}
/* The contents of the object x stands for. cf_el_obj may grow obj_cont and so move it: it is called before the
   array is read. */
static int cf_el_cont(CF *f, int x) {
  int o = cf_el_obj(f, x);
  return f->obj_cont[o];
}
/* every set along the edges, until none grows */
static void cf_drain(CF *f) {
  if (f->draining) return;
  f->draining = 1;
  while (f->nwl || f->nfs) {
    if (f->nfs) {
      int dst = f->fs[--f->nfs], src = f->fs[--f->nfs];
      int nps = f->npts[src];
      if (f->summ[dst]) {
        for (int j = 0; j < nps; j++) {
          int o = f->pts[src][j];
          if (!f->obj_gsum[o]) cf_pts_add(f, dst, o);
        }
      } else {
        unsigned long long dmask = f->pts_mask[dst];
        for (int j = 0, at = 0; j < nps; j++) {
          int o = f->pts[src][j];
          if (o < 64 && (dmask & (1ULL << o))) continue;
          /* (both are in order: most of what a hub sends on, dst has) */
          while (at < f->npts[dst] && f->pts[dst][at] < o) at++;
          if (at < f->npts[dst] && f->pts[dst][at] == o) continue;
          if (f->summ[dst] && f->obj_gsum[o]) continue;
          cf_pts_add(f, dst, o);
          dmask = f->pts_mask[dst];
        }
      }
      continue;
    }
    int x = f->wl[--f->nwl];
    f->inwl[x] = 0;
    f->st_drain++;
    /* the objects x gained since it was last sent on (a new edge sends all
       of them itself, cf_edge) */
    int nd = f->npdel[x], *dl = NULL;
    if (nd) { dl = f->pdel[x]; f->pdel[x] = NULL; f->npdel[x] = 0; f->cpdel[x] = 0; }
    /* the set goes on only when it changed since it last did (a new edge
       sends it itself, cf_edge); the objects only those gained since */
    int sx = f->set[x], dosets = (sx ^ CF_EMPTY) != f->sent[x] || (f->ptop[x] && !f->sentp[x]);
    f->sent[x] = sx ^ CF_EMPTY; f->sentp[x] = f->ptop[x];
    for (int i = 0; (dosets || nd) && i < f->nsucc[x]; i++) {
      int y = f->succ[x][i];
      if (dosets) {
        int u = cf_union(f, f->set[y], sx);
        if (u != f->set[y]) {
          if (f->orig && u == CF_ALL && !f->orig[y]) f->orig[y] = f->orig[x] ? f->orig[x] : -1;
          f->set[y] = u; f->changed = 1; cf_wl_push(f, y);
          if (u == CF_ALL) cf_ptop_set(f, y);
        }
        if (f->ptop[x]) cf_ptop_set(f, y);
      }
      if (nd) {
        if (f->summ[y]) {
          for (int j = 0; j < nd; j++) if (!f->obj_gsum[dl[j]]) cf_pts_add(f, y, dl[j]);
        } else {
          unsigned long long ym = f->pts_mask[y];
          for (int j = 0; j < nd; j++) {
            int o = dl[j];
            if (o < 64 && (ym & (1ULL << o))) continue;
            if (f->summ[y] && f->obj_gsum[o]) continue;
            cf_pts_add(f, y, o);
            ym = f->pts_mask[y];
          }
        }
      }
    }
    free(dl);
  }
  f->draining = 0;
}
/* an edge src -> dst, once */
static void cf_edge(CF *f, int src, int dst) {
  if (src < 0 || dst < 0 || src == dst) return;
  /* Edges incident to an o < 64 object's contents hub are deduplicated in O(1)
     via oe_out[src] / oe_in[dst] without hashing into f->eh. */
  if (f->cont_obj[dst]) {
    unsigned long long m = 1ULL << (f->cont_obj[dst] - 1);
    if (f->oe_out[src] & m) return;
    f->oe_out[src] |= m;
    /* Preserve cf_mark_adj's CF_SMALL_ADJ spill invariant for non-hub src:
       if this hub edge pushes nsucc[src] from 16 to 17, migrate prior non-hub
       edges into f->eh so subsequent non-hub lookups cannot miss them. */
    if (!f->cont_obj[src] && f->nsucc[src] == CF_SMALL_ADJ) {
      for (int i = 0; i < CF_SMALL_ADJ; i++) {
        int y = f->succ[src][i];
        if (!f->cont_obj[y]) cf_mark(f, CF_KEY(src, y, 0));
      }
    }
  } else if (f->cont_obj[src]) {
    unsigned long long m = 1ULL << (f->cont_obj[src] - 1);
    if (f->oe_in[dst] & m) return;
    f->oe_in[dst] |= m;
  } else if (!cf_mark_adj(f, src, dst, 0, f->succ[src], f->nsucc[src])) {
    return;
  }
  cf_push_int(&f->succ[src], &f->nsucc[src], &f->csucc[src], dst);
  f->st_edges++;
  f->changed = 1;
  if (f->npts[src]) { cf_push_int(&f->fs, &f->nfs, &f->cfs, src); cf_push_int(&f->fs, &f->nfs, &f->cfs, dst); }
  /* the set src has goes along the new edge now (the drain sends a set on
     only when it changed) */
  int u = cf_union(f, f->set[dst], f->set[src]);
  if (u != f->set[dst]) {
    if (f->orig && u == CF_ALL && !f->orig[dst]) f->orig[dst] = f->orig[src] ? f->orig[src] : -1;
    f->set[dst] = u; cf_wl_push(f, dst);
    if (u == CF_ALL) cf_ptop_set(f, dst);
  }
  if (f->ptop[src]) cf_ptop_set(f, dst);
  cf_drain(f);
}

/* an edge between x and object o's contents, x -> cont(o) (out) or
   cont(o) -> x (in), once (cf_edge deduplicates o < 64 via oe_out/oe_in). */
static int cf_entry(CF *f, int cls, const char *name);
static void cf_obj_edge(CF *f, int x, int o, int out) {
  if (x < 0) return;
  if (out) cf_edge(f, x, f->obj_cont[o]);
  else cf_edge(f, f->obj_cont[o], x);
}

/* Does set pidx hold an object of a class the kinds cannot stand on: one
   whose instances the walk does not follow from their construction
   (cls_fact_bounded), or a builtin container's subclass? */
static int cf_container_class(Compiler *c, int k);
/* May a builtin of the name fill its arguments' containers? Its share rows
   say what it does with them: only FILL1, FILL2 and PACK write into one; a
   name no row covers may, when a builtin answers it (and a query never
   does). */
/* Does some builtin answer a call of the name on a boxed value (a share
   row, an operator, a face of a builtin receiver, which is what a call on
   a box dispatches over)? */
static int cf_builtin_operator(const char *nm);
static int cf_scalar_answer(const char *nm);
static int cf_element_answer(const char *nm);
#define CF_PR_TO_ARY 0    /* (indexes into cf_proto_ret_names) */
#define CF_PR_TO_HASH 3
static void cf_proto_parts(CF *f, int pi, int el, int u);

static int cf_find(CF *f, int x) {
  while (f->uf[x] != x) { f->uf[x] = f->uf[f->uf[x]]; x = f->uf[x]; }
  return x;
}
static void cf_unite_at(CF *f, int a, int b, int line) {
  if (a < 0 || b < 0) return;
  if (f->directed) { (void)line; cf_edge(f, a, b); cf_edge(f, b, a); return; }
  a = cf_find(f, a); b = cf_find(f, b);
  if (a == b) return;
  if (a > b) { int t = a; a = b; b = t; }
  f->uf[b] = a;
  if (f->usz) {
    int lo = f->usz[a] < f->usz[b] ? f->usz[a] : f->usz[b];
    f->usz[a] += f->usz[b];
    SP_VEC_ENSURE(f->uev, f->cuev, f->nuev + 1, 4096);
    f->uev[f->nuev][0] = line; f->uev[f->nuev][1] = a; f->uev[f->nuev][2] = lo; f->nuev++;
  }
  int sa = f->set[a], sb = f->set[b];
  f->set[a] = cf_union(f, sa, sb);
  if (f->why && f->set[a] == CF_ALL && sa != CF_ALL) {
    f->why[a] = sb == CF_ALL ? f->why[b] : CF_WHY_CAP;
    f->why_el[a] = sb == CF_ALL ? f->why_el[b] : -1;
  }
  f->changed = 1;
}
static void cf_add_set_at(CF *f, int x, int pidx, int line) {
  if (x < 0) return;
  if (f->directed) {
    /* (the closed world) a value from anywhere is one of the program's
       classes, Class objects or builtin kinds, and any object it holds is
       one code the walk does not see may have filled (ptop) */
    if (pidx == CF_ALL && f->every >= 0) {
      if (f->orig && !f->orig[x]) f->orig[x] = line;
      pidx = f->every;
      cf_ptop_set_at(f, x, line);
    }
    int u = cf_union(f, f->set[x], pidx);
    if (u != f->set[x]) {
      if (f->orig && u == CF_ALL && !f->orig[x]) f->orig[x] = pidx == CF_ALL ? line : -line;
      f->set[x] = u; f->changed = 1;
      if (u == CF_ALL) cf_ptop_set(f, x);
      cf_wl_push(f, x); cf_drain(f);
    }
    return;
  }
  int x0 = x;
  x = cf_find(f, x);
  int u = cf_union(f, f->set[x], pidx);
  if (u != f->set[x]) {
    if (f->why && u == CF_ALL) { f->why[x] = pidx == CF_ALL ? line : CF_WHY_CAP; f->why_el[x] = x0; }
    f->set[x] = u; f->changed = 1;
  }
}
#define cf_add_set(f, x, pidx) cf_add_set_at((f), (x), (pidx), __LINE__)
#define cf_unite(f, a, b) cf_unite_at((f), (a), (b), __LINE__)
/* a flow from src to dst: an edge in directed mode, else one element */
static void cf_flow_at(CF *f, int src, int dst, int line) {
  if (f->directed) { (void)line; cf_edge(f, src, dst); return; }
  cf_unite_at(f, src, dst, line);
}
#define cf_flow(f, src, dst) cf_flow_at((f), (src), (dst), __LINE__)
/* e stored into container c: e is in the contents of every object c holds
   (c's own, made here, when it holds none: a value whose contents only
   these calls name) */
static void cf_store_at(CF *f, int c, int e, int line) {
  if (f->directed) {
    (void)line; if (c < 0 || e < 0) return;
    if (!cf_mark_adj(f, c, e, 2, f->st[c], f->nst[c])) return;
    cf_push_int(&f->st[c], &f->nst[c], &f->cst[c], e);
    f->changed = 1;
    for (int i = 0; i < f->npts[c]; i++) if (!f->obj_str[f->pts[c][i]]) cf_obj_edge(f, e, f->pts[c][i], 1);
    if (f->ptop[c]) cf_escape(f, e);
    if (!f->npts[c] && !f->ptop[c]) cf_el_obj(f, c);
    return;
  }
  cf_unite_at(f, c, e, line);
}
#define cf_store(f, c, e) cf_store_at((f), (c), (e), __LINE__)
/* v read out of container c: v holds the contents of every object c holds */
static void cf_load_at(CF *f, int c, int v, int line) {
  if (f->directed) {
    (void)line; if (c < 0 || v < 0) return;
    if (!cf_mark_adj(f, c, v, 3, f->ld[c], f->nld[c])) return;
    cf_push_int(&f->ld[c], &f->nld[c], &f->cld[c], v);
    f->changed = 1;
    for (int i = 0; i < f->npts[c]; i++) {
      if (f->obj_str[f->pts[c][i]]) cf_add_set_at(f, v, cf_bv_set(f), line);   /* a String's slice is a String */
      else cf_obj_edge(f, v, f->pts[c][i], 0);
    }
    if (f->ptop[c]) cf_add_set_at(f, v, CF_ALL, f->orig && f->orig[c] > 0 ? f->orig[c] : __LINE__);
    return;
  }
  cf_unite_at(f, v, c, line);
}
#define cf_load(f, c, v) cf_load_at((f), (c), (v), __LINE__)
/* a's own container holds b's elements (a splat into a literal, a
   builtin's answer built from its receiver, a rest parameter's Array of a
   splat's) */
static void cf_share_at(CF *f, int a, int b, int line) {
  if (f->directed) {
    (void)line; if (a < 0 || b < 0) return;
    int o = cf_el_obj(f, a);
    if (f->obj_str[o]) { cf_add_set_at(f, f->obj_cont[o], cf_bv_set(f), line); return; }   /* (a String holds bytes) */
    cf_load_at(f, b, f->obj_cont[o], line);
    return;
  }
  cf_unite_at(f, a, b, line);
}
#define cf_share(f, a, b) cf_share_at((f), (a), (b), __LINE__)
#define cf_all(f, x) cf_add_set_at((f), (x), CF_ALL, __LINE__)
static int cf_set_of(CF *f, int x) { return x < 0 ? CF_ALL : f->set[cf_find(f, x)]; }

/* ---- the slots ---- */

static int cf_scope_of(CF *f, int v) {
  int si = v >= 0 && v < f->nnodes ? f->c->nscope[v] : 0;
  return si < 0 || si >= f->c->nscopes ? 0 : si;
}
static int cf_lv_slot(CF *f, int si, LocalVar *lv) {
  if (!lv) return -1;
  Scope *s = &f->c->scopes[si];
  if (lv->owner != si) { si = lv->owner; s = &f->c->scopes[si]; }
  int idx = (int)(lv - s->locals);
  if (idx < 0 || idx >= f->nlv[si]) return -1;
  if (!f->lv_el[si]) {
    f->lv_el[si] = sp_xmalloc(sizeof(int) * (size_t)(f->nlv[si] + 1));
    for (int k = 0; k < f->nlv[si]; k++) f->lv_el[si][k] = -1;
  }
  if (f->lv_el[si][idx] < 0) f->lv_el[si][idx] = cf_new_el(f);
  return f->lv_el[si][idx];
}
/* the element of local `nm` as node v's scope sees it, -1 for none */
static int cf_lv(CF *f, int v, const char *nm) {
  if (!nm) return -1;
  int si = cf_scope_of(f, v);
  return cf_lv_slot(f, si, scope_local(&f->c->scopes[si], nm));
}
static int cf_lv_sym(CF *f, int v, SpSymId sym) {
  if (!sym) return -1;
  int si = cf_scope_of(f, v);
  return cf_lv_slot(f, si, scope_local_sym(f->nt, &f->c->scopes[si], sym));
}
static int cf_lv_node(CF *f, int v) {
  return cf_lv_sym(f, v, nt_name_sym(f->nt, v));
}
static int cf_lv_in(CF *f, int si, const char *nm) {
  return nm ? cf_lv_slot(f, si, scope_local(&f->c->scopes[si], nm)) : -1;
}
static int cf_lv_in_sym(CF *f, int si, SpSymId sym) {
  return sym ? cf_lv_slot(f, si, scope_local_sym(f->nt, &f->c->scopes[si], sym)) : -1;
}

static unsigned cf_ent_hash(int cls, const char *name) {
  unsigned h = sp_strhash(name) * 0x9E3779B1u ^ ((unsigned)cls * 0x85EBCA6Bu);
  return h ^ (h >> 16);
}
/* the element of the (key, name) slot: an ivar by class family, a class's
   own ivar (key -(k+2)), the main object's (-1), a class variable (-2), a
   global (-3), a constant (-4) */
static int cf_entry(CF *f, int cls, const char *name) {
  if (!name) return -1;
  if (f->ent_n * 2 >= f->ent_cap) {
    int ncap = f->ent_cap ? f->ent_cap * 2 : 256;
    CFEntry *nv = sp_xcalloc((size_t)ncap, sizeof *nv);
    unsigned nmask = (unsigned)(ncap - 1);
    for (int k = 0; k < f->ent_cap; k++) {
      if (!f->ent[k].name) continue;
      unsigned j = f->ent[k].hash & nmask;
      while (nv[j].name) j = (j + 1) & nmask;
      nv[j] = f->ent[k];
    }
    free(f->ent); f->ent = nv; f->ent_cap = ncap;
  }
  unsigned h = cf_ent_hash(cls, name);
  unsigned mask = (unsigned)(f->ent_cap - 1);
  unsigned j = h & mask;
  while (f->ent[j].name) {
    if (f->ent[j].hash == h && f->ent[j].cls == cls &&
        (f->ent[j].name == name || sp_streq(f->ent[j].name, name))) return f->ent[j].el;
    j = (j + 1) & mask;
  }
  char *own = sp_xstrdup(name);
  f->ent[j].cls = cls; f->ent[j].hash = h; f->ent[j].name = own; f->ent[j].el = cf_new_el(f);
  f->ent_n++;
  return f->ent[j].el;
}
/* is there a (key, name) slot already? */
static int cf_entry_has(CF *f, int cls, const char *name) {
  if (!name || !f->ent_cap) return 0;
  unsigned h = cf_ent_hash(cls, name);
  unsigned mask = (unsigned)(f->ent_cap - 1);
  unsigned j = h & mask;
  while (f->ent[j].name) {
    if (f->ent[j].hash == h && f->ent[j].cls == cls &&
        (f->ent[j].name == name || sp_streq(f->ent[j].name, name))) return 1;
    j = (j + 1) & mask;
  }
  return 0;
}
#define CF_K_MAIN  (-1)
#define CF_K_CVAR  (-2)
#define CF_K_GVAR  (-3)
#define CF_K_CONST (-4)
#define CF_K_CONSTW (-5)   /* a constant the program writes (by its last segment) */

/* a method the compiler supplies (builtins/ .rb files, spliced in and marked
   node_bi; a desugar's synthesized def): calls the desugars make reach it
   after this pass, so its parameters and its self take anything, and a
   call that resolves to it is answered as the builtin it implements */
static int cf_prelude_scope(CF *f, int mi) {
  Scope *s = &f->c->scopes[mi];
  if (s->def_node < 0) return 0;
  return comp_scope_is_prelude(f->c, mi) || nt_int(f->nt, s->def_node, "node_line", 0) == 0;
}
/* does class k carry native bindings (ffi_func, a Fiddle extern): a call
   on it the program's own methods do not answer may be one of those, whose
   value is anything */
static int cf_class_has_natives(CF *f, int k) {
  if (k < 0 || k >= f->c->nclasses) return 0;
  if (!f->has_native) {
    f->has_native = sp_xcalloc((size_t)f->c->nclasses + 1, 1);
    for (int i = 0; i < f->c->n_native_methods; i++) {
      int ck = f->c->native_methods[i].class_id;
      if (ck >= 0 && ck < f->c->nclasses) f->has_native[ck] = 1;
    }
  }
  return f->has_native[k] || f->c->classes[k].is_native_class;
}
/* a top-level class or module of the runtime's that the program reopens
   (Object, Kernel, Comparable, String, Exception, ...): its methods run for
   objects the program's classes do not list, its own subclasses and
   includers among them */
static int cf_open_self_cls(const Compiler *c, int k) {
  const ClassInfo *ci = &c->classes[k];
  const char *nm = ci->name;
  if (!nm || ci->enclosing_class >= 0) return 0;
  return is_builtin_reopen_name(nm) || is_object_root(nm) || is_builtin_class_name(nm) ||
         is_builtin_module_name(nm) || is_builtin_exception_name(nm);
}
static int cf_open_self(CF *f, int k) { return cf_open_self_cls(f->c, k); }
/* a reopened builtin class (not a module) whose instances hold no value of the program's: an instance method
   of it runs for its own instances only, where one of a mixin, of Object or of a container class may run for
   any object */
static int cf_scalar_builtin_class(Compiler *c, int k) {
  static const char *const names[] = {"String", "Symbol", "Integer", "Float", "NilClass", "TrueClass", "FalseClass",
                                      "Regexp", "Rational", "Complex", NULL};
  const ClassInfo *ci = &c->classes[k];
  if (!ci->name || ci->enclosing_class >= 0 || comp_class_is_module(c, ci)) return 0;
  for (int i = 0; names[i]; i++) if (sp_streq(ci->name, names[i])) return 1;
  return 0;
}
/* a Kernel function or a class body's declaration: a receiverless call
   whose answer does not come from self */
static int cf_selfless_fn(const char *nm) {
  static const char *const names[] = { "puts", "print", "p", "pp", "printf", "sprintf", "format", "putc",
    "raise", "fail", "require", "require_relative", "load", "sleep", "rand", "srand", "Integer", "Float",
    "String", "Array", "Hash", "Rational", "Complex", "loop", "catch", "throw", "lambda", "proc",
    "block_given?", "binding", "caller", "caller_locations", "exit", "exit!", "abort", "at_exit", "gets",
    "warn", "open", "system", "spawn", "`", "select", "trap", "fork", "exec", "autoload", "readline",
    "readlines", "__method__", "__dir__", "attr_reader", "attr_writer", "attr_accessor", "attr", "private",
    "public", "protected", "module_function", "include", "prepend", "define_method", "alias_method",
    "remove_method", "undef_method", "private_constant", "private_class_method", "public_class_method", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* a scope's instance class: the class whose instances run it, -1 for a
   class method, a class body or the top level */
static int cf_inst_class(CF *f, int si) {
  Scope *s = &f->c->scopes[si];
  return s->def_node >= 0 && !s->is_cmethod && s->class_id >= 0 ? s->class_id : -1;
}
static int cf_opaque_name(const char *nm);
static int cf_scalar_answer(const char *nm);
static int cf_element_answer(const char *nm);
static int cf_builtin_operator(const char *nm);
static int cf_drops_block_value(const char *nm);
static int cf_kernel_conversion(const char *nm);
static CFByName *cf_byname_slot(CF *f, const char *name);
/* the receiver of node v's call on self, -1 for none: an instance's self,
   or a class method's Class object (as its `self` reads it), so that
   `def self.me = itself` answers the class */
static int cf_self_recv(CF *f, int v, int si, const char *nm) {
  int selfless = nm && (cf_byname_slot(f, nm)->nflags & CF_NF_SELFLESS);
  int ik = cf_inst_class(f, si);
  if (ik >= 0) return selfless ? -1 : f->self_el[ik];
  Scope *s = &f->c->scopes[si];
  if (selfless || s->def_node < 0 || !s->is_cmethod || s->class_id < 0) return -1;
  int t = cf_entry(f, -(v + 2), "#cself");
  if (cf_open_self(f, s->class_id)) { cf_all(f, t); return t; }
  cf_add_set(f, t, cf_classvals_of(f, f->desc[s->class_id]));
  if (f->mod[s->class_id]) cf_add_set(f, t, cf_classval(f, s->class_id));
  return t;
}
/* the ivar slots node v's scope reads `name` from, into out (at most max) */
static int cf_ivar_els(CF *f, int v, const char *name, int *out, int max) {
  Compiler *c = f->c;
  int si = cf_scope_of(f, v), n = 0;
  int k = cf_inst_class(f, si);
  if (k >= 0 && !f->mod[k]) { out[n++] = cf_entry(f, f->fam[k], name); return n; }
  if (k >= 0) {
    /* a module's method runs in its includers */
    for (int i = 0; i < c->nclasses && n < max - 1; i++) {
      if (f->mod[i]) continue;
      int inc = 0;
      for (int m = 0; m < c->classes[i].nincluded_mods && !inc; m++)
        if (c->classes[i].included_mods[m] == k) inc = 1;
      if (inc) out[n++] = cf_entry(f, f->fam[i], name);
    }
    out[n++] = cf_entry(f, CF_K_MAIN, name);
    return n;
  }
  Scope *s = &c->scopes[si];
  int ck = s->def_node >= 0 && s->is_cmethod ? s->class_id
         : v >= 0 && v < f->nnodes && c->node_cbody ? c->node_cbody[v] : -1;
  out[n++] = cf_entry(f, ck >= 0 ? -(ck + 2) : CF_K_MAIN, name);
  return n;
}
/* `X.name` or `X.name = v` through a `class << self` accessor of class k:
   k's class-level ivar, the slot its class body and its class methods name
   `@name` (an over-approximation where the accessor's storage is its own) */
static int cf_sg_access(CF *f, int v, int k, const char *nm, const int *argv, int argc) {
  ClassInfo *ci = &f->c->classes[k];
  const char *ivn = NULL;
  if (argc == 0 && comp_is_sg_reader(ci, nm)) {
    ivn = ivar_name_of(nm);
    if (v >= 0) cf_flow(f, cf_entry(f, -(k + 2), ivn), v);
    return 1;
  }
  const char *base = setter_base(nm);
  if (base) {
    if (!comp_is_sg_writer(ci, base)) return 0;
    const char *wivn = ivar_name_of(base);
    int e = cf_entry(f, -(k + 2), wivn);
    for (int a = 0; a < argc; a++) { cf_flow(f, argv[a], e); if (v >= 0) cf_flow(f, argv[a], v); }
    return 1;
  }
  return 0;
}
/* the last segment of a constant path's name */
static const char *cf_const_key(const char *name) {
  if (!name) return NULL;
  const char *p = strrchr(name, ':');
  return p ? p + 1 : name;
}

/* ---- the classes ---- */

static int cf_is_class_const(CF *f, int n) {
  if (n < 0) return -1;
  NodeKind k = nt_kind(f->nt, n);
  if (!nt_is_const_ref_kind(k)) return -1;
  return const_node_class_index(f->c, n);
}
/* the methods named `name`, memoized: the class structure does not move
   during the pass */
static CFByName *cf_byname_slot(CF *f, const char *name) {
  CFShared *sh = f->sh;
  if (sh->bn_n * 2 >= sh->bn_cap) {
    int ncap = sh->bn_cap ? sh->bn_cap * 2 : 512;
    CFByName **nv = sp_xcalloc((size_t)ncap, sizeof *nv);
    for (int k = 0; k < sh->bn_cap; k++) {
      if (!sh->bn[k]) continue;
      unsigned j = sp_strhash(sh->bn[k]->name) & (unsigned)(ncap - 1);
      while (nv[j]) j = (j + 1) & (unsigned)(ncap - 1);
      nv[j] = sh->bn[k];
    }
    free(sh->bn); sh->bn = nv; sh->bn_cap = ncap;
  }
  unsigned j = sp_strhash(name) & (unsigned)(sh->bn_cap - 1);
  while (sh->bn[j]) {
    if (sp_streq(sh->bn[j]->name, name)) return sh->bn[j];
    j = (j + 1) & (unsigned)(sh->bn_cap - 1);
  }
  CFByName *e = sh->bn[j] = sp_xcalloc(1, sizeof *e);
  e->name = sp_xstrdup(name);
  unsigned nf = 0;
  if (cf_opaque_name(name)) nf |= CF_NF_OPAQUE;
  if (cf_scalar_answer(name)) nf |= CF_NF_SCALAR;
  if (cf_element_answer(name)) nf |= CF_NF_ELEM;
  if (cf_builtin_operator(name)) nf |= CF_NF_BOP;
  if (cf_selfless_fn(name)) nf |= CF_NF_SELFLESS;
  if (cf_drops_block_value(name)) nf |= CF_NF_DROPS_BLK;
  if (cf_kernel_conversion(name)) nf |= CF_NF_KCONV;
  if (setter_base(name) != NULL) nf |= CF_NF_SETTER;
  if (is_time_answer_name(name)) nf |= CF_NF_TIME;
  e->nflags = (unsigned short)nf;
  sh->bn_n++;
  return e;
}
static CFByName *cf_byname(CF *f, const char *name) {
  CFByName *e = cf_byname_slot(f, name);
  if (e->built) return e;
  Compiler *c = f->c;
  CFShared *sh = f->sh;
  e->built = 1;
  int elab_ver = elab_method_versions(c, name) > 0;
  e->versioned = (unsigned char)(ct_version_named(c, name) || sp_strset_has(&sh->ver_names, name) != 0);
  int cap = 8, ccap = 4, rcap = 4, wcap = 4, scap = 0, icap = 4, mcap = 4;
  e->mi = sp_xmalloc(sizeof(int) * (size_t)cap); e->cmi = sp_xmalloc(sizeof(int) * (size_t)ccap);
  e->cm_rep = sp_xmalloc(sizeof(int) * (size_t)ccap);
  e->rd = sp_xmalloc(sizeof(int) * (size_t)rcap); e->wr = sp_xmalloc(sizeof(int) * (size_t)wcap);
  e->inst_mi = sp_xmalloc(sizeof(int) * (size_t)icap); e->inst_rep = sp_xmalloc(sizeof(int) * (size_t)icap);
  e->mod_mi = sp_xmalloc(sizeof(int) * (size_t)mcap); e->mod_rep = sp_xmalloc(sizeof(int) * (size_t)mcap);
  size_t ncl = (size_t)(c->nclasses > 0 ? c->nclasses : 1);
  e->k_flags = sp_xcalloc(ncl, 1);
  if (!e->versioned) {
    e->k_mi = sp_xmalloc(sizeof(int) * ncl);
    if (!elab_ver) e->k_cm = sp_xmalloc(sizeof(int) * ncl);
  }
  const char *base = NULL;
  int is_w = (base = setter_base(name)) != NULL;
  int is_aref = is_aref_name(name);
  /* (per class, whether its chain may answer the name as a method, 1, or a class method, 2: comp_chain_classes,
     every class where it cannot tell. A class that may not is not asked, as each name asked both of every class
     of the program, the names times the classes) */
  unsigned char *may = sp_xcalloc(ncl, 1);
  for (int side = 0; side < 2; side++) {
    int nm = 0, *ms = NULL;
    if (comp_chain_classes(c, name, side, &ms, &nm)) for (int i = 0; i < nm; i++) may[ms[i]] |= (unsigned char)(1 << side);
    else for (int k = 0; k < c->nclasses; k++) may[k] |= (unsigned char)(1 << side);
    free(ms);
  }
  for (int k = 0; k < c->nclasses; k++) {
    int mdc = -1, rdc = -1;
    int mi = (may[k] & 1) ? comp_method_in_chain(c, k, name, &mdc) : -1;
    int has_rd = comp_reader_in_chain(c, k, name, &rdc);
    if (mi >= 0 || has_rd) e->k_flags[k] |= 1;
    int rd_wins = has_rd;
    if (has_rd && mi >= 0) {
      for (int ck = k; ck >= 0; ck = c->classes[ck].parent) {
        if (ck == mdc) { rd_wins = 0; break; }
        if (ck == rdc) { rd_wins = 1; break; }
      }
    }
    if (e->k_mi) {
      if (rd_wins) e->k_mi[k] = -2;
      else if (mi >= 0 && elab_ver && c->classes[k].core_slot >= 0 && c->classes[k].enclosing_class < 0)
        e->k_mi[k] = -3; /* ct_builtin_reopen_undefined_at depends on call site v */
      else e->k_mi[k] = mi;
    }
    if (mi >= 0) {
      int seen = 0;
      for (int i = 0; i < e->n; i++) if (e->mi[i] == mi) { seen = 1; break; }
      if (!seen) {
        SP_VEC_ENSURE(e->mi, cap, e->n + 1, 8);
        e->mi[e->n++] = mi;
      }
      if (!f->mod[k] && !rd_wins) {
        int iseen = 0;
        for (int i = 0; i < e->ninst; i++) if (e->inst_mi[i] == mi) { iseen = 1; break; }
        if (!iseen) {
          if (e->ninst >= icap) {
            icap *= 2;
            e->inst_mi = sp_xrealloc(e->inst_mi, sizeof(int) * (size_t)icap);
            e->inst_rep = sp_xrealloc(e->inst_rep, sizeof(int) * (size_t)icap);
          }
          e->inst_mi[e->ninst] = mi;
          e->inst_rep[e->ninst] = k;
          e->ninst++;
        }
      }
    }
    int cm = (may[k] & 2) ? comp_cmethod_in_chain(c, k, name, NULL) : -1;
    if (e->k_cm) e->k_cm[k] = cm;
    if (cm >= 0) {
      e->k_flags[k] |= 2;
      int seen = -1;
      for (int i = 0; i < e->ncm; i++) if (e->cmi[i] == cm) { seen = i; break; }
      if (seen < 0) {
        if (e->ncm >= ccap) {
          ccap *= 2;
          e->cmi = sp_xrealloc(e->cmi, sizeof(int) * (size_t)ccap);
          e->cm_rep = sp_xrealloc(e->cm_rep, sizeof(int) * (size_t)ccap);
        }
        e->cmi[e->ncm] = cm;
        e->cm_rep[e->ncm] = k;
        e->ncm++;
      } else if (is_aref && comp_class_builds_by_aref(c, e->cm_rep[seen]) && !comp_class_builds_by_aref(c, k)) {
        e->cm_rep[seen] = k;
      }
    } else if (f->mod[k] && mi >= 0 && !rd_wins) {
      int mseen = 0;
      for (int i = 0; i < e->nmod; i++) if (e->mod_mi[i] == mi) { mseen = 1; break; }
      if (!mseen) {
        if (e->nmod >= mcap) {
          mcap *= 2;
          e->mod_mi = sp_xrealloc(e->mod_mi, sizeof(int) * (size_t)mcap);
          e->mod_rep = sp_xrealloc(e->mod_rep, sizeof(int) * (size_t)mcap);
        }
        e->mod_mi[e->nmod] = mi;
        e->mod_rep[e->nmod] = k;
        e->nmod++;
      }
    }
    if (has_rd) {
      SP_VEC_ENSURE(e->rd, rcap, e->nrd + 1, 4);
      e->rd[e->nrd++] = k;
    }
    int has_wr = is_w && comp_writer_in_chain(c, k, base, NULL);
    if (has_wr) {
      e->k_flags[k] |= 4;
      SP_VEC_ENSURE(e->wr, wcap, e->nwr + 1, 4);
      e->wr[e->nwr++] = k;
    }
    if (comp_is_sg_reader(&c->classes[k], name) || (is_w && comp_is_sg_writer(&c->classes[k], base))) {
      e->k_flags[k] |= 8;
      SP_VEC_ENSURE(e->sg, scap, e->nsg + 1, 4);
      e->sg[e->nsg++] = k;
    }
    if (!f->mod[k]) {
      int own = (mi >= 0) || has_rd || has_wr;
      if (!own) e->any_inst_fall = 1;
      const ClassInfo *ci = &c->classes[k];
      if ((ci->is_struct || ci->is_data) && ci->nreaders > 0) {
        if (own) e->any_data_over = 1;
        else e->any_data_fall = 1;
      }
      if (f->each_mi && f->each_mi[k] >= 0) {
        if (own) e->any_each_over = 1;
        else e->any_each_fall = 1;
      }
    }
  }
  free(may);
  int tl = comp_method_index(c, name);
  int mm_main = comp_main_method(c, name);
  e->has_tl = (unsigned char)(tl >= 0 || mm_main >= 0);
  if (e->has_tl) {
    int ob = comp_core_class(c, CORE_OBJECT);
    if (ob >= 0 && ob < c->nclasses) e->k_flags[ob] |= 1;
  }
  if (tl >= 0) {
    int seen = 0;
    for (int i = 0; i < e->n; i++) if (e->mi[i] == tl) { seen = 1; break; }
    if (!seen) {
      SP_VEC_ENSURE(e->mi, cap, e->n + 1, 8);
      e->mi[e->n++] = tl;
    }
  }
  /* (kept, not asked per call: a call of a name many classes define read the class of each) */
  int rocap = 0;
  for (int i = 0; i < e->n; i++) {
    int k = c->scopes[e->mi[i]].class_id;
    if (k < 0 || k >= c->nclasses) { e->ro_top = 1; continue; }
    if (!is_builtin_reopen_name(c->classes[k].name) && !comp_class_is_module(c, &c->classes[k])) continue;
    SP_VEC_ENSURE(e->ro_k, rocap, e->nro + 1, 4);
    e->ro_k[e->nro++] = k;
  }
  return e;
}
static inline int cf_v_pinned(const Compiler *c, int v) {
  return v >= 0 && c->ver_pin_bits && v < c->ver_pin_bits_cap &&
         (c->ver_pin_bits[v >> 3] & (1u << (v & 7)));
}
static inline int cf_fast_nonver(CF *f, int v, int versioned, int has_tl, int v_pinned) {
  return !versioned && !v_pinned &&
         !nt_send_marks(f->nt, v, NT_CF_SEND_BLIND | NT_CF_VIS_ENFORCE) &&
         !(nt_any_builtin_call(f->nt) && v >= 0 && cplan_marked_builtin(f->c, v)) &&
         !(has_tl && v >= 0 && nt_int(f->nt, v, "main_split", 0) == MSPLIT_MAIN);
}
static void cf_open_build(CF *f, CFByName *e) {
  Compiler *c = f->c;
  CFShared *sh = f->sh;
  e->open_built = 1;
  e->open_ver = (unsigned char)(ct_version_named(c, e->name) || sp_strset_has(&sh->ver_names, e->name) != 0);
  if (e->open_ver || !sh->nopen) return;
  int elab_ver = elab_method_versions(c, e->name) > 0;
  /* Route through call_target rather than comp_method_index to satisfy route_audit. */
  int has_tl = e->built ? e->has_tl
                        : (call_target(c, -1, -1, e->name, CT_TOP, NULL) >= 0 || comp_main_method(c, e->name) >= 0);
  e->open_has_tl = (unsigned char)has_tl;
  int ob_ci = has_tl ? comp_core_class(c, CORE_OBJECT) : -1;
  int cap = 0;
  for (int i = 0; i < sh->nopen; i++) {
    int k = sh->open[i];
    int resolved = e->k_mi ? (e->k_mi[k] >= 0 ? e->k_mi[k] : -1)
                           : call_target(c, -1, k, e->name, 0, NULL);
    int needs_ct = (k == ob_ci) ||
                   (e->k_mi && e->k_mi[k] == -3) ||
                   (resolved >= 0 && elab_ver && c->classes[k].core_slot >= 0 && c->classes[k].enclosing_class < 0);
    if (resolved < 0 && !needs_ct) continue;
    if (e->nopen_cls >= cap) {
      cap = cap ? cap * 2 : 4;
      e->open_cls = sp_xrealloc(e->open_cls, sizeof(int) * (size_t)cap);
      e->open_mi = sp_xrealloc(e->open_mi, sizeof(int) * (size_t)cap);
    }
    e->open_cls[e->nopen_cls] = k;
    e->open_mi[e->nopen_cls] = needs_ct ? -3 : resolved;
    e->nopen_cls++;
  }
}
static CFByName *cf_byname_for_known_slot(CF *f, CFByName *e, int nnew) {
  if (e->built) return e;
  e->hits += nnew;
  if (e->hits >= 4) return cf_byname(f, e->name);
  return NULL;
}

/* A super in an instance method, or a class method, of class k reaches the methods of its name on k's chain: its classes into ch (cap
   long), their count; 0 where the super keeps every method of the name: a class the tables do not chain (a module, an
   object's singleton class, an anonymous class on the way), or a chain longer than cap */
static int cf_super_chain(CF *f, int k, int *ch, int cap) {
  Compiler *c = f->c;
  if (k < 0 || k >= c->nclasses || f->mod[k] || c->classes[k].is_singleton_of) return 0;
  int n = 0;
  for (int a = k; a >= 0 && a < c->nclasses; a = c->classes[a].parent) {
    if (n == cap || comp_class_anonymous(c, a)) return 0;
    ch[n++] = a;
  }
  return n;
}
/* ...may that super reach method t: one of a class on the chain (ch, n long), or of what the tables may hold off it
   (a module's own, a builtin class's reopening, a top-level def) */
static int cf_super_reaches(CF *f, int t, const int *ch, int n) {
  Compiler *c = f->c;
  int k = c->scopes[t].class_id;
  if (k < 0 || k >= c->nclasses || c->classes[k].is_builtin_const || f->mod[k]) return 1;
  for (int i = 0; i < n; i++) if (ch[i] == k) return 1;
  return 0;
}
/* The hidden copies a super of method s reaches (comp_super_shadow): the one behind s, and past a copy that a cell
   guards, the one a call reaches while it is unset (Scope.guard_behind). Into out, their count. */
static int cf_super_behind(Compiler *c, const Scope *s, int *out) {
  int n = 0;
  if (!comp_super_shadow(c, s)) return 0;
  for (int t = cplan_super_target(c, -1, s, NULL); t >= 0 && n < CF_SUPER_BEHIND; ) {
    out[n++] = t;
    t = c->scopes[t].mixin_guarded ? c->scopes[t].guard_behind : -1;
  }
  return n;
}
static int cf_is_dyn(CF *f, const char *name) {
  if (f->dyn_all || f->ndsend) return 1;
  return anh_has(&f->dyn_names, name);
}
static int cf_opaque_name(const char *nm);
/* a method a send of a computed name may call, which no other way of the
   analysis reaches by name: it waits for such a send's receivers */
static int cf_dyn_by_send(CF *f, const char *name) {
  if (f->dyn_all || !f->ndsend || cf_opaque_name(name)) return 0;
  return !anh_has(&f->dyn_names, name);
}
static void cf_dyn_add(CF *f, const char *name) {
  if (!name) return;
  SP_VEC_ENSURE(f->dyn, f->cdyn, f->ndyn + 1, 16);
  f->dyn[f->ndyn++] = name;
  if (!anh_has(&f->dyn_names, name)) anh_add(&f->dyn_names, name);
}

/* a method name whose call the analysis cannot follow: its value, and
   where its arguments go, are unknown */
static int cf_opaque_name(const char *nm) {
  static const char *const names[] = {
    "send", "__send__", "public_send", "method", "public_method", "instance_method",
    "singleton_method", "define_method", "define_singleton_method", "instance_variable_get",
    "instance_variable_set", "instance_variables", "instance_exec", "instance_eval", "class_eval",
    "class_exec", "module_eval", "module_exec", "const_get", "const_set", "eval", "binding",
    "catch", "throw", "method_missing", "remove_instance_variable", "singleton_class", "extend",
    "local_variable_get", "local_variable_set", "receiver", "owner", "unbind", "bind", "bind_call",
    "__method__", "caller", "caller_locations", "ObjectSpace", "superclass", "subclasses", "ancestors",
    "included_modules", "instance_methods", "public_instance_methods", "const_source_location",
    /* a C extension's call into its C, which answers whatever VALUE it returns (a stored object handed back) */
    "__cext_invoke", "__cext_constant_value", "__cext_box", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* the runtime module whose protocol a method of the name is; NULL for one
   any builtin may call (to_s, ==, each, ...) */
static const char *cf_protocol_gate(const char *nm) {
  if (sp_streq(nm, "marshal_dump") || sp_streq(nm, "marshal_load") || sp_streq(nm, "_dump") || sp_streq(nm, "_load")) return "Marshal";
  if (sp_streq(nm, "encode_with") || sp_streq(nm, "init_with")) return "Psych";
  if (sp_streq(nm, "pretty_print")) return "PP";
  if (sp_streq(nm, "to_json") || sp_streq(nm, "as_json")) return "JSON";
  return NULL;
}
static int cf_owner_def(CF *f, int v, int lambda_stop, int *lambda);
/* The protocol methods of a runtime module (Marshal's marshal_load, Psych's
   init_with, PP's pretty_print, JSON's to_json) run only when that module
   runs: a program that names the module nowhere but inside those methods
   (Date's _load calls Marshal.load), and calls none of them itself, never
   runs them. Such a method is dead: its parameters bind nothing, and its
   body's values are no value (the Marshal.load inside it answered every
   class, which reached every Date through its marshal_load). */
static void cf_mark_dead_protocols(CF *f) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  static const char *const gates[] = { "Marshal", "Psych", "PP", "JSON", NULL };
  for (int g = 0; gates[g]; g++) {
    int used = 0;
    /* (a call of one from another of the same module's, _load's
       `marshal_load`, runs only when that one runs) */
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      const char *cn = nt_str(nt, id, "name");
      if (!cn || !cf_protocol_gate(cn) || !sp_streq(cf_protocol_gate(cn), gates[g])) continue;
      int mi = cf_owner_def(f, id, 0, NULL);
      const char *mn = mi >= 0 ? c->scopes[mi].name : NULL;
      if (mn && cf_protocol_gate(mn) && sp_streq(cf_protocol_gate(mn), gates[g])) continue;
      used = 1; break;
    }
    static const NodeKind ck[] = { NK_ConstantReadNode, NK_ConstantPathNode };
    for (int q = 0; q < 2 && !used; q++)
      NT_FOREACH_KIND(nt, ck[q], id) {
        const char *cn = key_name(c, id);
        if (!cn || !(sp_streq(cn, gates[g]) || (sp_streq(gates[g], "Psych") && sp_streq(cn, "YAML")))) continue;
        int mi = cf_owner_def(f, id, 0, NULL);
        const char *mn = mi >= 0 ? c->scopes[mi].name : NULL;
        if (!mn || !cf_protocol_gate(mn) || !sp_streq(cf_protocol_gate(mn), gates[g])) { used = 1; break; }
      }
    if (used) continue;
    for (int mi = 1; mi < c->nscopes; mi++) {
      Scope *sc = &c->scopes[mi];
      if (sc->name && sc->def_node >= 0 && cf_protocol_gate(sc->name) && sp_streq(cf_protocol_gate(sc->name), gates[g])) f->dead[mi] = 1;
    }
  }
}
/* an operator every builtin answers with a value of its own kind (a
   number, a bool, a new container), or with the receiver (`<<`); not `[]`,
   `[]=` or `===` (a Proc's runs it) */
static int cf_builtin_operator(const char *nm) {
  static const char *const names[] = { "+", "-", "*", "/", "%", "**", "&", "|", "^", "<<", ">>", "<=>", "==", "!=",
    "<", "<=", ">", ">=", "-@", "+@", "~", "!", "=~", "!~", NULL };
  for (int i = 0; nm && names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* Kernel's conversion functions, named like the class they answer */
static int cf_kernel_conversion(const char *nm) {
  static const char *const names[] = { "Integer", "Float", "String", "Rational", "Complex", "Array", "Hash", NULL };
  for (int i = 0; nm && names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* Is node v an argument a class test reads only as a class: `x.is_a?(v)`,
   kind_of?, instance_of?, `v === x`, `v == x`, `x == v`, a `when v`, a
   `rescue v`? */
static int cf_class_test_arg(CF *f, int v) {
  const NodeTable *nt = f->nt;
  int p = f->par[v];
  if (p >= 0 && nt_kind(nt, p) == NK_ArgumentsNode) p = f->par[p];
  if (p < 0) return 0;
  NodeKind pk = nt_kind(nt, p);
  if (pk == NK_RescueNode || pk == NK_WhenNode) return 1;
  if (pk != NK_CallNode) return 0;
  const char *cn = nt_str(nt, p, "name");
  if (!cn) return 0;
  if (is_kind_query(cn)) return nt_ref(nt, p, "receiver") != v;
  return sp_streq(cn, "===") || sp_streq(cn, "==") || sp_streq(cn, "!=") || sp_streq(cn, "equal?");
}
/* a constant whose methods hand out values from anywhere */
static int cf_poison_const(const char *nm) {
  static const char *const names[] = { "Marshal", "ObjectSpace", "Fiber", "Thread", "Ractor", "Binding",
    "TracePoint", "YAML", "Psych", "Kernel", "BasicObject", "Module", "Class", "Method", "UnboundMethod",
    "RubyVM", "ThreadGroup", "DRb", "PP", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* a method the runtime calls back with arguments of its own: the implicit
   conversions, the equality and ordering a container or a sort asks,
   coerce and the operators it hands on, each and call, the IO protocol
   an object standing in for a stream answers, Marshal's and Psych's, the
   hooks a class definition fires, and what a pattern asks. A method named
   like a builtin's (`fetch`, `find`, `map`, `delete`, `[]`) is not one:
   its calls are the program's own, bound where they stand (a call on a
   receiver that may be anything binds every method of the name,
   cf_call_any), and the prelude's Enumerable and Comparable call `each`
   and `<=>` of their includers, which stay here. Naming those here made a
   Hash-like class's parameters every class (#8837: 148 methods of the
   blog, []/[]= first). */
static int cf_protocol_name(const char *nm) {
  static const char *const names[] = {
    "to_s", "inspect", "==", "!=", "eql?", "equal?", "hash", "<=>", "===", "=~", "!~", "<", "<=", ">", ">=",
    "+", "-", "*", "/", "%", "**", "&", "|", "^", "<<", ">>", "!", "~", "+@", "-@",
    "each", "each_pair", "call", "to_proc", "to_ary", "to_a", "to_h", "to_hash", "to_str", "to_int",
    "to_i", "to_f", "to_r", "to_c", "to_sym", "to_path", "to_io", "to_json", "as_json", "coerce",
    "succ", "pred", "dup", "clone", "initialize_copy", "initialize_dup", "initialize_clone",
    "method_missing", "respond_to?", "respond_to_missing?", "exception", "message", "backtrace",
    "set_backtrace", "cause", "full_message", "detailed_message", "marshal_dump", "marshal_load",
    "_dump", "_load", "encode_with", "init_with", "pretty_print", "inherited", "included", "extended",
    "prepended", "method_added", "singleton_method_added", "const_missing", "write", "print", "puts",
    "read", "getc", "gets", "readpartial", "sysread", "syswrite", "close", "flush", "sync", "fileno",
    "tty?", "isatty", "binmode", "external_encoding", "set_encoding", "path",
    "between?", "clamp", "step", "divmod", "fdiv", "arity", "curry", "parameters", "lambda?", "yield",
    "dig", "deconstruct", "deconstruct_keys", "next", "peek", "rewind", "default", "default_proc",
    "then", "yield_self", "tap", "display", "define_method", "attr_accessor", "attr_reader", "attr_writer",
    "new", "allocate", "superclass", "ancestors", "name", "instance_methods", "const_get", "exit", "at_exit", "trap", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}

int an_protocol_method_name(const char *nm) { return cf_protocol_name(nm); }

/* the statements' value: the last one, -1 for none */
static int cf_tail(CF *f, int st) {
  if (st < 0) return -1;
  if (nt_kind(f->nt, st) != NK_StatementsNode) return st;
  int n = 0; const int *b = nt_arr(f->nt, st, "body", &n);
  return n > 0 ? b[n - 1] : -1;
}

/* a block's or a lambda's parameter names, into out; -1 for a splat, a
   keyword or a rest among them (the positions past it are unknown) */
static int cf_block_params(CF *f, int blk, const char **out, int max, int *plain, const char **rest) {
  const NodeTable *nt = f->nt;
  int n = 0;
  *plain = 1;
  if (rest) *rest = NULL;
  int bp = nt_ref(nt, blk, "parameters");
  if (bp < 0) return 0;
  int pn = nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : bp;
  if (nt_kind(nt, bp) == NK_NumberedParametersNode) {
    for (int i = 0; i < max; i++) {
      const char *nm = block_param_name(f->c, blk, i);
      if (!nm) break;
      out[n++] = nm;
    }
    return n;
  }
  if (pn < 0 || nt_kind(nt, pn) != NK_ParametersNode) return 0;
  int rn = 0; const int *rq = nt_arr(nt, pn, "requireds", &rn);
  for (int i = 0; i < rn && n < max; i++) {
    const char *nm = nt_kind(nt, rq[i]) == NK_RequiredParameterNode ? nt_str(nt, rq[i], "name") : NULL;
    if (!nm && nt_kind(nt, rq[i]) != NK_MultiTargetNode) { *plain = 0; continue; }
    out[n++] = nm;   /* NULL: a destructuring `|(a, b)|`, bound by cf_bind_destructured */
  }
  int on = 0; const int *op = nt_arr(nt, pn, "optionals", &on);
  for (int i = 0; i < on && n < max; i++) { out[n++] = nt_str(nt, op[i], "name"); }
  int pon = 0; nt_arr(nt, pn, "posts", &pon);
  int kn = 0; nt_arr(nt, pn, "keywords", &kn);
  if (pon > 0 || kn > 0 || nt_ref(nt, pn, "keyword_rest") >= 0) *plain = 0;
  /* `|a, *more|`: the rest takes the yield arguments past the named ones,
     as an Array (cf_bind_block); an anonymous `*` takes nothing anyone
     reads. A rest among them made the block opaque, and one synthesized
     `each { |*args| }` of the prelude's held every class in its args and
     passed them on to 1,374 receivers of the blog (#8837). */
  int rp = nt_ref(nt, pn, "rest");
  if (rp >= 0) {
    const char *rnm = nt_kind(nt, rp) == NK_RestParameterNode ? nt_str(nt, rp, "name") : NULL;
    if (rnm && rest) *rest = rnm;
    else if (nt_kind(nt, rp) != NK_RestParameterNode && nt_kind(nt, rp) != NK_ImplicitRestNode) *plain = 0;
  }
  return n;
}
/* does a block of blk's parameters spread one yielded Array over them
   (`|a, b|`, `|a, *r|`, `|a, |`, `_2`), as CRuby does? Then each parameter may
   also take an element of the one value handed to it. */
static int cf_block_autosplats(CF *f, int blk) {
  const NodeTable *nt = f->nt;
  int bp = nt_ref(nt, blk, "parameters");
  /* `{ _2.m }` takes two numbered parameters: the same spread */
  if (bp >= 0 && nt_kind(nt, bp) == NK_NumberedParametersNode) return block_param_name(f->c, blk, 1) != NULL;
  if (bp < 0 || nt_kind(nt, bp) != NK_BlockParametersNode) return 0;
  int pn = nt_ref(nt, bp, "parameters");
  if (pn < 0 || nt_kind(nt, pn) != NK_ParametersNode) return 0;
  int rn = 0, on = 0, pon = 0;
  nt_arr(nt, pn, "requireds", &rn); nt_arr(nt, pn, "optionals", &on); nt_arr(nt, pn, "posts", &pon);
  int rp = nt_ref(nt, pn, "rest");
  if (rp >= 0 && nt_kind(nt, rp) == NK_ImplicitRestNode) return 1;
  return rn + on + pon + (rp >= 0) >= 2;
}
/* Does block blk take one plain parameter, which an iterator's one value
   is bound to as it is: `|x|`, `|x = 1|`, `{ _1 }`? Not a rest (`|*x|`
   wraps the value in a new Array), a keyword, a `&b` or a destructuring. */
static int cf_block_one_plain_param(CF *f, int blk) {
  const NodeTable *nt = f->nt;
  int bp = nt_ref(nt, blk, "parameters");
  if (bp < 0) return 0;
  if (nt_kind(nt, bp) == NK_NumberedParametersNode)
    return block_param_name(f->c, blk, 0) != NULL && block_param_name(f->c, blk, 1) == NULL;
  if (nt_kind(nt, bp) != NK_BlockParametersNode) return 0;
  int pn = nt_ref(nt, bp, "parameters");
  if (pn < 0 || nt_kind(nt, pn) != NK_ParametersNode) return 0;
  int rn = 0, on = 0, pon = 0, kn = 0;
  const int *rq = nt_arr(nt, pn, "requireds", &rn);
  const int *op = nt_arr(nt, pn, "optionals", &on);
  nt_arr(nt, pn, "posts", &pon); nt_arr(nt, pn, "keywords", &kn);
  if (rn + on != 1 || pon || kn || nt_ref(nt, pn, "rest") >= 0 || nt_ref(nt, pn, "keyword_rest") >= 0 ||
      nt_ref(nt, pn, "block") >= 0)
    return 0;
  NodeKind k = nt_kind(nt, rn ? rq[0] : op[0]);
  return k == NK_RequiredParameterNode || k == NK_OptionalParameterNode;
}
/* every name a block, a lambda or a def declares as a parameter, into out */
static int cf_all_param_names(CF *f, int params_owner, const char **out, int max, int *npos) {
  if (npos) *npos = 0;
  const NodeTable *nt = f->nt;
  int bp = nt_ref(nt, params_owner, "parameters");
  if (bp < 0) return 0;
  if (nt_kind(nt, bp) == NK_NumberedParametersNode) {
    int n = 0;
    for (int i = 0; i < max; i++) {
      const char *nm = block_param_name(f->c, params_owner, i);
      if (!nm) break;
      out[n++] = nm;
    }
    if (npos) *npos = n;
    return n;
  }
  int pn = nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : bp;
  if (pn < 0) return 0;
  static const char *const lists[] = { "requireds", "optionals", "posts", "keywords", NULL };
  int n = 0;
  for (int l = 0; lists[l]; l++) {
    if (npos && sp_streq(lists[l], "keywords")) *npos = n;
    int ln = 0; const int *ps = nt_arr(nt, pn, lists[l], &ln);
    for (int i = 0; i < ln && n < max; i++) {
      const char *nm = nt_str(nt, ps[i], "name");
      if (nm) out[n++] = nm;
    }
  }
  static const char *const refs[] = { "rest", "keyword_rest", "block", NULL };
  for (int r = 0; refs[r]; r++) {
    int p = nt_ref(nt, pn, refs[r]);
    const char *nm = p >= 0 ? nt_str(nt, p, "name") : NULL;
    if (nm && n < max) out[n++] = nm;
  }
  return n;
}
/* the names a destructuring parameter `|(a, (b, *c)), d|` of a block or a
   lambda binds, each with the position of the required parameter it is
   part of (pos, -1 for a post's) and whether it takes the rest as an
   Array (splat) */
static int cf_destructured_collect(CF *f, int t, int pos, int splat, const char **names, int *poss,
                                   unsigned char *splats, int n, int max) {
  const NodeTable *nt = f->nt;
  if (t < 0 || n >= max) return n;
  NodeKind k = nt_kind(nt, t);
  if (k == NK_MultiTargetNode) {
    static const char *const parts[] = { "lefts", "rights" };
    for (int a = 0; a < 2; a++) {
      int ln = 0; const int *ps = nt_arr(nt, t, parts[a], &ln);
      for (int i = 0; i < ln; i++) n = cf_destructured_collect(f, ps[i], pos, 0, names, poss, splats, n, max);
    }
    int r = nt_ref(nt, t, "rest");
    if (r >= 0 && nt_kind(nt, r) == NK_SplatNode)
      n = cf_destructured_collect(f, nt_ref(nt, r, "expression"), pos, 1, names, poss, splats, n, max);
    return n;
  }
  if (k == NK_LocalVariableTargetNode && nt_str(nt, t, "name")) {
    names[n] = nt_str(nt, t, "name"); poss[n] = pos; splats[n] = (unsigned char)splat; n++;
  }
  return n;
}
static int cf_destructured_params(CF *f, int blk, const char **names, int *poss, unsigned char *splats, int max) {
  const NodeTable *nt = f->nt;
  int bp = nt_ref(nt, blk, "parameters");
  if (bp < 0 || nt_kind(nt, bp) == NK_NumberedParametersNode) return 0;
  int pn = nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : bp;
  if (pn < 0 || nt_kind(nt, pn) != NK_ParametersNode) return 0;
  int n = 0;
  int rn = 0; const int *rq = nt_arr(nt, pn, "requireds", &rn);
  for (int i = 0; i < rn; i++)
    if (nt_kind(nt, rq[i]) == NK_MultiTargetNode) n = cf_destructured_collect(f, rq[i], i, 0, names, poss, splats, n, max);
  int pon = 0; const int *po = nt_arr(nt, pn, "posts", &pon);
  for (int i = 0; i < pon; i++)
    if (nt_kind(nt, po[i]) == NK_MultiTargetNode) n = cf_destructured_collect(f, po[i], -1, 0, names, poss, splats, n, max);
  return n;
}
/* is target node v a name a block's or a lambda's destructuring parameter
   binds (cf_destructured_params)? The rules that bind the block's
   parameters give it its classes. */
static int cf_destructured_block_param(CF *f, int v) {
  const NodeTable *nt = f->nt;
  if (!f->par) return 0;
  int p = f->par[v], seen = 0;
  while (p >= 0 && (nt_kind(nt, p) == NK_MultiTargetNode || nt_kind(nt, p) == NK_SplatNode)) { seen = 1; p = f->par[p]; }
  if (!seen || p < 0 || nt_kind(nt, p) != NK_ParametersNode) return 0;
  p = f->par[p];
  if (p >= 0 && nt_kind(nt, p) == NK_BlockParametersNode) p = f->par[p];
  return p >= 0 && (nt_is_block_kind(nt_kind(nt, p)));
}
/* name q, a destructuring parameter's, bound from pe, what the parameter
   takes as a whole: an element of it, the value itself (a non-Array is
   taken whole, with nil for the others), what a to_ary of the program's
   answers; the rest takes an Array of them */
static void cf_bind_destructured(CF *f, int blk, const char *q, int pe, int splat) {
  int body = nt_ref(f->nt, blk, "body");
  int lq = cf_lv(f, body >= 0 ? body : blk, q);
  if (lq < 0) return;
  if (splat || pe < 0) { cf_all(f, lq); return; }
  cf_flow(f, pe, lq);
  cf_load(f, pe, lq);
  CFByName *b = cf_byname(f, "to_ary");
  for (int i = 0; i < b->n; i++) if (!cf_prelude_scope(f, b->mi[i])) cf_load(f, f->ret_el[b->mi[i]], lq);
}
/* A write the walk follows no flow into (`a.b, c[0] = x, y`): the setter's or
   the program's `[]=`'s parameters and the receiver's contents are any
   builtin. (The class sets stay as they are: the write is not followed.) */
static int cf_param_el(CF *f, int mi, int idx);
static void cf_target_any(CF *f, int t) {
  const NodeTable *nt = f->nt;
  NodeKind k = nt_kind(nt, t);
  const char *nm = nt_str(nt, t, "name");
  char wn[256];
  /* (Prism names a call target by its writer, `b=`) */
  if (k == NK_CallTargetNode && nm && *nm && strlen(nm) + 2 <= sizeof wn) { snprintf(wn, sizeof wn, "%s%s", nm, nm[strlen(nm) - 1] == '=' ? "" : "="); nm = wn; }
  else if (k == NK_IndexTargetNode) nm = "[]=";
  else return;
  CFByName *b = cf_byname(f, nm);
  for (int i = 0; i < b->n; i++)
    for (int p = 0; p < f->c->scopes[b->mi[i]].nparams; p++) cf_add_set(f, cf_param_el(f, b->mi[i], p), cf_bk_any(f));
  if (k == NK_IndexTargetNode) {
    int tmp = cf_entry(f, -(t + 2), "#tg");
    cf_add_set(f, tmp, cf_bk_any(f));
    cf_store(f, nt_ref(nt, t, "receiver"), tmp);
  }
}
/* The write a multiple assignment makes through target t, `r.b` or `r[i]`: the call `r.b = e` or `r[i] = e`,
   where e is what a local in t's place would take of val (cf_masgn_targets), or a value of every class
   for val < 0 (a splat's rest). The call's classes take e as a single assignment's would. */
/* whether a runtime class or module the program reopens defines `nm`
   (the methods cf_call_known's builtin path binds for a builtin receiver) */
static int cf_user_target(CF *f, int v, int mi, const int *argv, int argc, int blk);
/* Visit every reopened runtime class/module in f->open that answers `nm` at
   call `v`. When `bind` is 0, stops at the first matching target and returns 1
   (used by cf_open_answers); when `bind` is 1, binds every matching target via
   cf_user_target (used by cf_call_known). */
static int cf_open_dispatch(CF *f, CFByName *bn, int v, const char *nm,
                            const int *argv, int argc, int blk, int bind) {
  if (!f->nopen || !nm) return 0;
  if (!bn) bn = cf_byname_slot(f, nm);
  if (!bn->open_built) cf_open_build(f, bn);
  Compiler *c = f->c;
  int vp = cf_v_pinned(c, v);
  int hit = 0;
  if (bn->open_ver || vp) {
    for (int i = 0; i < f->nopen; i++) {
      int mi = call_target(c, v, f->open[i], nm, 0, NULL);
      if (mi < 0) continue;
      if (!bind) return 1;
      cf_user_target(f, v, mi, argv, argc, blk);
      hit = 1;
    }
    return hit;
  }
  if (!bn->nopen_cls) return 0;
  int fast = cf_fast_nonver(f, v, 0, bn->open_has_tl, 0);
  for (int i = 0; i < bn->nopen_cls; i++) {
    int mi = fast && bn->open_mi[i] >= 0 ? bn->open_mi[i]
                                         : call_target(c, v, bn->open_cls[i], nm, 0, NULL);
    if (mi < 0) continue;
    if (!bind) return 1;
    cf_user_target(f, v, mi, argv, argc, blk);
    hit = 1;
  }
  return hit;
}
static int cf_open_answers(CF *f, int v, const char *nm) {
  return cf_open_dispatch(f, NULL, v, nm, NULL, 0, -1, 0);
}

static void cf_call_known(CF *f, int v, int pidx, int recv_el, const char *nm, const int *argv, int argc, int blk);
static void cf_call_any_at(CF *f, int v, const char *nm, const int *argv, int argc, int blk, int line);
static void cf_any_fills(CF *f, int v, int recv_el, const char *nm, const int *argv, int argc, int blk);
static void cf_target_write(CF *f, int t, int val) {
  const NodeTable *nt = f->nt;
  int r = nt_ref(nt, t, "receiver");
  const char *nm = nt_str(nt, t, "name");
  char wn[256];
  int argv[33], argc = 0;
  if (r < 0) return;
  if (nt_kind(nt, t) == NK_IndexTargetNode) {
    int an; const int *av = nt_call_args(nt, t, &an);
    for (int i = 0; i < an && argc < 32; i++) argv[argc++] = av[i];
    nm = "[]=";
  }
  else if (nm && *nm && strlen(nm) + 2 <= sizeof wn) { snprintf(wn, sizeof wn, "%s%s", nm, nm[strlen(nm) - 1] == '=' ? "" : "="); nm = wn; }
  else return;
  int e = cf_entry(f, -(t + 2), "#tv");
  if (val < 0) cf_all(f, e);
  else {
    cf_flow(f, val, e);
    cf_load(f, val, e);
    CFByName *b = cf_byname(f, "to_ary");
    for (int j = 0; j < b->n; j++) if (!cf_prelude_scope(f, b->mi[j])) cf_load(f, f->ret_el[b->mi[j]], e);
  }
  argv[argc++] = e;
  int pidx = cf_set_of(f, r);
  if (pidx == CF_ALL) { cf_any_fills(f, t, r, nm, argv, argc, -1); cf_call_any_at(f, t, nm, argv, argc, -1, __LINE__); }
  else cf_call_known(f, t, pidx, r, nm, argv, argc, -1);
}
static int cf_in_exec_block(CF *f, int v);
static int cf_ret_arity(CF *f, int mi);
/* the local targets of a multiple assignment node mw (lefts, rights, a
   splat rest, a nested MultiTargetNode), bound from val (cf_masgn_targets);
   depth bounds the nesting. With pv (cf_masgn_positions: only lefts, one per
   value of an Array of known arity), left i takes pv[i] itself. */
/* is v, through parentheses, an assignment through a writer (`K.x = v`,
   `r[i] = v`), whose value is its argument? */
static int cf_attr_write_value(CF *f, int v) {
  const NodeTable *nt = f->nt;
  /* (a value that is no node, an element a nested target is bound from, is
     asked through its parent: cf_masgn_targets) */
  if (v >= f->nnodes) return 0;
  for (int d = 0; v >= 0 && d < 16 && nt_kind(nt, v) == NK_ParenthesesNode; d++) v = cf_tail(f, nt_ref(nt, v, "body"));
  return v >= 0 && v < f->nnodes && nt_kind(nt, v) == NK_CallNode && nt_attr_write(nt, v);
}
/* every ivar target under the multiple-assignment node mw, at any depth,
   takes anything */
static void cf_masgn_ivars_all(CF *f, int mw);
static void cf_masgn_ivar_all(CF *f, int t) {
  const NodeTable *nt = f->nt;
  if (t < 0) return;
  if (nt_kind(nt, t) == NK_InstanceVariableTargetNode) {
    int els[64]; int n = cf_ivar_els(f, t, nt_str(nt, t, "name"), els, 64);
    for (int j = 0; j < n; j++) cf_all(f, els[j]);
  } else if (nt_kind(nt, t) == NK_MultiTargetNode) cf_masgn_ivars_all(f, t);
}
static void cf_masgn_ivars_all(CF *f, int mw) {
  const NodeTable *nt = f->nt;
  static const char *const parts[] = { "lefts", "rights" };
  for (int a = 0; a < 2; a++) {
    int n = 0; const int *xs = nt_arr(nt, mw, parts[a], &n);
    for (int i = 0; i < n; i++) cf_masgn_ivar_all(f, xs[i]);
  }
  int r = nt_ref(nt, mw, "rest");
  if (r >= 0 && nt_kind(nt, r) == NK_SplatNode) cf_masgn_ivar_all(f, nt_ref(nt, r, "expression"));
}
static void cf_masgn_targets(CF *f, int mw, int val, int depth, const int *pv) {
  const NodeTable *nt = f->nt;
  static const char *const parts[] = { "lefts", "rights" };
  for (int a = 0; a < 2; a++) {
    int ln = 0; const int *ps = nt_arr(nt, mw, parts[a], &ln);
    for (int i = 0; i < ln; i++) {
      int t = ps[i];
      NodeKind k = nt_kind(nt, t);
      if (pv) {
        int src = pv[i];
        if (k == NK_LocalVariableTargetNode) { int lq = cf_lv_node(f, t); if (lq >= 0) cf_flow(f, src, lq); }
        else if (k == NK_InstanceVariableTargetNode) {
          int els[64]; int n = cf_ivar_els(f, t, nt_str(nt, t, "name"), els, 64);
          for (int j = 0; j < n; j++) if (cf_in_exec_block(f, t)) cf_all(f, els[j]); else cf_flow(f, src, els[j]);
        }
        else if (k == NK_CallTargetNode || k == NK_IndexTargetNode) { cf_target_any(f, t); cf_target_write(f, t, src); }
        else if (k == NK_MultiTargetNode) cf_masgn_targets(f, t, src, depth + 1, NULL);
        continue;
      }
      if (k == NK_LocalVariableTargetNode) {
        int lq = cf_lv_node(f, t);
        if (lq < 0) continue;
        if (val < 0) { cf_all(f, lq); continue; }
        cf_flow(f, val, lq);
        cf_load(f, val, lq);
        CFByName *b = cf_byname(f, "to_ary");
        for (int j = 0; j < b->n; j++) if (!cf_prelude_scope(f, b->mi[j])) cf_load(f, f->ret_el[b->mi[j]], lq);
      }
      else if (k == NK_InstanceVariableTargetNode) {
        /* the ivar's slots take what a local in its place would; not while
           to_ary has versions (a redefinition, a removal, ...), whose
           earlier bodies the by-name list does not hold, nor while a
           method_missing may answer to_ary, nor from an assignment
           `K.x = v`, whose call takes the writer's returns, not v. A local
           target misses these (the same before) */
        int els[64]; int n = cf_ivar_els(f, t, nt_str(nt, t, "name"), els, 64);
        CFByName *b = cf_byname(f, "to_ary");
        if (val < 0 || cf_in_exec_block(f, t) || b->versioned || f->has_mm || cf_attr_write_value(f, val)) { for (int j = 0; j < n; j++) cf_all(f, els[j]); continue; }
        int e = cf_entry(f, -(t + 2), "#iv");
        cf_flow(f, val, e);
        cf_load(f, val, e);
        for (int j = 0; j < b->n; j++) if (!cf_prelude_scope(f, b->mi[j])) cf_load(f, f->ret_el[b->mi[j]], e);
        for (int j = 0; j < n; j++) cf_flow(f, e, els[j]);
      }
      else if (k == NK_CallTargetNode || k == NK_IndexTargetNode) { cf_target_any(f, t); cf_target_write(f, t, val); }
      else if (k == NK_MultiTargetNode && depth < 8) {
        /* an element of the value, destructured again */
        int e = -1;
        if (val >= 0) { e = cf_entry(f, -(t + 2), "#mt"); cf_flow(f, val, e); cf_load(f, val, e); }
        cf_masgn_targets(f, t, e, depth + 1, NULL);
        /* (an assignment's value is not what its call takes: the ivars
           under it take anything, as an ivar target of it does above) */
        if (cf_attr_write_value(f, val)) cf_masgn_ivars_all(f, t);
      }
      /* (past the bound, the ivars under it take anything, as cf_node
         leaves them to this walk: cf_masgn_target) */
      else if (k == NK_MultiTargetNode) cf_masgn_ivars_all(f, t);
    }
  }
  int r = nt_ref(nt, mw, "rest");
  if (r >= 0 && nt_kind(nt, r) == NK_SplatNode) {
    int e = nt_ref(nt, r, "expression");
    if (e >= 0 && nt_kind(nt, e) == NK_LocalVariableTargetNode) cf_all(f, cf_lv_node(f, e));
    else if (e >= 0 && nt_kind(nt, e) == NK_InstanceVariableTargetNode) {
      int els[64]; int n = cf_ivar_els(f, e, nt_str(nt, e, "name"), els, 64);
      for (int j = 0; j < n; j++) cf_all(f, els[j]);
    }
    else if (e >= 0 && (nt_kind(nt, e) == NK_CallTargetNode || nt_kind(nt, e) == NK_IndexTargetNode)) { cf_target_any(f, e); cf_target_write(f, e, -1); }
  }
}
/* `a, @b = K.m(...)`, where K names a class of the program's and the call
   reaches its class method m, every return of which is `return x, y` of
   the arity of the lefts (cf_ret_arity), with no splat and nothing to the
   right of one: each target takes its own position's values, not every
   value m hands back. NULL otherwise. */
static const int *cf_masgn_positions(CF *f, int mw, int val) {
  const NodeTable *nt = f->nt;
  Compiler *c = f->c;
  /* (an assignment's value is its argument, whatever the writer returns;
     a block's break hands the call another value) */
  if (val < 0 || nt_kind(nt, val) != NK_CallNode || nt_attr_write(nt, val) || nt_ref(nt, val, "block") >= 0) return NULL;
  int ln = 0, rn = 0;
  nt_arr(nt, mw, "lefts", &ln);
  nt_arr(nt, mw, "rights", &rn);
  if (ln < 2 || rn > 0 || nt_ref(nt, mw, "rest") >= 0) return NULL;
  int r = nt_ref(nt, val, "receiver");
  const char *nm = nt_str(nt, val, "name");
  if (r < 0 || !nm || (nt_kind(nt, r) != NK_ConstantReadNode && nt_kind(nt, r) != NK_ConstantPathNode)) return NULL;
  if (cf_opaque_name(nm)) return NULL;
  int kc = const_node_class_index(c, r);
  if (kc < 0) return NULL;
  MethodLookup ml = { .def_class = -1 };
  int mi = call_target(c, val, kc, nm, CT_CMETHOD, &ml);
  /* (the method the call runs, as the record proves it: a computed send
     that may also call it, or the runtime calling a protocol method, hands
     it other arguments, which reach its returns as any argument does; a
     host's method answers what its C returns) */
  Scope *s = &c->scopes[mi];
  if (mi <= 0 || ml.kind != ML_METHOD || f->dead[mi] || s->is_ext_entry || s->is_ext_method ||
      (c->n_cext_extensions && s->def_node >= 0 && nt_int(nt, s->def_node, "cext_stub", 0)) ||
      cf_ret_arity(f, mi) != ln) return NULL;
  return f->ret_pos[mi];
}
/* is target node v a local a multiple assignment binds (cf_masgn_targets)? */
static int cf_masgn_target(CF *f, int v) {
  const NodeTable *nt = f->nt;
  if (!f->par) return 0;
  int p = f->par[v];
  while (p >= 0 && (nt_kind(nt, p) == NK_MultiTargetNode || nt_kind(nt, p) == NK_SplatNode)) p = f->par[p];
  return p >= 0 && nt_kind(nt, p) == NK_MultiWriteNode;
}
static void cf_src_block_params(CF *f, int blk, int src);
static void cf_all_block_params_from(CF *f, int blk, int src, int line) {
  const char *names[64];
  int n = cf_all_param_names(f, blk, names, 64, NULL);
  int body = nt_ref(f->nt, blk, "body");
  for (int i = 0; i < n; i++) cf_add_set_at(f, cf_lv(f, body >= 0 ? body : blk, names[i]), CF_ALL, line);
  int poss[64]; unsigned char splats[64];
  n = cf_destructured_params(f, blk, names, poss, splats, 64);
  for (int i = 0; i < n; i++) cf_all(f, cf_lv(f, body >= 0 ? body : blk, names[i]));
  /* (directed) ...and the very containers src holds, those the block may be
     handed: a store into a parameter fills them */
  if (f->directed && src >= 0) cf_src_block_params(f, blk, src);
}
/* (any a call the walk cannot bind hands on, dynarg) */
#define cf_all_block_params(f, blk) cf_all_block_params_from((f), (blk), (f)->dynarg, __LINE__)

/* `proc { }` and `lambda { }`: the value is a Proc, and the block's
   parameters take what the Proc's calls pass: anything, but for the one
   call of a proc called where it is made (cf_lit_proc_call) */
static int cf_lit_proc_called(CF *f, int v, int blk);
static void cf_proc_constructor(CF *f, int v, int blk) {
  if (blk >= 0 && nt_kind(f->nt, blk) == NK_BlockNode && cf_lit_proc_called(f, v, blk) < 0) cf_all_block_params(f, blk);
  if (v >= 0) cf_add_set(f, v, cf_proc_set(f));
}
/* (directed) a lambda's or a proc's parameters, where the walk binds no
   call of it: what a call of one hands on (dynarg: `l.call(x)`, `l.(x)`,
   `l[x]`, `l === x`, a yield of a method it is given to, a builtin it is
   handed to). A rest, keyword or block parameter is a container the
   runtime builds around those values. */
static void cf_dyn_block_params(CF *f, int blk) {
  if (!CF_CLOSED(f) || f->dynarg < 0) { cf_all_block_params(f, blk); return; }
  cf_src_block_params(f, blk, f->dynarg);
}
/* (directed) a block code the walk does not see calls (a native method's):
   its parameters take what the runtime holds, and its value is handed to
   the runtime */
static void cf_rt_block_params(CF *f, int blk) {
  if (!CF_CLOSED(f) || f->rtc < 0) { cf_all_block_params(f, blk); return; }
  cf_src_block_params(f, blk, f->rtc);
  cf_escape(f, blk);
}
/* blk's parameters take what src holds */
static void cf_src_block_params(CF *f, int blk, int src) {
  const char *names[64];
  /* A post takes an argument itself, unlike a rest which holds the
     arguments as elements. Count every named positional in the same
     walk, including posts and numbered parameters. */
  int npos;
  int n = cf_all_param_names(f, blk, names, 64, &npos);
  int body = nt_ref(f->nt, blk, "body");
  for (int i = 0; i < n; i++) {
    int el = cf_lv(f, body >= 0 ? body : blk, names[i]);
    if (el < 0) continue;
    if (i < npos) {
      cf_edge(f, src, el);
      continue;
    }
    cf_add_set(f, el, cf_bv_set(f));
    cf_edge(f, src, cf_el_cont(f, el));
  }
  int poss[64]; unsigned char splats[64];
  n = cf_destructured_params(f, blk, names, poss, splats, 64);
  for (int i = 0; i < n; i++) {
    int el = cf_lv(f, body >= 0 ? body : blk, names[i]);
    cf_edge(f, src, el);
    cf_load(f, src, el);
    if (splats[i]) { cf_add_set(f, el, cf_bv_set(f)); cf_edge(f, src, cf_el_cont(f, el)); }
  }
}

/* the owning method of node v: the DefNode above it, -1 at the top level
   or inside a lambda that comes first (when lambda_stop) */
static int cf_owner_def(CF *f, int v, int lambda_stop, int *lambda) {
  if (lambda) *lambda = -1;
  if (lambda_stop)
    for (int q = f->par ? f->par[v] : -1, d = 0; q >= 0 && d < 100000; q = f->par[q], d++) {
      NodeKind k = nt_kind(f->nt, q);
      if (k == NK_LambdaNode) { if (lambda) *lambda = q; return -1; }
      if (nt_is_scope_owner_kind(k)) break;
    }
  /* the owning scope, which a synthesized def's detached subtree still has */
  int si = cf_scope_of(f, v);
  return si > 0 && f->c->scopes[si].def_node >= 0 ? si : -1;
}
/* the block above node v (a BlockNode, a LambdaNode), stopping at a def;
   -1 for none */
static int cf_owner_block(CF *f, int v, int loop_stop) {
  for (int q = f->par ? f->par[v] : -1, d = 0; q >= 0 && d < 100000; q = f->par[q], d++) {
    NodeKind k = nt_kind(f->nt, q);
    if (nt_is_block_kind(k)) return q;
    if (loop_stop && (nt_is_loop_kind(k))) return -1;
    if (nt_is_class_mod_def_kind(k)) return -1;
  }
  return -1;
}
/* The arity n every value of method mi has, when each is a `return a, b,
   ...` of the same n (n >= 2) values, none a splat, and the body's tail is
   one of them: the method answers an n-element Array, and a multiple
   assignment from it takes the value at position i from f->ret_pos[mi][i]
   alone. 0 or -1 otherwise. */
static int cf_ret_arity(CF *f, int mi) {
  const NodeTable *nt = f->nt;
  Compiler *c = f->c;
  if (!f->ret_n) {
    f->ret_n = sp_xcalloc((size_t)c->nscopes + 1, sizeof *f->ret_n);
    f->ret_pos = sp_xcalloc((size_t)c->nscopes + 1, sizeof *f->ret_pos);
    for (int v = 0; v < nt->count; v++) {
      if (nt_kind(nt, v) != NK_ReturnNode) continue;
      int lam = -1, m = cf_owner_def(f, v, 1, &lam);
      if (m <= 0 || lam >= 0 || f->ret_n[m] < 0) continue;
      int a = nt_ref(nt, v, "arguments"), an = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      int n = an >= 2 && !nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK) ? an : -1;
      f->ret_n[m] = f->ret_n[m] == 0 || f->ret_n[m] == n ? n : -1;
    }
    for (int m = 1; m < c->nscopes; m++) {
      Scope *s = &c->scopes[m];
      int t = s->def_node >= 0 && s->body >= 0 ? cf_tail(f, s->body) : -1;
      if (f->ret_n[m] > 0 && (t < 0 || nt_kind(nt, t) != NK_ReturnNode)) f->ret_n[m] = -1;
      if (f->ret_n[m] > 0) {
        f->ret_pos[m] = sp_xmalloc(sizeof(int) * (size_t)f->ret_n[m]);
        for (int i = 0; i < f->ret_n[m]; i++) f->ret_pos[m][i] = cf_new_el(f);
      }
    }
  }
  return mi > 0 && mi < c->nscopes ? f->ret_n[mi] : -1;
}

static int cf_in_exec_block(CF *f, int v);
static void cf_ivar_write_any(CF *f, const char *name, int v);
static const char *cf_ivar_lit(CF *f, int call);

/* The receiver whose object is self in v's block, when that block is the
   literal block of `x.instance_eval`, `x.class_eval` or one of their _exec
   forms (x not self), which runs it with x as its self; else -1 */
static int cf_exec_runner(const char *pn) {
  return pn && is_eval_exec_family(pn);
}
/* The body of the block a local read x holds, when its scope writes it
   once with a literal `proc { }`, `lambda { }` or `Proc.new { }` and reads
   it only as the `&x` of an instance_exec or instance_eval: 1 with it in
   out[0], else -1 */
static int cf_local_proc_body(CF *f, int x, int *out) {
  const NodeTable *nt = f->nt;
  if (x < 0 || nt_kind(nt, x) != NK_LocalVariableReadNode) return -1;
  const char *ln = nt_str(nt, x, "name");
  const Scope *s = comp_scope_of(f->c, x);
  if (!ln || !s) return -1;
  int w = -1;
  for (int id = 0; id < nt->count && id < f->nnodes; id++) {
    NodeKind k = nt_kind(nt, id);
    int lv = nt_is_lvar_kind(k);
    if (!lv || !sp_streq(nt_str(nt, id, "name"), ln) || comp_scope_of(f->c, id) != s) continue;
    if (k == NK_LocalVariableReadNode) {
      int ba = f->par ? f->par[id] : -1, call = ba >= 0 ? f->par[ba] : -1;
      if (ba < 0 || nt_kind(nt, ba) != NK_BlockArgumentNode || call < 0 || nt_kind(nt, call) != NK_CallNode ||
          nt_ref(nt, call, "block") != ba || !cf_exec_runner(nt_str(nt, call, "name"))) return -1;
      continue;
    }
    if (k != NK_LocalVariableWriteNode || w >= 0) return -1;
    w = id;
  }
  for (int i = 0; i < s->nparams; i++) if (s->pnames[i] && sp_streq(s->pnames[i], ln)) return -1;
  int v = w >= 0 ? nt_ref(nt, w, "value") : -1;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return -1;
  const char *vn = nt_str(nt, v, "name");
  int vr = nt_ref(nt, v, "receiver"), vb = nt_ref(nt, v, "block");
  int maker = vn && ((vr < 0 && (sp_streq(vn, "proc") || sp_streq(vn, "lambda"))) ||
                     (vr >= 0 && sp_streq(vn, "new") && nt_kind(nt, vr) == NK_ConstantReadNode && nt_name_is(nt, vr, SYM_PROC)));
  if (!maker || nt_ref(nt, v, "arguments") >= 0 || vb < 0 || nt_kind(nt, vb) != NK_BlockNode) return -1;
  if (vr < 0 && cf_byname(f, vn)->n) return -1;   /* (a `proc` or `lambda` of the program's) */
  out[0] = nt_ref(nt, vb, "body");
  return out[0] >= 0 ? 1 : -1;
}
/* Does a class of the program's define instance_eval or instance_exec (pn)
   itself and take the block, by a block parameter or a yield? Its
   instances run the block of `x.instance_exec { }` through that method,
   which may yield to it on its maker's self (ie_own_split_blocks), so the
   block's self is not bounded by x. Asked once per name. */
static int cf_own_runner(CF *f, int call) {
  const char *pn = nt_str(f->nt, call, "name");
  int *slot = &f->own_runner[sp_streq(pn, "instance_exec")];
  if (!*slot) {
    const Compiler *c = f->c;
    *slot = 1;
    for (int s = an_scopes_named_first(f->c, pn); s >= 0 && *slot != 2; s = an_scopes_named_next(f->c, pn, s)) {
      const Scope *sc = &c->scopes[s];
      if (sc->class_id >= 0 && !sc->is_cmethod && sc->def_node >= 0 && (sc->blk_param || sc->yields))
        *slot = is_builtin_reopen(c->classes[sc->class_id].name) ? 3 : 2;
    }
    /* (... or has the name as an alias of another method: cplan_ie_own_cands) */
    int nk = 0; const int *ks = *slot != 2 ? cplan_ie_own_cands((Compiler *)c, pn, &nk) : NULL;
    for (int q = 0; q < nk && *slot != 2; q++)
      if (!sp_streq(comp_resolve_alias((Compiler *)c, ks[q], pn), pn)) *slot = is_builtin_reopen(c->classes[ks[q]].name) ? 3 : 2;
  }
  /* (3: a builtin class alone does) */
  return *slot == 2 || (*slot == 3 && !cplan_ie_plain(f->c, call));
}
static int cf_exec_self_recv_ex(CF *f, int v, int *own) {
  const NodeTable *nt = f->nt;
  if (own) *own = 0;
  int q = cf_owner_block(f, v, 0), p = q >= 0 && f->par ? f->par[q] : -1;
  if (p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "block") == q && cf_exec_runner(nt_str(nt, p, "name"))) {
    int pr = nt_ref(nt, p, "receiver");
    const char *pn = nt_str(nt, p, "name");
    if (pr < 0 || nt_kind(nt, pr) == NK_SelfNode) return -1;
    if (cf_own_runner(f, p)) {
      /* (a builtin value's own method yields with the block's self) */
      int takes = 0;
      if (own && !cplan_ie_plain(f->c, p) && !ty_is_object(comp_ntype(f->c, pr)) && cplan_ie_own_any(f->c, p, &takes) && takes) *own = 1;
      int ps = cf_set_of(f, pr);
      if (ps == CF_ALL) return -1;
      Compiler *c = f->c;
      for (int k = cls_set_next(&f->pool[ps], -1); k >= 0 && k < c->nclasses; k = cls_set_next(&f->pool[ps], k)) {
        if (is_builtin_reopen(c->classes[k].name) || comp_class_is_module(c, &c->classes[k])) continue;
        int mi = cplan_ie_own_mi(f->c, p, k, pn);
        if (mi >= 0 && (c->scopes[mi].blk_param || c->scopes[mi].yields)) {
          if (own) *own = 1;
          break;
        }
      }
    }
    return pr;
  }
  /* a block handed on as `x.instance_exec(&b)`, where b traces to it alone
     (ie_trace_bodies, as the instance_eval map has it) and no other runner
     with another receiver takes it */
  if (q < 0 || nt_kind(nt, q) != NK_BlockNode) return -1;
  if (!f->xself) {
    f->xself = sp_xmalloc(sizeof(int) * ((size_t)f->nnodes + 1));
    for (int i = 0; i < f->nnodes; i++) f->xself[i] = -1;
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      if (id >= f->nnodes || !cf_exec_runner(nt_str(nt, id, "name"))) continue;
      int ba = nt_ref(nt, id, "block"), pr = nt_ref(nt, id, "receiver");
      if (ba < 0 || nt_kind(nt, ba) != NK_BlockArgumentNode) continue;
      int traced[16], tn = cf_local_proc_body(f, nt_ref(nt, ba, "expression"), traced);
      if (tn < 0) tn = ie_trace_bodies(f->c, nt_ref(nt, ba, "expression"), traced, 16, 0);
      /* (an own runner may call the block on its maker's self: not bounded by the receiver, cf_own_runner) */
      int known = pr >= 0 && nt_kind(nt, pr) != NK_SelfNode && !cf_own_runner(f, id);
      for (int t = 0; t < tn; t++) {
        int tb = traced[t];
        if (tb < 0 || tb >= f->nnodes) continue;
        f->xself[tb] = known && (f->xself[tb] == -1 || f->xself[tb] == pr) ? pr : -2;
      }
    }
  }
  int body = nt_ref(nt, q, "body");
  return body >= 0 && body < f->nnodes && f->xself[body] >= 0 ? f->xself[body] : -1;
}

/* the loop a break under v leaves: the nearest enclosing while, until or
   for, or -1 when a block, a lambda or a def is nearer */
static int cf_owner_loop(CF *f, int v) {
  for (int q = f->par ? f->par[v] : -1, d = 0; q >= 0 && d < 100000; q = f->par[q], d++) {
    NodeKind k = nt_kind(f->nt, q);
    if (nt_is_loop_kind(k)) return q;
    if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode) return -1;
  }
  return -1;
}

/* ---- parameters ---- */

/* method mi's parameter record (CFParams), made at the first bind: the
   keyword parameters are the ones a keyword of the def's parameter list
   names (a rest or a keyword-rest parameter is neither) */
static CFParams *cf_params(CF *f, int mi) {
  CFParams *p = &f->pm[mi];
  if (p->el) return p;
  Scope *m = &f->c->scopes[mi];
  const NodeTable *nt = f->nt;
  int n = m->nparams > 0 ? m->nparams : 0;
  p->kw = sp_xcalloc((size_t)n + 1, 1);
  p->el = sp_xmalloc(sizeof(int) * ((size_t)n + 1));
  for (int i = 0; i <= n; i++) p->el[i] = -2;
  int pn = m->def_node >= 0 ? nt_ref(nt, m->def_node, "parameters") : -1;
  int kn = 0; const int *kws = pn >= 0 ? nt_arr(nt, pn, "keywords", &kn) : NULL;
  for (int i = 0; i < kn; i++) {
    const char *nm = nt_str(nt, kws[i], "name");
    if (!nm) continue;
    for (int idx = 0; idx < n; idx++)
      if (idx != m->rest_idx && idx != m->kwrest_idx && m->pnames[idx] && sp_streq(nm, m->pnames[idx])) p->kw[idx] = 1;
  }
  return p;
}
/* is parameter idx of method m a keyword parameter? */
static int cf_param_is_kw(CF *f, Scope *m, int idx) {
  if (idx < 0 || idx >= m->nparams) return 0;
  return cf_params(f, (int)(m - f->c->scopes))->kw[idx];
}
/* parameter idx's element, -1 for none: the local's, which the first ask
   makes and the record keeps */
static int cf_param_el(CF *f, int mi, int idx) {
  Scope *m = &f->c->scopes[mi];
  if (idx < 0 || idx >= m->nparams || !m->pnames[idx]) return -1;
  CFParams *p = cf_params(f, mi);
  if (p->el[idx] == -2) p->el[idx] = cf_lv_in(f, mi, m->pnames[idx]);
  return p->el[idx];
}
static void cf_all_params_at(CF *f, int mi, int line) {
  Scope *m = &f->c->scopes[mi];
  for (int i = 0; i < m->nparams; i++) cf_add_set_at(f, cf_param_el(f, mi, i), CF_ALL, line);
  if (m->blk_param && m->blk_param[0]) cf_add_set_at(f, cf_lv_in(f, mi, m->blk_param), CF_ALL, line);
}
#define cf_all_params(f, mi) cf_all_params_at((f), (mi), __LINE__)
/* The type of a parameter of a method the host calls whose C slot is a
   number or a bool, else TY_UNKNOWN: it holds what the host passes. An
   Integer, Float or bool seed on such a parameter never gives way
   (param_seed_holds keeps a host's Integer, and the other rules are a
   container's), and --ext-class's sp_ext_send converts each argument to the
   slot's type, so whoever calls the method, the parameter holds that builtin
   and nothing else */
TyKind ext_param_scalar(const LocalVar *lv) {
  TyKind t = lv && lv->rbs_seeded && !lv->rbs_nilable ? lv->rbs_type : TY_UNKNOWN;
  /* (under --int-overflow=promote an Integer's slot is a boxed sp_RbVal
     the entry does not check, so it holds what the host passes) */
  if (t == TY_INT && g_promote_mode) return TY_UNKNOWN;
  return t == TY_INT || t == TY_FLOAT || t == TY_BOOL ? t : TY_UNKNOWN;
}
/* The parameters of a method the host calls (an --ext-entry or --ext-class
   method): what the host holds, except a number or a bool */
static void cf_host_params_at(CF *f, int mi, int line) {
  Scope *m = &f->c->scopes[mi];
  for (int i = 0; i < m->nparams; i++) {
    LocalVar *lv = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
    TyKind t = lv && lv->ext_abi ? ext_param_scalar(lv) : TY_UNKNOWN;
    if (t == TY_UNKNOWN) { cf_add_set_at(f, cf_param_el(f, mi, i), CF_ALL, line); continue; }
    unsigned long long bk[CLS_BK_WORDS] = { 0 };
    if (t == TY_BOOL) { cf_bk_bit(bk, CORE_TRUECLASS); cf_bk_bit(bk, CORE_FALSECLASS); }
    else cf_bk_bit(bk, t == TY_INT ? CORE_INTEGER : CORE_FLOAT);
    cf_add_set_at(f, cf_param_el(f, mi, i), cf_bset_mask(f, 1, 0, 0, bk), line);
  }
  if (m->blk_param && m->blk_param[0]) cf_add_set_at(f, cf_lv_in(f, mi, m->blk_param), CF_ALL, line);
}
/* Exception's `exception` hands its keywords to initialize as a positional
   Hash, whatever else initialize takes, as exc_ctor_spell_new spells it */
static void cf_exc_ctor_kw(CF *f, const int *argv, int argc) {
  if (argc == 0 || nt_kind(f->nt, argv[argc - 1]) != NK_KeywordHashNode) return;
  if (!f->exc_kw) f->exc_kw = sp_xcalloc((size_t)f->nnodes + 1, 1);
  f->exc_kw[argv[argc - 1]] = 1;
}
/* the call's arguments to method mi's parameters */
static void cf_splat_parts(CF *f, int a, int el);
/* What the splat node s spreads (cf_splat_parts), which the node itself
   takes afresh at every visit (cf_node), as its value gains classes: a call
   binds a method once per receiver class, and what it took from the splat
   at that visit would miss a class the value gains later */
static int cf_splat_el(CF *f, int s) { return cf_entry(f, -(s + 2), "#sa"); }
static int cf_splat_spreads(const NodeTable *nt, int s) {
  int x = nt_ref(nt, s, "expression");
  return x >= 0 && !(nt_kind_traits(nt_kind(nt, x)) & NTK_TARGET);
}
static void cf_bind_args(CF *f, int mi, const int *argv, int argc) {
  const NodeTable *nt = f->nt;
  Compiler *c = f->c;
  if (mi < 0 || mi >= c->nscopes) return;
  Scope *m = &c->scopes[mi];
  int pos[256], npos = 0, splat = 0, kwh = -1, fwd = 0;
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(nt, argv[i]);
    if (k == NK_BlockArgumentNode) continue;
    if (k == NK_ForwardingArgumentsNode) { fwd = 1; continue; }
    if (k == NK_KeywordHashNode) { kwh = argv[i]; continue; }
    if (k == NK_SplatNode) splat = 1;
    if (npos < 256) pos[npos++] = argv[i];
  }
  if (fwd) { cf_all_params(f, mi); return; }
  /* the positional parameters, in order */
  int ppos[256], np = 0, has_kw = 0;
  for (int i = 0; i < m->nparams && np < 256; i++) {
    if (i == m->kwrest_idx) { has_kw = 1; continue; }
    if (cf_param_is_kw(f, m, i)) { has_kw = 1; continue; }
    ppos[np++] = i;
  }
  /* a keyword hash the method takes as a positional Hash */
  int kw_as_hash = kwh >= 0 && (!has_kw || (f->exc_kw && f->exc_kw[kwh] && m->name && is_initialize_name(m->name)));
  if (kw_as_hash && npos < 256) { pos[npos++] = kwh; kwh = -1; }
  if (splat || m->rest_idx >= 0 || m->npost_rest > 0 || npos > np) {
    /* the positions are not known: every argument may reach every parameter */
    for (int i = 0; i < np; i++)
      for (int a = 0; a < npos; a++) {
        int an = nt_kind(nt, pos[a]) == NK_SplatNode ? nt_ref(nt, pos[a], "expression") : pos[a];
        int pe = cf_param_el(f, mi, ppos[i]);
        cf_flow(f, an, pe);
        if (ppos[i] == m->rest_idx) cf_store(f, pe, an);
        /* a splat hands on its Array's elements */
        if (an != pos[a]) {
          int t = cf_splat_el(f, pos[a]);
          cf_flow(f, t, pe);
          if (ppos[i] == m->rest_idx) { cf_share(f, pe, an); cf_store(f, pe, t); }
        }
      }
  }
  else {
    for (int a = 0; a < npos && a < np; a++) cf_flow(f, pos[a], cf_param_el(f, mi, ppos[a]));
  }
  /* a Data's `new` hands its positionals to initialize as keywords named by
     the members (data_new_kw_class): each reaches the keyword of its name,
     or the `**` rest */
  int dk = kwh < 0 && !splat && m->name && is_initialize_name(m->name) ? data_new_kw_class(c, m->class_id, mi, npos) : -1;
  for (int a = 0; dk >= 0 && a < npos && a < c->classes[dk].nmembers; a++) {
    const char *mn = c->classes[dk].ivars[a] + 1;
    int bound = 0;
    for (int i = 0; i < m->nparams; i++)
      if (m->pnames[i] && sp_streq(m->pnames[i], mn) && cf_param_is_kw(f, m, i)) { cf_flow(f, pos[a], cf_param_el(f, mi, i)); bound = 1; }
    if (!bound && m->kwrest_idx >= 0) { cf_flow(f, pos[a], cf_param_el(f, mi, m->kwrest_idx)); cf_store(f, cf_param_el(f, mi, m->kwrest_idx), pos[a]); }
  }
  if (kwh >= 0) {
    int en = 0; const int *els = nt_arr(nt, kwh, "elements", &en);
    for (int e = 0; e < en; e++) {
      int key = nt_kind(nt, els[e]) == NK_AssocNode ? nt_ref(nt, els[e], "key") : -1;
      const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
      int val = nt_ref(nt, els[e], "value");
      int bound = 0;
      if (kn) {
        for (int i = 0; i < m->nparams; i++)
          if (m->pnames[i] && sp_streq(m->pnames[i], kn) && cf_param_is_kw(f, m, i)) { cf_flow(f, val, cf_param_el(f, mi, i)); bound = 1; }
        if (m->kwrest_idx >= 0) { cf_flow(f, val, cf_param_el(f, mi, m->kwrest_idx)); cf_store(f, cf_param_el(f, mi, m->kwrest_idx), val); bound = 1; }
      }
      if (!bound) {
        /* a computed key, a double splat: any keyword parameter */
        for (int i = 0; i < m->nparams; i++)
          if (i == m->kwrest_idx || cf_param_is_kw(f, m, i)) {
            int dsplat = nt_kind(nt, els[e]) == NK_AssocSplatNode;
            cf_flow(f, val, cf_param_el(f, mi, i));
            if (i == m->kwrest_idx) {
              cf_store(f, cf_param_el(f, mi, i), val);
              /* (and the values of a Hash the program's to_hash makes of an
                 object, `**obj`: the rest holds them) */
              if (dsplat) { int u = cf_entry(f, -(els[e] + 2), "#th"); cf_proto_parts(f, CF_PR_TO_HASH, val, u); cf_store(f, cf_param_el(f, mi, i), u); }
            }
            /* (a `**` hands a keyword one of its values, or of what the
               program's to_hash answers for the object it splats) */
            else if (dsplat) { cf_load(f, val, cf_param_el(f, mi, i)); cf_proto_parts(f, CF_PR_TO_HASH, val, cf_param_el(f, mi, i)); }
          }
      }
    }
  }
}
/* the block of a call with a user method target: its parameters take the
   method's yield arguments, its value is what the yields answer */
/* A proc's element stands for its value (a yield to `&pr` answers it). The
   block parameter of the enclosing method stands for the blocks its
   callers give, whose values reach it only when the method reads a yield's
   value (yval_used): a read of it as a proc's value counts as one. */
static void cf_proc_value_ready(CF *f, int e) {
  const NodeTable *nt = f->nt;
  if (e < 0 || e >= f->nnodes || nt_kind(nt, e) != NK_LocalVariableReadNode) return;
  int om = cf_owner_def(f, e, 1, NULL);
  const char *en = nt_str(nt, e, "name");
  if (om < 0 || !en || !f->c->scopes[om].blk_param || !sp_streq(en, f->c->scopes[om].blk_param)) return;
  if (!f->yval_used[om]) {
    f->yval_used[om] = 1; f->changed = 1;
    /* (the calls that bound a block to om bind it again: its value now
       goes to the yields', see cf_call_known) */
    for (int i = 0; i < f->nysite[om]; i++) f->site[f->ysite[om][i]].stale = 1;
    free(f->ysite[om]); f->ysite[om] = NULL; f->nysite[om] = f->cysite[om] = 0;
  }
}
/* the Array of rest parameter re holds the value of element x */
static void cf_rest_takes(CF *f, int re, int x) {
  if (f->directed) cf_edge(f, x, cf_el_cont(f, re));
  else cf_store(f, re, x);
}
/* what mi yields goes to parameters that take anything (a proc's, a block's
   the walk does not bind): each such value is one a call hands on. In the
   unified walk, which has no element for those, it is anything too, for a
   store into the parameter may fill it. */
static void cf_yields_handed_on(CF *f, int mi) {
  for (int y = 0; y < CF_YARGS; y++) {
    int ye = cf_yarg_el(f, mi, y);
    if (!f->directed) cf_all(f, ye);
    else if (f->dynarg >= 0) cf_edge(f, ye, f->dynarg);
  }
}
static void cf_bind_block(CF *f, int mi, int blk) {
  const NodeTable *nt = f->nt;
  Compiler *c = f->c;
  if (blk < 0) return;
  Scope *m = &c->scopes[mi];
  if (nt_kind(nt, blk) == NK_BlockArgumentNode && f->blk_local) {
    /* `&blk`, the block parameter of a method that only calls it: mi's
       yields are that method's, and their values its block's */
    int e = nt_ref(nt, blk, "expression");
    int om = e >= 0 && nt_kind(nt, e) == NK_LocalVariableReadNode ? cf_owner_def(f, e, 1, NULL) : -1;
    const char *en = e >= 0 ? nt_str(nt, e, "name") : NULL;
    if (om >= 0 && f->blk_local[om] && en && sp_streq(en, c->scopes[om].blk_param)) {
      /* om answers its yields' value too, so its callers' blocks reach it */
      cf_proc_value_ready(f, e);
      for (int y = 0; y < CF_YARGS; y++) cf_flow(f, cf_yarg_el(f, mi, y), cf_yarg_el(f, om, y));
      cf_flow(f, f->yval_el[om], f->yval_el[mi]);
      return;
    }
  }
  if (nt_kind(nt, blk) == NK_BlockArgumentNode) {
    /* `&pr`: the proc's value is its body's, its parameters take anything */
    int e = nt_ref(nt, blk, "expression");
    if (e >= 0 && nt_kind(nt, e) == NK_SymbolNode) {
      const char *sym = nt_str(nt, e, "value");
      if (sym) { CFByName *b = cf_byname(f, sym); for (int i = 0; i < b->n; i++) cf_flow(f, f->ret_el[b->mi[i]], f->yval_el[mi]); }
      if (!sym || sp_streq(sym, "new") || sp_streq(sym, "allocate") || cf_opaque_name(sym)) cf_all(f, f->yval_el[mi]);
    }
    else {
      cf_proc_value_ready(f, e);
      cf_unite(f, f->yval_el[mi], e);
      cf_yields_handed_on(f, mi);   /* (the proc's parameters take what mi yields) */
    }
    return;
  }
  if (nt_kind(nt, blk) != NK_BlockNode) return;
  if (f->yval_used[mi]) cf_flow(f, blk, f->yval_el[mi]);
  else if (f->cur_site >= 0 && (!f->nysite[mi] || f->ysite[mi][f->nysite[mi] - 1] != f->cur_site))
    cf_push_int(&f->ysite[mi], &f->nysite[mi], &f->cysite[mi], f->cur_site);
  int body = nt_ref(nt, blk, "body");
  const char *names[CF_YARGS];
  int plain = 1;
  const char *rest = NULL;
  int n = cf_block_params(f, blk, names, CF_YARGS, &plain, &rest);
  if (rest) {
    /* the yield arguments past the named ones, in an Array of the block's own */
    int re = cf_lv(f, body >= 0 ? body : blk, rest);
    if (re >= 0) {
      cf_add_set(f, re, cf_bv_set(f));
      for (int y = n; y < CF_YARGS; y++) cf_rest_takes(f, re, cf_yarg_el(f, mi, y));
    }
  }
  if (!plain || (m->blk_param && m->blk_param[0] && !(f->blk_local && f->blk_local[mi])) || f->has_super[mi] ||
      scope_yields_by_proc(m)) {
    cf_all_block_params(f, blk);
    cf_yields_handed_on(f, mi);
    return;
  }
  for (int i = 0; i < n; i++) if (names[i]) cf_flow(f, cf_yarg_el(f, mi, i), cf_lv(f, body >= 0 ? body : blk, names[i]));
  /* `yield [a, b]` to `|x, y|`: one yielded Array is spread over the
     parameters, so each takes an element of the first yield argument too */
  if (cf_block_autosplats(f, blk)) {
    int y0 = cf_yarg_el(f, mi, 0);
    for (int i = 0; i < n; i++) if (names[i]) cf_bind_destructured(f, blk, names[i], y0, 0);
    int re = rest ? cf_lv(f, body >= 0 ? body : blk, rest) : -1;
    if (re >= 0) cf_load(f, y0, f->directed ? cf_el_cont(f, re) : re);
  }
  const char *dn[64]; int poss[64]; unsigned char splats[64];
  int nd = cf_destructured_params(f, blk, dn, poss, splats, 64);
  for (int i = 0; i < nd; i++)
    cf_bind_destructured(f, blk, dn[i], poss[i] >= 0 && poss[i] < CF_YARGS ? cf_yarg_el(f, mi, poss[i]) : -1, splats[i]);
}

/* ---- calls ---- */

static void cf_construct(CF *f, int v, int x, const int *argv, int argc, int blk, const char *nm);
/* a subclass of Array, Hash or String: its instances are that container */
static int cf_container_class(Compiler *c, int k) {
  if (k < 0 || k >= c->nclasses) return 0;
  ClassInfo *ci = &c->classes[k];
  return ci->ary_root || ci->ary_hash || ci->ary_str;
}
/* a subclass of Array or Hash: a container of objects the walk does not
   follow. Not a String's or a Time's (ary_root marks those chains too): a
   String holds bytes, a load out of it is a builtin value (cf_share), and a
   ptop self of a String subclass made every variable one of its instances
   flows into a container of every class */
static int cf_object_container_class(Compiler *c, int k) {
  if (k < 0 || k >= c->nclasses) return 0;
  ClassInfo *ci = &c->classes[k];
  return ci->ary_root && !ci->ary_str && !ci->ary_time && !ci->ary_range;
}
/* x holds such a container, or is self in a method of one: its elements are
   anything. In the unified walk, where a container's own set holds its
   elements', that is x's set. */
static void cf_untracked_container(CF *f, int x) {
  if (f->directed) cf_ptop_set(f, x); else cf_all(f, x);
}

/* an iteration that drops its block's values */
static int cf_drops_block_value(const char *nm) {
  static const char *const names[] = { "each", "each_pair", "each_with_index", "each_index", "each_key",
    "each_value", "each_char", "each_byte", "each_line", "each_slice", "each_cons", "each_entry", "reverse_each",
    "times", "upto", "downto", "step", "cycle", "each_char", "each_codepoint", "each_grapheme_cluster", NULL };
  for (int i = 0; nm && names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* the builtin answer: the call's value is its receiver's, its arguments',
   its block's parameters' and its block's value (an element read, an
   iteration, a store, a pick, a copy, a conversion that hands on what it
   was given); an iteration that drops its block's values does not take
   them */
/* the methods a builtin calls back on the objects it is handed, whose
   values it may answer or build from (flatten's to_ary, sort's <=>) */
static const char *const cf_proto_ret_names[] = { "to_ary", "to_a", "to_h", "to_hash", "to_s", "to_str", "to_proc",
  "to_path", "to_io", "to_int", "to_i", "coerce", "<=>", "==", "call", "succ", "exception", "message",
  "inspect", "hash", "eql?", "each", "dup", "clone", NULL };
#define CF_PRN 24
/* per name of cf_proto_ret_names, the program's methods of it, each with
   the classes whose chain answers with it: built on first use */
static void cf_proto_ret_build(CF *f) {
  Compiler *c = f->c;
  f->pr_built = 1;
  int *by = sp_xmalloc(sizeof(int) * ((size_t)c->nclasses + 1));
  for (int q = 0; q < CF_PRN; q++) {
    f->pr_n[q] = 0; f->pr_mi[q] = NULL; f->pr_disp[q] = NULL;
    for (int k = 0; k < c->nclasses; k++) {
      int mi = comp_method_in_chain(c, k, cf_proto_ret_names[q], NULL);
      by[k] = mi >= 0 && !cf_prelude_scope(f, mi) ? mi : -1;   /* (the compiler's own answers as the builtin) */
    }
    for (int k = 0; k < c->nclasses; k++) {
      int mi = by[k];
      if (mi < 0) continue;
      int seen = 0;
      for (int i = 0; i < f->pr_n[q]; i++) if (f->pr_mi[q][i] == mi) seen = 1;
      if (seen) continue;
      int b = cf_tb(f, 3);
      for (int j = k; j < c->nclasses; j++) if (by[j] == mi) cf_tb_bit(f, b, j);
      f->pr_mi[q] = sp_xrealloc(f->pr_mi[q], sizeof(int) * (size_t)(f->pr_n[q] + 1));
      f->pr_disp[q] = sp_xrealloc(f->pr_disp[q], sizeof(int) * (size_t)(f->pr_n[q] + 1));
      f->pr_mi[q][f->pr_n[q]] = mi; f->pr_disp[q][f->pr_n[q]] = cf_pool_tb(f, b, 0, 0); f->pr_n[q]++;
    }
  }
  free(by);
}
static int cf_sets_meet(const ClsSet *a, const ClsSet *b) {
  for (int i = 0, j = 0; i < a->nw && j < b->nw; ) {
    if (a->wi[i] < b->wi[j]) i++;
    else if (b->wi[j] < a->wi[i]) j++;
    else { if (a->w[i] & b->w[j]) return 1; i++; j++; }
  }
  return 0;
}
/* Lazy hub elements for Data/Struct members and `each` yields (#13377).
   A per-class / per-`each` hub aggregates a class's members or a method's
   CF_YARGS yield slots once, so each call wires 1 edge + 1 store instead of
   nreaders / CF_YARGS. Directed mode also shares global hubs (all_data_hub,
   all_each_hub, all_user_each_hub) and per-pool hubs (pool_dh, pool_eh) so
   unbounded or wide receivers stay O(1) per call instead of O(classes). */
static int cf_data_hub(CF *f, int k) {
  if (f->data_hub[k] >= 0) return f->data_hub[k];
  int h = cf_new_el(f);
  f->data_hub[k] = h;
  ClassInfo *ci = &f->c->classes[k];
  for (int r = 0; r < ci->nreaders; r++) {
    const char *ivn = ivar_name_of(ci->readers[r]);
    cf_flow(f, cf_entry(f, f->fam[k], ivn), h);
  }
  return h;
}
static int cf_each_hub(CF *f, int each) {
  if (f->each_hub[each] >= 0) return f->each_hub[each];
  int h = cf_new_el(f);
  f->each_hub[each] = h;
  for (int y = 0; y < CF_YARGS; y++) cf_flow(f, cf_yarg_el(f, each, y), h);
  return h;
}
static int cf_all_data_hub(CF *f) {
  if (f->all_data_hub >= 0) return f->all_data_hub;
  int h = cf_new_el(f);
  f->all_data_hub = h;
  for (int i = 0; i < f->ndata_cls; i++) {
    int k = f->data_cls[i];
    if (f->c->classes[k].nreaders > 0) cf_flow(f, cf_data_hub(f, k), h);
  }
  for (int i = 0; i < f->nstruct_cls; i++) {
    int k = f->struct_cls[i];
    if (f->c->classes[k].nreaders > 0) cf_flow(f, cf_data_hub(f, k), h);
  }
  return h;
}
static int cf_all_each_hub(CF *f) {
  if (f->all_each_hub >= 0) return f->all_each_hub;
  int h = cf_new_el(f);
  f->all_each_hub = h;
  for (int i = 0; i < f->neach_cls; i++) {
    int em = f->each_mi[f->each_cls[i]];
    if (em >= 0) cf_flow(f, cf_each_hub(f, em), h);
  }
  return h;
}
static int cf_all_user_each_hub(CF *f) {
  if (f->all_user_each_hub >= 0) return f->all_user_each_hub;
  int h = cf_new_el(f);
  f->all_user_each_hub = h;
  for (int i = 0; i < f->neach_cls; i++) {
    int em = f->each_mi[f->each_cls[i]];
    if (em >= 0 && !cf_prelude_scope(f, em)) cf_flow(f, cf_each_hub(f, em), h);
  }
  return h;
}
static void cf_pool_hub_ensure(CF *f, int pidx) {
  if (pidx < f->pool_hcap) return;
  int ncap = f->pool_hcap ? f->pool_hcap : 256;
  while (ncap <= pidx) ncap *= 2;
  f->pool_dh = sp_xrealloc(f->pool_dh, sizeof(int) * (size_t)ncap);
  f->pool_eh = sp_xrealloc(f->pool_eh, sizeof(int) * (size_t)ncap);
  f->pool_pr = sp_xrealloc(f->pool_pr, sizeof(int) * (size_t)ncap);
  f->pool_pr_e = sp_xrealloc(f->pool_pr_e, sizeof(int) * (size_t)ncap);
  for (int i = f->pool_hcap; i < ncap; i++) f->pool_dh[i] = f->pool_eh[i] = f->pool_pr[i] = f->pool_pr_e[i] = -1;
  f->pool_hcap = ncap;
}

static void cf_protocol_returns(CF *f, int v, int el) {
  if (el < 0) return;
  int pidx = cf_set_of(f, el);
  if (pidx == CF_ALL || pidx == CF_EMPTY) return;
  if (!f->pr_built) cf_proto_ret_build(f);
  if (f->pool[pidx].n == 0) return;
  if (f->directed && f->pool[pidx].n > 8) {
    cf_pool_hub_ensure(f, pidx);
    int h = f->pool_pr[pidx], he = f->pool_pr_e[pidx];
    if (h < 0) {
      h = cf_new_el(f); he = cf_new_el(f);
      f->pool_pr[pidx] = h; f->pool_pr_e[pidx] = he;
      for (int q = 0; q < CF_PRN; q++)
        for (int i = 0; i < f->pr_n[q]; i++) {
          if (!cf_sets_meet(&f->pool[pidx], &f->pool[f->pr_disp[q][i]])) continue;
          int mi = f->pr_mi[q][i];
          cf_flow(f, f->ret_el[mi], h);
          if (q == 21) { int eh = cf_each_hub(f, mi); cf_flow(f, eh, h); cf_flow(f, eh, he); }
        }
    }
    cf_flow(f, h, v);
    cf_store(f, v, he);
    return;
  }
  for (int q = 0; q < CF_PRN; q++)
    for (int i = 0; i < f->pr_n[q]; i++) {
      /* (by index: a flow adds sets, and the pool they go into moves) */
      if (!cf_sets_meet(&f->pool[pidx], &f->pool[f->pr_disp[q][i]])) continue;
      int mi = f->pr_mi[q][i];
      cf_flow(f, f->ret_el[mi], v);
      if (q == 21) {   /* each */
        int eh = cf_each_hub(f, mi);
        cf_flow(f, eh, v); cf_store(f, v, eh);
      }
    }
}
/* a builtin whose value is a scalar no program class is: a comparison, a
   count or size, a conversion to a String, a number or a Symbol, a
   predicate, a match's MatchData (whose groups are Strings). It keeps none
   of its arguments. */
static int cf_scalar_answer(const char *nm) {
  static const char *const names[] = { "==", "!=", "<", "<=", ">", ">=", "<=>", "===", "eql?", "equal?",
    "=~", "!~", "size", "length", "bytesize", "count", "hash", "to_i", "to_f", "to_s", "to_str", "to_sym",
    "inspect", "match", NULL };
  if (!nm) return 0;
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  size_t l = strlen(nm);
  return l > 1 && nm[l - 1] == '?';
}
/* a builtin that answers its receiver's elements (one, or a run of them)
   and keeps none of its arguments: an index or a key is only looked up */
static int cf_element_answer(const char *nm) {
  static const char *const names[] = { "[]", "first", "last", "pop", "shift", "sample", "min", "max",
    "dig", "at", NULL };
  for (int i = 0; nm && names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* What may a container's builtin of the name, or Object's, answer: 0,
   nothing it was handed (or it has no share row); 1, an element of the
   receiver; 2, the receiver too, or a new container of its elements,
   which the walk reads as the receiver. */
static int cf_answers_held(const char *nm, int argc) {
  static const TyKind fams[] = { BOP_ANY_ARRAY, BOP_ANY_HASH, BOP_ANY_RECV };
  int held = 0;
  for (int i = 0; i < 3; i++) {
    int s = bop_share_named(fams[i], nm);
    if (!s || s == BSH_PURE) continue;
    if (s == BSH_FETCH || s == BSH_ITER_FIND || (s == BSH_ELEM_N && !argc) || (s == BSH_ELEM && argc < 2)) held |= 1;
    else return 2;
  }
  return held;
}
/* Is class k a builtin one the program reopens, or a module, which a builtin class may include? */
static int cf_open_class(CF *f, int k) {
  return k >= 0 && k < f->c->nclasses && (is_builtin_reopen_name(f->c->classes[k].name) || comp_class_is_module(f->c, &f->c->classes[k]));
}
/* May a define_method in the body of class k, such a one, have made nm? */
static int cf_open_defines(CF *f, int k, const char *nm) {
  if (!f->dm_open) {
    Compiler *c = f->c;
    f->dm_open = sp_xcalloc((size_t)c->nclasses + 1, 1);
    for (int id = an_calls_named_first(c, "define_method"); id >= 0; id = an_calls_named_next(id)) {
      int b = c->node_cbody && id < f->nnodes ? c->node_cbody[id] : -1;
      if (b >= 0 && b < c->nclasses && cf_open_class(f, b)) f->dm_open[b] = f->dm_open[c->nclasses] = 1;
    }
  }
  return f->dm_open[f->c->nclasses] && (k == f->c->nclasses || f->dm_open[k]) && cf_is_dyn(f, nm);
}
/* Does the program define nm on a builtin class it reopens, or in a module one may include? */
static int cf_open_named(CF *f, const char *nm) {
  if (cf_open_defines(f, f->c->nclasses, nm)) return 1;
  const CFByName *b = cf_byname(f, nm);
  return b->nro > 0 || b->ro_top;
}
/* May self in a method of k, a module or a reopened builtin class, be an Array, a Hash, a Struct or another object that holds elements? Yes where a class
   that mixes k in is one, and where an `extend` of a value, or one of a module no constant names, gives k to any object. */
static int cf_self_fills(CF *f, int k) {
  Compiler *c = f->c;
  if (!f->mod[k]) return !cf_scalar_builtin_class(c, k) && !(cf_open_self(f, k) && sp_streq(c->classes[k].name, "Numeric"));
  const NodeTable *nt = f->nt;
  if (cf_open_self(f, k) || cf_set_of(f, f->self_el[k]) == CF_ALL) return 1;
  const ClsSet *ds = &f->pool[f->desc[k]];
  if (ds->all || ds->os || ds->bv) return 1;
  for (int j = cls_set_next(ds, -1); j >= 0; j = cls_set_next(ds, j)) {
    if (j >= c->nclasses) continue;
    const ClassInfo *ci = &c->classes[j];
    if (cf_open_self(f, j) || ci->ary_root || ci->is_struct || ci->is_singleton_of || class_builtin_parent(c, j) != -116) return 1;   /* (-116: Object) */
  }
  for (int id = an_calls_named_first(c, "extend"); id >= 0; id = an_calls_named_next(id)) {
    int rv = nt_ref(nt, id, "receiver"), an = 0;
    if (nt_kind(nt, id) != NK_CallNode) continue;
    /* (self is a class in a class's body or its own method; a constant may hold a value, `ITEMS.extend(Fill)`) */
    const Scope *sc = comp_scope_of(c, id);
    if (rv < 0 || nt_kind(nt, rv) == NK_SelfNode ? sc && sc->class_id >= 0 && (sc->def_node < 0 || sc->is_cmethod)
                                                 : nt_is_const_ref_kind(nt_kind(nt, rv)) && const_node_class_index(c, rv) >= 0) continue;
    const int *av = nt_call_args(nt, id, &an);
    for (int a = 0; a < an; a++) {
      int m = nt_is_const_ref_kind(nt_kind(nt, av[a])) ? const_node_class_index(c, av[a]) : -1;
      if (m < 0 || comp_mixes_in(c, m, k, 1)) return 1;
    }
  }
  return 0;
}
/* (directed) A method nm of a reopened builtin class or a module, run on recv_el: its self is what recv_el holds, so a
   store into self fills that. Where self is of known classes, only what the two hold is joined. */
static void cf_open_self_meets(CF *f, int v, int recv_el, int k) {
  /* (not `<<` of a module only plain objects mix in, Digest::Instance's, nor a number's `dup`: each joined every
     receiver of a call of the name) */
  if (!f->fills[k]) return;
  int se = f->self_el[k];
  if (cf_set_of(f, se) == CF_ALL) { cf_edge(f, recv_el, se); return; }
  int t = cf_entry(f, -(v + 2), "#os");
  cf_el_obj(f, se);
  cf_load(f, se, t); cf_store(f, recv_el, t);
  cf_load(f, recv_el, t); cf_store(f, se, t);
}
static void cf_open_self_takes(CF *f, int v, int recv_el, const char *nm) {
  if (!f->directed) return;
  const CFByName *b = cf_byname(f, nm);
  for (int i = 0; i < b->nro; i++) cf_open_self_meets(f, v, recv_el, b->ro_k[i]);
  if (!cf_open_defines(f, f->c->nclasses, nm)) return;
  for (int k = 0; k < f->c->nclasses; k++)
    if (cf_open_defines(f, k, nm)) cf_open_self_meets(f, v, recv_el, k);
}
/* Is a builtin container of the name neither filled nor handed on by its call nm? */
static int cf_name_leaves_container(CF *f, const char *nm) {
  static const TyKind fams[] = { BOP_ANY_ARRAY, BOP_ANY_HASH, BOP_ANY_RECV };
  int rows = 0;
  for (int i = 0; i < 3; i++) {
    int s = bop_share_named(fams[i], nm);
    if (s && s != BSH_PURE) return 0;
    rows |= s != 0;
  }
  return (rows || !core_method_name_any(nm)) && !cf_open_named(f, nm);
}
/* May the value of call v, a container something else holds, be filled or handed on? Not where it is dropped, nor as
   the receiver of a call that does neither. */
static int cf_kept_container(CF *f, int v) {
  const NodeTable *nt = f->nt;
  int p = v < f->nnodes && f->par ? f->par[v] : -1;
  if (p < 0) return 1;
  if (nt_kind(nt, p) == NK_StatementsNode) {
    int n = 0; const int *b = nt_arr(nt, p, "body", &n);
    return !n || b[n - 1] == v;
  }
  if (nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != v || nt_ref(nt, p, "block") >= 0) return 1;
  const char *pn = nt_str(nt, p, "name");
  return !pn || !cf_name_leaves_container(f, pn);
}
/* The block of a builtin iterating over an object whose class has an each
   of its own (Enumerable's any?, count, map over it) takes what that each
   yields. (A row that keeps the call's value apart from the receiver no
   longer hands them on through the value's contents.) */
static int cf_set_within(const ClsSet *a, const ClsSet *b);
static int cf_set_covers_every(const CF *f, int pidx) {
  if (f->every < 0 || pidx <= CF_EMPTY) return 0;
  if (pidx == f->every) return 1;
  return f->pool[pidx].n >= f->pool[f->every].n && cf_set_within(&f->pool[f->every], &f->pool[pidx]);
}
static void cf_each_yields(CF *f, int recv_el, int pe) {
  int pidx = cf_set_of(f, recv_el);
  if (pidx == CF_ALL || pidx == CF_EMPTY) return;
  if (f->directed && cf_set_covers_every(f, pidx)) {
    if (f->neach_cls > 0) cf_flow(f, cf_all_user_each_hub(f), pe);
    return;
  }
  /* (the set by its index each step: a flow adds sets, and the pool they
     go into moves) */
  for (int k = cls_set_next(&f->pool[pidx], -1); k >= 0; k = cls_set_next(&f->pool[pidx], k)) {
    if (k < 0 || k >= f->c->nclasses) continue;
    int mi = f->each_mi[k];
    if (mi < 0 || cf_prelude_scope(f, mi)) continue;
    cf_flow(f, cf_each_hub(f, mi), pe);
  }
}
/* May the value at x be an instance of builtin class `core` or of a class below it? Yes unless the set names
   builtin classes and none of them is: every class, a class of the program's (it may be below `core`, or
   reopen it) and no value yet rule nothing out, as cls_fact_may_hold_builtin reads a fact. */
static int cf_may_be_core(CF *f, int x, int core) {
  int ps = x >= 0 ? cf_set_of(f, x) : CF_ALL;
  if (ps == CF_ALL || ps == CF_EMPTY || f->pool[ps].n || f->pool[ps].os) return 1;
  const unsigned long long *sub = cls_bk_subtree(f->c, core);
  for (int i = 0; i < CLS_BK_WORDS; i++) if (f->pool[ps].bk[i] & sub[i]) return 1;
  return 0;
}
/* May `recv[...] = x` put the elements of x into the receiver? An Array's `a[i, n] = x` and `a[i..j] = x` do.
   `a[i] = x` and a Hash's `h[k] = x` keep x whole, as one element. A splat may spread to either form. */
static int cf_index_assign_splices(CF *f, int recv_el, const int *argv, int argc) {
  if (!cf_may_be_core(f, recv_el, CORE_ARRAY)) return 0;
  int n = 0, idx = -1;
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(f->nt, argv[i]);
    if (k == NK_BlockArgumentNode) continue;
    if (k == NK_SplatNode) return 1;
    if (n++ == 0) idx = argv[i];
  }
  return n != 2 || cf_may_be_core(f, idx, CORE_RANGE);
}
/* v's own object, for what a blockless iterator answers. The closed
   walk's objects are its allocation kinds (cf_obj_by_kind), few enough to
   need no cap; the one of v's kind is the one every call-made container
   of it shares, and a Thread's value or a define_method parameter would
   read what was stored there. So the answers of blockless iterators get
   kinds of their own, by the same key. */
static int cf_own_obj(CF *f, int v) {
  if (!CF_CLOSED(f)) return cf_el_obj(f, v);
  char key[176];
  snprintf(key, sizeof key, "#own/%s", nt_type(f->nt, v) ? nt_type(f->nt, v) : "?");
  int o = sp_strint_get(&f->okey, key, -1);
  if (o < 0) { o = cf_new_obj(f); sp_strint_put_copy(&f->okey, key, o, 1024); }
  cf_pts_add(f, v, o);
  return o;
}
/* e into v's own container: v may hold its receiver's or its memo's
   objects too (each answers the receiver, each_with_object the memo), and
   those must not take e. (The unified walk unites them anyway.) */
static void cf_store_own(CF *f, int v, int e) {
  if (f->directed) { int o = cf_own_obj(f, v); cf_edge(f, e, f->obj_cont[o]); }
  else cf_store(f, v, e);
}
/* An element a Hash's iteration answers (find, max_by, first, shift) is a
   pair: a container of its own holding a key and a value, so a read of it
   by any builtin (`fetch`, `reverse`, `values_at`, `to_a`) is one of them */
static void cf_hash_pair(CF *f, int v, int recv_el) {
  if (recv_el < 0 || !cf_may_be_core(f, recv_el, CORE_HASH)) return;
  int t = cf_entry(f, -(v + 2), "#hp");
  cf_load(f, recv_el, t);
  cf_store_own(f, v, t);
}
/* the elements of what the program's conversion cf_proto_ret_names[pi]
   answers, for the classes el may hold: the pair to_h takes apart and a
   block's parameters spread (to_ary, CF_PR_TO_ARY), the keywords a `**`
   hands on (to_hash, CF_PR_TO_HASH) */
static void cf_proto_parts(CF *f, int pi, int el, int u) {
  int pidx = cf_set_of(f, el);
  if (pidx == CF_EMPTY) return;
  if (!f->pr_built) cf_proto_ret_build(f);
  for (int i = 0; i < f->pr_n[pi]; i++)   /* (by index: a load adds sets, and the pool moves) */
    if (pidx == CF_ALL || cf_sets_meet(&f->pool[pidx], &f->pool[f->pr_disp[pi][i]])) cf_load(f, f->ret_el[f->pr_mi[pi][i]], u);
}
/* An iterator called with no block answers what its block would have been
   handed: an Enumerator over the receiver (map, min_by, each_with_object),
   so v holds the receiver's elements (unless it answers the receiver,
   each's, and holds them already: whole), and for a memo row
   (each_with_object) the memo, with the [element, memo] pairs it yields
   as v's own object: it holds itself. An Array's to_h answers its pairs
   taken apart (`[[k, v]].to_h[k]` is v): their elements, and what a
   program's to_ary answers for one. All of it goes into v's own
   container, never into a slot of the walk's own (in the closed walk
   those share one object) nor into the receiver or the memo v holds. */
static void cf_blockless_iter(CF *f, int v, int recv_el, const int *pos, int npos, int whole, int memo, int pairs) {
  int t = cf_entry(f, -(v + 2), "#be");
  cf_load(f, recv_el, t);
  if (!whole) cf_store_own(f, v, t);
  if (pairs) {
    int u = cf_entry(f, -(v + 2), "#bp");
    cf_load(f, t, u);
    cf_proto_parts(f, CF_PR_TO_ARY, t, u);
    cf_store_own(f, v, u);
  }
  if (memo) {
    for (int i = 0; i < npos; i++) cf_store_own(f, v, pos[i]);
    if (f->directed) { int o = cf_own_obj(f, v); int pe = cf_entry(f, -(v + 2), "#bm"); cf_pts_add(f, pe, o); cf_store_own(f, v, pe); }
  }
}
/* the class-fact rule of one share kind (bop_share_kinds): what the
   call's value is made of; known cleared for a kind with no rule */
static void cf_each_yields(CF *f, int recv_el, int pe);
static int cf_member_el(CF *f, int x, const char *name);
/* What `*a` spreads, into el: the elements of an Array or a Hash, and, where
   a may hold one of the program's classes or instances, the value itself (a
   Class object has no to_a, so `[*K]` is [K]) and what the to_a of each
   class it may be answers: one the program defines, a Struct's members, or
   what its each yields. */
static void cf_splat_to_a(CF *f) {
  CFShared *sh = f->sh;
  Compiler *c = f->c;
  int ncl = c->nclasses;
  if (sh->to_a_made == ncl + 1) return;
  free(sh->to_a_mi); free(sh->to_a_cm); free(sh->to_a_rd);
  sh->to_a_mi = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->to_a_cm = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->to_a_rd = sp_xcalloc((size_t)ncl + 1, 1);
  for (int k = 0; k < ncl; k++) {
    sh->to_a_mi[k] = comp_method_in_chain(c, k, "to_a", NULL);
    sh->to_a_cm[k] = comp_cmethod_in_chain(c, k, "to_a", NULL);
    sh->to_a_rd[k] = (unsigned char)(comp_reader_in_chain(c, k, "to_a", NULL) != 0);
  }
  sh->to_a_made = ncl + 1;
}
enum { CF_SPL_LOAD, CF_SPL_FLOW, CF_SPL_ALL, CF_SPL_END };
static void cf_spl_op(CF *f, int op, int x) {
  if (op == CF_SPL_LOAD || op == CF_SPL_FLOW) {   /* (each element once a plan: the classes of a set share most) */
    if (x < 0) return;
    if (x >= f->cspl_seen) {
      int had = f->cspl_seen;
      SP_VEC_ENSURE(f->spl_seen, f->cspl_seen, x + 1, 256);
      memset(f->spl_seen + had, 0, sizeof *f->spl_seen * (size_t)(f->cspl_seen - had));
    }
    unsigned st = f->spl_stamp * 2 + (op == CF_SPL_FLOW);
    if (f->spl_seen[x] == st + 1) return;
    f->spl_seen[x] = st + 1;
  }
  SP_VEC_ENSURE(f->spl_ops, f->cspl_ops, f->nspl_ops + 2, 64);
  f->spl_ops[f->nspl_ops++] = op;
  f->spl_ops[f->nspl_ops++] = x;
}
/* The steps of a splat of a value of set rs, made at its first ask: for each class the set holds, what its to_a
   answers (one the program defines, an attr_reader's, a method_missing's), a Struct's members, every class where an
   each that tells nothing answers it, and a Class object's own to_a */
static int cf_splat_plan(CF *f, int rs) {
  if (rs < f->cspl_at && f->spl_at[rs]) return f->spl_at[rs] - 1;
  Compiler *c = f->c;
  const CFShared *sh = f->sh;
  int at = f->nspl_ops;
  f->spl_stamp++;
  /* (the set by its index each step, as cf_each_yields reads it) */
  for (int k = cls_set_next(&f->pool[rs], -1); k >= 0; k = cls_set_next(&f->pool[rs], k)) {
    if (k >= c->nclasses) {   /* (a Class object, with a to_a of its own) */
      int cm = sh->to_a_cm[k - c->nclasses];
      if (cm >= 0) cf_spl_op(f, CF_SPL_LOAD, f->ret_el[cm]);
      continue;
    }
    int tm = sh->to_a_mi[k], em = f->each_mi[k];
    if (sh->to_a_rd[k]) {   /* (an attr_reader's, a Struct member's) */
      cf_spl_op(f, CF_SPL_LOAD, cf_member_el(f, k, "to_a"));
      if (tm < 0 || cf_prelude_scope(f, tm)) continue;
    }
    if (tm >= 0 && !cf_prelude_scope(f, tm)) { cf_spl_op(f, CF_SPL_LOAD, f->ret_el[tm]); continue; }
    /* (a method_missing may answer to_a) */
    if (tm < 0 && f->mm_mi[k] >= 0) cf_spl_op(f, CF_SPL_LOAD, f->ret_el[f->mm_mi[k]]);
    if (c->classes[k].is_struct) {
      for (int m = 0; m < c->classes[k].nreaders; m++) cf_spl_op(f, CF_SPL_FLOW, cf_member_el(f, k, c->classes[k].readers[m]));
      continue;
    }
    /* (an each the prelude makes, or one nothing else calls, which is left
       out of the walk, tells nothing of what a to_a built on it answers: a
       Set's, an Enumerable's) */
    if (em >= 0 && (f->dead[em] || cf_prelude_scope(f, em))) { cf_spl_op(f, CF_SPL_ALL, -1); break; }
  }
  cf_spl_op(f, CF_SPL_END, -1);
  if (rs >= f->cspl_at) {
    int had = f->cspl_at;
    SP_VEC_ENSURE(f->spl_at, f->cspl_at, rs + 1, 256);
    memset(f->spl_at + had, 0, sizeof *f->spl_at * (size_t)(f->cspl_at - had));
  }
  f->spl_at[rs] = at + 1;
  return at;
}
static void cf_splat_parts(CF *f, int a, int el) {
  cf_load(f, a, el);
  int rs = a >= 0 ? cf_set_of(f, a) : CF_ALL;
  if (rs == CF_ALL || rs == CF_EMPTY || f->pool[rs].n == 0) return;
  Compiler *c = f->c;
  cf_flow(f, a, el);
  CFByName *b = cf_byname(f, "to_a");
  if (b->versioned)   /* (which of its bodies runs depends on when) */
    for (int i = 0; i < b->n; i++) cf_load(f, f->ret_el[b->mi[i]], el);
  cf_each_yields(f, a, el);
  cf_splat_to_a(f);
  for (int i = cf_splat_plan(f, rs); f->spl_ops[i] != CF_SPL_END; i += 2) {
    int op = f->spl_ops[i], x = f->spl_ops[i + 1];
    if (op == CF_SPL_LOAD) cf_load(f, x, el);
    else if (op == CF_SPL_FLOW) cf_flow(f, x, el);
    else { cf_all(f, el); return; }
  }
}
/* Does the Array literal or yield at v spread a value? What it spreads is
   read by its set (cf_splat_parts), so each round visits it, as a call */
static int cf_has_splat(const NodeTable *nt, int v) {
  int n = 0;
  const int *a = nt_kind(nt, v) == NK_ArrayNode ? nt_arr(nt, v, "elements", &n) : nt_call_args(nt, v, &n);
  return a && nt_argv_has(nt, a, n, NT_ARG_SPLAT);
}
/* The values of the return, next or break at v, into what it answers, to.
   Several, or a splat, are an Array that holds them, which v itself stands
   for as an Array literal does: `return 1, K` then `m.fetch(1)` is K. They
   flow on as themselves too, for the reads that take a value's own set. */
static void cf_jump_values(CF *f, int v, const int *av, int an, int to) {
  const NodeTable *nt = f->nt;
  if (an >= 2 || nt_argv_has(nt, av, an, NT_ARG_SPLAT)) {
    cf_add_set(f, v, cf_bv_nil_set(f, CORE_ARRAY));
    if (f->directed) cf_el_obj(f, v);
    for (int i = 0; i < an; i++) {
      if (nt_kind(nt, av[i]) != NK_SplatNode) { cf_store(f, v, av[i]); continue; }
      cf_share(f, v, nt_ref(nt, av[i], "expression"));
      if (cf_splat_spreads(nt, av[i])) cf_store(f, v, cf_splat_el(f, av[i]));
    }
    cf_flow(f, v, to);
  }
  for (int i = 0; i < an; i++) cf_flow(f, nt_kind(nt, av[i]) == NK_SplatNode ? nt_ref(nt, av[i], "expression") : av[i], to);
}
/* The value of the proc the call hands on (`&pr`), among argv or at blk, into recv_el's containers. */
static void cf_keeps_proc_value(CF *f, int recv_el, const int *argv, int argc, int blk) {
  const NodeTable *nt = f->nt;
  if (blk < 0 && argc > 0 && argv[argc - 1] < f->nnodes) blk = argv[argc - 1];
  int e = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  if (e < 0 || nt_kind(nt, e) == NK_SymbolNode) return;
  cf_proc_value_ready(f, e);
  cf_store(f, recv_el, e);
}
static void cf_share_kind_rule(CF *f, int sh, int v, int recv_el, const int *pos, int npos, int blk, int has_blk, int splices, int *known) {
  switch (sh) {
  case BSH_PURE: case BSH_ITER_FRESH:
    cf_add_set(f, v, cf_bv_set(f));
    break;
  case BSH_FROZEN: case BSH_RECV: case BSH_ITER: case BSH_ITER_SELF: case BSH_ITER_FRESH_RECV: case BSH_ITER_MAP_BANG:
    cf_flow(f, recv_el, v);
    if (sh == BSH_ITER_MAP_BANG && has_blk) cf_store(f, recv_el, blk);
    break;
  case BSH_STORE_LAST: case BSH_STORE_ALL: case BSH_STORE_TAIL: case BSH_MERGE:
    /* (the rows tell the String a store keeps from the index or the key it
       copies; a class fact keeps the key as an element too, `h[k] = v`, so
       every argument is stored) */
    cf_flow(f, recv_el, v);
    for (int i = 0; i < npos; i++) {
      if (sh == BSH_MERGE) { cf_share(f, recv_el, pos[i]); cf_share(f, v, pos[i]); }
      else cf_store(f, recv_el, pos[i]);
    }
    if (sh == BSH_MERGE) {
      cf_add_set(f, v, cf_bv_set(f)); cf_share(f, v, recv_el);
      /* concat, update, merge! and replace put the arguments' elements
         into the receiver's own objects, not only into the answer's
         (`a.concat([B.new]); a[0]` is a B) */
      int t = cf_entry(f, -(v + 2), "#mg");
      for (int i = 0; i < npos; i++) cf_load(f, pos[i], t);
      cf_store(f, recv_el, t);
    }
    /* `a[i, n] = [x]` and `a[i..j] = [x]` put the elements of the last argument into the receiver */
    else if (npos > 0 && splices) {
      int t = cf_entry(f, -(v + 2), "#as");
      cf_load(f, pos[npos - 1], t);
      cf_store(f, recv_el, t);
    }
    break;
  case BSH_ELEM: case BSH_ITER_FIND:
    cf_load(f, recv_el, v); cf_add_set(f, v, cf_elem_nil_set(f, recv_el));
    break;
  case BSH_ELEM_N:
    cf_load(f, recv_el, v); cf_add_set(f, v, cf_elem_nil_set(f, recv_el)); cf_share(f, v, recv_el);
    break;
  case BSH_FETCH:
    cf_load(f, recv_el, v); cf_add_set(f, v, cf_elem_nil_set(f, recv_el));
    if (npos >= 2) cf_flow(f, pos[npos - 1], v);
    if (has_blk) cf_flow(f, blk, v);
    break;
  case BSH_SUB: case BSH_ITER_SEL: case BSH_ITER_SUB:
    cf_add_set(f, v, cf_bv_set(f)); cf_share(f, v, recv_el);
    /* group_by's keys are the block's values; each_slice and each_cons
       with a block answer the receiver */
    if (sh == BSH_ITER_SUB) cf_flow(f, recv_el, v);
    if (sh == BSH_ITER_SUB && has_blk) {
      /* (into the answer's own container, not the receiver's it may be) */
      if (f->directed) { int o = cf_el_obj(f, v); cf_edge(f, blk, f->obj_cont[o]); }
      else cf_store(f, v, blk);
    }
    break;
  case BSH_FLATTEN: {
    cf_add_set(f, v, cf_bv_set(f)); cf_share(f, v, recv_el);
    /* the nested containers' elements too, at any depth */
    int t = cf_entry(f, -(v + 2), "#fl");
    cf_load(f, recv_el, t);
    cf_load(f, t, t);
    if (f->directed) { int o = cf_el_obj(f, v); cf_load(f, t, f->obj_cont[o]); }
    else cf_load(f, t, v);
    /* what a to_ary of the program's answers, and the containers nested in it */
    CFByName *b = cf_byname(f, "to_ary");
    for (int i = 0; i < b->n; i++)
      if (!cf_prelude_scope(f, b->mi[i])) { cf_share(f, v, f->ret_el[b->mi[i]]); cf_load(f, f->ret_el[b->mi[i]], t); }
    break;
  }
  case BSH_ITER_MAP: {
    /* (a new Array -- map, flat_map, filter_map, grep -- or Hash -- to_h,
       transform_values -- of exactly that class, whatever the receiver's;
       no Class object. The Enumerator a lazy one answers is added below.) */
    unsigned long long bk[CLS_BK_WORDS] = { 0 };
    cf_bk_bit(bk, CORE_ARRAY); cf_bk_bit(bk, CORE_HASH);
    cf_add_set(f, v, cf_bset_mask(f, 1, 0, 0, bk));
    if (has_blk) {
      cf_store(f, v, blk);
      /* to_h takes the pair the block answers apart, flat_map the Array:
         the value's elements are stored too (a plain map's are not, which
         only widens its elements) */
      int t = cf_entry(f, -(v + 2), "#mv");
      cf_load(f, blk, t);
      cf_store(f, v, t);
    }
    break;
  }
  case BSH_ITER_MEMO0: case BSH_ITER_MEMO1: case BSH_SUM:
    for (int i = 0; i < npos; i++) cf_flow(f, pos[i], v);
    if (has_blk) cf_flow(f, blk, v);
    if (sh == BSH_SUM) { cf_load(f, recv_el, v); cf_add_set(f, v, cf_bv_set(f)); }
    break;
  case BSH_ITER_THEN: case BSH_EXEC:
    if (has_blk) cf_flow(f, blk, v); else cf_all(f, v);
    break;
  case BSH_ARGS: case BSH_LAST: case BSH_CLAMP: case BSH_ARRAY_OF:
    for (int i = 0; i < npos; i++) { cf_flow(f, pos[i], v); if (sh == BSH_ARGS || sh == BSH_ARRAY_OF) { cf_store(f, v, pos[i]); cf_share(f, v, pos[i]); } }
    if (sh == BSH_CLAMP) {
      cf_flow(f, recv_el, v);
      /* (a Range bound holds its ends: `5.clamp(1.0..3.0)` answers 3.0) */
      for (int i = 0; i < npos; i++) cf_load(f, pos[i], v);
    }
    if (sh == BSH_ARGS || sh == BSH_ARRAY_OF) cf_add_set(f, v, cf_bv_set(f));
    break;
  default:
    *known = 0;
  }
}
/* Is the call plain: no block, no Symbol (a method a builtin may call by
   name), no splat? Only then is the answer by kind. A block keeps today's
   rule: its parameters take what the call's value is united with, and a
   receiver built by a method the compiler supplies (ThreadGroup's
   __groups) reaches them only that way. */
static int cf_plain_builtin_call(CF *f, const int *argv, int argc, int blk) {
  const NodeTable *nt = f->nt;
  if (blk >= 0) return 0;
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(nt, argv[i]);
    if (k == NK_SymbolNode || k == NK_BlockArgumentNode || k == NK_SplatNode) return 0;
  }
  return 1;
}
/* `&blk` handed to a builtin, where blk is the block parameter of a method
   that only calls it (cf_collect_blk_local, which can't tell an Array's
   `map(&blk)` from a program's): the literal blocks its callers give bind to
   its yields (cf_bind_block), and no program method makes those, so what the
   builtin yields is anything, as for a parameter that isn't only called.
   Of any other method, the builtin's yields are its own too: what a
   builtin with a known receiver hands a literal block (an element, the
   receiver, an argument, a builtin value) reaches its yield arguments,
   which an Enumerable method on its class reads (cf_each_yields); with
   recv_el -1 (a receiver that can be anything) they are anything. */
static void cf_blk_local_to_builtin(CF *f, int e, int recv_el, const int *argv, int argc) {
  if (e < 0 || nt_kind(f->nt, e) != NK_LocalVariableReadNode) return;
  int om = cf_owner_def(f, e, 1, NULL);
  const char *en = nt_str(f->nt, e, "name");
  if (om < 0 || !en || !f->c->scopes[om].blk_param || !sp_streq(en, f->c->scopes[om].blk_param)) return;
  if ((f->blk_local && f->blk_local[om]) || recv_el < 0) {
    for (int y = 0; y < CF_YARGS; y++) cf_all(f, cf_yarg_el(f, om, y));
    /* (directed: and the very containers it yields, which a store in the block fills) */
    if (!f->directed || recv_el < 0) return;
  }
  for (int y = 0; y < CF_YARGS; y++) {
    int ye = cf_yarg_el(f, om, y);
    cf_load(f, recv_el, ye);
    cf_flow(f, recv_el, ye);
    cf_each_yields(f, recv_el, ye);
    cf_add_set(f, ye, cf_bk_any(f));
    for (int q = 0; q < argc; q++) {
      NodeKind ak = nt_kind(f->nt, argv[q]);
      if (ak == NK_BlockArgumentNode || ak == NK_SymbolNode) continue;
      cf_flow(f, ak == NK_SplatNode ? nt_ref(f->nt, argv[q], "expression") : argv[q], ye);
    }
  }
}
/* a proc handed to a builtin as its block (`a.map(&pr)`, `Hash.new(&pr)`):
   the builtin calls it with its receiver or the receiver's elements, its
   arguments, a memo the proc e answered, or a value the runtime holds. In
   the unified walk each of those is anything, for a store into the proc's
   parameter may fill it. */
static void cf_builtin_proc_args(CF *f, int e, int recv_el, const int *argv, int argc) {
  if (!f->directed) {
    if (recv_el >= 0) cf_all(f, recv_el);
    for (int i = 0; i < argc; i++)
      if (nt_kind(f->nt, argv[i]) != NK_BlockArgumentNode)
        cf_all(f, nt_kind(f->nt, argv[i]) == NK_SplatNode ? nt_ref(f->nt, argv[i], "expression") : argv[i]);
    return;
  }
  if (f->dynarg < 0) return;
  cf_edge(f, e, f->dynarg);
  if (recv_el >= 0) { cf_edge(f, recv_el, f->dynarg); cf_load(f, recv_el, f->dynarg); }
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(f->nt, argv[i]);
    if (k == NK_BlockArgumentNode) continue;
    int a = k == NK_SplatNode ? nt_ref(f->nt, argv[i], "expression") : argv[i];
    cf_edge(f, a, f->dynarg);
    cf_load(f, a, f->dynarg);
  }
  if (f->rtc >= 0) cf_edge(f, f->rtc, f->dynarg);
}
/* a resume's or a transfer's arguments are what the fiber's Fiber.yield
   answers, or its block's parameters at the first: the channel (anything
   in the unified walk) */
static void cf_resume_args(CF *f, const int *argv, int argc) {
  if (!CF_CLOSED(f)) { cf_all(f, f->fiber_ch); return; }
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(f->nt, argv[i]);
    if (k == NK_BlockArgumentNode) continue;
    if (k == NK_SplatNode) cf_load(f, nt_ref(f->nt, argv[i], "expression"), f->fiber_ch);
    else cf_flow(f, argv[i], f->fiber_ch);
  }
}
/* Does the one parameter of call v's block take only the elements of its
   receiver recv_el, not the receiver itself? So in a directed walk when
   the receiver can only be an Array (no class of the program's, no Class
   object, no other builtin class, listed or not) and nm is an Array or
   Enumerable iterator that yields each element alone, as long as the
   program does not define nm or `each` (which Enumerable's iterators call)
   in a runtime class or module it reopens. Then `rules.each { |rule|
   rule.check(x) }` does not take the rules Array into `rule`, where a
   builtin call on `rule` that no row covers would store x into the rules
   Array, and so into `rule` again.
   The receiver is still handed on while the Arrays it holds have no
   elements yet: a parameter that takes nothing reads as a block that never
   runs, which the container alias groups do not take as such (a local the
   block writes would join one, and its assignment copy). The walk
   revisits the call each round and the sets only grow, so a receiver that
   later may be something else, or that is never filled, binds it then. */
static int cf_array_elem_param(CF *f, int v, int recv_el, const char *nm) {
  static const char *const names[] = { "each", "map", "collect", "select", "filter", "reject", "find", "detect",
    "find_all", "any?", "all?", "none?", "one?", "flat_map", "collect_concat", "filter_map", "sort_by",
    "min_by", "max_by", "group_by", "partition", "find_index", "index", "take_while", "drop_while",
    "each_entry", "count", "uniq", NULL };
  if (!f->directed || !nm || recv_el < 0 || recv_el >= f->nel || f->ptop[recv_el]) return 0;
  int known = 0;
  for (int i = 0; names[i] && !known; i++) known = sp_streq(nm, names[i]);
  if (!known) return 0;
  int rs = cf_set_of(f, recv_el);
  if (rs == CF_ALL || rs == CF_EMPTY) return 0;
  const ClsSet *s = &f->pool[rs];
  if (s->all || s->n || s->os || s->pr || s->bc) return 0;
  int array = 0;
  for (int k = 0; k <= CLS_BK_OTHER; k++) {
    if (!cls_bk_has(s, k)) continue;
    if (k != CORE_ARRAY) return 0;
    array = 1;
  }
  if (!array || cf_open_answers(f, v, nm) || cf_open_answers(f, v, "each")) return 0;
  for (int i = 0; i < f->npts[recv_el]; i++) {
    int o = f->pts[recv_el][i];
    if (o >= 0 && o < f->nobj && !f->obj_str[o] && f->obj_cont[o] >= 0 && cf_set_of(f, f->obj_cont[o]) != CF_EMPTY) return 1;
  }
  /* (Arrays with no elements yet, which a store the walk has still to reach may fill, `members.each` where
     `Box.new(members).v[0] = self` fills it through a reader: held back, as a builtin's answer is, until the
     rounds change nothing, and handed on only then. Handed on at once, the parameter kept the Array beside the
     elements that came later, and a local the block wrote from it joined the Array's alias group) */
  if (f->npts[recv_el] && f->phase < 2) { f->pending++; return 2; }
  return 0;
}
/* what a builtin is handed, the runtime has seen: it may hand it to a
   method it calls back (rvis, a protocol method's parameters) */
static void cf_runtime_sees(CF *f, int recv_el, const int *argv, int argc, int blk) {
  const NodeTable *nt = f->nt;
  if (f->rvis < 0) return;
  if (recv_el >= 0) cf_edge(f, recv_el, f->rvis);
  for (int i = 0; i < argc; i++) cf_edge(f, argv[i], f->rvis);
  /* and what its block answers (sort_by compares the keys, uniq hashes them) */
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_edge(f, blk, f->rvis);
  else if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode && nt_ref(nt, blk, "expression") >= 0)
    cf_edge(f, nt_ref(nt, blk, "expression"), f->rvis);
}
/* May element x be any class, or nothing yet (the walk visits the call again
   once a value reaches it)? */
static int cf_identity_any(CF *f, int x) {
  int s = x >= 0 ? cf_set_of(f, x) : CF_EMPTY;
  return s == CF_EMPTY || s == CF_ALL || cf_set_covers_every(f, s);
}
/* enum.to_set is Set.new(enum.to_a) once the program has the set package's
   Set (analyze.c, LR_TO_SET, which runs after these facts): its answer is
   one of Set's instances, so a poly call on it keeps Set's arms. Read as
   only a builtin value, `[[1, 1]].map { |a| a.to_set }[0].size` left Set
   out of the receiver's classes (cls_fact_excludes) and answered NoMethodError
   (Kilau K-044). So is a call a to_set of the program's answers, which may be
   made after the call has run. A superset is safe: it only adds a class a poly
   receiver may hold, and where the rewrite declines the call stays the
   builtin's. */
static void cf_to_set_value(CF *f, int v, const char *nm, int argc) {
  if (v < 0 || !nm || argc || !sp_streq(nm, "to_set")) return;
  int sk = comp_builtin_class_named(f->c, "Set");
  if (sk >= 0 && sk < f->c->nclasses) cf_add_set(f, v, f->desc[sk]);
}
/* the set of a Time the runtime makes: a builtin value of class Time and no
   Class object, or an instance of a class of the program's below Time */
static int cf_time_set(CF *f) {
  if (f->time_set) return f->time_set;
  Compiler *c = f->c;
  int b = cf_tb(f, 1), tk = comp_core_class(c, CORE_TIME);
  for (int k = 0; k < c->nclasses; k++)
    if (c->has_arysub && c->classes[k].ary_root > 0 && c->classes[k].ary_time) cf_tb_bit(f, b, k);
  int s = cf_union(f, cf_pool_tb(f, b, 0, 0), cf_bset(f, 1, 0, 0, CORE_TIME));
  if (tk >= 0 && tk < c->nclasses) s = cf_union(f, s, f->desc[tk]);
  return f->time_set = s;
}
/* May code of the program answer a call of nm on a builtin value, with an
   answer the walk may not see: a method_missing of a builtin class it
   reopens, a method or a reader it gives one, by itself or through a module,
   or an alias in any class? (`class String; attr_accessor :local` is a
   method there, whose body reads the value where the walk does not look;
   `class Fiber; alias local resume` answers what the builtin does.) */
static int cf_open_answer_unbound(CF *f, const char *nm) {
  for (int i = 0; i < f->nopen; i++) if (f->mm_mi[f->open[i]] >= 0) return 1;
  const CFByName *b = cf_byname(f, nm);
  if (b->nro || b->ro_top) return 1;
  for (int i = 0; i < b->nrd; i++) if (cf_open_class(f, b->rd[i]) || cf_open_self(f, b->rd[i])) return 1;
  for (int k = 0; k < f->c->nclasses; k++) {
    const ClassInfo *ci = &f->c->classes[k];
    for (int i = 0; i < ci->naliases; i++) if (sp_streq(ci->alias_new[i], nm)) return 1;
  }
  return cf_open_defines(f, f->c->nclasses, nm);
}
static void cf_builtin_rule(CF *f, int v, int recv_el, const int *argv, int argc, int blk, const char *nm) {
  const NodeTable *nt = f->nt;
  unsigned nf = nm ? cf_byname_slot(f, nm)->nflags : 0;
  /* a builtin that answers a Proc: a conversion, a currying, a Hash's
     default proc, and a composition of a Proc */
  if (v >= 0 && nm) {
    int rs = recv_el >= 0 ? cf_set_of(f, recv_el) : CF_EMPTY;
    if (sp_streq(nm, "to_proc") || sp_streq(nm, "curry") || sp_streq(nm, "default_proc") ||
        ((sp_streq(nm, ">>") || sp_streq(nm, "<<")) && rs != CF_EMPTY && (rs == CF_ALL || f->pool[rs].pr)))
      cf_add_set(f, v, cf_proc_set(f));
  }
  if (nm && is_identity_query(nm) && cf_plain_builtin_call(f, argv, argc, blk)) {
    /* an identity query (`equal?`, `object_id`) calls no method of its
       operands' and keeps neither, so one that may be any class
       (`e.receiver.equal?(x)` in each_with_index) does not make the runtime
       see every class. One of known classes is still handed on: a call the
       walk does not follow may reach its methods (a method_missing's). */
    if (!cf_identity_any(f, recv_el)) cf_runtime_sees(f, recv_el, NULL, 0, -1);
    for (int i = 0; i < argc; i++) if (!cf_identity_any(f, argv[i])) cf_runtime_sees(f, argv[i], NULL, 0, -1);
  }
  else cf_runtime_sees(f, recv_el, argv, argc, blk);
  /* a String subclass's encode answers an instance of the receiver's class */
  if (v >= 0 && recv_el >= 0 && nm && f->c->has_arysub && sp_streq(nm, "encode") &&
      comp_strsub_encode_builtin(f->c)) cf_flow(f, recv_el, v);
  /* a Hash's first, shift, find, max_by, ... answer one of its pairs (BOPF_PAIR) */
  if (v >= 0 && nm && bop_answers_pair(BOP_ANY_HASH, nm, argc, blk >= 0)) cf_hash_pair(f, v, recv_el);
  /* Exception#cause is the exception being handled when this one was
     raised: one of any class, not its receiver's */
  if (nm && sp_streq(nm, "cause") && argc == 0) cf_add_set(f, v, f->exc_set);
  /* sock.recvmsg's answer holds the Socket::AncillaryData the runtime made of
     each control message (LR_RECVMSG) */
  if (v >= 0 && nm && (sp_streq(nm, "recvmsg") || sp_streq(nm, "recvmsg_nonblock"))) {
    int ak = comp_class_at_ruby_path(f->c, "Socket::AncillaryData");
    if (ak >= 0 && ak < f->c->nclasses) {
      int el = cf_entry(f, -(v + 2), "#cm");
      cf_add_set(f, v, cf_bv_nil_set(f, CORE_ARRAY));
      cf_add_set(f, el, f->own[ak]);
      cf_store(f, v, el);
    }
  }
  cf_to_set_value(f, v, nm, argc);
  /* (directed) Thread#value is what the thread's block answered, which was
     handed to the runtime (cf_poison_class_call) */
  if (nm && sp_streq(nm, "value") && argc == 0 && CF_CLOSED(f) && f->rtc >= 0) cf_edge(f, f->rtc, v);
  /* ...and in a walk with no runtime holder, any class: UncaughtThrowError#value
     is what an uncaught throw handed on, which an open walk does not follow.
     Read as a builtin call's value it had no class, and `e.value.show` on a
     thrown object raised NoMethodError for a method its class has */
  else if (nm && sp_streq(nm, "value") && argc == 0 && !CF_CLOSED(f)) cf_all(f, v);
  /* KeyError#key is the key a fetch was handed, which the runtime has seen;
     in a walk with no holder of that, any class */
  if (nm && sp_streq(nm, "key") && argc == 0 && cf_may_be_core(f, recv_el, CORE_EXCEPTION)) {
    if (f->rvis >= 0) cf_edge(f, f->rvis, v); else cf_all(f, v);
  }
  if (cf_plain_builtin_call(f, argv, argc, blk)) {
    /* a builtin's `name` is never its receiver: Module's, Method's,
       Thread's and Encoding's answer a String, a Symbol or nil, and a
       NameError's the name it was made with (nerr_name). Read as an
       unknown builtin's answer, which may be its receiver,
       `ancestors.map { |a| proxy(a.name) }` handed proxy the Class objects
       ancestors lists. (An OpenStruct reads it as its member.) */
    int nrs = recv_el >= 0 ? cf_set_of(f, recv_el) : CF_ALL;
    if (nm && sp_streq(nm, "name") && argc == 0 && nrs != CF_ALL && (nrs == CF_EMPTY || !f->pool[nrs].os)) {
      unsigned long long bk[CLS_BK_WORDS] = { 0 };
      cf_bk_bit(bk, CORE_STRING); cf_bk_bit(bk, CORE_SYMBOL);
      cf_add_set(f, v, cf_bset_mask(f, 1, 0, 0, bk));
      cf_flow(f, f->nerr_name, v);
      return;
    }
    if (nf & CF_NF_SCALAR) {
      cf_add_set(f, v, cf_op_set(f, nm));
      /* an OpenStruct reads such a name as its member (ostruct_member_name),
         whose value is one of its contents (an OpenStruct of a parsed
         document's, `doc.size.max`) */
      int rs = recv_el >= 0 ? cf_set_of(f, recv_el) : CF_EMPTY;
      if (rs != CF_EMPTY && (rs == CF_ALL || f->pool[rs].os) && ostruct_member_name(nm)) cf_load(f, recv_el, v);
      return;
    }
    /* a name only Time answers, of its instances or of its class
       (is_time_answer_name): a Time, never the receiver or an argument as
       they came. Read as an unknown builtin's, `Time.utc(y, m)` was
       whatever its arguments may be, and `x.getutc` whatever x may be.
       The answer shares what the receiver holds (the zone object it was
       made with). An OpenStruct, which a program has only where it
       requires ostruct, reads the name as its member. */
    if ((nf & CF_NF_TIME) && !cf_open_answer_unbound(f, nm)) {
      cf_add_set(f, v, cf_time_set(f));
      if (recv_el >= 0) {
        cf_share(f, v, recv_el);
        int rs = sp_feature_required("ostruct") ? cf_set_of(f, recv_el) : CF_EMPTY;
        if (rs != CF_EMPTY && (rs == CF_ALL || f->pool[rs].os)) cf_load(f, recv_el, v);
      }
      return;
    }
    if (nf & CF_NF_ELEM) {
      cf_load(f, recv_el, v);
      /* A pair a Hash's iteration or zip answers is folded into its key and
         its value (it holds no elements of its own), so a read of it, by any
         name, answers one of them: the receiver, where it may hold the
         program's objects. A run of it, `pair.last(1)`, holds them in a
         container of the answer's own. */
      int frs = recv_el >= 0 ? cf_set_of(f, recv_el) : CF_ALL;
      int folded = frs == CF_ALL || (frs != CF_EMPTY && f->pool[frs].n > 0);
      int index_read = sp_streq(nm, "[]");
      /* (a Proc's [] is its call: its set is its value's, and a pair a
         Hash's iteration answers is its key and its value, whose `[1]` is
         one of them. A receiver that is only a builtin and no Proc is a
         container: its read answers its elements, not itself, or every
         container read out of another was the container itself, and a store
         into a row reached every read of the table, #10520. Its answer may
         still be a run of them, `a[0, 2]` or `a[1..]`, a container of its
         own holding the receiver's, as `last(2)` below) */
      if (index_read) {
        int rs = recv_el >= 0 ? cf_set_of(f, recv_el) : CF_ALL;
        if (rs == CF_ALL || (rs != CF_EMPTY && (f->pool[rs].pr || f->pool[rs].n > 0))) {
          cf_flow(f, recv_el, v);
        }
        else cf_share(f, v, recv_el);
      }
      /* no other element read answers its receiver (the receiver flowing
         on made the container one of its own elements, and a store into
         the answer, `scopes.last[k] = v`, a store into the container,
         #10016). A run of elements, `last(2)`, is a container of its own
         holding the receiver's, and so is the pair a Hash's first, min,
         max and shift answer. */
      else if (argc > 0 || sp_streq(nm, "first") || sp_streq(nm, "min") || sp_streq(nm, "max") || sp_streq(nm, "shift"))
        if (!sp_streq(nm, "dig") && !sp_streq(nm, "at")) cf_share(f, v, recv_el);
      if (folded && !index_read) {
        if (argc > 0 && bop_share_named(BOP_ANY_ARRAY, nm) == BSH_ELEM_N) cf_store_own(f, v, recv_el);
        else cf_flow(f, recv_el, v);
      }
      /* dig reads through the containers it finds, to any depth */
      if (f->directed && sp_streq(nm, "dig")) cf_load(f, v, v);
      cf_add_set(f, v, cf_elem_nil_set(f, recv_el));
      cf_protocol_returns(f, v, recv_el);
      return;
    }
  }
  /* (directed) the answer may be a container of its own, of what it was
     built from or of builtin values */
  if (f->directed) { int o = cf_el_obj(f, v); if (o >= 0) cf_add_set(f, f->obj_cont[o], cf_bv_set(f)); }
  /* an operator of a builtin: a builtin value (a number, a bool, a new
     container of the operands' elements), never the operand itself; `<<`
     answers the receiver with the argument added. A user class's coerce
     can hand the operation to the program's own operator of the name. */
  if (nf & CF_NF_BOP) {
    int shl = sp_streq(nm, "<<");
    cf_add_set(f, v, cf_op_set(f, nm));
    if (shl) cf_flow(f, recv_el, v);
    /* a composition `g >> h` of a Proc or a Method is a Proc that answers h's value (its element stands for it, as
       a lambda's does), as `g << h` answers g's, the receiver's above */
    int rs = recv_el >= 0 ? cf_set_of(f, recv_el) : CF_EMPTY;
    if (!shl && is_shift_op(nm) && argc == 1 && rs != CF_EMPTY && (rs == CF_ALL || f->pool[rs].pr)) cf_flow(f, argv[0], v);
    cf_share(f, v, recv_el);
    for (int i = 0; i < argc; i++) {
      NodeKind k = nt_kind(nt, argv[i]);
      if (k == NK_BlockArgumentNode || k == NK_SymbolNode) continue;
      int a = k == NK_SplatNode ? nt_ref(nt, argv[i], "expression") : argv[i];
      cf_share(f, v, a);
      if (shl) cf_store(f, recv_el, a);
      cf_protocol_returns(f, v, a);
    }
    if (cf_byname(f, "coerce")->n) {
      CFByName *b = cf_byname(f, nm);
      for (int i = 0; i < b->n; i++) if (!cf_prelude_scope(f, b->mi[i])) cf_flow(f, f->ret_el[b->mi[i]], v);
    }
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
    return;
  }
  /* The share rows of the builtin-op table (bop_share_kinds: Object's,
     String's, Array's and Hash's rows) say what a builtin of
     the name answers: a value of its own (PURE: split, to_s), the receiver
     (RECV, each, the stores), an element (ELEM, find, fetch), a container
     of elements (SUB, select, flatten), of the block's values (map), the
     memo (inject), the block's value (then), an argument (p, clamp). Only
     the stores put an argument into the receiver. */
  int kinds[4], nk = bop_share_kinds(nm, kinds, 4), known = nk > 0;
  int pos[64], npos = 0, spl = -1;
  for (int i = 0; i < argc && npos < 64; i++) {
    NodeKind k = nt_kind(nt, argv[i]);
    if (k == NK_BlockArgumentNode || k == NK_SymbolNode) continue;
    if (k != NK_SplatNode) { pos[npos++] = argv[i]; continue; }
    /* a splat's arguments are the elements of the Array it spreads
       (`a.push(*[B.new])` stores a B, `a.concat(*[[B.new]])` a B's
       container), one slot for every splat of the call */
    if (spl < 0) { spl = cf_entry(f, -(v + 2), "#sp"); pos[npos++] = spl; }
    cf_flow(f, cf_splat_el(f, argv[i]), spl);
  }
  int has_blk = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode;
  int splices = nm && is_index_assign(nm) && cf_index_assign_splices(f, recv_el, argv, argc);
  for (int i = 0; i < nk && known; i++) cf_share_kind_rule(f, kinds[i], v, recv_el, pos, npos, blk, has_blk, splices, &known);
  /* (map!(&pr) and fill(&pr) keep what the proc answers) */
  int keeps_blk = 0;
  for (int i = 0; i < nk; i++) keeps_blk |= kinds[i] == BSH_ITER_MAP_BANG || kinds[i] == BSH_FILL;
  if (keeps_blk && !has_blk) cf_keeps_proc_value(f, recv_el, argv, argc, blk);
  /* an iterator may answer an Enumerator, whatever its row says it answers (`[].each` with no block is not the
     receiver, `lazy` and `chunk` are Enumerators with one), and so do to_enum and lazy */
  int enumer = nm && (is_enumerator_maker(nm) || is_lazy_name(nm));
  /* (with a block, a new container of the block's values -- map, to_h -- is an Enumerator only as a Lazy's;
     `&:sym` is a block too) */
  int sym_blk = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode && nt_kind(nt, nt_ref(nt, blk, "expression")) == NK_SymbolNode;
  for (int i = 0; i < argc && !sym_blk; i++)
    sym_blk = nt_kind(nt, argv[i]) == NK_BlockArgumentNode && nt_kind(nt, nt_ref(nt, argv[i], "expression")) == NK_SymbolNode;
  int map_not_lazy = (has_blk || sym_blk) && !cf_may_be_core(f, recv_el, CORE_ENUMERATOR_LAZY);
  for (int i = 0; i < nk && known && !enumer; i++)
    enumer = kinds[i] >= BSH_ITER && kinds[i] <= BSH_ITER_THEN && !(kinds[i] == BSH_ITER_MAP && map_not_lazy);
  if (enumer) cf_add_set(f, v, cf_bset_mask(f, 0, 0, 0, cls_bk_subtree(f->c, CORE_ENUMERATOR)));
  if (enumer && blk < 0) {
    int whole = 0, memo = 0;
    for (int i = 0; i < nk && known; i++) {
      if (kinds[i] == BSH_ITER_MEMO0 || kinds[i] == BSH_ITER_MEMO1) memo = 1;
      if (kinds[i] == BSH_FROZEN || kinds[i] == BSH_RECV || kinds[i] == BSH_ITER || kinds[i] == BSH_ITER_SELF ||
          kinds[i] == BSH_ITER_FRESH_RECV || kinds[i] == BSH_ITER_MAP_BANG) whole = 1;
    }
    /* an Array's to_h takes the values apart as [key, value] pairs (its
       row says so: IRF_PAIRS); a Hash's elements are its keys and values
       already, and an empty set has none yet */
    int pairs = iter_row_pairs(BOP_ANY_ARRAY, nm) && cf_set_of(f, recv_el) != CF_EMPTY && cf_may_be_core(f, recv_el, CORE_ARRAY);
    cf_blockless_iter(f, v, recv_el, pos, npos, whole, memo, pairs);
  }
  /* a fetch answers its default or its block's value for a missing key
     (`h.fetch(:z, C)`, `a.delete(x) { }`), not only an element */
  for (int i = 0; i < nk && known; i++)
    if (kinds[i] == BSH_FETCH) { if (argc >= 2) cf_flow(f, argv[argc - 1], v); if (has_blk) cf_flow(f, blk, v); }
  /* a find answers what its if-none argument's call does where no element
     is found: a Proc's value (its element stands for it), or a `call` the
     program defines */
  if (known && npos > 0 && (sp_streq(nm, "find") || sp_streq(nm, "detect"))) {
    cf_flow(f, pos[0], v);
    CFByName *b = cf_byname(f, "call");
    for (int i = 0; i < b->n; i++) cf_flow(f, f->ret_el[b->mi[i]], v);
    for (int i = 0; i < b->ncm; i++) cf_flow(f, f->ret_el[b->cmi[i]], v);
  }
  /* a Hash's store answers the value it is handed, not the Hash its row
     says keeps it */
  if (known && sp_streq(nm, "store") && npos > 0) cf_flow(f, pos[npos - 1], v);
  /* flatten! puts the nested containers' elements, at any depth, into the
     receiver's own objects */
  if (sp_streq(nm, "flatten!")) {
    int t = cf_entry(f, -(v + 2), "#fb");
    cf_load(f, recv_el, t);
    cf_load(f, t, t);
    CFByName *ta = cf_byname(f, "to_ary");
    for (int i = 0; i < ta->n; i++) if (!cf_prelude_scope(f, ta->mi[i])) cf_load(f, f->ret_el[ta->mi[i]], t);
    cf_store(f, recv_el, t);
  }
  /* dig reads through the containers it finds, to any depth */
  if (known && f->directed && sp_streq(nm, "dig")) cf_load(f, v, v);
  /* the block's value becomes a parameter only as inject's memo (sum's
     too); a name no row covers keeps the old rule, an iteration dropping
     its block's values aside (each_with_index's `Thread.pass` tail is no
     element) */
  int blk_memo = !known && !(nf & CF_NF_DROPS_BLK);
  for (int i = 0; known && i < nk; i++)
    if (kinds[i] == BSH_ITER_MEMO0 || kinds[i] == BSH_ITER_MEMO1 || kinds[i] == BSH_SUM) blk_memo = 1;
  /* (whatever the row, the builtin may call back on what it was handed) */
  if (known) {
    cf_protocol_returns(f, v, recv_el);
    for (int i = 0; i < npos; i++) cf_protocol_returns(f, v, pos[i]);
  }
  if (!known) {
    /* any other: the value may be the receiver, its contents or an argument,
       and shares the receiver's contents; an argument may be stored into the
       receiver */
    cf_flow(f, recv_el, v);
    cf_load(f, recv_el, v);
    if (f->directed && sp_streq(nm, "dig")) cf_load(f, v, v);   /* to any depth */
    cf_share(f, v, recv_el);
    cf_add_set(f, v, cf_bv_set(f));
    cf_protocol_returns(f, v, recv_el);
    for (int i = 0; i < npos; i++) cf_protocol_returns(f, v, pos[i]);
  }
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(nt, argv[i]);
    if (k == NK_BlockArgumentNode) {
      int e = nt_ref(nt, argv[i], "expression");
      if (e >= 0 && nt_kind(nt, e) == NK_SymbolNode) {
        const char *sym = nt_str(nt, e, "value");
        if (!sym || sp_streq(sym, "new") || sp_streq(sym, "allocate") || cf_opaque_name(sym)) cf_all(f, v);
        else { CFByName *b = cf_byname(f, sym); for (int q = 0; q < b->n; q++) { cf_flow(f, f->ret_el[b->mi[q]], v); cf_store(f, v, f->ret_el[b->mi[q]]); } }
      }
      else { cf_proc_value_ready(f, e); cf_unite(f, v, e); cf_builtin_proc_args(f, e, recv_el, argv, argc); }
      continue;
    }
    if (k == NK_SymbolNode) {
      /* `reduce(:m)`, `inject(seed, :m)`: an element, the seed, or what m
         answers on the memo (m's parameter takes the elements, cf_collect_dyn) */
      if (is_reduce_alias(nm)) {
        cf_load(f, recv_el, v);
        for (int j = 0; j < i; j++) cf_flow(f, argv[j], v);
        const char *sym = nt_str(nt, argv[i], "value");
        if (sym) { CFByName *b = cf_byname(f, sym); for (int q = 0; q < b->n; q++) cf_flow(f, f->ret_el[b->mi[q]], v); }
      }
      /* `to_enum(:m)`: the Enumerator yields what m yields, so its values
         are m's yield arguments (as each's are, cf_protocol_returns) */
      if (i == 0 && (sp_streq(nm, "to_enum") || sp_streq(nm, "enum_for"))) {
        CFByName *b = cf_byname(f, nt_str(nt, argv[i], "value"));
        for (int q = 0; q < b->n; q++)
          for (int y = 0; y < CF_YARGS; y++) { int ye = cf_yarg_el(f, b->mi[q], y); cf_flow(f, ye, v); cf_store(f, v, ye); }
      }
      continue;
    }
    if (known) continue;   /* the row said where the argument goes */
    int a = k == NK_SplatNode ? nt_ref(nt, argv[i], "expression") : argv[i];
    cf_flow(f, a, v);
    cf_store(f, recv_el, a);
    /* (and its elements: `concat`, `merge`), through the answer's own
       container in directed mode */
    if (f->directed) { int o = cf_el_obj(f, v); cf_load(f, a, f->obj_cont[o]); cf_store(f, recv_el, f->obj_cont[o]); }
    else cf_share(f, recv_el, a);
  }
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
    /* (a row said what becomes of the block's value) */
    /* (Array.new answers a new Array holding the block's values: the
       values are its elements, not it, or a table built of rows is each of
       its rows, #10520) */
    if (!known && !(nf & CF_NF_DROPS_BLK)) {
      int nr = v >= 0 && v < f->nnodes ? nt_ref(nt, v, "receiver") : -1;
      NodeKind nrk = nr >= 0 ? nt_kind(nt, nr) : NK_NONE;
      int arr_new = (nt_is_const_ref_kind(nrk)) && is_array_new(nt_str(nt, nr, "name"), nm);
      if (!arr_new) cf_flow(f, blk, v);
      cf_store(f, v, blk);
    }
    int body = nt_ref(nt, blk, "body");
    const char *names[64];
    int n = cf_all_param_names(f, blk, names, 64, NULL);
    /* `[[a, b]].each { |x, y| }`: an element that is an Array is spread
       over the parameters, so each takes that element's elements too; one
       element of the block's own holds what a parameter takes whole */
    int asp = -1;
    if (cf_block_autosplats(f, blk)) {
      asp = cf_entry(f, -(blk + 2), "#as");
      cf_load(f, recv_el, asp);
      cf_flow(f, recv_el, asp);
      cf_each_yields(f, recv_el, asp);
    }
    /* (an element that is an object of a class with a to_ary of the
       program's is spread as what that answers: `[pt].each { |x, y| }`) */
    int asp_parts = -1;
    if (asp >= 0) {
      int e1 = cf_entry(f, -(blk + 2), "#ae");
      cf_load(f, recv_el, e1);
      asp_parts = cf_entry(f, -(blk + 2), "#ap");
      cf_proto_parts(f, CF_PR_TO_ARY, e1, asp_parts);
    }
    /* (the one parameter of an element iterator on what can only be an
       Array takes an element, not the Array: cf_array_elem_param) */
    int elem_only = n == 1 && asp < 0 && !blk_memo && cf_block_one_plain_param(f, blk) ? cf_array_elem_param(f, v, recv_el, nm) : 0;
    for (int i = 0; i < n; i++) {
      int pe = cf_lv(f, body >= 0 ? body : blk, names[i]);
      if (asp >= 0 && pe >= 0) { cf_load(f, asp, pe); cf_flow(f, asp_parts, pe); }
      /* an element, the receiver, an argument (a memo, an initial value),
         the block's own value (an accumulator); bound from those, not from
         the call's value, which a row may keep apart from the receiver
         (count answers an Integer, then its block's value) */
      cf_load(f, recv_el, pe);
      if (!elem_only) cf_flow(f, recv_el, pe);
      if (blk_memo) cf_flow(f, blk, pe);
      cf_each_yields(f, recv_el, pe);
      /* (with no receiver, what a class's or Kernel's builtin hands its
         block is its own: `Hash.new { |h, k| }`, `File.open { |io| }`) */
      /* what an iterator hands its block besides the elements and the receiver
         (an index, a pair, a slice, a yielder) is a builtin value of a class the
         rows do not state: any builtin */
      cf_add_set(f, pe, cf_bk_any(f));
      for (int q = 0; q < argc; q++) {
        NodeKind ak = nt_kind(nt, argv[q]);
        if (ak == NK_BlockArgumentNode || ak == NK_SymbolNode) continue;
        cf_flow(f, ak == NK_SplatNode ? nt_ref(nt, argv[q], "expression") : argv[q], pe);
      }
    }
    /* a destructuring parameter takes the same as a whole, through an
       element of its own (one per such parameter), and its names are
       bound from that (cf_bind_destructured) */
    { const char *dn[64]; int poss[64], dpe[64]; unsigned char splats[64];
      int nd = cf_destructured_params(f, blk, dn, poss, splats, 64);
      for (int i = 0; i < nd; i++) {
        int j = 0;
        while (j < i && poss[j] != poss[i]) j++;
        if (j < i) dpe[i] = dpe[j];
        else {
          char tag[24]; snprintf(tag, sizeof tag, "#dp%d", poss[i]);
          int pe = dpe[i] = cf_entry(f, -(blk + 2), tag);   /* one per parameter, held across the rounds */
          cf_load(f, recv_el, pe);
          cf_flow(f, recv_el, pe);
          if (blk_memo) cf_flow(f, blk, pe);
          cf_each_yields(f, recv_el, pe);
          cf_add_set(f, pe, cf_bk_any(f));
          for (int q = 0; q < argc; q++) {
            NodeKind ak = nt_kind(nt, argv[q]);
            if (ak == NK_BlockArgumentNode || ak == NK_SymbolNode) continue;
            cf_flow(f, ak == NK_SplatNode ? nt_ref(nt, argv[q], "expression") : argv[q], pe);
          }
        }
        cf_bind_destructured(f, blk, dn[i], dpe[i], splats[i]);
      } }
  }
  else if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) {
    int e = nt_ref(nt, blk, "expression");
    if (e >= 0 && nt_kind(nt, e) == NK_SymbolNode) {
      const char *sym = nt_str(nt, e, "value");
      if (!sym || sp_streq(sym, "new") || sp_streq(sym, "allocate") || cf_opaque_name(sym)) cf_all(f, v);
      else { CFByName *b = cf_byname(f, sym); for (int q = 0; q < b->n; q++) { cf_flow(f, f->ret_el[b->mi[q]], v); cf_store(f, v, f->ret_el[b->mi[q]]); } }
    }
    else { cf_proc_value_ready(f, e); cf_unite(f, v, e); cf_builtin_proc_args(f, e, recv_el, argv, argc); cf_blk_local_to_builtin(f, e, recv_el, argv, argc); }
  }
  (void)nm;
}

/* a user method target: its value, its parameters, its block; 0 for a
   method the compiler supplies, which answers as the builtin it is */
static int cf_user_target(CF *f, int v, int mi, const int *argv, int argc, int blk) {
  if (mi < 0) return 0;
  if (cf_prelude_scope(f, mi)) {
    /* The compiler's own answer, which the caller takes as the builtin's.
       (directed) A class the compiler supplies whole (ThreadGroup) runs its
       body too: what it hands back (state the class keeps, __groups) is
       the same object at each call, which the builtin's answer, one per
       call, is not. A runtime class or module the prelude reopens
       (Enumerable, Comparable) stays the builtin's: its methods run for
       any receiver, so their bodies see every class, and their values
       would hand that on (each_with_index's Enumerator held every class,
       and every `|n, i|` over it was every class). */
    Scope *ps = &f->c->scopes[mi];
    int k = ps->class_id;
    /* (a class supplied whole keeps state of its own, ThreadGroup's
       @threads; a reopening of a runtime class or module declares none. A
       class method the compiler gives a runtime class, Socket.getifaddrs,
       runs for that class alone: its body's value is the call's) */
    int whole = k >= 0 && k < f->c->nclasses && !f->mod[k] &&
                (!cf_open_self(f, k) || f->c->classes[k].nivars > 0 || ps->is_cmethod);
    if (whole) {
      if (v >= 0) cf_flow(f, f->ret_el[mi], v);
      cf_bind_args(f, mi, argv, argc);
      cf_bind_block(f, mi, blk);
    }
    /* (Numeric's, of builtins/numeric.rb, runs for the program's subclasses: `-x`, `+x` and `x.nonzero?` answer the
       receiver or what the class's own operators do, where the builtin of the name answers a number or a bool. With no
       such subclass in the program, the builtin's answer is the call's) */
    else if (v >= 0 && k >= 0 && !ps->is_cmethod && k == comp_core_class(f->c, CORE_NUMERIC)) {
      const ClsSet *d = &f->pool[f->desc[k]];
      int i = cls_set_next(d, -1);
      while (i >= 0 && f->c->classes[i].core_slot >= 0) i = cls_set_next(d, i);
      if (d->all || i >= 0) cf_flow(f, f->ret_el[mi], v);   /* (all: more classes than the unified walk keeps, cf_pool) */
    }
    return 0;
  }
  if (v >= 0) cf_flow(f, f->ret_el[mi], v);
  cf_bind_args(f, mi, argv, argc);
  cf_bind_block(f, mi, blk);
  return 1;
}

/* member name's element in the Struct or Data x */
static int cf_member_el(CF *f, int x, const char *name) {
  const char *ivn = ivar_name_of(name);
  return cf_entry(f, f->fam[x], ivn);
}
/* a keyword list's or a Hash literal's pairs into x's members: by the Symbol
   key that names one, or into every member */
static void cf_member_pairs(CF *f, int x, int hash) {
  const NodeTable *nt = f->nt;
  ClassInfo *k = &f->c->classes[x];
  int en = 0; const int *els = nt_arr(nt, hash, "elements", &en);
  for (int e = 0; e < en; e++) {
    int dsplat = nt_kind(nt, els[e]) == NK_AssocSplatNode;
    int key = nt_kind(nt, els[e]) == NK_AssocNode ? nt_ref(nt, els[e], "key") : -1;
    const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    int val = nt_ref(nt, els[e], "value");
    if (val < 0) continue;
    if (kn) { cf_flow(f, val, cf_member_el(f, x, kn)); continue; }
    for (int r = 0; r < k->nreaders; r++) {
      int me = cf_member_el(f, x, k->readers[r]);
      cf_flow(f, val, me);
      if (dsplat) cf_load(f, val, me);
    }
  }
}
/* the arguments the builtin initialize of a Struct or Data x stores: the
   members in order, or by keyword; a splat, a computed key or a `**` may
   reach any member, a splat and a `**` with what they hold; a positional
   argument after a splat may reach any member. A Struct's keywords are one
   positional Hash after a positional argument or with keyword_init: false. */
static void cf_member_args(CF *f, int x, const int *argv, int argc) {
  const NodeTable *nt = f->nt;
  ClassInfo *k = &f->c->classes[x];
  int p = 0, after_splat = 0;
  for (int i = 0; i < argc; i++) {
    NodeKind ak = nt_kind(nt, argv[i]);
    if (ak == NK_BlockArgumentNode) continue;
    if (ak == NK_SplatNode) {
      /* (the splatted value itself too: cf_splat_parts flows it only where it
         may hold one of the program's classes) */
      int sx = nt_ref(nt, argv[i], "expression"), t = cf_splat_el(f, argv[i]);
      for (int r = 0; r < k->nreaders; r++) { int me = cf_member_el(f, x, k->readers[r]); cf_flow(f, sx, me); cf_flow(f, t, me); }
      after_splat = 1;
      continue;
    }
    int kwh = ak == NK_KeywordHashNode;
    /* a keyword_init Struct given one positional: a Hash is its keywords,
       as CRuby's Struct#initialize takes a lone Hash (the constant form is
       rewritten to them, desugar_kw_init_hash_new; a class value's `new`
       tells a Hash at run time): a literal's Symbol keys name the members,
       any other value it may hold reaches every member, as a `**` does. Any
       other argument raises and stores nothing. Taken as the first member's
       value, the Hash typed that member, and the keyword it named was
       unboxed into a Hash slot: nil. */
    if (!kwh && k->is_struct && !k->is_data && k->kw_init > 0 && argc == 1 && !after_splat) {
      if (ak == NK_HashNode) cf_member_pairs(f, x, argv[i]);
      else {
        for (int r = 0; r < k->nreaders; r++) {
          int me = cf_member_el(f, x, k->readers[r]);
          cf_flow(f, argv[i], me);
          cf_load(f, argv[i], me);
        }
      }
      p++;
      continue;
    }
    /* (after an empty splat the keywords still go by name) */
    int by_name = kwh && (k->is_data || (k->kw_init != -1 && p == 0));
    int as_hash = kwh && !k->is_data && (k->kw_init == -1 || p > 0 || after_splat);
    if (!kwh || as_hash) {
      if (after_splat) { for (int r = 0; r < k->nreaders; r++) cf_flow(f, argv[i], cf_member_el(f, x, k->readers[r])); }
      else if (p < k->nreaders) cf_flow(f, argv[i], cf_member_el(f, x, k->readers[p]));
      p++;
    }
    if (!by_name) continue;
    cf_member_pairs(f, x, argv[i]);
  }
}
/* a bare `super` in method mi of a Struct or Data x hands on mi's
   parameters: the positional ones in order, the keywords by name, what a
   rest or a **rest holds to any member */
static void cf_member_params(CF *f, int x, int mi) {
  Scope *m = &f->c->scopes[mi];
  ClassInfo *k = &f->c->classes[x];
  int p = 0, after_rest = 0;
  for (int i = 0; i < m->nparams; i++) {
    int pe = cf_param_el(f, mi, i);
    if (pe < 0) continue;
    if (i == m->rest_idx || i == m->kwrest_idx) {
      for (int r = 0; r < k->nreaders; r++) cf_load(f, pe, cf_member_el(f, x, k->readers[r]));
      if (i == m->rest_idx) after_rest = 1;
      continue;
    }
    if (cf_param_is_kw(f, m, i)) { cf_flow(f, pe, cf_member_el(f, x, m->pnames[i])); continue; }
    if (after_rest) { for (int r = 0; r < k->nreaders; r++) cf_flow(f, pe, cf_member_el(f, x, k->readers[r])); continue; }
    if (p < k->nreaders) cf_flow(f, pe, cf_member_el(f, x, k->readers[p]));
    p++;
  }
}

/* The initialize methods a `new` of class x may run, each of which a
   construction binds (cplan_new_initializers), into ms[0..VER_MAX_ARMS):
   how many. Where the plan cannot list them all, the table's and those it
   could: a flow into each of them is a flow into every one there is. */
static int cf_inits(Compiler *c, int x, int *ms) {
  int whole;
  return cplan_new_initializers(c, x, ms, VER_MAX_ARMS, &whole);
}

static int cf_inits_cached(CF *f, int x, const int **out) {
  CFShared *sh = f->sh;
  if (sh->init_n[x] < 0) {
    int whole;
    sh->init_n[x] = cplan_new_initializers(f->c, x, sh->init_mi[x], VER_MAX_ARMS, &whole);
  }
  *out = sh->init_mi[x];
  return sh->init_n[x];
}

static int cf_new_cm_cached(CF *f, int x) {
  CFShared *sh = f->sh;
  if (sh->new_cm[x] == -2) sh->new_cm[x] = comp_cmethod_in_chain(f->c, x, "new", NULL);
  return sh->new_cm[x];
}

/* Does class x answer `nm` with the `new` every class has, which an alias in its singleton class or an ancestor's
   took (`class << self; alias make new; end`)? */
static int cf_alias_builds(Compiler *c, int x, const char *nm) {
  int builtin = 0;
  const char *t = comp_resolve_cm_alias_ex(c, x, nm, &builtin);
  return builtin == 2 && t && is_new_name(t);
}

#define CF_UT_CAP 256
static int cf_user_target_once(CF *f, int v, int mi, const int *argv, int argc, int blk, int *seen, int *res, int *n);

/* `X.new(...)`: an instance of the user class X, initialized by each
   initialize it may run. Optional ut_mi/ut_r/nut deduplicate `def self.new`
   and init_seen/ninit_seen deduplicate `initialize` across wide class sets. */
static void cf_construct_ut(CF *f, int v, int x, const int *argv, int argc, int blk, const char *nm,
                            int *ut_mi, int *ut_r, int *nut, int *init_seen, int *ninit_seen) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  cf_add_set(f, v, f->own[x]);
  /* an instance of a builtin class the program reopens, or of a subclass of Array, Hash or String, is a builtin
     value whose contents the runtime fills */
  if (cf_container_class(c, x) || is_builtin_reopen_name(c->classes[x].name)) cf_add_set(f, v, cf_bk_any(f));
  /* an instance of a subclass of Array or Hash is a container whose
     contents the walk does not follow (its own methods fill it through
     self) */
  if (cf_object_container_class(c, x)) cf_untracked_container(f, v);
  ClassInfo *k = &c->classes[x];
  int cn = sp_streq(nm, "new") ? cf_new_cm_cached(f, x) : -1;
  int forwarded = 0;
  if (cn >= 0) {
    int hit = ut_mi ? cf_user_target_once(f, v, cn, argv, argc, blk, ut_mi, ut_r, nut)
                    : cf_user_target(f, v, cn, argv, argc, blk);
    /* The synthetic rest of a self.new(...) forwarding to super loses
       the classes of nested elements. Also flow the caller's arguments
       directly to the initializers this construction may reach. */
    if (hit) {
      forwarded = nt_int(nt, c->scopes[cn].def_node, "fwd_new_super", 0);
      /* (a def made after a run of the call: its initialize takes them there) */
      if (!forwarded && (v < 0 || c->scopes[cn].def_node < 0 || elab_def_before_call(c, v, c->scopes[cn].def_node))) return;
    }
  }
  if (sp_streq(nm, "allocate")) return;
  const int *ms = NULL;
  int ni = cf_inits_cached(f, x, &ms);
  for (int i = 0; i < ni; i++) {
    int m = ms[i];
    if (init_seen) {
      int dup = 0;
      for (int j = 0; j < *ninit_seen && !dup; j++) dup = init_seen[j] == m;
      if (dup) continue;
      if (*ninit_seen < 256) init_seen[(*ninit_seen)++] = m;
    }
    if (forwarded == 2) cf_all_params(f, m);
    cf_user_target(f, -1, m, argv, argc, blk);
  }
  if (ni > 0) return;
  if (k->is_struct || k->is_data) cf_member_args(f, x, argv, argc);
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
}

/* May `x.new` run class x's own method_missing: a class of its chain hides `new`, or an undef of the name is about? */
static int cf_new_missing(Compiler *c, int x) {
  if (x < 0 || x >= c->nclasses || comp_cmethod_in_chain(c, x, "method_missing", NULL) < 0) return 0;
  if (elab_name_has_undef(c, "new")) return 1;
  for (int k = x, d = 0; k >= 0 && k < c->nclasses && d <= c->nclasses; k = c->classes[k].parent, d++)
    if (elab_history_vis_word(c, k, 1, "new")) return 1;
  return 0;
}
static void cf_construct(CF *f, int v, int x, const int *argv, int argc, int blk, const char *nm) {
  /* (the call is rewritten to the hook's once these facts are solved, and keeps the fact: its value is what that gives) */
  if (v >= 0 && is_new_name(nm) && cf_new_missing(f->c, x)) cf_all(f, v);
  cf_construct_ut(f, v, x, argv, argc, blk, nm, NULL, NULL, NULL, NULL, NULL);
}

/* `self.new` (or `allocate`) at v in a class method of class cid: an
   instance of cid or of a class below it, the one the method runs for, each
   built as `X.new` builds it. A bare super that builds so (zsuper_of, its
   method) hands initialize that method's parameters, by position */
static void cf_self_new(CF *f, int v, int cid, const int *argv, int argc, int blk, const char *nm, int zsuper_of) {
  Compiler *c = f->c;
  int dsi = f->desc[cid];   /* (by index: a construction adds sets, and the pool moves) */
  cf_add_set(f, v, dsi);
  if (f->pool[dsi].all) { for (int i = 0; i < argc; i++) cf_all(f, argv[i]); return; }
  int was_draining = f->draining;
  f->draining = 1;
  int ut_mi[CF_UT_CAP], ut_r[CF_UT_CAP], nut = 0, init_seen[256], ninit = 0;
  for (int i = cls_set_next(&f->pool[dsi], -1); i >= 0; i = cls_set_next(&f->pool[dsi], i)) {
    cf_construct_ut(f, -1, i, argv, argc, blk, nm, ut_mi, ut_r, &nut, init_seen, &ninit);
    const int *ms = NULL;
    int ni = zsuper_of >= 0 ? cf_inits_cached(f, i, &ms) : 0;
    for (int q = 0; q < ni; q++) {
      const Scope *s = &c->scopes[zsuper_of], *ts = &c->scopes[ms[q]];
      for (int p = 0; p < s->nparams && p < ts->nparams; p++) cf_flow(f, cf_param_el(f, zsuper_of, p), cf_param_el(f, ms[q], p));
    }
  }
  f->draining = was_draining;
  if (!was_draining) cf_drain(f);
}

/* `d.with(k: v)` on a Data x: a new instance, initialized as `new`
   initializes one from the given keywords and the receiver's other
   members, which each initialize of x's it may run takes as keywords */
static void cf_data_with(CF *f, int v, int x, const int *argv, int argc) {
  Compiler *c = f->c;
  ClassInfo *k = &c->classes[x];
  if (v >= 0) cf_add_set(f, v, f->own[x]);
  int ms[VER_MAX_ARMS], ni = cf_inits(c, x, ms);
  if (ni <= 0) { cf_member_args(f, x, argv, argc); return; }
  for (int q = 0; q < ni; q++) {
    int init = ms[q];
    cf_bind_args(f, init, argv, argc);
    Scope *m = &c->scopes[init];
    for (int r = 0; r < k->nreaders; r++) {
      int me = cf_member_el(f, x, k->readers[r]);
      for (int i = 0; i < m->nparams; i++)
        if (m->pnames[i] && sp_streq(m->pnames[i], k->readers[r]) && cf_param_is_kw(f, m, i)) cf_flow(f, me, cf_param_el(f, init, i));
      if (m->kwrest_idx >= 0) cf_store(f, cf_param_el(f, init, m->kwrest_idx), me);
    }
  }
}
/* `s[i] = v` on a Struct x: v is in the member a Symbol, a String or an
   Integer names, else in any member */
static void cf_struct_aset(CF *f, int x, const int *argv, int argc) {
  const NodeTable *nt = f->nt;
  ClassInfo *k = &f->c->classes[x];
  if (argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode) {
    int an = nt_ref(nt, argv[0], "expression");
    for (int r = 0; r < k->nreaders; r++) cf_load(f, an, cf_member_el(f, x, k->readers[r]));
    return;
  }
  if (argc != 2) return;
  NodeKind ik = nt_kind(nt, argv[0]);
  const char *kn = ik == NK_SymbolNode ? nt_str(nt, argv[0], "value") : ik == NK_StringNode ? nt_str(nt, argv[0], "content") : NULL;
  if (!kn && ik == NK_IntegerNode) {
    long long i = nt_int(nt, argv[0], "value", 0);
    if (i < 0) i += k->nreaders;
    if (i >= 0 && i < k->nreaders) kn = k->readers[i];
  }
  int is_splat = nt_kind(nt, argv[1]) == NK_SplatNode;
  int src = is_splat ? nt_ref(nt, argv[1], "expression") : argv[1];
  for (int r = 0; r < k->nreaders; r++)
    if (!kn || sp_streq(kn, k->readers[r])) {
      int me = cf_member_el(f, x, k->readers[r]);
      cf_flow(f, src, me);
      if (is_splat) cf_load(f, src, me);
    }
}

/* the call on a receiver whose classes are known (set pidx, not every
   class): each class's method, reader or writer; the builtin answer where
   one has none */
/* The value of a call on an instance of a native class (a `native_struct`
   with `native_method` bindings): the binding's declared answer, a builtin
   value for a String, a number, a bool or nil (`:string`, `:nstring`,
   `:int`, ...), the receiver itself for `:self`, anything for `:any`. A
   name no binding takes answers as Object's method would when it is one
   whose answer is a builtin (`nil?`, `==`, `to_s`), else anything. */
/* What a native binding answers when its declaration does not tell (`:any`,
   a name it does not declare): a value the runtime holds (#8837), which
   in the directed walk is the runtime object's contents, the call's
   arguments handed to it first (the C side may keep them and give them
   back); every class in the unified one */
static void cf_native_runtime_value(CF *f, int v) {
  if (!f->directed || f->rtc < 0) { cf_all(f, v); return; }
  if (v >= 0 && v < f->nnodes && nt_kind(f->nt, v) == NK_CallNode) {
    int an; const int *av = nt_call_args(f->nt, v, &an);
    for (int i = 0; i < an; i++) {
      NodeKind k = nt_kind(f->nt, av[i]);
      cf_escape(f, k == NK_SplatNode ? nt_ref(f->nt, av[i], "expression") : av[i]);
    }
  }
  cf_edge(f, f->rtc, v);
}
static void cf_native_answer(CF *f, int v, int recv_el, int k, const char *nm, int argc) {
  Compiler *c = f->c;
  int m = comp_native_method_find(c, k, nm, argc, 0);
  if (m < 0) {
    /* (a name only Time answers is no method of the object: it raises) */
    if (cf_scalar_answer(nm) || is_time_answer_name(nm)) cf_add_set(f, v, cf_bv_set(f));
    else cf_native_runtime_value(f, v);
    return;
  }
  const char *ret = c->native_methods[m].ret;
  if (!ret || !*ret) { cf_add_set(f, v, cf_bv_set(f)); return; }   /* no value: nil */
  if (sp_streq(ret, "self")) { cf_flow(f, recv_el, v); return; }
  TyKind t = native_spec_to_ty(ret);
  if (sp_streq(ret, "string?") || sp_streq(ret, "int?") || sp_streq(ret, "float?") ||
      (!ty_is_untyped(t))) { cf_add_set(f, v, cf_bv_set(f)); return; }
  cf_native_runtime_value(f, v);
}

/* The value of a call on a native class or module itself (`SQL.sqlite3_column_int(stmt, i)`,
   `Lib.new(...)`): an ffi_func answers a C value, a builtin (a number, a
   String, a pointer), a native_new an instance of the class, and a name no
   binding takes answers as a Class's method would. Every such call used
   to answer anything, and the Row it filled held every class (#8837). A
   native_func declared `:runtime` (Fluxpinel.eval_with, .call) answers what
   the runtime may hand back, as a native_method of no type does: an object
   the program handed it, or one a method of such an object made. */
static void cf_native_class_answer(CF *f, int v, int x, const char *nm, int argc) {
  Compiler *c = f->c;
  const char *cn = x >= 0 && x < c->nclasses ? c->classes[x].name : NULL;
  for (int i = 0; cn && i < c->n_native_funcs; i++)
    if (c->native_funcs[i].mod && sp_streq(c->native_funcs[i].mod, cn) && sp_streq(c->native_funcs[i].name, nm)) {
      if (c->native_funcs[i].runtime_ret) cf_native_runtime_value(f, v);
      else cf_add_set(f, v, cf_bv_set(f));
      return;
    }
  if (comp_native_method_find(c, x, nm, argc, 1) >= 0) { cf_add_set(f, v, f->own[x]); return; }
  if (cf_scalar_answer(nm) || is_time_answer_name(nm)) { cf_add_set(f, v, cf_bv_set(f)); return; }
  cf_native_runtime_value(f, v);
}

static int cf_poison_class_call(CF *f, int v, const char *key, const char *nm, const int *argv, int argc, int blk) {
  const NodeTable *nt = f->nt;
  if (!key || !cf_poison_const(key)) return 0;
  /* its value, and its block's parameters, come from anywhere; its
     arguments are only stored (a Fiber's yield hands them to a resume,
     whose value is one of these). Fiber.yield answers what a resume
     passes: the channel, which a resume with arguments makes anything
     (the enumerators the compiler makes resume with none). */
  if (key && sp_streq(key, "Fiber") && sp_streq(nm, "yield")) {
    cf_flow(f, f->fiber_ch, v);
    /* (directed) its arguments are what the resume answers: the runtime's */
    if (CF_CLOSED(f) && f->rtc >= 0)
      for (int i = 0; i < argc; i++) {
        NodeKind k = nt_kind(nt, argv[i]);
        if (k != NK_BlockArgumentNode) cf_escape(f, k == NK_SplatNode ? nt_ref(nt, argv[i], "expression") : argv[i]);
      }
    return 1;
  }
  /* Thread.current is one object for the walk, whose [] and []= the
     builtin rules read as a container's: what the program stores
     under any key is what a read answers, not every class (#8837: the
     blog's 58 reads of its thread-local state). */
  if (key && sp_streq(key, "Thread") && sp_streq(nm, "current") && argc == 0) {
    int tls = cf_entry(f, -1, "#thread_current");
    cf_add_set(f, tls, cf_bv_set(f));
    if (f->directed) cf_el_obj(f, tls);
    cf_flow(f, tls, v);
    return 1;
  }
  /* Thread.new(a, b) { |x, y| }: the block's parameters are the
     arguments; Fiber.new { |x| }: the first resume's, the channel. The
     thread or fiber itself is anything (its value, its storage). */
  if (key && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode &&
      ((sp_streq(key, "Thread") && (sp_streq(nm, "new") || sp_streq(nm, "start") || sp_streq(nm, "fork"))) ||
       (sp_streq(key, "Fiber") && sp_streq(nm, "new")))) {
    const char *names[CF_YARGS];
    int plain = 1;
    const char *rest = NULL;
    int n = cf_block_params(f, blk, names, CF_YARGS, &plain, &rest);
    int body = nt_ref(nt, blk, "body");
    if (!plain) cf_all_block_params(f, blk);
    else if (sp_streq(key, "Thread")) {
      int splat = nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK);
      if (splat) cf_all_block_params(f, blk);
      else for (int i = 0; i < n; i++) if (names[i]) { int pe = cf_lv(f, body >= 0 ? body : blk, names[i]); if (i < argc) cf_flow(f, argv[i], pe); }
    }
    else for (int i = 0; i < n; i++) if (names[i]) cf_flow(f, f->fiber_ch, cf_lv(f, body >= 0 ? body : blk, names[i]));
    /* one Array is spread over several parameters, and the rest takes the
       values past the named ones in an Array of its own (cf_bind_block) */
    int is_fiber = sp_streq(key, "Fiber");
    int one = is_fiber ? f->fiber_ch : argc == 1 ? argv[0] : -1;
    int spread = one >= 0 && cf_block_autosplats(f, blk);
    if (plain && spread)
      for (int i = 0; i < n; i++) if (names[i]) cf_bind_destructured(f, blk, names[i], one, 0);
    int re = plain && rest ? cf_lv(f, body >= 0 ? body : blk, rest) : -1;
    if (re >= 0) {
      int in = f->directed ? cf_el_cont(f, re) : re;
      cf_add_set(f, re, cf_bv_set(f));
      if (is_fiber) cf_rest_takes(f, re, f->fiber_ch);
      else if (!nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK))
        for (int i = n; i < argc; i++) cf_rest_takes(f, re, argv[i]);
      if (spread) cf_load(f, one, in);
    }
    /* (directed) the thread or fiber is an object the runtime holds, and
       what its block answers (a thread's value, a fiber's last resume) is
       handed to it */
    if (CF_CLOSED(f) && f->rtc >= 0) { cf_edge(f, f->rtc, v); cf_escape(f, cf_tail(f, body)); }
    else cf_all(f, v);
    return 1;
  }
  cf_all(f, v);
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) { cf_all_block_params(f, blk); cf_all(f, blk); }
  return 1;
}

/* `Kernel.proc { }` and `Kernel.lambda { }` on the builtin module call the
   module function a bare `proc { }` calls, and answer the same Proc:
   Kernel's other calls answer anything (cf_poison_const), which would
   leave the Proc's set without its `pr` */
static int cf_kernel_proc(const char *recv, const char *nm) {
  return recv && is_kernel_module_name(recv) && is_proc_constructor(nm);
}
static int cf_kernel_proc_call(CF *f, int v, const char *recv, const char *nm, const int *argv, int argc, int blk) {
  if (!cf_kernel_proc(recv, nm)) return 0;
  cf_proc_constructor(f, v, blk);
  cf_builtin_rule(f, v, -1, argv, argc, blk, nm);
  return 1;
}
/* the same call where the program writes the constant: the Proc beside
   whatever the call answers */
static void cf_kernel_proc_beside(CF *f, int v, const char *recv, const char *nm, int blk) {
  if (cf_kernel_proc(recv, nm)) cf_proc_constructor(f, v, blk);
}

/* cf_user_target, once per method in one call (its answer kept) */
static int cf_user_target(CF *f, int v, int mi, const int *argv, int argc, int blk);
static int cf_user_target_once(CF *f, int v, int mi, const int *argv, int argc, int blk, int *seen, int *res, int *n) {
  /* Classes often introduce their methods in visit order. Keep the largest
     method index last so a new high needs no scan, even at the cap. */
  int last = *n - 1;
  if (last >= 0 && mi <= seen[last]) {
    if (mi == seen[last]) return res[last];
    for (int i = 0; i < last; i++) if (seen[i] == mi) return res[i];
  }
  int r = cf_user_target(f, v, mi, argv, argc, blk);
  if (*n < CF_UT_CAP) {
    int i = (*n)++;
    if (last >= 0 && mi < seen[last]) {
      seen[i] = seen[last]; res[i] = res[last];
      i = last;
    }
    seen[i] = mi; res[i] = r;
  }
  return r;
}
static unsigned cf_site_hash(int v, int recv_el, const char *nm, const int *argv, int argc, int blk) {
  unsigned long long h = (unsigned)v * 0x9E3779B97F4A7C15ULL ^ (unsigned)recv_el * 0xC2B2AE3D27D4EB4FULL ^
                         (unsigned long long)sp_strhash(nm) << 20 ^ (unsigned)argc * 40503u ^ (unsigned)blk * 2654435761u;
  for (int i = 0; i < argc; i++) h = (h ^ (unsigned)argv[i]) * 0x100000001B3ULL;
  return (unsigned)(h >> 32);
}
/* The call's entry, made when new. The name and the arguments are
   compared by value: a caller may pass them in a buffer of its own. */
static int cf_site(CF *f, int v, int recv_el, const char *nm, const int *argv, int argc, int blk) {
  if (f->site_n * 2 >= f->site_hcap) {
    int ncap = f->site_hcap ? f->site_hcap * 2 : 1 << 12;
    int *nh = sp_xmalloc(sizeof *nh * (size_t)ncap);
    for (int i = 0; i < ncap; i++) nh[i] = -1;
    for (int i = 0; i < f->site_hcap; i++)
      if (f->site_h[i] >= 0) {
        const CFSite *e = &f->site[f->site_h[i]];
        unsigned j = cf_site_hash(e->v, e->recv_el, e->nm, e->argv, e->argc, e->blk) & (unsigned)(ncap - 1);
        while (nh[j] >= 0) j = (j + 1) & (unsigned)(ncap - 1);
        nh[j] = f->site_h[i];
      }
    free(f->site_h); f->site_h = nh; f->site_hcap = ncap;
  }
  unsigned j = cf_site_hash(v, recv_el, nm, argv, argc, blk) & (unsigned)(f->site_hcap - 1);
  for (; f->site_h[j] >= 0; j = (j + 1) & (unsigned)(f->site_hcap - 1)) {
    const CFSite *e = &f->site[f->site_h[j]];
    if (e->v == v && e->recv_el == recv_el && e->argc == argc && e->blk == blk && sp_streq(e->nm, nm) &&
        (argc == 0 || !memcmp(e->argv, argv, sizeof(int) * (size_t)argc))) return f->site_h[j];
  }
  SP_VEC_ENSURE(f->site, f->site_cap, f->site_n + 1, 1024);
  CFSite *e = &f->site[f->site_n];
  e->v = v; e->recv_el = recv_el; e->argc = argc; e->blk = blk;
  e->nm = sp_xstrdup(nm); e->argv = argc > 0 ? sp_xmalloc(sizeof(int) * (size_t)argc) : NULL;
  if (argc > 0) memcpy(e->argv, argv, sizeof(int) * (size_t)argc);
  e->pidx = CF_EMPTY; e->builtin = 0; e->stale = 0; e->unanswered = 0; e->bdone = 0; e->open_done = 0;
  f->site_h[j] = f->site_n;
  return f->site_n++;
}
/* Can a call with these arguments and block produce new edges on a later round
   even when its receiver set and target set do not change?
   - A literal BlockNode reads f->yval_used[mi] inside cf_bind_block.
   - A keyword hash containing an AssocSplatNode (`**obj`) reads cf_set_of(val)
     inside cf_proto_parts in cf_bind_args. */
static inline int cf_call_args_dynamic(const NodeTable *nt, const int *argv, int argc, int blk) {
  return (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) || nt_argv_has_kwsplat(nt, argv, argc);
}
/* every member of a is one of b's */
static int cf_set_within(const ClsSet *a, const ClsSet *b) {
  int j = 0;
  for (int i = 0; i < a->nw; i++) {
    while (j < b->nw && b->wi[j] < a->wi[i]) j++;
    if (j == b->nw || b->wi[j] != a->wi[i] || (a->w[i] & ~b->w[j])) return 0;
  }
  return 1;
}
/* Indexed fast path for cf_call_known when the receiver already holds every
   class and Class object in the closed world (f->every) and `nm` is not
   versioned/redefined/removed/explicitly re-visibility-changed: dispatches in
   O(responders to nm) instead of scanning all 2 * nclasses classes at every
   unbounded call site, and routes Data/Struct members and `each` yields
   through global hubs (#13377). */
static inline int cf_lookup_cm(Compiler *c, int v, int kc, const char *nm,
                               const int *k_cm, const unsigned char *k_flags, int v_pinned) {
  if (k_cm) return k_cm[kc];
  return (!k_flags || v_pinned || (k_flags[kc] & 2)) ? call_target(c, v, kc, nm, CT_CMETHOD, NULL) : -1;
}
static inline int cf_lookup_inst(Compiler *c, int v, int k, const char *nm,
                                 const int *k_mi, const unsigned char *k_flags,
                                 int v_pinned, int ob_ci, MethodLookup *ml) {
  if (k_mi && k != ob_ci && k_mi[k] != -3) {
    int km = k_mi[k];
    if (km == -2) { if (ml) ml->kind = ML_ATTR; return -1; }
    return km;
  }
  return (!k_flags || v_pinned || (k_flags[k] & 1)) ? call_target(c, v, k, nm, 0, ml) : -1;
}
static void cf_call_every(CF *f, int v, int recv_el, const char *nm, const char *base, int is_w,
                          const int *argv, int argc, int blk, int scalar_ans, const CFByName *b,
                          int *ut_mi, int *ut_r, int *nut, int *builtin_out) {
  Compiler *c = f->c;
  int builtin = *builtin_out;
  int v_pinned = cf_v_pinned(c, v);
  int fast_nonver = cf_fast_nonver(f, v, 0, b->has_tl, v_pinned);
  int ob_ci = b->has_tl ? comp_core_class(c, CORE_OBJECT) : -1;
  const int *k_mi = fast_nonver ? b->k_mi : NULL;
  const int *k_cm = fast_nonver ? b->k_cm : NULL;
  const unsigned char *k_flags = b->k_flags;
#define CF_UT_E(mi) cf_user_target_once(f, v, (mi), argv, argc, blk, ut_mi, ut_r, nut)
  /* Class-object side (kc = 0..c->nclasses - 1) */
  if (is_new_name(nm) || is_allocate_name(nm)) {
    for (int kc = 0; kc < c->nclasses; kc++) cf_construct(f, v, kc, argv, argc, blk, nm);
  } else {
    int is_aref = is_aref_name(nm), is_exc = is_exception_ctor_name(nm);
    if (is_aref)
      for (int i = 0; i < f->naref_cls; i++) cf_construct(f, v, f->aref_cls[i], argv, argc, blk, nm);
    if (is_exc)
      for (int i = 0; i < f->nexc_cls; i++) {
        int kc = f->exc_cls[i];
        if (exc_ctor_class(c, v, kc)) { cf_exc_ctor_kw(f, argv, argc); cf_construct(f, v, kc, argv, argc, blk, "new"); }
      }
    for (int i = 0; i < b->ncm; i++) {
      int kc = b->cm_rep[i];
      if (is_aref && comp_class_builds_by_aref(c, kc)) continue;
      if (is_exc && exc_ctor_class(c, v, kc)) continue;
      int cm = cf_lookup_cm(c, v, kc, nm, k_cm, k_flags, v_pinned);
      if (cm >= 0) (void)CF_UT_E(cm);
    }
    for (int i = 0; i < b->nsg; i++) {
      int kc = b->sg[i];
      if (is_aref && comp_class_builds_by_aref(c, kc)) continue;
      if (is_exc && exc_ctor_class(c, v, kc)) continue;
      int cm = cf_lookup_cm(c, v, kc, nm, k_cm, k_flags, v_pinned);
      if (cm >= 0 && CF_UT_E(cm)) continue;
      if (cm < 0) (void)cf_sg_access(f, v, kc, nm, argv, argc);
    }
    for (int i = 0; i < b->nmod; i++) {
      int kc = b->mod_rep[i];
      if (is_aref && comp_class_builds_by_aref(c, kc)) continue;
      if (is_exc && exc_ctor_class(c, v, kc)) continue;
      int cm = cf_lookup_cm(c, v, kc, nm, k_cm, k_flags, v_pinned);
      if (cm >= 0 && CF_UT_E(cm)) continue;
      if (cm < 0 && (!k_flags || (k_flags[kc] & 8)) && cf_sg_access(f, v, kc, nm, argv, argc)) continue;
      if (cm < 0) { int mm = cf_lookup_inst(c, v, kc, nm, k_mi, k_flags, v_pinned, ob_ci, NULL); if (mm >= 0) (void)CF_UT_E(mm); }
    }
    for (int i = 0; i < f->nnat_cls; i++) {
      int kc = f->nat_cls[i];
      if (is_aref && comp_class_builds_by_aref(c, kc)) continue;
      if (is_exc && exc_ctor_class(c, v, kc)) continue;
      int cm = cf_lookup_cm(c, v, kc, nm, k_cm, k_flags, v_pinned);
      if (cm >= 0 && CF_UT_E(cm)) continue;
      if (cm < 0 && (!k_flags || (k_flags[kc] & 8)) && cf_sg_access(f, v, kc, nm, argv, argc)) continue;
      if (cm < 0 && f->mod[kc]) { int mm = cf_lookup_inst(c, v, kc, nm, k_mi, k_flags, v_pinned, ob_ci, NULL); if (mm >= 0 && CF_UT_E(mm)) continue; }
      cf_native_class_answer(f, v, kc, nm, argc);
    }
    for (int i = 0; i < f->npoison_cls; i++) {
      int kc = f->poison_cls[i];
      if (is_aref && comp_class_builds_by_aref(c, kc)) continue;
      if (is_exc && exc_ctor_class(c, v, kc)) continue;
      int cm = cf_lookup_cm(c, v, kc, nm, k_cm, k_flags, v_pinned);
      if (cm >= 0 && CF_UT_E(cm)) continue;
      if (cm < 0 && (!k_flags || (k_flags[kc] & 8)) && cf_sg_access(f, v, kc, nm, argv, argc)) continue;
      if (cm < 0 && f->mod[kc]) { int mm = cf_lookup_inst(c, v, kc, nm, k_mi, k_flags, v_pinned, ob_ci, NULL); if (mm >= 0 && CF_UT_E(mm)) continue; }
      if (cf_class_has_natives(f, kc)) continue;
      (void)cf_poison_class_call(f, v, c->classes[kc].name, nm, argv, argc, blk);
    }
    builtin = 1;
  }
  /* Instance side (non-module k = 0..c->nclasses - 1) */
  int any_vis_miss = 0;
  for (int i = 0; i < b->ninst; i++) {
    int k = b->inst_rep[i];
    MethodLookup ml = { .def_class = -1 };
    int mi = cf_lookup_inst(c, v, k, nm, k_mi, k_flags, v_pinned, ob_ci, &ml);
    if (mi >= 0) { if (!CF_UT_E(mi)) builtin = 1; }
    else any_vis_miss = 1;
  }
  for (int i = 0; i < b->nrd; i++) {
    int k = b->rd[i];
    if (f->mod[k]) continue;
    MethodLookup ml = { .def_class = -1 };
    int mi = cf_lookup_inst(c, v, k, nm, k_mi, k_flags, v_pinned, ob_ci, &ml);
    if (mi >= 0) { if (!CF_UT_E(mi)) builtin = 1; continue; }
    if (ml.kind == ML_ATTR) {
      SP_NAME(ivnn); const char *ivn = sp_namef(&ivnn, "@%s", comp_resolve_alias(c, k, nm));
      cf_flow(f, cf_entry(f, f->fam[k], ivn), v);
      if (cf_ivars_reflected(f, k)) cf_all(f, v);
    }
  }
  if (is_w) {
    for (int i = 0; i < b->nwr; i++) {
      int k = b->wr[i];
      if (f->mod[k]) continue;
      MethodLookup ml = { .def_class = -1 };
      int mi = cf_lookup_inst(c, v, k, nm, k_mi, k_flags, v_pinned, ob_ci, &ml);
      if (mi >= 0) { if (!CF_UT_E(mi)) builtin = 1; continue; }
      if (ml.kind == ML_ATTR) continue;
      const char *ivn = ivar_name_of(base);
      for (int a = 0; a < argc; a++) { cf_flow(f, argv[a], cf_entry(f, f->fam[k], ivn)); cf_flow(f, argv[a], v); }
    }
  }
  if (b->any_inst_fall || any_vis_miss) {
    int tl = (!v_pinned && !b->has_tl) ? -1 : call_target(c, v, -1, nm, CT_TOP, NULL);
    int tl_handled = (tl >= 0 && CF_UT_E(tl));
    if (!tl_handled) {
      if (f->has_mm) {
        for (int i = 0; i < f->nmm_cls; i++) {
          int k = f->mm_cls[i];
          if (class_is_blank_slate(c, k) ? basicobject_own_method(nm) : object_public_method_name(nm)) continue;
          MethodLookup ml = { .def_class = -1 };
          if (cf_lookup_inst(c, v, k, nm, k_mi, k_flags, v_pinned, ob_ci, &ml) >= 0 || ml.kind == ML_ATTR) continue;
          if (is_w && (!k_flags || (k_flags[k] & 4)) && comp_writer_in_chain(c, k, base, NULL)) continue;
          int mm = f->mm_mi[k];
          if (f->rvis >= 0) {
            cf_add_set(f, f->rvis, f->own[k]);   /* (it is called on one of k's: cf_proto_wake) */
            for (int a = 0; a < argc; a++) {
              NodeKind ak = nt_kind(f->nt, argv[a]);
              if (ak == NK_BlockArgumentNode) continue;
              int x = ak == NK_SplatNode ? nt_ref(f->nt, argv[a], "expression") : argv[a];
              cf_edge(f, x, f->rvis);
            }
            cf_bind_block(f, mm, blk);
            cf_flow(f, f->ret_el[mm], v);
          } else {
            cf_all(f, v);
            for (int a = 0; a < argc; a++) cf_all(f, argv[a]);
            if (blk >= 0 && nt_kind(f->nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
          }
        }
      }
      for (int i = 0; i < f->nnat_cls; i++) {
        int k = f->nat_cls[i];
        if (f->mod[k]) continue;
        MethodLookup ml = { .def_class = -1 };
        if (cf_lookup_inst(c, v, k, nm, k_mi, k_flags, v_pinned, ob_ci, &ml) >= 0 || ml.kind == ML_ATTR) continue;
        if (is_w && (!k_flags || (k_flags[k] & 4)) && comp_writer_in_chain(c, k, base, NULL)) continue;
        if (f->mm_mi[k] >= 0 &&
            !(class_is_blank_slate(c, k) ? basicobject_own_method(nm) : object_public_method_name(nm))) continue;
        cf_native_answer(f, v, recv_el, k, nm, argc);
        if (blk >= 0 && nt_kind(f->nt, blk) == NK_BlockNode) cf_rt_block_params(f, blk);
      }
      builtin = 1;
      if (is_with_name(nm)) {
        for (int i = 0; i < f->ndata_cls; i++) {
          int k = f->data_cls[i];
          MethodLookup ml = { .def_class = -1 };
          if (cf_lookup_inst(c, v, k, nm, k_mi, k_flags, v_pinned, ob_ci, &ml) >= 0 || ml.kind == ML_ATTR) continue;
          if (f->mm_mi[k] >= 0 &&
              !(class_is_blank_slate(c, k) ? basicobject_own_method(nm) : object_public_method_name(nm))) continue;
          if (cf_class_has_natives(f, k)) continue;
          cf_data_with(f, v, k, argv, argc);
        }
      }
      if (is_index_assign(nm) && argc > 0) {
        for (int i = 0; i < f->nstruct_cls; i++) {
          int k = f->struct_cls[i];
          MethodLookup ml = { .def_class = -1 };
          if (cf_lookup_inst(c, v, k, nm, k_mi, k_flags, v_pinned, ob_ci, &ml) >= 0 || ml.kind == ML_ATTR) continue;
          if (f->mm_mi[k] >= 0 &&
              !(class_is_blank_slate(c, k) ? basicobject_own_method(nm) : object_public_method_name(nm))) continue;
          if (cf_class_has_natives(f, k)) continue;
          cf_struct_aset(f, k, argv, argc);
        }
      }
      if ((b->any_data_fall || any_vis_miss) && (f->ndata_cls > 0 || f->nstruct_cls > 0)) {
        if (scalar_ans) {
          if (f->rvis >= 0) cf_edge(f, cf_all_data_hub(f), f->rvis);
        } else if ((!b->any_data_over && !any_vis_miss) || f->ndata_cls + f->nstruct_cls > 16) {
          int dh = cf_all_data_hub(f);
          cf_flow(f, dh, v); cf_store(f, recv_el, dh);
        } else {
          for (int pass = 0; pass < 2; pass++) {
            int *cls = pass == 0 ? f->data_cls : f->struct_cls;
            int ncls = pass == 0 ? f->ndata_cls : f->nstruct_cls;
            for (int i = 0; i < ncls; i++) {
              int k = cls[i];
              if (c->classes[k].nreaders <= 0) continue;
              MethodLookup ml = { .def_class = -1 };
              if (cf_lookup_inst(c, v, k, nm, k_mi, k_flags, v_pinned, ob_ci, &ml) >= 0 || ml.kind == ML_ATTR) continue;
              if (is_w && (!k_flags || (k_flags[k] & 4)) && comp_writer_in_chain(c, k, base, NULL)) continue;
              if (f->mm_mi[k] >= 0 &&
                  !(class_is_blank_slate(c, k) ? basicobject_own_method(nm) : object_public_method_name(nm))) continue;
              if (cf_class_has_natives(f, k)) continue;
              int dh = cf_data_hub(f, k);
              cf_flow(f, dh, v); cf_store(f, recv_el, dh);
            }
          }
        }
      }
      if ((b->any_each_fall || any_vis_miss) && f->neach_cls > 0) {
        if (scalar_ans) {
          if (f->rvis >= 0) cf_edge(f, cf_all_each_hub(f), f->rvis);
        } else if ((!b->any_each_over && !any_vis_miss) || f->neach_cls > 16) {
          int eh = cf_all_each_hub(f);
          cf_flow(f, eh, v); cf_store(f, recv_el, eh);
        } else {
          for (int i = 0; i < f->neach_cls; i++) {
            int k = f->each_cls[i];
            MethodLookup ml = { .def_class = -1 };
            if (cf_lookup_inst(c, v, k, nm, k_mi, k_flags, v_pinned, ob_ci, &ml) >= 0 || ml.kind == ML_ATTR) continue;
            if (is_w && (!k_flags || (k_flags[k] & 4)) && comp_writer_in_chain(c, k, base, NULL)) continue;
            if (f->mm_mi[k] >= 0 &&
                !(class_is_blank_slate(c, k) ? basicobject_own_method(nm) : object_public_method_name(nm))) continue;
            if (cf_class_has_natives(f, k)) continue;
            int eh = cf_each_hub(f, f->each_mi[k]);
            cf_flow(f, eh, v); cf_store(f, recv_el, eh);
          }
        }
      }
    }
  }
  *builtin_out = builtin;
#undef CF_UT_E
}

static void cf_call_known(CF *f, int v, int pidx, int recv_el, const char *nm, const int *argv, int argc, int blk) {
  Compiler *c = f->c;
  /* The walk visits every call each round, and a receiver's set only
     grows: what a class's binding makes (edges, loads, stores, the
     elements it names) stands, so a call binds only the classes its
     receiver holds now that it did not at its last visit. A Rails
     application's closed walk bound some 1.7 billion classes, nearly all
     of them again. A block's binding also reads yval_used, which the walk
     sets: a call that bound a block to a method before its flag was set
     binds every class again at its next visit, as each visit did. The
     builtin answer is kept per call for the classes bound, and taken
     afresh for the set itself (an empty set takes it until a class comes). */
  int si = cf_site(f, v, recv_el, nm, argv, argc, blk);
  int last = f->site[si].pidx;
  int same = !f->site[si].stale && last == pidx;
  CFByName *bn_slot = NULL;
  if (same) {
    /* Non-builtin sites set bdone=1 on the visit that stored pidx; a fresh
       site with pidx==CF_EMPTY is always classless (builtin=1). So !bdone here
       guarantees builtin=1. */
    if (f->site[si].bdone) return;
    if (!f->phase) { f->pending++; return; }
    goto run_builtin;
  }
  if (f->directed && recv_el >= 0 && (cf_may_be_core(f, recv_el, CORE_ARRAY) || cf_may_be_core(f, recv_el, CORE_HASH)))
    cf_open_self_takes(f, v, recv_el, nm);
  const ClsSet *s = &f->pool[pidx];
  bn_slot = cf_byname_slot(f, nm);
  int builtin = 0;
  const char *base = (bn_slot->nflags & CF_NF_SETTER) ? setter_base(nm) : NULL;
  int is_w = base != NULL;
  if (!base) base = "";
  int scalar_ans = ((bn_slot->nflags & CF_NF_SCALAR) || ((bn_slot->nflags & CF_NF_TIME) && !cf_open_answer_unbound(f, nm))) &&
                   cf_plain_builtin_call(f, argv, argc, blk);
  /* a method many of the classes answer with is bound once (a receiver
     that may be any of hundreds of classes, a protocol method's parameter) */
  int ut_mi[CF_UT_CAP], ut_r[CF_UT_CAP], nut = 0;
#define CF_UT(mi) cf_user_target_once(f, v, (mi), argv, argc, blk, ut_mi, ut_r, &nut)
  f->site[si].bdone = 0;
  if (f->site[si].stale) f->site[si].open_done = 0;
  if (f->site[si].stale || !cf_set_within(&f->pool[last], s)) { last = CF_EMPTY; f->site[si].builtin = 0; }
  f->site[si].stale = 0;
  int outer = f->cur_site;
  f->cur_site = si;
  int is_every = f->directed && cf_set_covers_every(f, pidx);
  int fast_every = 0;
  if (is_every) {
    if (last != CF_EMPTY && cf_set_covers_every(f, last) && s->n == f->pool[last].n) {
      fast_every = 1;
    } else {
      CFByName bn = *cf_byname(f, nm);
      if (!bn.versioned) {
        cf_call_every(f, v, recv_el, nm, base, is_w, argv, argc, blk, scalar_ans, &bn, ut_mi, ut_r, &nut, &builtin);
        fast_every = 1;
      }
    }
  }
  int nnew = 0, nbuf[256], *knew = nbuf;
  int use_pool_hub = 0;
  if (!fast_every) {
    s = &f->pool[pidx];
    if (s->n > (int)(sizeof nbuf / sizeof *nbuf)) knew = sp_xmalloc(sizeof(int) * (size_t)s->n);
    const ClsSet *o = &f->pool[last];
    for (int i = 0, j = 0; i < s->nw; i++) {
      while (j < o->nw && o->wi[j] < s->wi[i]) j++;
      unsigned long long m = s->w[i] & ~(j < o->nw && o->wi[j] == s->wi[i] ? o->w[j] : 0);
      for (; m; m &= m - 1) knew[nnew++] = s->wi[i] * 64 + __builtin_ctzll(m);
    }
    use_pool_hub = f->directed && !scalar_ans && last == CF_EMPTY && s->n >= 8;
  }
  int dh_buf[64], *dh_list = dh_buf, ndh = 0, cdh = 64;
  int eh_buf[64], *eh_list = eh_buf, neh = 0, ceh = 64;
  int n_data_seen = 0, n_each_seen = 0;
  int tl_checked = 0, tl_handled = 0;
  int init_seen[256], ninit_seen = 0;
  const unsigned char *k_flags = NULL;
  CFByName *bnp = NULL;
  int v_pinned = cf_v_pinned(c, v);
  if (nnew >= 1) {
    bnp = cf_byname_for_known_slot(f, bn_slot, nnew);
    if (bnp) {
      k_flags = bnp->k_flags;
      if (!v_pinned && !bnp->has_tl) { tl_checked = 1; tl_handled = 0; }
    }
  }
  int fast_nonver = bnp && cf_fast_nonver(f, v, bnp->versioned, bnp->has_tl, v_pinned);
  int ob_ci = bnp && bnp->has_tl ? comp_core_class(c, CORE_OBJECT) : -1;
  /* Hoist array pointers before the loop. */
  const int *k_mi = fast_nonver ? bnp->k_mi : NULL;
  const int *k_cm = fast_nonver ? bnp->k_cm : NULL;
  bnp = NULL;
  int was_draining = f->draining;
  if (nnew >= 1) f->draining = 1;
  for (int q = 0; q < nnew; q++) {
    int k = knew[q];
    if (k >= c->nclasses) {
      /* the Class object: a construction, a class method, else Class's own */
      int kc = k - c->nclasses;
      if (kc < 0 || kc >= c->nclasses) { builtin = 1; continue; }
      if (is_new_name(nm) || is_allocate_name(nm) || (comp_class_builds_by_aref(c, kc) && is_aref_name(nm))) {
        cf_construct_ut(f, v, kc, argv, argc, blk, nm, ut_mi, ut_r, &nut, init_seen, &ninit_seen);
        continue;
      }
      /* Receiver types select the guarded constructor arm after this
         walk. Include its result and member flow in the class facts now. */
      int alias_node = blk < 0 ? cplan_record_index_alias_node(c, kc, nm) : -1;
      if (alias_node >= 0) {
        cf_construct_ut(f, v, kc, argv, argc, blk, "[]", ut_mi, ut_r, &nut, init_seen, &ninit_seen);
        /* Before the alias runs, the original method may still answer.
           Keep that result through the ordinary class-side flow below. */
        if (elab_def_before_call(c, v, alias_node) &&
            !cplan_record_alias_denials(c, v, kc, nm, alias_node, NULL)) continue;
      }
      if (c->has_cm_builtin_alias && cf_alias_builds(c, kc, nm)) {
        cf_construct_ut(f, v, kc, argv, argc, blk, "[]", ut_mi, ut_r, &nut, init_seen, &ninit_seen);
        continue;
      }
      /* a Class value's `exception`, too, as the call is desugared later */
      if (is_exception_ctor_name(nm) && exc_ctor_class(c, v, kc)) {
        cf_exc_ctor_kw(f, argv, argc);
        cf_construct_ut(f, v, kc, argv, argc, blk, "new", ut_mi, ut_r, &nut, init_seen, &ninit_seen);
        continue;
      }
      int cm = cf_lookup_cm(c, v, kc, nm, k_cm, k_flags, v_pinned);
      if (cm >= 0 && CF_UT(cm)) continue;
      if (cm < 0 && (!k_flags || (k_flags[kc] & 8)) && cf_sg_access(f, v, kc, nm, argv, argc)) continue;
      if (cm < 0 && f->mod[kc]) {
        int mm = cf_lookup_inst(c, v, kc, nm, k_mi, k_flags, v_pinned, ob_ci, NULL);
        if (mm >= 0 && CF_UT(mm)) continue;
      }
      if (cf_class_has_natives(f, kc)) { cf_native_class_answer(f, v, kc, nm, argc); continue; }
      if (f->poison[kc] && cf_poison_class_call(f, v, c->classes[kc].name, nm, argv, argc, blk)) continue;
      /* Module#name with no class method of the name: a String, or nil
         (which the fact does not track) -- no Class object, as any
         builtin's answer may be (cf_bv_set): `map[self.name] = proxy`
         made every value the Hash gave out a possible Class object, and a
         call on it a possible class method's. A runtime class the program
         reopens with its own `name` (`class Module; def name`) answers
         instead, through the builtin path's open-class binding */
      if (argc == 0 && blk < 0 && sp_streq(nm, "name") && !cf_open_answers(f, v, nm)) { cf_add_set(f, v, cf_bv_nil_set(f, CORE_STRING)); continue; }
      builtin = 1;
      continue;
    }
    if (k < 0) { builtin = 1; continue; }
    ClassInfo *ci = &c->classes[k];
    int has_data_m = (ci->is_struct || ci->is_data) && ci->nreaders > 0;
    int each = f->each_mi[k];
    if (has_data_m) n_data_seen++;
    if (each >= 0) n_each_seen++;
    MethodLookup ml = { .def_class = -1 };
    int mi = cf_lookup_inst(c, v, k, nm, k_mi, k_flags, v_pinned, ob_ci, &ml);
    if (mi >= 0) {
      /* A versioned Object public method whose absent-fallback entry is built
         later (ver_late_make) returns ML_TABLE here, or the entry that build
         makes again (one a send of a computed name asked for early); before
         that version is installed, Object's builtin answers the call too. */
      int late = ml.kind == ML_TABLE || (ml.kind == ML_ENTRY && cplan_entry_remade_late(c, mi));
      if (!CF_UT(mi) || (late && !class_is_blank_slate(c, k) && object_public_method_name(nm))) builtin = 1;
      /* a singleton's override runs its parent's method through its own C
         function until its def has run, and in a #dup of the object
         (emit_method's early-call arm): the call's value is that one's too */
      if (ci->is_singleton_of && !ci->is_value_type && !is_w && mi < c->nscopes) {
        const Scope *ps = sg_override_parent(c, &c->scopes[mi]);
        if (ps) (void)CF_UT((int)(ps - c->scopes));
      }
      continue;
    }
    if (ml.kind == ML_ATTR) {
      /* the reader an alias names reads its own ivar (`alias loc location`) */
      SP_NAME(ivnn); const char *ivn = sp_namef(&ivnn, "@%s", comp_resolve_alias(c, k, nm));
      cf_flow(f, cf_entry(f, f->fam[k], ivn), v);
      /* (an ivar reflection writes may hold anything, as a read of it) */
      if (cf_ivars_reflected(f, k)) cf_all(f, v);
      continue;
    }
    if (is_w && (!k_flags || (k_flags[k] & 4)) && comp_writer_in_chain(c, k, base, NULL)) {
      const char *ivn = ivar_name_of(base);
      for (int a = 0; a < argc; a++) { cf_flow(f, argv[a], cf_entry(f, f->fam[k], ivn)); cf_flow(f, argv[a], v); }
      continue;
    }
    if (!tl_checked) {
      int tl = call_target(c, v, -1, nm, CT_TOP, NULL);
      tl_handled = (tl >= 0 && CF_UT(tl));
      tl_checked = 1;
    }
    if (tl_handled) continue;
    /* (one of Object's public methods is found before the hook; on a
       blank slate, one of BasicObject's own) */
    int mm = f->mm_mi[k];
    if (mm >= 0 &&
        !(class_is_blank_slate(c, k) ? basicobject_own_method(nm) : object_public_method_name(nm))) {
      /* (directed) the runtime calls the class's method_missing with the
         name and the arguments, which it has seen, and the block */
      if (f->directed && f->rvis >= 0) {
        cf_add_set(f, f->rvis, f->own[k]);   /* (it is called on one of k's: cf_proto_wake) */
        for (int a = 0; a < argc; a++) {
          NodeKind ak = nt_kind(f->nt, argv[a]);
          if (ak == NK_BlockArgumentNode) continue;
          int x = ak == NK_SplatNode ? nt_ref(f->nt, argv[a], "expression") : argv[a];
          cf_edge(f, x, f->rvis);
        }
        cf_bind_block(f, mm, blk);
        cf_flow(f, f->ret_el[mm], v);
        continue;
      }
      cf_all(f, v);
      for (int a = 0; a < argc; a++) cf_all(f, argv[a]);
      if (blk >= 0 && nt_kind(f->nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
      continue;
    }
    /* a native binding of the class: what its declaration says it answers */
    if (cf_class_has_natives(f, k)) {
      cf_native_answer(f, v, recv_el, k, nm, argc);
      if (blk >= 0 && nt_kind(f->nt, blk) == NK_BlockNode) cf_rt_block_params(f, blk);
      continue;
    }
    /* a builtin method of the object: a copy, a conversion, a Struct's
       members, Enumerable over the class's own each */
    builtin = 1;
    if (ci->is_data && sp_streq(nm, "with")) cf_data_with(f, v, k, argv, argc);
    if (ci->is_struct && sp_streq(nm, "[]=") && argc > 0) cf_struct_aset(f, k, argv, argc);
    if (has_data_m) {
      int dh = cf_data_hub(f, k);
      if (scalar_ans) {
        if (f->rvis >= 0) cf_edge(f, dh, f->rvis);
      } else if (use_pool_hub) {
        if (ndh >= cdh) {
          cdh *= 2;
          int *nl = sp_xmalloc(sizeof(int) * (size_t)cdh);
          memcpy(nl, dh_list, sizeof(int) * (size_t)ndh);
          if (dh_list != dh_buf) free(dh_list);
          dh_list = nl;
        }
        dh_list[ndh++] = dh;
      } else {
        cf_flow(f, dh, v); cf_store(f, recv_el, dh);
      }
    }
    if (each >= 0) {
      int eh = cf_each_hub(f, each);
      if (scalar_ans) {
        if (f->rvis >= 0) cf_edge(f, eh, f->rvis);
      } else if (use_pool_hub) {
        if (neh >= ceh) {
          ceh *= 2;
          int *nl = sp_xmalloc(sizeof(int) * (size_t)ceh);
          memcpy(nl, eh_list, sizeof(int) * (size_t)neh);
          if (eh_list != eh_buf) free(eh_list);
          eh_list = nl;
        }
        eh_list[neh++] = eh;
      } else {
        cf_flow(f, eh, v); cf_store(f, recv_el, eh);
      }
    }
  }
  if (ndh > 0) {
    if (ndh == n_data_seen && ndh >= 4) {
      cf_pool_hub_ensure(f, pidx);
      int ph = f->pool_dh[pidx];
      if (ph < 0) {
        ph = cf_new_el(f);
        f->pool_dh[pidx] = ph;
        for (int i = 0; i < ndh; i++) cf_flow(f, dh_list[i], ph);
      }
      cf_flow(f, ph, v); cf_store(f, recv_el, ph);
    } else {
      for (int i = 0; i < ndh; i++) { cf_flow(f, dh_list[i], v); cf_store(f, recv_el, dh_list[i]); }
    }
  }
  if (neh > 0) {
    if (neh == n_each_seen && neh >= 4) {
      cf_pool_hub_ensure(f, pidx);
      int ph = f->pool_eh[pidx];
      if (ph < 0) {
        ph = cf_new_el(f);
        f->pool_eh[pidx] = ph;
        for (int i = 0; i < neh; i++) cf_flow(f, eh_list[i], ph);
      }
      cf_flow(f, ph, v); cf_store(f, recv_el, ph);
    } else {
      for (int i = 0; i < neh; i++) { cf_flow(f, eh_list[i], v); cf_store(f, recv_el, eh_list[i]); }
    }
  }
  if (dh_list != dh_buf) free(dh_list);
  if (eh_list != eh_buf) free(eh_list);
  if (knew != nbuf) free(knew);
  f->draining = was_draining;
  if (!was_draining && nnew >= 1) cf_drain(f);
  /* (by index: a binding may call again, and the table moves) */
  f->cur_site = outer;
  f->site[si].pidx = pidx;
  builtin |= f->site[si].builtin;
  f->site[si].builtin = (unsigned char)builtin;
  s = &f->pool[pidx];
  /* (a builtin part that is no Class object, bc 0: an element read's nil,
     makes nothing, so `new` and `allocate` on such a receiver are left to
     the program's Class objects it lists, #11154) */
  int ctor = is_new_name(nm) || is_allocate_name(nm);
  int nil_raises = 0;
  if (!nil_raises && (cf_set_classless(f, pidx) || (s->bv && (s->bc || !ctor)) || s->os)) builtin = 1;
  /* a receiver that may be a builtin value (bk) answers a builtin's value too, though the classes of the
     program in its set took the call: any builtin, in the builtin part alone */
  if (!builtin) {
    if (cls_bk_any(s)) cf_add_set(f, v, cf_bk_any(f));
    f->site[si].bdone = 1;
    return;
  }
  /* Deferred until the classes have settled: the builtin answer unifies
     the receiver with the call's value and arguments, which a receiver
     whose class is known only later (its write is a later node, or a
     method's value) would then share with that class's methods. */
  if (!f->phase) { f->pending++; return; }
run_builtin: {
    CFByName *bn = bn_slot ? bn_slot : cf_byname_slot(f, nm);
    int opaque = (bn->nflags & CF_NF_OPAQUE) != 0;
    int is_ctor = is_new_name(nm) || is_allocate_name(nm);
    if (argc > 0 && (sp_streq(nm, "resume") || sp_streq(nm, "transfer"))) cf_resume_args(f, argv, argc);
    if (opaque || is_ctor) {
      /* `new` on the receiver's builtin part (the Class(X) part made X
         above): a runtime class makes a runtime value (Hash.new, a
         String.new, StandardError.new), and a Class object of the
         program's that the runtime was handed (a fetch's default, a
         block's answer, cf_builtin_rule's rvis) may come back out of a
         builtin as this receiver, so it makes an instance of that class
         too. The walk revisits the call each round, so a Class object
         handed over later joins as well. Every class where the walk keeps
         no runtime (the unified walk) or a class can be made at run time
         (Class.new, Struct.new, Data.define), whose Class object has no
         bit of its own here (#10303) */
      int made = !opaque && f->directed && f->rvis >= 0 && f->rtc >= 0 &&
                 !f->c->has_anonymous_classes && !f->nanon;
      if (made) {
        cf_add_set(f, v, cf_bv_set(f));
        const int esc[2] = { f->rvis, f->rtc };
        for (int e = 0; e < 2 && made; e++) {
          int ps = cf_set_of(f, esc[e]);
          if (ps == CF_ALL) { made = 0; break; }
          /* (by index: a construction adds sets, and the pool moves) */
          for (int i = cls_set_next(&f->pool[ps], -1); i >= 0; i = cls_set_next(&f->pool[ps], i))
            if (i >= f->c->nclasses && i - f->c->nclasses < f->c->nclasses) cf_construct(f, v, i - f->c->nclasses, argv, argc, blk, nm);
        }
      }
      if (!made) cf_all(f, v);
      for (int a = 0; a < argc; a++) cf_all(f, argv[a]);
      if (blk >= 0 && nt_kind(f->nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
      /* (only the initialize of a class whose Class object may reach this
         receiver: dynamic_new_may_reach_untyped, which needs no settled
         types; a class whose Class value is sealed is built only where it
         is named) */
      if (is_new_name(nm)) {
        CFByName *b = cf_byname(f, "initialize");
        for (int q = 0; q < b->n; q++) {
          int k = f->c->scopes[b->mi[q]].class_id;
          if (k >= 0 && k < f->c->nclasses && f->c->classes[k].core_slot < 0 &&
              !comp_class_is_module(f->c, &f->c->classes[k]) && !dynamic_new_may_reach_untyped(f->c, v, k)) continue;
          cf_bind_args(f, b->mi[q], argv, argc);
        }
      }
      return;
    }
    int args_dyn = cf_call_args_dynamic(f->nt, argv, argc, blk);
    /* `.class`: the Class objects of the receiver's classes, and a
       runtime Class object for its builtin part; nothing of the receiver
       itself (the builtin rule below would hand that on) */
    int is_class = sp_streq(nm, "class");
    int class_of = is_class && argc == 0 && blk < 0;
    if (is_class && argc == 0) cf_add_set(f, v, cf_classvals_of(f, pidx));
    /* a method the program adds to a runtime class or module it reopens
       answers for the runtime's values too (`class Object; def tagged`,
       `42.tagged`) */
    if (!f->site[si].open_done && f->nopen > 0) {
      cf_open_dispatch(f, bn, v, nm, argv, argc, blk, 1);
      if (!args_dyn) f->site[si].open_done = 1;
    }
    if (class_of && pidx != CF_ALL) {
      const ClsSet *sp = &f->pool[pidx];   /* (the pool moves as sets are added) */
      if (sp->bv || sp->os || cf_set_classless(f, pidx)) cf_add_set(f, v, cf_bset(f, 0, 0, 0, CORE_CLASS));
      f->site[si].bdone = 1;
      return;
    }
    /* a name no runtime value answers (`model`, runtime_value_lacks_method):
       the builtin part raises NoMethodError there, so it answers nothing
       and stores none of the arguments (an OpenStruct answers any name; the
       program's own methods of the name, on its classes and on a runtime
       class it reopens, answered above). The exception it raises holds the
       receiver and the arguments. Only where one of those did answer: a call
       nothing answers reads as one that never runs, which the container
       alias groups do not take as such (cf_array_elem_param), so it keeps
       the builtin's answer, once no other call's answer is left to bring
       the receiver a class (phase 2), and from then on. */
    if (pidx != CF_ALL && !f->pool[pidx].os && v >= 0 && !f->site[si].unanswered && runtime_value_lacks_method(c, nm)) {
      if (cf_set_of(f, v) != CF_EMPTY) {
        cf_runtime_sees(f, recv_el, argv, argc, blk);
        if (!args_dyn) f->site[si].bdone = 1;
        return;
      }
      if (f->phase < 2) { f->pending++; return; }
      f->site[si].unanswered = 1;
    }
    cf_builtin_rule(f, v, recv_el, argv, argc, blk, nm);
    if (!args_dyn) {
      if ((argc == 0 && blk < 0 && !iter_row_pairs(BOP_ANY_ARRAY, nm)) ||
          (cf_plain_builtin_call(f, argv, argc, blk) &&
           (((bn->nflags & CF_NF_SCALAR) && !is_identity_query(nm)) || (bn->nflags & CF_NF_ELEM))))
        f->site[si].bdone = 1;
    }
  }
#undef CF_UT
}

/* Could an `initialize` (scope `is`) take `argc` plain positional
   arguments? Counted loosely, so that it answers yes where unsure: a
   keyword counts as a positional, and a required keyword as a required one
   (a positional call cannot give it, and raises either way). */
static int cf_init_may_take(const Scope *is, int argc) {
  if (is->rest_idx >= 0 || is->fwd_target1 || !is->pnames) return 1;
  int req = 0;
  for (int j = 0; j < is->nparams; j++)
    if (j != is->kwrest_idx && (!is->pdefault || is->pdefault[j] < 0)) req++;
  return argc <= is->nparams && argc >= req;
}
/* `new` (call v) on a receiver that can be anything (`Object.const_get(x)
   .new(req)`): an instance of a class of the program that can be built so
   (each built as `X.new` builds it), or a builtin value (String.new,
   Hash.new, an exception), not every class. A module has no `new`, and a
   class whose initialize does not take that many positional arguments
   raises ArgumentError. 0, for every class, where the value may be
   anything else: an instance's own `new` or method_missing may answer the
   call, or a class made at run time (Class.new, an anonymous Struct, a C
   extension's) may be the receiver. Without it, a computed send on such a
   value dispatched over every class's methods, and its arms kept every
   method they reach in the binary. */
static int cf_any_new(CF *f, int v, const int *argv, int argc, int blk) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  if (v < 0 || c->has_anonymous_classes || f->nanon || c->n_cext_extensions) return 0;
  /* (the unified walk holds a container's contents in its own set: a
     builtin's `new` with arguments (`Hash.new(x)`, `Array.new(n, x)`) holds
     what they are, which is anything here) */
  if (!f->directed && argc > 0) return 0;
  CFByName *nb = cf_byname(f, "new");
  if (nb->n) return 0;
  if (f->has_mm) return 0;
  int plain = blk < 0 || nt_kind(nt, blk) == NK_BlockNode;
  for (int a = 0; a < argc && plain; a++) {
    NodeKind ak = nt_kind(nt, argv[a]);
    plain = !nt_is_nonpos_arg_kind(ak) &&
            ak != NK_ForwardingArgumentsNode;
  }
  for (int k = 0; k < c->nclasses; k++) {
    if (comp_class_is_module(c, &c->classes[k])) continue;
    /* (a class's own `self.new` takes what it takes: it is built as
       cf_construct builds it, whatever its initialize takes) */
    int initm = plain && comp_cmethod_in_chain(c, k, "new", NULL) < 0
                ? comp_method_in_chain(c, k, "initialize", NULL) : -1;
    if (initm >= 0 && !cf_init_may_take(&c->scopes[initm], argc)) continue;
    cf_construct(f, v, k, argv, argc, blk, "new");
  }
  /* the builtins' `new` the run-time switch reaches (emit_builtin_new_arms,
     sp_class_value_new_fallback): a String, an Array, a Hash, an Object, an
     exception, a BasicObject, a Random, a Range, a Time, a Proc, an
     Enumerator or a Thread
     primitive (a Queue, a SizedQueue, a Mutex, a ConditionVariable), and no
     Class object */
  unsigned long long bk[CLS_BK_WORDS];
  memcpy(bk, cls_bk_subtree(c, CORE_EXCEPTION), sizeof bk);
  cf_bk_bit(bk, CORE_STRING); cf_bk_bit(bk, CORE_ARRAY); cf_bk_bit(bk, CORE_HASH); cf_bk_bit(bk, CORE_OBJECT);
  cf_bk_bit(bk, CORE_BASIC_OBJECT); cf_bk_bit(bk, CORE_RANDOM); cf_bk_bit(bk, CORE_QUEUE);
  cf_bk_bit(bk, CORE_SIZEDQUEUE); cf_bk_bit(bk, CORE_MUTEX); cf_bk_bit(bk, CORE_CONDITIONVARIABLE);
  cf_bk_bit(bk, CORE_RANGE); cf_bk_bit(bk, CORE_TIME); cf_bk_bit(bk, CORE_PROC); cf_bk_bit(bk, CORE_ENUMERATOR);
  cf_add_set(f, v, cf_bset_mask(f, 1, 0, 0, bk));
  /* (directed) the builtin's contents are what its arguments were, which
     the walk does not follow here: an element read is anything */
  if (f->directed) cf_ptop_set(f, v);
  return 1;
}

/* What a builtin of the name gives its block of the containers it has: 0, none; 1, its receiver's elements; 2, the
   receiver too, or one built of its elements. */
static int cf_block_given(const char *nm) {
  static const TyKind fams[] = { BOP_ANY_ARRAY, BOP_ANY_HASH, BOP_ANY_RECV };
  int g = 0;
  for (int i = 0; i < 3; i++) {
    int s = bop_share_named(fams[i], nm);
    if (!s || s == BSH_PURE || s == BSH_ITER_FRESH || s == BSH_ITER_FRESH_RECV) continue;
    if (s == BSH_ITER || s == BSH_ITER_SEL || s == BSH_ITER_MAP || s == BSH_ITER_MAP_BANG || s == BSH_ITER_FIND) g |= 1;
    else return 2;
  }
  return g;
}
/* the call on a receiver that can be anything: every method of the name
   takes the arguments and the block; the value is anything */
static void cf_call_any_at(CF *f, int v, const char *nm, const int *argv, int argc, int blk, int line) {
  Compiler *c = f->c;
  if (!(sp_streq(nm, "new") && cf_any_new(f, v, argv, argc, blk))) cf_add_set_at(f, v, CF_ALL, line);
  /* (anything includes a builtin, which yields where no method of the name does) */
  if (blk >= 0 && nt_kind(f->nt, blk) == NK_BlockArgumentNode) cf_blk_local_to_builtin(f, nt_ref(f->nt, blk, "expression"), -1, NULL, 0);
  /* a reader of the name answers its ivar's object: the call's value holds
     each such object, so what is stored into it (`x.items << y`) reaches the
     containers the readers answer, as on a known receiver. Without it the
     store went into no container, and an Array a reader answers kept only
     the classes its own writes gave it (#9777) */
  if (argc == 0) {
    /* (the classes that own such a reader, listed once per name: asked class
       by class, each a chain walk, for every such call at every solve, this
       was half of a Rails application's class walk) */
    int nk = 0; const int *ks = comp_name_reader_owners(c, nm, &nk);
    /* ("@name" formatted once: only an alias names another ivar) */
    const char *ivs = NULL;
    for (int i = 0; i < nk; i++) {
      int k = ks[i];
      const char *rn = comp_resolve_alias(c, k, nm);
      const char *ivp = rn != nm ? ivar_name_of(rn) : ivs ? ivs : (ivs = ivar_name_of(nm));
      cf_flow(f, cf_entry(f, f->fam[k], ivp), v);
    }
  }
  if (argc > 0 && (sp_streq(nm, "resume") || sp_streq(nm, "transfer"))) cf_resume_args(f, argv, argc);
  CFByName *b = cf_byname(f, nm);
  for (int i = 0; i < b->n; i++) { cf_bind_args(f, b->mi[i], argv, argc); cf_bind_block(f, b->mi[i], blk); }
  for (int i = 0; i < b->ncm; i++) { cf_bind_args(f, b->cmi[i], argv, argc); cf_bind_block(f, b->cmi[i], blk); }
  /* (the lists hold the last version of a method: one with several is called
     through its entry, whose body hands each version the arguments. A
     class that holds one version alone answers with it, or as an ancestor
     that is asked here: ver_holders) */
  if (b->versioned) {
    int ut_mi[CF_UT_CAP], ut_r[CF_UT_CAP], nut = 0, nh;
    const int *hold = ver_holders(c, nm, &nh);
    for (int i = 0; i < nh; i++) {
      int mi = call_target(c, v, hold[2 * i], nm, hold[2 * i + 1] ? CT_CMETHOD : 0, NULL);
      hold = ver_holders(c, nm, &nh);   /* (the lookup may have moved the pool) */
      (void)cf_user_target_once(f, v, mi, argv, argc, blk, ut_mi, ut_r, &nut);
    }
  }
  if (b->nwr) {
    const char *ivn = ivar_name_of(name_keep(nm, strlen(nm) - 1));
    for (int i = 0; i < b->nwr; i++)
      for (int a = 0; a < argc; a++) cf_flow(f, argv[a], cf_entry(f, f->fam[b->wr[i]], ivn));
  }
  /* (`new` on a receiver the walk cannot pin builds only a class whose
     Class object may reach it (dynamic_new_may_reach_untyped); a sealed
     class's initialize is not run here) */
  if (sp_streq(nm, "new")) {
    CFByName *ini = cf_byname(f, "initialize");
    for (int q = 0; q < ini->n; q++) {
      int k = c->scopes[ini->mi[q]].class_id;
      if (k >= 0 && k < c->nclasses && c->classes[k].core_slot < 0 && !comp_class_is_module(c, &c->classes[k]) &&
          !dynamic_new_may_reach_untyped(c, v, k)) continue;
      cf_bind_args(f, ini->mi[q], argv, argc);
    }
  }
  /* Data#with: into each Data's members that takes it */
  if (sp_streq(nm, "with"))
    for (int k = 0; k < c->nclasses; k++)
      if (c->classes[k].is_data && comp_method_in_chain(c, k, "with", NULL) < 0) cf_data_with(f, -1, k, argv, argc);
  /* Struct#[]=: into each Struct's members that takes it */
  if (is_index_assign(nm) && argc > 0)
    for (int k = 0; k < c->nclasses; k++)
      if (c->classes[k].is_struct && comp_method_in_chain(c, k, "[]=", NULL) < 0) cf_struct_aset(f, k, argv, argc);
  /* the block's parameters and the arguments may go anywhere; of the
     containers, a builtin hands the block its receiver, its arguments and
     what they hold (a program method's yields are bound above) */
  if (blk >= 0 && nt_kind(f->nt, blk) == NK_BlockNode) {
    int r = nt_kind(f->nt, v) == NK_CallNode ? nt_ref(f->nt, v, "receiver") : -1, src = f->dynarg;
    int gives = cf_block_given(nm);
    if (f->directed && r >= 0 && !gives) src = -1;
    else if (f->directed && r >= 0) {
      src = cf_entry(f, -(v + 2), "#cb");
      if (gives == 2) cf_flow(f, r, src);
      cf_load(f, r, src);
      for (int a = 0; a < argc; a++) {
        NodeKind k = nt_kind(f->nt, argv[a]);
        if (k == NK_BlockArgumentNode || k == NK_SymbolNode) continue;
        int an = k == NK_SplatNode ? nt_ref(f->nt, argv[a], "expression") : argv[a];
        cf_flow(f, an, src);
        cf_load(f, an, src);
      }
    }
    cf_all_block_params_from(f, blk, src, __LINE__);
    cf_flow(f, blk, v);
  }
  for (int a = 0; a < argc; a++) {
    NodeKind k = nt_kind(f->nt, argv[a]);
    if (k == NK_BlockArgumentNode || k == NK_SymbolNode) continue;
    int an = k == NK_SplatNode ? nt_ref(f->nt, argv[a], "expression") : argv[a];
    /* (directed) code the walk does not see can store anything into an
       argument, which changes its contents, not the classes the argument
       holds */
    if (f->directed) cf_escape(f, an);
    else cf_all(f, an);
  }
  (void)c;
}

/* (the call site's line is the root's, for SPINEL_CLS_FLOW=why) */
#define cf_call_any(f, v, nm, argv, argc, blk) cf_call_any_at((f), (v), (nm), (argv), (argc), (blk), __LINE__)

/* a call on self a method_missing may answer: the runtime calls the hook on
   an instance of a class of set `set` that has one, of any class for -1 (a
   block that may run under another self), which wakes it (cf_proto_wake) */
static void cf_self_hooks_seen(CF *f, int set) {
  if (f->rvis < 0 || !f->has_mm) return;
  for (int i = 0; i < f->nmm_cls; i++) {
    int k = f->mm_cls[i];
    if (set < 0 || cls_set_has(&f->pool[set], k)) cf_add_set(f, f->rvis, f->own[k]);
  }
}
/* A send of a computed name on a builtin container may be one of its stores (push, <<, []=, insert, fill, concat,
   replace, map!): an argument past the name, the elements of one (concat, a slice assignment, and a splat, whose
   elements are the arguments) and the block's value may each end up among the receiver's elements. */
static void cf_send_stores(CF *f, int v, int r, const int *argv, int argc, int blk) {
  const NodeTable *nt = f->nt;
  int rv = r >= 0 ? r : cf_self_recv(f, v, cf_scope_of(f, v), "send");
  if (rv < 0) return;
  int t = cf_entry(f, -(v + 2), "#ds");
  for (int i = 1; i < argc; i++) {
    NodeKind k = nt_kind(nt, argv[i]);
    if (k == NK_BlockArgumentNode) continue;
    int a = k == NK_SplatNode ? nt_ref(nt, argv[i], "expression") : argv[i];
    if (k != NK_SplatNode) cf_store(f, rv, a);
    cf_load(f, a, t);
  }
  cf_load(f, t, t);
  cf_store(f, rv, t);
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_store(f, rv, blk);
}
static void cf_send_writers(CF *f, int v, int r, const int *argv, int argc) {
  Compiler *c = f->c;
  Scope *sc = &c->scopes[cf_scope_of(f, v)];
  int ks = r >= 0 ? cf_set_of(f, r) : sc->def_node >= 0 && sc->class_id >= 0 ? f->desc[sc->class_id] : CF_EMPTY;
  for (int k = 0; k < c->nclasses; k++) {
    const ClsSet *s = &f->pool[ks];   /* (read for each class: the writers bound below may add a set, which moves the pool) */
    int in = s->all;
    if (!in) in = cls_set_has(s, k);
    for (int x = in ? k : -1; x >= 0; x = c->classes[x].parent)
      for (int w = 0; w < c->classes[x].nwriters; w++) {
        const char *ivn = NULL;
        ivn = ivar_name_of(c->classes[x].writers[w]);
        int ie = cf_entry(f, f->fam[k], ivn);
        /* (a writer takes one argument: a send's value, unless a splat or a
           keyword hash hands it another) */
        NodeKind vk = argc == 2 ? nt_kind(f->nt, argv[1]) : NK_SplatNode;
        if (!nt_is_nonpos_arg_kind(vk)) cf_flow(f, argv[1], ie);
        else cf_all(f, ie);
      }
  }
}

/* The scalar helpers (#8837, decision 5): desugar_builtin_scalar_calls
   rewrites `recv.gcd(x)` into `__int_gcd__1(recv, x)` inside the type
   fixpoint, after this walk, so the walk binds such a call to the helpers
   of its name itself: the receiver (in a helper's own body, a
   receiverless call's is its `__self`) to the first parameter, the
   arguments to the rest, and the helper's value to the call's. A call the
   desugar leaves alone (a receiver that is no Integer, a splat) binds
   values the helper never sees, which only widens it. */
static int cf_enum_copy_bind(CF *f, int mi);
static void cf_scal_build(CF *f) {
  Compiler *c = f->c;
  static const char *const pre[] = { "__int_", "__flt_", "__cmp_" };
  f->scal_mi = sp_xcalloc((size_t)c->nscopes + 1, 1);
  f->scal = sp_xmalloc(sizeof *f->scal * (size_t)(c->nscopes + 1));
  for (int mi = 1; mi < c->nscopes; mi++) {
    const char *nm = c->scopes[mi].name;
    if (!nm || c->scopes[mi].is_cmethod || c->scopes[mi].class_id >= 0 || !cf_prelude_scope(f, mi)) continue;
    /* a copy of an Enumerable method for one call (desugar_builtins): bound
       from that call, else from every call of the method's name, as a
       helper is (its first parameter is the receiver) */
    if (CF_CLOSED(f) && !strncmp(nm, "__enum_", 7) && strncmp(nm, "__enumw_", 8)) {
      if (cf_enum_copy_bind(f, mi)) { f->scal_mi[mi] = 1; continue; }
      const char *b = nm + 7, *e = b + strlen(b), *u = NULL;
      for (const char *q2 = b + 1; *q2; q2++) if (q2[0] == '_' && q2[1] == '_') u = q2;
      if (u) { const char *d = u + 2; while (*d >= '0' && *d <= '9') d++; if (!*d && d > u + 2) e = u; }
      if (e > b) {
        char *base = sp_xmalloc((size_t)(e - b) + 1);
        memcpy(base, b, (size_t)(e - b)); base[e - b] = 0;
        f->scal[f->nscal].base = base; f->scal[f->nscal].mi = mi; f->nscal++;
        f->scal_mi[mi] = 1;
      }
      continue;
    }
    int q = -1;
    for (int i = 0; i < 3 && q < 0; i++) if (!strncmp(nm, pre[i], 6)) q = i;
    if (q < 0 || !nm[6]) continue;
    /* the base name: past the prefix, less a clone's `__<n>` */
    const char *b = nm + 6, *e = b + strlen(b), *u = strstr(b, "__");
    if (u && u > b) { const char *d = u + 2; while (*d >= '0' && *d <= '9') d++; if (!*d && d > u + 2) e = u; }
    char *base = sp_xmalloc((size_t)(e - b) + 1);
    memcpy(base, b, (size_t)(e - b)); base[e - b] = 0;
    f->scal[f->nscal].base = base; f->scal[f->nscal].mi = mi; f->nscal++;
    f->scal_mi[mi] = 1;
  }
  /* desugar_enum_walk_calls rewrites `enum.map { break }` into
     `__enumw_map(enum) { }` inside the fixpoint too: each helper by the
     names of the calls it stands for, which hand it their block as well */
  static const char *const enumw[][2] = {
    { "__enumw_map", "map" }, { "__enumw_map", "collect" }, { "__enumw_select", "select" },
    { "__enumw_select", "filter" }, { "__enumw_select", "find_all" }, { "__enumw_reject", "reject" },
    { "__enumw_filter_map", "filter_map" }, { "__enumw_each_with_object", "each_with_object" },
    { "__enumw_inject0", "inject" }, { "__enumw_inject0", "reduce" }, { "__enumw_inject1", "inject" },
    { "__enumw_inject1", "reduce" }, { "__enumw_each_slice", "each_slice" }, { "__enumw_each_cons", "each_cons" },
    { "__enumw_each_entry", "each_entry" }, { "__enumw_with_index", "with_index" },
    { "__enumw_str_chars_with_index", "with_index" }, { "__enumw_str_bytes_with_index", "with_index" },
    { "__enumw_str_lines_with_index", "with_index" }, { "__enumw_str_codepoints_with_index", "with_index" },
    { "__enumw_sum0", "sum" }, { "__enumw_sum1", "sum" }, { "__enumw_sum_splat", "sum" } };
  for (size_t i = 0; CF_CLOSED(f) && i < sizeof enumw / sizeof enumw[0]; i++) {
    int mi = comp_method_index(c, enumw[i][0]);
    if (mi <= 0 || !cf_prelude_scope(f, mi)) continue;
    f->scal = sp_xrealloc(f->scal, sizeof *f->scal * (size_t)(f->nscal + 1));
    f->scal[f->nscal].base = sp_xstrdup(enumw[i][1]); f->scal[f->nscal].mi = mi; f->nscal++;
    f->scal_mi[mi] = 1;
  }
  qsort(f->scal, (size_t)f->nscal, sizeof *f->scal, sp_str_ptr_cmp);
}
static void cf_scal_bind(CF *f, int v, const char *nm, int r, const int *argv, int argc, int blk) {
  if (!f->nscal) return;
  int lo = 0, hi = f->nscal;
  while (lo < hi) { int m = (lo + hi) / 2; if (strcmp(f->scal[m].base, nm) < 0) lo = m + 1; else hi = m; }
  if (lo >= f->nscal || strcmp(f->scal[lo].base, nm)) return;
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(f->nt, argv[i]);
    if (nt_is_nonpos_arg_kind(k)) return;   /* (no rewrite) */
  }
  int recv = r >= 0 ? r : cf_lv(f, v, "__self");
  for (int j = lo; j < f->nscal && !strcmp(f->scal[j].base, nm); j++) {
    int mi = f->scal[j].mi;
    if (recv >= 0) cf_flow(f, recv, cf_param_el(f, mi, 0));
    for (int i = 0; i < argc; i++) cf_flow(f, argv[i], cf_param_el(f, mi, i + 1));
    cf_flow(f, f->ret_el[mi], v);
    if (blk >= 0) cf_bind_block(f, mi, blk);
  }
}
/* `k = Struct.new(:a) { }` (or Data.define): the analysis made an
   anonymous class for it (StructAnon_*, keyed to the write or to the call),
   whose Class object the call answers */
static void cf_anon_struct_value(CF *f, int v) {
  Compiler *c = f->c;
  if (!f->nanon) return;
  int p = f->par ? f->par[v] : -1;
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].is_anon_struct) continue;
    int d = c->classes[k].def_node;
    if (d == v || (d >= 0 && d == p && nt_kind(f->nt, d) == NK_LocalVariableWriteNode && nt_ref(f->nt, d, "value") == v))
      cf_add_set(f, v, cf_classval(f, k));
  }
}
/* The protocol methods whose objects the runtime has now seen (rvis holds
   an instance of a class that answers with the method): its callbacks reach
   them, their parameters take what the runtime has seen and their values
   are handed to it. A method of no class, of a builtin's class or module,
   or of a class object is reachable from the start. 1 when any woke. */
static int cf_proto_wake(CF *f) {
  Compiler *c = f->c;
  int woke = 0, keep = 0;
  int rs = cf_set_of(f, f->rvis);
  for (int i = 0; i < f->nproto_pend; i++) {
    int mi = f->proto_pend[i];
    Scope *s = &c->scopes[mi];
    int k = s->class_id, now = k < 0 || s->is_cmethod || k >= c->nclasses || is_builtin_class_name(c->classes[k].name) ||
                               sp_streq(c->classes[k].name, "Object") || sp_streq(c->classes[k].name, "BasicObject");
    if (!now && rs != CF_EMPTY) {
      if (rs == CF_ALL) now = 1;
      else {
        const ClsSet *r = &f->pool[rs], *d = &f->pool[f->desc[k]];
        for (int x = cls_set_next(d, -1); x >= 0 && !now; x = cls_set_next(d, x)) now = cls_set_has(r, x);
      }
    }
    if (!now) { f->proto_pend[keep++] = mi; continue; }
    for (int j = 0; j < s->nparams; j++) cf_edge(f, f->rvis, cf_param_el(f, mi, j));
    if (s->blk_param && s->blk_param[0]) cf_add_set(f, cf_lv_in(f, mi, s->blk_param), cf_proc_set(f));
    cf_edge(f, f->ret_el[mi], f->rvis);
    woke = 1;
  }
  f->nproto_pend = keep;
  return woke;
}
/* method mi is called by a Method object or a send of a computed name: its
   parameters take what those hand on, and its value (a memo handed back, a
   value sent on) is handed on in turn */
static void cf_dyn_takes(CF *f, int mi) {
  Scope *s = &f->c->scopes[mi];
  for (int i = 0; i < s->nparams; i++) cf_edge(f, f->dynarg, cf_param_el(f, mi, i));
  if (s->blk_param && s->blk_param[0]) cf_add_set(f, cf_lv_in(f, mi, s->blk_param), cf_proc_set(f));
  cf_edge(f, f->ret_el[mi], f->dynarg);
}
/* a method only a send of a computed name calls, once one's receiver may
   be an object of its class (a class method: the Class object): its
   parameters take what such sends hand on, as in cf_solve's seeding */
static int cf_dsend_wake(CF *f) {
  Compiler *c = f->c;
  int woke = 0, keep = 0, all = 0;
  int *rs = sp_xmalloc(sizeof(int) * ((size_t)f->ndsend + 1));
  for (int i = 0; i < f->ndsend; i++) {
    int v = f->dsend[i], r = nt_ref(f->nt, v, "receiver");
    /* (a class method's self is its Class object, which no self element
       holds; a block's self is its scope's unless the block may run under
       another self, as for any bare call in a block: cf_collect_exec; then
       the runner's receiver, when the walk knows it and the runner is no
       program method that may call the block on another self:
       cf_exec_self_recv_ex) */
    int si = cf_scope_of(f, v);
    int other_self = cf_owner_block(f, v, 0) >= 0 && cf_in_exec_block(f, v);
    int own_exec = 0, er = r < 0 && other_self ? cf_exec_self_recv_ex(f, v, &own_exec) : -1;
    int re = r >= 0 ? r : other_self ? (own_exec ? -1 : er) :
             c->scopes[si].is_cmethod ? -1 : cf_self_recv(f, v, si, nt_str(f->nt, v, "name"));
    rs[i] = re >= 0 ? cf_set_of(f, re) : CF_ALL;
    if (rs[i] == CF_ALL) all = 1;
  }
  for (int i = 0; i < f->ndsend_pend; i++) {
    int mi = f->dsend_pend[i];
    Scope *s = &c->scopes[mi];
    int k = s->class_id, now = all || k < 0 || k >= c->nclasses || is_builtin_class_name(c->classes[k].name) ||
                               sp_streq(c->classes[k].name, "Object") || sp_streq(c->classes[k].name, "BasicObject") ||
                               sp_streq(c->classes[k].name, "Kernel");
    const ClsSet *d = !now ? &f->pool[f->desc[k]] : NULL;
    /* (a computed `new` on the Class object runs initialize; a module's
       desc leaves the module out, whose Class object answers its own
       singleton methods) */
    int by_cls = s->is_cmethod || sp_streq(s->name, "initialize");
    for (int j = 0; j < f->ndsend && !now; j++) {
      if (rs[j] == CF_EMPTY) continue;
      const ClsSet *r = &f->pool[rs[j]];
      if (s->is_cmethod && cls_set_has(r, k + c->nclasses)) now = 1;
      /* a module's instance method is a singleton method of each Class
         object that extends it, or extends a module including it: any
         Class object in the set may be one */
      if (!s->is_cmethod && f->mod[k])
        for (int x = c->nclasses; x < 2 * c->nclasses && !now; x++) now = cls_set_has(r, x);
      for (int x = cls_set_next(d, -1); x >= 0 && !now; x = cls_set_next(d, x))
        now = (!s->is_cmethod && cls_set_has(r, x)) || (by_cls && cls_set_has(r, x + c->nclasses));
    }
    if (!now) { f->dsend_pend[keep++] = mi; continue; }
    cf_dyn_takes(f, mi);
    woke = 1;
  }
  free(rs);
  f->ndsend_pend = keep;
  return woke;
}
/* A module_function is one scope for both of its spellings, `Mod.m(x)`
   and an includer's private `m(x)`, and the second reaches no class
   method by its chain: every call of the name binds it (a call of
   another method of the name only widens it). */
static void cf_modfn_bind(CF *f, int v, const char *nm, const int *argv, int argc, int blk) {
  Compiler *c = f->c;
  if (!nm || !f->modfn_any) return;
  /* (only the names such a method has: building a name's list asks every class) */
  if (!f->bn_names) {
    f->bn_names = sp_xmalloc(sizeof(char *) * ((size_t)c->nscopes + 1));
    for (int mi = 1; mi < c->nscopes; mi++)
      if (c->scopes[mi].name && (c->scopes[mi].is_module_function || f->byname[mi])) f->bn_names[f->nbn_names++] = c->scopes[mi].name;
    qsort(f->bn_names, (size_t)f->nbn_names, sizeof *f->bn_names, sp_str_ptr_cmp);
  }
  if (!bsearch(&nm, f->bn_names, (size_t)f->nbn_names, sizeof *f->bn_names, sp_str_ptr_cmp)) return;
  CFByName *b = cf_byname(f, nm);
  for (int side = 0; side < 2; side++)
    for (int i = 0; i < (side ? b->ncm : b->n); i++) {
      int mi = side ? b->cmi[i] : b->mi[i];
      if (!c->scopes[mi].is_module_function && !f->byname[mi]) continue;
      cf_bind_args(f, mi, argv, argc);
      cf_bind_block(f, mi, blk);
      cf_flow(f, f->ret_el[mi], v);
    }
}
/* desugar_builtins gives each call of an Enumerable method a copy of the
   generic definition (`__enum_find__3`), which codegen calls with the
   site's receiver first, its arguments and its block: bound here from
   that site (enum_site), as the call itself binds nothing to the copy.
   0 for a scope that is no such copy, or a site the walk cannot bind
   (a splat, keywords, a block argument, a receiver it cannot name). */
static int cf_enum_copy_bind(CF *f, int mi) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  int d = c->scopes[mi].def_node;
  int site = d >= 0 ? (int)nt_int(nt, d, "enum_site", -1) : -1;
  if (site < 0 || site >= f->nnodes || nt_kind(nt, site) != NK_CallNode) return 0;
  int an; const int *av = nt_call_args(nt, site, &an);
  if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS)) return 0;
  int r = nt_ref(nt, site, "receiver");
  if (r < 0) r = cf_self_recv(f, site, cf_scope_of(f, site), nt_str(nt, site, "name"));
  if (r < 0) return 0;
  cf_flow(f, r, cf_param_el(f, mi, 0));
  for (int i = 0; i < an; i++) cf_flow(f, av[i], cf_param_el(f, mi, i + 1));
  cf_bind_block(f, mi, nt_ref(nt, site, "block"));
  cf_flow(f, f->ret_el[mi], site);
  return 1;
}
/* (directed, the closed world) what a call the walk cannot follow answers,
   by its name: the Class objects a reflection hands out, a Method object,
   a builtin's report, a constant's or an ivar's value, a block's value, or
   anything the program can make (f->every, else every class) for the rest
   (eval, a computed send, catch). Its arguments are handed to the runtime
   and to what a dynamic call hands on (a method of an opaque name takes
   them, cf_solve), and its block's parameters take them too. */
static int cf_name_in(const char *nm, const char *const *names) {
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* every Class object, and the builtin ones: what a class reflection the
   walk cannot follow hands out */
static int cf_every_class(CF *f) {
  Compiler *c = f->c;
  int b = cf_tb(f, 0);
  for (int k = 0; k < c->nclasses; k++) cf_tb_bit(f, b, k + c->nclasses);
  return cf_union(f, cf_pool_tb(f, b, 0, 0), cf_bv_set(f));
}
/* ...as the value of a reflection (superclass) and the elements of one that
   answers an Array of them (ancestors, subclasses; the undirected walk holds
   a value's elements in the value's own set) */
static void cf_class_reflection_answer(CF *f, int v, int every) {
  cf_add_set(f, v, every);
  if (f->directed) cf_add_set(f, cf_el_cont(f, v), every);
}
/* (directed) a call of method name `nm` the walk does not bind answers what a program method of the name answers,
   either side (cf_byname), its block bound to each (blk, -1 for none), and with `readers` an attr_reader's ivar; a
   prelude method's value is the builtin's, which the callers add as builtin kinds (cf_prelude_scope) */
static void cf_byname_values(CF *f, const char *nm, int v, int readers, int blk) {
  CFByName *b = cf_byname(f, nm);
  int *mis[2] = { b->mi, b->cmi }, ns[2] = { b->n, b->ncm }, *rd = b->rd, nrd = readers ? b->nrd : 0;
  for (int side = 0; side < 2; side++)
    for (int i = 0; i < ns[side]; i++) {
      int mi = mis[side][i];
      if (cf_prelude_scope(f, mi)) continue;
      cf_flow(f, f->ret_el[mi], v);
      cf_bind_block(f, mi, blk);
    }
  /* an attr_reader can answer the call too, with its ivar */
  for (int i = 0; i < nrd; i++) {
    int k = rd[i];
    if (f->c->classes[k].is_native_class) continue;
    const char *ivn = ivar_name_of(comp_resolve_alias(f->c, k, nm));
    cf_flow(f, cf_entry(f, f->fam[k], ivn), v);
  }
}
/* May a constant naming the class or value at node r be NameError or
   NoMethodError? Not one naming a class of the program's that is neither, nor
   a builtin class or module but these two whose name the program writes no
   constant of (`module N; String = NameError; end` makes N::String one); any
   other may (`Base = NameError`, `Made = Class.new(NameError)`) */
static int cf_nameerror_class(Compiler *c, int k, int may_set);
static int cf_const_may_be_nerr(CF *f, int r, int any_const_set) {
  Compiler *c = f->c;
  const char *cn = key_name(c, r);
  if (!cn) return 1;
  if (sp_streq(cn, "NameError") || sp_streq(cn, "NoMethodError")) return 1;
  int k = const_node_class_index(c, r);
  if (k >= 0) return cf_nameerror_class(c, k, any_const_set || f->dyn_all);
  if (any_const_set || f->dyn_all || cf_entry_has(f, CF_K_CONSTW, cf_const_key(cn))) return 1;
  return !is_builtin_class_name(cn) && !is_builtin_module_name(cn) && !is_builtin_exception_name(cn);
}
/* Is class k of the program a NameError (NoMethodError's too), or one whose
   superclass may be (a constant the walk cannot name, a value)? may_set:
   the program may set a constant by name (a const_set, a send of it or of
   a computed name) */
static int cf_nameerror_class(Compiler *c, int k, int may_set) {
  for (int guard = 0; k >= 0 && guard < 256; guard++) {
    int sc = class_def_super(c->nt, c->classes[k].def_node);
    if (sc < 0) return 0;
    if (!nt_is_const_ref_kind(nt_kind(c->nt, sc))) {
      /* (a Struct.new's or a Data.define's class is neither; any other value may be) */
      int sr = nt_kind(c->nt, sc) == NK_CallNode ? nt_ref(c->nt, sc, "receiver") : -1;
      const char *rn = sr >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, sr)) ? key_name(c, sr) : NULL;
      return !(rn && (sp_streq(rn, "Struct") || sp_streq(rn, "Data")));
    }
    const char *sn = key_name(c, sc);
    if (!sn || sp_streq(sn, "NameError") || sp_streq(sn, "NoMethodError")) return 1;
    int next = c->classes[k].parent;
    if (next < 0) next = const_node_class_index(c, sc);
    /* (a builtin exception name the program writes or may set,
       `LoadError = NameError`, may be a NameError still) */
    if (next < 0) return !is_builtin_class_name(sn) &&
                         (!is_builtin_exception_name(sn) || may_set || elab_source_writes_const(c, sn, 0));
    if (next == k) break;
    k = next;
  }
  return 0;
}
/* What a NameError's `name` may answer beside a String or a Symbol: the name
   a construction of one hands it, NameError.new(msg, name) (NoMethodError's
   too, and `exception`, also through a send of the literal name). Every such
   call whose receiver may be one of them hands its name argument here; a
   splat, a send or a Method of a name the walk cannot read, or a program's
   subclass of either (whose initialize may hand anything on), any value */
static void cf_nerr_names(CF *f) {
  const NodeTable *nt = f->nt;
  Compiler *c = f->c;
  /* (a const_set, by its name or a send of the literal one, may give a
     builtin's name to NameError: such a name is no builtin's then; a send
     of a name the walk cannot read may too, which only the superclass test
     below takes, as before this a builtin exception superclass's was any) */
  int any_const_set = 0, dyn_send = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && sp_streq(nm, "const_set")) { any_const_set = 1; break; }
    int an; const int *av = nm && is_send_family(nm) ? nt_call_args(nt, id, &an) : NULL;
    if (!av) continue;
    /* (the name sent, past the names of sends it sends: `public_send(:send,
       name, ..)`) */
    const char *sn = NULL;
    for (int j = 0; j < an; j++) {
      NodeKind kj = nt_kind(nt, av[j]);
      sn = kj == NK_SymbolNode ? nt_str(nt, av[j], "value") : kj == NK_StringNode ? nt_str(nt, av[j], "content") : NULL;
      if (!sn || !is_send_family(sn)) break;
    }
    if (an < 1) continue;
    if (!sn || is_send_family(sn)) dyn_send = 1;
    else if (sp_streq(sn, "const_set")) { any_const_set = 1; break; }
  }
  for (int k = 0; k < c->nclasses; k++)
    if (!f->mod[k] && cf_nameerror_class(c, k, any_const_set || dyn_send || f->dyn_all)) { cf_all(f, f->nerr_name); return; }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    int ctor = sp_streq(nm, "new") || sp_streq(nm, "exception");
    int sends = is_send_family(nm), meth = sp_streq(nm, "method") || sp_streq(nm, "public_method");
    if (!ctor && !sends && !meth) continue;
    int r = nt_ref(nt, id, "receiver");
    if (r < 0) continue;   /* (a class method's own new: a program class's, none of them a NameError) */
    if (nt_is_const_ref_kind(nt_kind(nt, r)) && !cf_const_may_be_nerr(f, r, any_const_set)) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    int at = 1;
    if (sends || meth) {
      /* (the name a send or a Method calls, past the names of sends it
         sends (`public_send(:send, :new, ..)`): a literal one only new or
         exception counts, whose message and name arguments follow it) */
      int j = 0;
      const char *sn = NULL;
      for (; j < an; j++) {
        NodeKind kj = nt_kind(nt, av[j]);
        sn = kj == NK_SymbolNode ? nt_str(nt, av[j], "value") : kj == NK_StringNode ? nt_str(nt, av[j], "content") : NULL;
        if (!sn || !is_send_family(sn) || (meth && j == 0)) break;
      }
      if (!sn) { if (j < an) { cf_all(f, f->nerr_name); return; } continue; }
      if (!sp_streq(sn, "new") && !sp_streq(sn, "exception")) continue;
      if (meth) { cf_all(f, f->nerr_name); return; }   /* (a Method of new: called with what the walk does not follow) */
      at = j + 2;   /* (the message first, then the name) */
    }
    for (int i = 0; i < an; i++) {
      NodeKind k = nt_kind(nt, av[i]);
      if (k == NK_SplatNode || k == NK_ForwardingArgumentsNode) { cf_all(f, f->nerr_name); return; }
      if (i == at && k != NK_KeywordHashNode && k != NK_BlockArgumentNode) cf_flow(f, av[i], f->nerr_name);
    }
  }
}
/* Does the program spell, as a Symbol or a String, a name that makes a
   Method (method, public_method, ...), which a send of a computed name may
   then call? */
static int cf_spells_method_maker(CF *f) {
  const NodeTable *nt = f->nt;
  if (f->spells_maker) return f->spells_maker > 1;
  f->spells_maker = 1;
  NT_FOREACH_KIND(nt, NK_SymbolNode, y) if (is_method_object_maker(nt_str(nt, y, "value"))) { f->spells_maker = 2; return 1; }
  NT_FOREACH_KIND(nt, NK_StringNode, y) if (is_method_object_maker(nt_str(nt, y, "content"))) { f->spells_maker = 2; return 1; }
  return 0;
}
/* (directed) The call nm on a receiver recv_el of every class: what a builtin container among them keeps. The arguments
   themselves, for a store; the elements of one, for a merge, a splat or a slice assignment; the block's value, for
   map! and fill. A name with no row that a container may answer (a method of a reopened Array, an alias of concat)
   keeps all of those. */
static void cf_any_fills(CF *f, int v, int recv_el, const char *nm, const int *argv, int argc, int blk) {
  const NodeTable *nt = f->nt;
  static const TyKind fams[] = { BOP_ANY_ARRAY, BOP_ANY_HASH, BOP_ANY_RECV };
  if (!f->directed || recv_el < 0) return;
  int stores = 0, merges = 0, block = 0, rows = 0;
  for (int i = 0; i < 3; i++) {
    int s = bop_share_named(fams[i], nm);
    rows |= s != 0;
    stores |= s == BSH_STORE_LAST || s == BSH_STORE_ALL || s == BSH_STORE_TAIL || s == BSH_FILL || s == BSH_MERGE;
    merges |= s == BSH_MERGE;
    block |= s == BSH_FILL || s == BSH_ITER_MAP_BANG;
  }
  if (!stores && !block && !sp_streq(nm, "flatten!") && cf_name_leaves_container(f, nm)) return;
  int open = cf_open_named(f, nm);
  if (open) cf_open_self_takes(f, v, recv_el, nm);
  if (!rows || open) stores = merges = block = 1;
  int t = -1;
  for (int a = 0; a < argc && stores; a++) {
    NodeKind k = argv[a] < f->nnodes ? nt_kind(nt, argv[a]) : NK_NONE;
    if (k == NK_BlockArgumentNode || k == NK_SymbolNode) continue;
    int spread = k == NK_SplatNode, an = spread ? nt_ref(nt, argv[a], "expression") : argv[a];
    if (!spread) cf_store(f, recv_el, an);
    if (!spread && !merges && !(is_index_assign(nm) && a == argc - 1 && cf_index_assign_splices(f, recv_el, argv, argc))) continue;
    if (t < 0) t = cf_entry(f, -(v + 2), "#mg");
    cf_load(f, an, t);
    if (spread && merges) cf_load(f, t, t);
  }
  if (t >= 0) cf_store(f, recv_el, t);
  if (block && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_store(f, recv_el, blk);
  else if (block) cf_keeps_proc_value(f, recv_el, argv, argc, blk);
  if (sp_streq(nm, "flatten!")) {
    t = cf_entry(f, -(v + 2), "#fb");
    cf_load(f, recv_el, t);
    cf_load(f, t, t);
    cf_store(f, recv_el, t);
  }
}
/* A builtin's method nm (NULL: a name the walk does not know) called through a Method, a Symbol's Proc or inject's
   Symbol, which v makes: what it is handed, the objects of arg and what they hold (`concat`), may go into the
   containers of to. */
static void cf_named_fills(CF *f, int v, const char *nm, int to, int arg, const char *slot) {
  if (to < 0 || arg < 0 || (nm && cf_name_leaves_container(f, nm))) return;
  int e = cf_entry(f, -(v + 2), slot);
  cf_store(f, to, arg);
  cf_load(f, arg, e);
  cf_store(f, to, e);
}
/* `a.inject(memo, :<<)`, `a.each_with_object(memo, &:concat)`: the Symbol's builtin fills the memo or an element */
static void cf_symbol_fills(CF *f, int v, int r, int reduce, const int *argv, int argc, int blk) {
  const NodeTable *nt = f->nt;
  const char *nm = NULL;
  if (blk < 0 && argc > 0 && nt_kind(nt, argv[argc - 1]) == NK_BlockArgumentNode) blk = argv[--argc];
  int e = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  if (e >= 0) nm = nt_kind(nt, e) == NK_SymbolNode ? nt_str(nt, e, "value") : NULL;
  /* (`&:m` written out as a block of one parameter, whose second is added later) */
  else if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && sym_proc_block_name(nt, blk)) nm = sym_proc_block_name(nt, blk);
  else {
    if (!reduce || argc < 1 || blk >= 0) return;
    NodeKind k = nt_kind(nt, argv[argc - 1]);
    nm = k == NK_SymbolNode ? nt_str(nt, argv[argc - 1], "value") : k == NK_StringNode ? nt_str(nt, argv[argc - 1], "content") : NULL;
    argc--;
  }
  if (r < 0 || (nm && cf_name_leaves_container(f, nm))) return;
  int el = cf_entry(f, -(v + 2), "#sf"), memo = argc >= 1 && !nt_is_nonpos_arg_kind(nt_kind(nt, argv[0])) ? argv[0] : -1;
  cf_load(f, r, el);
  if (reduce) {
    cf_named_fills(f, v, nm, el, el, "#sg");
    cf_named_fills(f, v, nm, memo, el, "#sh");
  }
  else cf_named_fills(f, v, nm, el, memo, "#sg");
}
/* `a.method(:push)`, `m.bind(a)`, `m.bind_call(a, x)`: what the Method is called with (dynarg; anything in the unified
   walk) may go into a, and a call of it may answer a or an element of it. */
static void cf_method_fills(CF *f, int v, int r, const char *nm, const int *argv, int argc) {
  const NodeTable *nt = f->nt;
  int binds = is_bind_name(nm) || is_bind_call(nm), to = r;
  const char *sym = NULL;
  if (argc < 1) return;
  if (binds) to = nt_kind(nt, argv[0]) == NK_SplatNode ? -1 : argv[0];
  else {
    if (!is_method_object_maker(nm) || is_instance_method_name(nm)) return;
    NodeKind k = nt_kind(nt, argv[0]);
    sym = k == NK_SymbolNode ? nt_str(nt, argv[0], "value") : k == NK_StringNode ? nt_str(nt, argv[0], "content") : NULL;
    if (to < 0) to = cf_self_recv(f, v, cf_scope_of(f, v), nm);
  }
  if (to < 0 || (sym && cf_name_leaves_container(f, sym))) return;
  if (!f->directed) { cf_all(f, to); return; }
  cf_named_fills(f, v, sym, to, f->dynarg, "#mf");
  if (!sym || cf_answers_held(sym, 1)) { cf_load(f, to, v); cf_flow(f, to, v); }
}
static void cf_opaque_answer(CF *f, int v, int r, const char *nm, const int *argv, int argc, int blk) {
  const NodeTable *nt = f->nt;
  static const char *const classes[] = { "superclass", "ancestors", "included_modules", "subclasses", "owner",
    "singleton_class", NULL };
  static const char *const reports[] = { "method", "public_method", "instance_method", "singleton_method",
    "unbind", "bind", "define_method", "define_singleton_method", "instance_variables", "caller",
    "caller_locations", "__method__", "instance_methods", "public_instance_methods", "const_source_location",
    "binding", "remove_instance_variable", NULL };
  static const char *const execs[] = { "instance_exec", "instance_eval", "class_eval", "class_exec",
    "module_eval", "module_exec", NULL };
  /* Kernel's catch answers its block's value or what a throw of its tag
     hands it: not the opaque rule below, whose every-class answer for
     `si = catch(:t) { ... }` in date's strptime reached every keyword
     argument a dispatcher forwards. Every call named throw, whatever its
     receiver or target, hands its value to throw_el and then goes on to
     the opaque rule (its value escapes for UncaughtThrowError#value); a
     throw by a computed name hands it to dynarg, which catch reads too. A
     program's own catch keeps the opaque rule (an_user_defines_method). */
  for (int i = 0; f->fwd_el >= 0 && i < argc; i++)
    if (nt_kind(nt, argv[i]) == NK_ForwardingArgumentsNode) cf_all(f, f->fwd_el);
  if (f->throw_el >= 0 && sp_streq(nm, "throw")) {
    /* (a splat or a forwarding moves the value off argv[1]) */
    int spread = 0;
    for (int i = 0; i < argc; i++) {
      NodeKind ak = nt_kind(nt, argv[i]);
      spread |= ak == NK_SplatNode || ak == NK_ForwardingArgumentsNode;
    }
    if (spread) cf_all(f, f->throw_el);
    else if (argc >= 2) cf_flow(f, argv[1], f->throw_el);
  }
  int kernel_fn = r < 0 || ((nt_kind(nt, r) == NK_ConstantReadNode ||
                             (nt_kind(nt, r) == NK_ConstantPathNode && nt_ref(nt, r, "parent") < 0)) &&
                            nt_name_is(nt, r, SYM_KERNEL));
  if (kernel_fn && f->throw_el >= 0 && sp_streq(nm, "catch") && !an_user_defines_method(f->c, nm)) {
    /* (an `it` or `_1` block reads the tag through no element: its value is every class, as before) */
    int bp = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "parameters") : -1;
    int implicit = bp >= 0 && (nt_kind(nt, bp) == NK_ItParametersNode || nt_kind(nt, bp) == NK_NumberedParametersNode);
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && !implicit) { cf_all_block_params(f, blk); cf_flow(f, blk, v); }
    else { if (implicit) cf_all_block_params(f, blk); cf_all(f, v); }
    cf_flow(f, f->throw_el, v);
    cf_flow(f, f->dynarg, v);
    cf_flow(f, f->fwd_el, v);
    return;
  }
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(nt, argv[i]);
    if (k == NK_BlockArgumentNode) continue;
    int a = k == NK_SplatNode ? nt_ref(nt, argv[i], "expression") : argv[i];
    cf_escape(f, a);
    cf_edge(f, a, f->dynarg);
    if (k == NK_SplatNode) cf_load(f, a, f->dynarg);
  }
  int has_blk = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode;
  /* instance_eval and class_eval hand their block the receiver */
  if (sp_streq(nm, "instance_eval") || sp_streq(nm, "class_eval") || sp_streq(nm, "module_eval")) {
    int rv = r >= 0 ? r : cf_self_recv(f, v, cf_scope_of(f, v), nm);
    if (rv >= 0) cf_edge(f, rv, f->dynarg);
  }
  if (has_blk) { cf_dyn_block_params(f, blk); cf_escape(f, blk); }
  /* a method of the program by the name may be the one this call runs
     (a user `superclass`, an object's own `bind`): its value too */
  cf_byname_values(f, nm, v, argc == 0, blk);
  int every = cf_every_class(f);
  if (cf_name_in(nm, classes)) { cf_class_reflection_answer(f, v, every); return; }
  if (cf_name_in(nm, reports)) {
    /* a Method (method, public_method, singleton_method, bind) is called
       by its `[]` as a Proc is: the Proc set, whose `pr` the typing of a
       boxed `[]` reads */
    int set = (is_method_object_maker(nm) && !is_instance_method_name(nm)) || is_bind_name(nm) ? cf_proc_set(f) : cf_bv_set(f);
    cf_add_set(f, v, set);
    cf_add_set(f, cf_el_cont(f, v), cf_bv_set(f));
    /* what a call of the Method answers is the Method's too, as a Proc's
       body's value is the Proc's: `[1, 2].map(&K.method(:make))` holds
       what make answers. By the name it spells, the methods of that name
       and the ivar an attr_reader of it reads (cf_byname_values), what a
       method_missing answers (an object of another class may answer the
       name by it), and any builtin kind (a builtin's method of the name,
       a prelude method's); a name it does not spell, and `new`, `allocate`
       or a name the walk cannot follow, answer anything. A bind or an
       unbind keeps what its receiver holds. */
    if (is_method_object_maker(nm)) {
      NodeKind ak = argc >= 1 ? nt_kind(nt, argv[0]) : NK_NONE;
      const char *sym = ak == NK_SymbolNode ? nt_str(nt, argv[0], "value") : ak == NK_StringNode ? nt_str(nt, argv[0], "content") : NULL;
      if (!sym || is_new_name(sym) || is_allocate_name(sym) || cf_opaque_name(sym)) cf_all(f, v);
      else {
        cf_add_set(f, v, cf_bk_any(f));
        cf_byname_values(f, sym, v, 1, -1);
        cf_byname_values(f, METHOD_MISSING_NAME, v, 0, -1);
      }
    }
    else if (r >= 0 && (is_bind_name(nm) || is_unbind_name(nm))) cf_flow(f, r, v);
    return;
  }
  if (sp_streq(nm, "extend") || sp_streq(nm, "instance_variable_set") || sp_streq(nm, "const_set") ||
      sp_streq(nm, "local_variable_set")) {
    if (sp_streq(nm, "extend")) {
      int rv = r >= 0 ? r : cf_self_recv(f, v, cf_scope_of(f, v), nm);
      if (rv >= 0) cf_flow(f, rv, v);
    }
    else if (argc >= 2) cf_flow(f, argv[argc - 1], v);
    /* (into the ivar of every class: the receiver's classes are not asked) */
    if (sp_streq(nm, "instance_variable_set") && argc == 2 && cf_ivar_lit(f, v)) cf_ivar_write_any(f, cf_ivar_lit(f, v), argv[1]);
    return;
  }
  if (sp_streq(nm, "const_get")) {
    cf_add_set(f, v, every);
    for (int i = 0; i < f->ent_cap; i++) if (f->ent[i].name && f->ent[i].cls == CF_K_CONST) cf_flow(f, f->ent[i].el, v);
    /* (and a value a const_set of a computed name keeps) */
    for (int s = an_calls_named_first(f->c, "const_set"); s >= 0; s = an_calls_named_next(s)) {
      int an = 0; const int *av = rtconst_call(f->c, s) ? nt_call_args(nt, s, &an) : NULL;
      if (av) cf_flow(f, av[1], v);
    }
    return;
  }
  if (sp_streq(nm, "instance_variable_get")) {
    cf_add_set(f, v, cf_bv_set(f));
    cf_edge(f, f->rtc, v);
    const char *lit = cf_ivar_lit(f, v);
    for (int i = 0; i < f->ent_cap; i++)
      if (f->ent[i].name && f->ent[i].cls >= 0 && f->ent[i].name[0] == '@' && f->ent[i].name[1] != '@' &&
          (!lit || sp_streq(f->ent[i].name, lit))) cf_flow(f, f->ent[i].el, v);
    return;
  }
  if (cf_name_in(nm, execs)) {
    if (has_blk) { cf_flow(f, blk, v); return; }
    /* `instance_exec(&pr)`: the proc's value (a proc's element stands for
       it, as a yield's to `&pr` does) */
    int ba = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? blk : -1;
    for (int i = 0; i < argc && ba < 0; i++) if (nt_kind(nt, argv[i]) == NK_BlockArgumentNode) ba = argv[i];
    int e = ba >= 0 ? nt_ref(nt, ba, "expression") : -1;
    if (e >= 0 && nt_kind(nt, e) != NK_SymbolNode) { cf_proc_value_ready(f, e); cf_flow(f, e, v); return; }
  }
  /* (every class is no Method, which a boxed `call` asks for) */
  if (is_send_family(nm) && (argc >= 2 || (argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode)) && cf_spells_method_maker(f))
    cf_add_set(f, v, cf_proc_set(f));
  cf_all(f, v);
}
static int cf_blk_call(CF *f, int v, int r, const char *nm, const int *argv, int argc);
static int cf_blk_call_name(const char *cn);
static int cf_lit_proc_call(CF *f, int v, int r, const int *argv, int argc);
/* the name a send-family call (nm, with arguments argv) spells with a literal Symbol or String, else NULL */
static const char *cf_send_literal(const NodeTable *nt, const char *nm, const int *argv, int argc) {
  if (argc < 1 || !nm || !is_send_family(nm)) return NULL;
  NodeKind k0 = nt_kind(nt, argv[0]);
  return k0 == NK_SymbolNode ? nt_str(nt, argv[0], "value") : k0 == NK_StringNode ? nt_str(nt, argv[0], "content") : NULL;
}
/* a builtin class's new that holds what it is handed (its BOP_CLASS_NEW
   row): Hash.new(x)'s default and Array.new(n, x)'s fill value are elements
   of the new value v (`Hash.new(B.new)[:k]` is a B) */
static void cf_new_holds(CF *f, int v, const char *cls, const int *argv, int argc) {
  if (v < 0) return;
  int sh = bop_share_named(BOP_CLASS_NEW, cls);
  int at = sh == BSH_NEW_DEFAULT ? 0 : sh == BSH_NEW_FILL ? 1 : -1;
  NodeKind ak = at >= 0 && at < argc ? nt_kind(f->nt, argv[at]) : NK_SplatNode;
  if (!nt_is_nonpos_arg_kind(ak)) cf_store(f, v, argv[at]);
}

/* The C of an extension's method may yield an element of args, the Array of what the method takes, to blk, its block
   parameter. */
static void cf_cext_yields(CF *f, int args, int blk) {
  const char *en = nt_kind(f->nt, blk) == NK_LocalVariableReadNode ? nt_str(f->nt, blk, "name") : NULL;
  int om = cf_owner_def(f, blk, 0, NULL);
  if (om < 0 || !en || !f->c->scopes[om].blk_param || !sp_streq(en, f->c->scopes[om].blk_param)) return;
  for (int y = 0; y < CF_YARGS; y++) cf_load(f, args, cf_yarg_el(f, om, y));
}

static int cf_call_superclass(CF *f, int v, int r) {
  Compiler *c = f->c;
  int ps = cf_set_of(f, r);
  if (cf_set_classless(f, ps)) { cf_add_set(f, v, cf_bv_set(f)); return 1; }
  int only_classes = ps != CF_ALL && !f->pool[ps].bv && !f->pool[ps].os;
  for (int k = only_classes ? cls_set_next(&f->pool[ps], -1) : -1; k >= 0 && only_classes;
       k = cls_set_next(&f->pool[ps], k))
    if (k < c->nclasses || comp_cmethod_in_chain(c, k - c->nclasses, "superclass", NULL) >= 0)
      only_classes = 0;
  if (!only_classes) return 0;
  const ClsSet *rs = &f->pool[ps];
  int b = cf_tb(f, 1);
  for (int k = cls_set_next(rs, -1); k >= 0; k = cls_set_next(rs, k)) {
    if (k < c->nclasses) continue;
    int par = c->classes[k - c->nclasses].parent;
    if (par >= 0 && par < c->nclasses) cf_tb_bit(f, b, par + c->nclasses);
  }
  cf_add_set(f, v, cf_pool_tb(f, b, 1, 0));
  cf_add_set(f, v, cf_bset(f, 0, 0, 0, CORE_CLASS));
  return 1;
}

static void cf_call_dynarg_flow(CF *f, const NodeTable *nt, const char *nm, int r,
                                const int *argv, int argc) {
  if (is_reduce_alias(nm) || sp_streq(nm, "each_with_object")) {
    if (r >= 0) cf_load(f, r, f->dynarg);
    for (int i = 0; i < argc; i++)
      if (nt_kind(nt, argv[i]) != NK_BlockArgumentNode && nt_kind(nt, argv[i]) != NK_SymbolNode)
        cf_flow(f, argv[i], f->dynarg);
  }
  if (cf_blk_call_name(nm) || is_send_family(nm) || is_bind_call(nm)) {
    int first = is_send_family(nm) || is_bind_call(nm);
    for (int i = first; i < argc; i++) {
      NodeKind ak = nt_kind(nt, argv[i]);
      if (ak == NK_BlockArgumentNode) continue;
      if (ak == NK_ForwardingArgumentsNode && f->fwd_el >= 0) cf_all(f, f->fwd_el);
      if (ak == NK_SplatNode) cf_load(f, nt_ref(nt, argv[i], "expression"), f->dynarg);
      else {
        cf_flow(f, argv[i], f->dynarg);
        if (ak == NK_KeywordHashNode) cf_load(f, argv[i], f->dynarg);
      }
    }
  }
}

static int cf_call_opaque(CF *f, const NodeTable *nt, int v, int r, const char *nm,
                          const int *argv, int argc, int blk, int args_dyn) {
  if (f->round == 0) cf_method_fills(f, v, r, nm, argv, argc);
  int dyn_send = argc >= 1 && is_send_family(nm) &&
                 nt_kind(nt, argv[0]) != NK_SymbolNode && nt_kind(nt, argv[0]) != NK_StringNode;
  if (CF_CLOSED(f) && f->rtc >= 0 && f->dynarg >= 0) {
    cf_opaque_answer(f, v, r, nm, argv, argc, blk);
    if (dyn_send) {
      cf_send_stores(f, v, r, argv, argc, blk);
      if (argc >= 2) cf_send_writers(f, v, r, argv, argc);
    }
    return args_dyn || (dyn_send && argc >= 2) ||
           sp_streq(nm, "const_get") || sp_streq(nm, "instance_variable_get");
  }
  cf_all(f, v);
  /* (a send's arguments were handed on above, and a C extension's call takes an Array of its own, whose elements its
     C may yield) */
  int cext = !strncmp(nm, "__cext_", 7), hands = f->directed && f->dynarg >= 0 && !cext && !is_send_family(nm);
  if (cext && f->directed && argc == 5) cf_cext_yields(f, argv[3], argv[4]);
  for (int i = 0; i < argc; i++) {
    cf_all(f, argv[i]);
    if (!hands || nt_kind(nt, argv[i]) == NK_BlockArgumentNode) continue;
    if (nt_kind(nt, argv[i]) == NK_SplatNode) cf_load(f, nt_ref(nt, argv[i], "expression"), f->dynarg);
    else cf_edge(f, argv[i], f->dynarg);
  }
  if (sp_streq(nm, "instance_variable_set") && argc == 2) {
    const char *ivl = cf_ivar_lit(f, v);
    if (ivl) cf_ivar_write_any(f, ivl, argv[1]);
  }
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) { cf_all_block_params(f, blk); cf_all(f, blk); }
  if (dyn_send) {
    cf_send_stores(f, v, r, argv, argc, blk);
    if (argc >= 2) cf_send_writers(f, v, r, argv, argc);
  }
  return args_dyn || (dyn_send && argc >= 2);
}

static int cf_call_builtin(CF *f, const NodeTable *nt, int v, int r, const char *nm,
                           const int *argv, int argc, int blk, int args_dyn) {
  Compiler *c = f->c;
  int nx = r >= 0 ? cf_is_class_const(f, r) : -1;
  if (nx >= 0 && c->classes[nx].is_struct && nt_int(nt, v, "index_ctor", 0)) {
    cf_construct(f, v, nx, argv, argc, blk, call_node_own_name(nt, v));
    return args_dyn;
  }
  if (is_new_name(nm)) {
    const Scope *s = r < 0 || nt_kind(nt, r) == NK_SelfNode ? &c->scopes[cf_scope_of(f, v)] : NULL;
    if (nx >= 0 && !is_builtin_reopen_name(c->classes[nx].name)) {
      cf_construct(f, v, nx, argv, argc, blk, "[]"); return args_dyn;
    }
    if (s && s->is_cmethod && s->class_id >= 0) {
      cf_self_new(f, v, s->class_id, argv, argc, blk, "[]", -1); return args_dyn;
    }
  }
  if (nx >= 0 && comp_native_find(c, key_name(c, r), nm) >= 0) {
    if (f->rvis >= 0) for (int i = 0; i < argc; i++) cf_edge(f, argv[i], f->rvis);
    cf_native_class_answer(f, v, nx, nm, argc);
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
    return args_dyn;
  }
  int recv_el = r < 0 ? cf_self_recv(f, v, cf_scope_of(f, v), nm) : r;
  cf_builtin_rule(f, v, recv_el, argv, argc, blk, nm);
  return 1;
}

static int cf_call_bare_scope(CF *f, int v, int si, const Scope *s, const char *nm,
                              const int *argv, int argc, int blk, CFByName *bn_slot,
                              int in_exec, int args_dyn, int *out_found, int *out_obj_ver_fb, int *out_ret) {
  Compiler *c = f->c;
  int dsi = f->desc[s->class_id];
  if (f->pool[dsi].all) { cf_call_any(f, v, nm, argv, argc, blk); *out_ret = in_exec || args_dyn; return 1; }
  int own_new = s->is_cmethod && (is_new_name(nm) || is_allocate_name(nm))
                ? call_target(c, v, s->class_id, nm, CT_CMETHOD, NULL) : 0;
  if (s->is_cmethod && c->has_cm_builtin_alias && cf_alias_builds(c, s->class_id, nm)) {
    cf_self_new(f, v, s->class_id, argv, argc, blk, "[]", -1);
    *out_ret = in_exec || args_dyn; return 1;
  }
  if (own_new > 0 && is_new_name(nm) && c->scopes[own_new].def_node >= 0 &&
      !elab_def_before_call(c, v, c->scopes[own_new].def_node))
    cf_self_new(f, v, s->class_id, argv, argc, blk, "[]", -1);
  if (own_new < 0) {
    cf_add_set(f, v, f->desc[s->class_id]);
    for (int i = cls_set_next(&f->pool[dsi], -1); i >= 0; i = cls_set_next(&f->pool[dsi], i)) {
      cf_construct(f, -1, i, argv, argc, blk, nm);
      if (cf_object_container_class(c, i)) cf_untracked_container(f, v);
    }
    *out_ret = in_exec || args_dyn; return 1;
  }
  int dsn = f->pool[dsi].n;
  int v_pinned = cf_v_pinned(c, v);
  CFByName *bnp = dsn >= 1 ? cf_byname_for_known_slot(f, bn_slot, dsn) : NULL;
  int fast_nonver = bnp && cf_fast_nonver(f, v, bnp->versioned, bnp->has_tl, v_pinned);
  const unsigned char *k_flags = bnp ? bnp->k_flags : NULL;
  const int *k_mi = fast_nonver ? bnp->k_mi : NULL;
  const int *k_cm = fast_nonver ? bnp->k_cm : NULL;
  int ob_ci = bnp && bnp->has_tl ? comp_core_class(c, CORE_OBJECT) : -1;
  if (s->is_cmethod) {
    int cm = cf_lookup_cm(c, v, s->class_id, nm, k_cm, k_flags, v_pinned);
    if (cm >= 0 && cf_user_target(f, v, cm, argv, argc, blk)) *out_found = 1;
    for (int i = cls_set_next(&f->pool[dsi], -1); i >= 0 && !*out_found; i = cls_set_next(&f->pool[dsi], i)) {
      int cm2 = cf_lookup_cm(c, v, i, nm, k_cm, k_flags, v_pinned);
      if (cm2 >= 0 && cf_user_target(f, v, cm2, argv, argc, blk)) *out_found = 1;
    }
    if (!*out_found && (!k_flags || (k_flags[s->class_id] & 8)) && cf_sg_access(f, v, s->class_id, nm, argv, argc))
      *out_found = 1;
    for (int i = cls_set_next(&f->pool[dsi], -1); i >= 0; i = cls_set_next(&f->pool[dsi], i))
      if (i != s->class_id && (!k_flags || (k_flags[i] & 8)) && cf_sg_access(f, v, i, nm, argv, argc))
        *out_found = 1;
  } else {
    int ut_mi[CF_UT_CAP], ut_r[CF_UT_CAP], nut = 0;
    for (int i = cls_set_next(&f->pool[dsi], -1); i >= 0; i = cls_set_next(&f->pool[dsi], i)) {
      MethodLookup ml = { .def_class = -1 };
      int mi = cf_lookup_inst(c, v, i, nm, k_mi, k_flags, v_pinned, ob_ci, &ml);
      if (mi >= 0) {
        int hit = dsn > 1 ? cf_user_target_once(f, v, mi, argv, argc, blk, ut_mi, ut_r, &nut)
                          : cf_user_target(f, v, mi, argv, argc, blk);
        if (hit) *out_found = 1;
        if (ml.kind == ML_TABLE && !class_is_blank_slate(c, i) && object_public_method_name(nm))
          *out_obj_ver_fb = 1;
        continue;
      }
      if (ml.kind == ML_ATTR) {
        const char *ivn = ivar_name_of(comp_resolve_alias(c, i, nm));
        cf_flow(f, cf_entry(f, f->fam[i], ivn), v);
        if (cf_ivars_reflected(f, i) || in_exec) cf_all(f, v);
        *out_found = 1;
      } else if (f->rvis >= 0 && f->mm_mi[i] >= 0 && !ie_kernel_global(nm) &&
                 !(class_is_blank_slate(c, i) ? basicobject_own_method(nm) : object_public_method_name(nm))) {
        cf_add_set(f, f->rvis, f->own[i]);
        cf_runtime_sees(f, -1, argv, argc, -1);
        cf_bind_block(f, f->mm_mi[i], blk);
        cf_flow(f, f->ret_el[f->mm_mi[i]], v);
      }
    }
    if (!*out_found) {
      MethodLookup ml = { .def_class = -1 };
      int mi = cf_lookup_inst(c, v, s->class_id, nm, k_mi, k_flags, v_pinned, ob_ci, &ml);
      if (mi >= 0 && cf_user_target(f, v, mi, argv, argc, blk)) *out_found = 1;
      if (mi >= 0 && ml.kind == ML_TABLE && !class_is_blank_slate(c, s->class_id) && object_public_method_name(nm))
        *out_obj_ver_fb = 1;
    }
    if (*out_found && *out_obj_ver_fb) cf_builtin_rule(f, v, cf_self_recv(f, v, si, nm), argv, argc, blk, nm);
    if (!*out_found && f->has_mm && !ie_kernel_global(nm)) {
      for (int i = cls_set_next(&f->pool[dsi], -1); i >= 0 && !*out_found; i = cls_set_next(&f->pool[dsi], i))
        if (i < c->nclasses && f->mm_mi[i] >= 0) {
          cf_self_hooks_seen(f, dsi);
          cf_call_any(f, v, nm, argv, argc, blk);
          *out_ret = in_exec || args_dyn; return 1;
        }
    }
  }
  return 0;
}

static int cf_call_bare_kernel(CF *f, const NodeTable *nt, int v, int si, const char *nm,
                               const int *argv, int argc, int blk, unsigned nf,
                               int in_exec, int args_dyn) {
  Compiler *c = f->c;
  if (is_define_method_name(nm) && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
  if (is_proc_constructor(nm)) cf_proc_constructor(f, v, blk);
  if ((nf & CF_NF_KCONV) && blk < 0) {
    cf_add_set(f, v, cf_bv_set(f));
    if (sp_streq(nm, "Array") || sp_streq(nm, "Hash")) {
      int cont = v;
      if (f->directed) { int o = cf_el_obj(f, v); cont = f->obj_cont[o]; }
      for (int i = 0; i < argc; i++) {
        NodeKind ak = nt_kind(nt, argv[i]);
        if (ak == NK_BlockArgumentNode || ak == NK_KeywordHashNode) continue;
        int a = ak == NK_SplatNode ? nt_ref(nt, argv[i], "expression") : argv[i];
        cf_flow(f, a, cont);
        cf_load(f, a, cont);
        if (sp_streq(nm, "Hash")) cf_flow(f, a, v);
        static const char *const convs[] = { "to_ary", "to_a", "to_hash", "to_h", NULL };
        for (int q = 0; convs[q]; q++) {
          CFByName *b = cf_byname(f, convs[q]);
          for (int j = 0; j < b->n; j++) {
            if (cf_prelude_scope(f, b->mi[j])) continue;
            cf_load(f, f->ret_el[b->mi[j]], cont);
          }
        }
      }
    }
    return in_exec || args_dyn;
  }
  if (cplan_kernel_diverges(c, v, -1, -1)) {
    cf_runtime_sees(f, cf_self_recv(f, v, si, nm), argv, argc, blk);
    return in_exec || args_dyn;
  }
  cf_builtin_rule(f, v, cf_self_recv(f, v, si, nm), argv, argc, blk, nm);
  return 1;
}

static int cf_call_bare(CF *f, const NodeTable *nt, int v, const char *nm, const int *argv,
                        int argc, int blk, CFByName *bn_slot, unsigned nf, int args_dyn) {
  Compiler *c = f->c;
  int si = cf_scope_of(f, v);
  int in_exec = cf_owner_block(f, v, 0) >= 0 && cf_in_exec_block(f, v);
  int own_exec = 0, exec_all = 0;
  if (in_exec) {
    int pr = cf_exec_self_recv_ex(f, v, &own_exec), ps = pr >= 0 ? cf_set_of(f, pr) : CF_ALL;
    if (pr >= 0 && ps == CF_ALL) cf_any_fills(f, v, pr, nm, argv, argc, blk);
    if (ps != CF_ALL) {
      cf_call_known(f, v, ps, pr, nm, argv, argc, blk);
      if (!own_exec) return 1;
    } else if (pr >= 0) {
      cf_call_any(f, v, nm, argv, argc, blk);
      if (!own_exec) return 1;
    } else {
      exec_all = 1;
      cf_add_set(f, v, cf_bk_any(f));
    }
  }
  Scope *s = &c->scopes[si];
  int found = 0, obj_ver_fallback = 0;
  if (s->def_node >= 0 && s->class_id >= 0) {
    int ret = 0;
    if (cf_call_bare_scope(f, v, si, s, nm, argv, argc, blk, bn_slot, in_exec, args_dyn,
                           &found, &obj_ver_fallback, &ret))
      return ret;
  } else if (v < f->nnodes && c->node_cbody && c->node_cbody[v] >= 0) {
    int cb = c->node_cbody[v];
    if (is_new_name(nm) || is_allocate_name(nm)) {
      cf_construct(f, v, cb, argv, argc, blk, nm); return in_exec || args_dyn;
    }
    int cm = call_target(c, v, cb, nm, CT_CMETHOD, NULL);
    if (cm >= 0 && cf_user_target(f, v, cm, argv, argc, blk)) found = 1;
    if (found && in_exec && cf_byname(f, nm)->n) {
      cf_self_hooks_seen(f, -1); cf_call_any(f, v, nm, argv, argc, blk); return 1;
    }
  }
  if (!found) {
    int tl = call_target(c, v, -1, nm, CT_TOP, NULL);
    if (tl >= 0 && cf_user_target(f, v, tl, argv, argc, blk)) found = 1;
  }
  if (!found) {
    int mi = call_target(c, v, -1, nm, CT_INCLUDED, NULL);
    if (mi >= 0 && cf_user_target(f, v, mi, argv, argc, blk)) found = 1;
  }
  if (!found) {
    int oc = comp_core_class(c, CORE_OBJECT);
    int mi = oc >= 0 ? call_target(c, v, oc, nm, 0, NULL) : -1;
    if (mi >= 0 && cf_user_target(f, v, mi, argv, argc, blk)) found = 1;
  }
  if (found) {
    if (exec_all) {
      CFByName *b = cf_byname(f, nm);
      if (b->n || b->ncm || b->nrd || b->nwr ||
          (f->has_mm && !ie_kernel_global(nm) && !(nf & CF_NF_OPAQUE))) {
        cf_self_hooks_seen(f, -1); cf_call_any(f, v, nm, argv, argc, blk);
      }
    }
    return in_exec || obj_ver_fallback || args_dyn;
  }
  if (s->def_node >= 0 && s->class_id >= 0) {
    int dsi = f->desc[s->class_id];
    int nat = cf_class_has_natives(f, s->class_id), whole = c->classes[s->class_id].is_native_class, bound = 0;
    for (int i = cls_set_next(&f->pool[dsi], -1); i >= 0 && !nat; i = cls_set_next(&f->pool[dsi], i))
      nat = cf_class_has_natives(f, i);
    if (nat) {
      int self_el = cf_self_recv(f, v, si, nm);
      if (comp_native_method_find(c, s->class_id, nm, argc, 0) >= 0) {
        cf_native_answer(f, v, self_el, s->class_id, nm, argc); bound = 1;
      }
      for (int i = cls_set_next(&f->pool[dsi], -1); i >= 0; i = cls_set_next(&f->pool[dsi], i))
        if (i < c->nclasses && i != s->class_id && comp_native_method_find(c, i, nm, argc, 0) >= 0) {
          cf_native_answer(f, v, self_el, i, nm, argc); bound = 1;
        }
      if (!bound && whole && cplan_kernel_diverges(c, v, -1, -1)) {
        cf_runtime_sees(f, self_el, argv, argc, blk); return in_exec || args_dyn;
      }
      if (bound || whole) {
        if (!bound) cf_all(f, v);
        if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
        return in_exec || args_dyn;
      }
    }
  }
  if (in_exec) {
    CFByName *b = cf_byname(f, nm);
    if (b->n || b->ncm || b->nrd || b->nwr ||
        (f->has_mm && !ie_kernel_global(nm) && !(nf & CF_NF_OPAQUE))) {
      cf_self_hooks_seen(f, -1); cf_call_any(f, v, nm, argv, argc, blk); return 1;
    }
  }
  return cf_call_bare_kernel(f, nt, v, si, nm, argv, argc, blk, nf, in_exec, args_dyn);
}

static int cf_call_class_const(CF *f, const NodeTable *nt, int v, int x, const char *nm,
                               const int *argv, int argc, int blk, int args_dyn) {
  Compiler *c = f->c;
  ClassInfo *k = &c->classes[x];
  if (is_new_name(nm) || is_allocate_name(nm) || (comp_class_builds_by_aref(c, x) && is_aref_name(nm))) {
    cf_construct(f, v, x, argv, argc, blk, nm);
    const int *ms = NULL;
    if (!is_new_name(nm) || !is_builtin_reopen_name(k->name) || cf_new_cm_cached(f, x) >= 0 ||
        cf_inits_cached(f, x, &ms) > 0)
      return args_dyn;
    cf_new_holds(f, v, k->name, argv, argc);
    cf_builtin_rule(f, v, -1, argv, argc, blk, nm);
    return 1;
  }
  if (c->has_cm_builtin_alias && cf_alias_builds(c, x, nm)) {
    cf_construct(f, v, x, argv, argc, blk, "[]"); return args_dyn;
  }
  int cm = call_target(c, v, x, nm, CT_CMETHOD, NULL);
  if (cm >= 0 && cf_user_target(f, v, cm, argv, argc, blk)) return args_dyn;
  if (cm < 0 && cf_sg_access(f, v, x, nm, argv, argc)) return args_dyn;
  if (cm < 0 && f->mod[x]) {
    int mi = call_target(c, v, x, nm, 0, NULL);
    if (mi >= 0 && cf_user_target(f, v, mi, argv, argc, blk)) return args_dyn;
  }
  if (cf_class_has_natives(f, x)) {
    cf_native_class_answer(f, v, x, nm, argc);
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
    return args_dyn;
  }
  if (cf_kernel_proc_call(f, v, k->name, nm, argv, argc, blk)) return 1;
  if (cf_poison_class_call(f, v, k->name, nm, argv, argc, blk)) return args_dyn;
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
  if (is_itself_name(nm) || is_tap_name(nm)) cf_add_set(f, v, cf_classval(f, x));
  cf_builtin_rule(f, v, -1, argv, argc, blk, nm);
  return 1;
}

static int cf_call_other_const(CF *f, const NodeTable *nt, int v, int r, const char *nm,
                               const int *argv, int argc, int blk, int args_dyn) {
  const char *cn = const_key_at(f->c, r);
  const char *key = cf_const_key(cn);
  int prog = cf_entry_has(f, CF_K_CONSTW, key);
  if (prog) cf_kernel_proc_beside(f, v, key, nm, blk);
  else if (cf_kernel_proc_call(f, v, key, nm, argv, argc, blk)) return 1;
  if (cf_poison_class_call(f, v, key, nm, argv, argc, blk)) return args_dyn;
  int ce = prog ? cf_entry(f, CF_K_CONST, key) : -1;
  int pidx = prog ? cf_set_of(f, ce) : CF_EMPTY;
  if (prog && (pidx == CF_EMPTY || !cf_set_classless(f, pidx))) {
    if (pidx == CF_ALL) { cf_call_any(f, v, nm, argv, argc, blk); return args_dyn; }
    cf_call_known(f, v, pidx, ce, nm, argv, argc, blk);
    return 1;
  }
  if (key && is_new_name(nm)) {
    if (sp_streq(key, "Proc")) {
      if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) cf_all_block_params(f, blk);
      if (v >= 0) cf_add_set(f, v, cf_proc_set(f));
    } else if (v >= 0 && sp_streq(key, "OpenStruct")) {
      cf_add_set(f, v, cf_os_set(f));
    }
    cf_new_holds(f, v, key, argv, argc);
  }
  cf_builtin_rule(f, v, ce, argv, argc, blk, nm);
  return 1;
}

/* `class_variable_set(:@@v, x)` stores x as `@@v = x` does, and `class_variable_get(:@@v)` at v reads as `@@v` does: any
   object where the name is not written out. (A set of such a name is refused.) */
static void cf_cvar_reflect(CF *f, int v, const char *nm, const int *argv, int argc) {
  int set = is_cvar_set_name(nm);
  if (set ? argc != 2 : !is_cvar_get_name(nm) || argc != 1) return;
  const NodeTable *nt = f->nt;
  NodeKind k = nt_kind(nt, argv[0]);
  const char *cv = k == NK_SymbolNode ? nt_str(nt, argv[0], "value") : k == NK_StringNode ? nt_str(nt, argv[0], "content") : NULL;
  if (!cv) { if (!set) cf_all(f, v); return; }
  if (cv[0] != '@' || cv[1] != '@' || !cv[2]) return;
  int el = cf_entry(f, CF_K_CVAR, cv);
  if (set) cf_flow(f, argv[1], el); else cf_flow(f, el, v);
}

/* `raise K, x` (on self, Kernel, a Thread or a Fiber) builds K from x, as
   `K.new(x)` does: x is in the parameters of K's initialize, which a builtin
   value may be in too. K a constant, or any exception class the value may
   be. Returns 1 where a later round may add classes to that value. */
static int cf_raise_builds(CF *f, const int *argv, int argc) {
  Compiler *c = f->c;
  int x = cf_is_class_const(f, argv[0]);
  if (x >= 0) {
    for (int i = cls_set_next(&f->pool[f->desc[x]], -1); i >= 0; i = cls_set_next(&f->pool[f->desc[x]], i)) {
      int ms[VER_MAX_ARMS], ni = cf_inits(c, i, ms);
      for (int q = 0; q < ni; q++)
        for (int p = 0; p < c->scopes[ms[q]].nparams; p++)
          cf_add_set(f, cf_param_el(f, ms[q], p), cf_bk_any(f));
    }
    cf_construct(f, -1, x, argv + 1, 1, -1, "new");
    return 0;
  }
  if (nt_is_const_ref_kind(nt_kind(f->nt, argv[0]))) return 0;
  int ps = cf_set_of(f, argv[0]);
  for (int q = 0; q < f->nexc_cls; q++) {
    int k = f->exc_cls[q];
    if (ps == CF_ALL || cls_set_has(&f->pool[ps], c->nclasses + k)) cf_construct(f, -1, k, argv + 1, 1, -1, "new");
  }
  return ps != CF_ALL;
}

/* Returns 1 if call node v may produce new edges on a later round (and must
   remain in cf_solve's dynamic worklist), or 0 once all of its edges are
   permanently wired. */
static int cf_call(CF *f, int v) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  const char *nm = nt_str(nt, v, "name");
  int r = nt_ref(nt, v, "receiver"), argc = 0;
  const int *argv = nt_call_args(nt, v, &argc);
  int blk = nt_ref(nt, v, "block");
  if (!nm) { cf_all(f, v); return 0; }
  const char *lit = cf_send_literal(nt, nm, argv, argc);
  if (lit && c->has_cm_builtin_alias && blk < 0) {
    int owner, an = an_record_send_alias(c, v, r, lit, &owner);
    if (an >= 0) {
      if (an_class_owns_send(c, v, owner, nm)) lit = NULL;
      else {
        cf_construct(f, v, owner, argv + 1, argc - 1, blk, "[]");
        if (elab_def_before_call(c, v, an) &&
            (!is_public_send(nm) || !cplan_record_alias_denials(c, v, owner, lit, an, NULL)))
          return cf_call_args_dynamic(nt, argv + 1, argc - 1, blk);
      }
    }
  }
  if (lit) { nm = lit; argv++; argc--; }
  if (is_exception_ctor_name(nm)) {
    NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_SelfNode;
    int nc = rk == NK_SelfNode ? exc_ctor_self_class(c, v) : cf_is_class_const(f, r);
    if (nc >= 0 && exc_ctor_class(c, v, nc)) { nm = "new"; cf_exc_ctor_kw(f, argv, argc); }
  }
  CFByName *bn_slot = cf_byname_slot(f, nm);
  unsigned nf = bn_slot->nflags;
  int args_dyn = cf_call_args_dynamic(nt, argv, argc, blk);
  if (argc >= 2 && is_raise_alias(nm) && cf_raise_builds(f, argv, argc)) args_dyn = 1;
  if (f->round == 0 && ((nf & CF_NF_SETTER) || is_index_assign(nm))) cf_add_set(f, v, cf_bk_any(f));
  /* the value of `obj.x = v` is v: a store through it is one into v */
  if (f->round == 0 && (nf & CF_NF_SETTER) && argc == 1 && call_is_setter_assign(nt, v) &&
      nt_kind(nt, argv[0]) != NK_SplatNode && !an_value_dropped(c, f->par, v))
    cf_flow(f, argv[0], v);
  if (f->round == 0 || args_dyn) cf_scal_bind(f, v, nm, r, argv, argc, blk);
  if (f->round == 0) cf_anon_struct_value(f, v), cf_to_set_value(f, v, nm, argc);
  { int site; if (cplan_class_new(c, v, &site) != CNEW_NONE) { cf_add_set(f, v, cf_classval(f, site)); return args_dyn; } }
  if (f->round == 0 || args_dyn) cf_modfn_bind(f, v, nm, argv, argc, blk);
  if (cf_blk_call(f, v, r, nm, argv, argc)) return args_dyn;
  if (cf_lit_proc_call(f, v, r, argv, argc)) return args_dyn;
  if (sp_streq(nm, "superclass") && argc == 0 && r >= 0 && f->directed && cf_call_superclass(f, v, r))
    return 1;
  if (f->round == 0 && f->directed && f->dynarg >= 0) cf_call_dynarg_flow(f, nt, nm, r, argv, argc);
  if (f->round == 0 && (is_reduce_alias(nm) || sp_streq(nm, "each_with_object"))) cf_symbol_fills(f, v, r, is_reduce_alias(nm), argv, argc, blk);
  if (nf & CF_NF_OPAQUE) return cf_call_opaque(f, nt, v, r, nm, argv, argc, blk, args_dyn);
  if (f->round == 0) cf_cvar_reflect(f, v, nm, argv, argc);
  if (cplan_marked_builtin(c, v)) return cf_call_builtin(f, nt, v, r, nm, argv, argc, blk, args_dyn);
  if (r < 0) return cf_call_bare(f, nt, v, nm, argv, argc, blk, bn_slot, nf, args_dyn);

  int x = cf_is_class_const(f, r);
  if (x >= 0) return cf_call_class_const(f, nt, v, x, nm, argv, argc, blk, args_dyn);
  NodeKind rk = nt_kind(nt, r);
  if (nt_is_const_ref_kind(rk)) return cf_call_other_const(f, nt, v, r, nm, argv, argc, blk, args_dyn);
  if (rk == NK_SelfNode && (is_new_name(nm) || is_allocate_name(nm))) {
    Scope *s = &c->scopes[cf_scope_of(f, v)];
    if (s->def_node >= 0 && s->is_cmethod && s->class_id >= 0 &&
        call_target(c, v, s->class_id, nm, CT_CMETHOD, NULL) < 0) {
      cf_self_new(f, v, s->class_id, argv, argc, blk, nm, -1);
      return args_dyn;
    }
  }
  int pidx = cf_set_of(f, r);
  if (pidx == CF_ALL && f->directed && f->orig && v >= 0 && !f->orig[v] && f->set[v] != CF_ALL)
    f->orig[v] = f->orig[r];
  if (pidx == CF_ALL) {
    cf_any_fills(f, v, r, nm, argv, argc, blk);
    int held = f->directed && v >= 0 && !(nf & CF_NF_SCALAR) && cf_kept_container(f, v) ? cf_open_named(f, nm) ? 2 : cf_answers_held(nm, argc) : 0;
    if (held) cf_load(f, r, v);
    if (held == 2) cf_flow(f, r, v);
    cf_call_any(f, v, nm, argv, argc, blk);
    return args_dyn;
  }
  cf_call_known(f, v, pidx, r, nm, argv, argc, blk);
  return 1;
}

/* an attribute or index write through a call: `o.x ||= v`, `h[k] += v`,
   `o.x += v`. The node's value is the
   read, the right side and an operator's answer; that is what the write
   stores. */
static void cf_op_answer(CF *f, int v, const char *op, int val) {
  if (!op) return;
  int pidx = cf_set_of(f, v), argv[1] = { val };
  if (pidx == CF_ALL) cf_call_any(f, v, op, argv, 1, -1);
  else cf_call_known(f, v, pidx, v, op, argv, 1, -1);
}
static void cf_call_write(CF *f, int v) {
  const NodeTable *nt = f->nt;
  NodeKind k = nt_kind(nt, v);
  int r = nt_ref(nt, v, "receiver");
  int val = nt_ref(nt, v, "value");
  const char *op = k == NK_IndexOperatorWriteNode || k == NK_CallOperatorWriteNode ? nt_str(nt, v, "binary_operator") : NULL;
  cf_unite(f, v, val);
  if (r < 0) { cf_all(f, v); return; }
  int argv[33], argc = 0;
  if (k == NK_IndexAndWriteNode || k == NK_IndexOrWriteNode || k == NK_IndexOperatorWriteNode) {
    int an; const int *av = nt_call_args(nt, v, &an);
    for (int i = 0; i < an && argc < 32; i++) argv[argc++] = av[i];
    int pidx = cf_set_of(f, r);
    if (pidx == CF_ALL) cf_call_any(f, v, "[]", argv, argc, -1);
    else cf_call_known(f, v, pidx, r, "[]", argv, argc, -1);
    cf_op_answer(f, v, op, val);
    argv[argc++] = v;
    if (pidx == CF_ALL) { cf_any_fills(f, v, r, "[]=", argv, argc, -1); cf_call_any(f, v, "[]=", argv, argc, -1); }
    else cf_call_known(f, v, pidx, r, "[]=", argv, argc, -1);
    return;
  }
  /* the parser keeps the reader's name; the writer's is it with `=` */
  const char *rn = nt_str(nt, v, "name");
  char wn[256];
  if (!rn || strlen(rn) + 2 > sizeof wn) { cf_all(f, v); return; }
  snprintf(wn, sizeof wn, "%s=", rn);
  int x = cf_is_class_const(f, r);
  if (x >= 0) {
    int cm = call_target(f->c, v, x, rn, CT_CMETHOD, NULL);
    if (cm >= 0) cf_user_target(f, v, cm, NULL, 0, -1);
    else cf_sg_access(f, v, x, rn, NULL, 0);
    cf_op_answer(f, v, op, val);
    argv[argc++] = v;
    cm = call_target(f->c, v, x, wn, CT_CMETHOD, NULL);
    if (cm >= 0) cf_user_target(f, v, cm, argv, argc, -1);
    else cf_sg_access(f, v, x, wn, argv, argc);
    return;
  }
  int pidx = cf_set_of(f, r);
  if (pidx == CF_ALL) { cf_call_any(f, v, rn, NULL, 0, -1); cf_op_answer(f, v, op, val); argv[argc++] = v; cf_call_any(f, v, wn, argv, argc, -1); return; }
  cf_call_known(f, v, pidx, r, rn, NULL, 0, -1);
  cf_op_answer(f, v, op, val);
  argv[argc++] = v;
  cf_call_known(f, v, pidx, r, wn, argv, argc, -1);
}

/* ---- the node walk ---- */

/* the builtin part of what a rescue clause names by constant node n binds: the
   class with its builtin subclasses, or any builtin when the name is not a
   core class the program leaves alone (an alias, a constant it writes) */
static int cf_rescue_bk(CF *f, int n) {
  const char *nm = const_key_at(f->c, n);
  int core = nm && !cf_entry_has(f, CF_K_CONSTW, cf_const_key(nm)) ? builtin_core_class_slot(nm) : -1;
  return core >= 0 ? cf_bset_mask(f, 0, 0, 0, cls_bk_subtree(f->c, core)) : cf_bk_any(f);
}
static void cf_rescue(CF *f, int v) {
  const NodeTable *nt = f->nt;
  int ref = nt_ref(nt, v, "reference");
  if (ref < 0) return;
  int el = -1;
  NodeKind rk = nt_kind(nt, ref);
  if (rk == NK_LocalVariableTargetNode) el = cf_lv_node(f, ref);
  else if (rk == NK_InstanceVariableTargetNode) { int els[64]; int n = cf_ivar_els(f, ref, nt_str(nt, ref, "name"), els, 64); for (int i = 0; i < n; i++) cf_all(f, els[i]); return; }
  else if (rk == NK_CallTargetNode) { cf_target_any(f, ref); return; }
  else if (rk == NK_IndexTargetNode) {
    /* `rescue => h[k]` is `h[k] = e`: e in h's contents, and an argument of
       the program's own `[]=` (the exception is any of the clause's) */
    int ex = cf_entry(f, -(v + 2), "#rx");
    cf_all(f, ex);
    cf_store(f, nt_ref(nt, ref, "receiver"), ex);
    CFByName *b = cf_byname(f, "[]=");
    for (int i = 0; i < b->n; i++) cf_all_params(f, b->mi[i]);
    return;
  }
  else return;
  if (el < 0) return;
  int en = 0; const int *ex = nt_arr(nt, v, "exceptions", &en);
  if (en == 0) {
    cf_add_set(f, el, f->exc_set);
    cf_add_set(f, el, cf_bset_mask(f, 0, 0, 0, cls_bk_subtree(f->c, CORE_STANDARDERROR)));
    return;
  }
  for (int i = 0; i < en; i++) {
    int x = cf_is_class_const(f, ex[i]);
    if (x >= 0) {
      cf_add_set(f, el, f->desc[x]);
      /* (a module, or a class with a === of its own, catches whatever it answers true for: builtin exceptions too) */
      if (f->mod[x] || comp_cmethod_in_chain(f->c, x, "===", NULL) >= 0) cf_add_set(f, el, cf_bk_any(f));
    }
    else if (nt_is_const_ref_kind(nt_kind(nt, ex[i]))) {
      cf_add_set(f, el, f->exc_set);  /* a builtin class: its user subclasses too */
      cf_add_set(f, el, cf_rescue_bk(f, ex[i]));
    }
    else cf_all(f, el);
  }
}


/* The builtin classes node v's own value is an instance of, which no flow
   of the walk brings in (the new fact, bk): a literal's class, any builtin
   for a value whose source the walk does not model. A node that passes
   values on (a read, a write, a call, a branch, a jump) states none: its
   sources are the entries and edges the walk makes. The default is any
   builtin, so a node kind this switch does not know widens rather than
   narrows. Returns a pool index, CF_EMPTY for none (nil is no one's). */
static int cf_bk_own(CF *f, NodeKind k) {
  switch (k) {
  case NK_IntegerNode: case NK_SourceLineNode: return cf_bset(f, 0, 0, 0, CORE_INTEGER);
  case NK_FloatNode: return cf_bset(f, 0, 0, 0, CORE_FLOAT);
  case NK_RationalNode: return cf_bset(f, 0, 0, 0, CORE_RATIONAL);
  case NK_ImaginaryNode: return cf_bset(f, 0, 0, 0, CORE_COMPLEX);
  case NK_StringNode: case NK_InterpolatedStringNode: case NK_XStringNode: case NK_InterpolatedXStringNode:
  case NK_SourceFileNode: case NK_DefinedNode:
    return cf_bset(f, 0, 0, 0, CORE_STRING);
  case NK_SymbolNode: case NK_InterpolatedSymbolNode: case NK_DefNode: return cf_bset(f, 0, 0, 0, CORE_SYMBOL);
  case NK_MatchWriteNode: return cf_bset(f, 0, 0, 0, CORE_INTEGER);   /* (`/(?<a>x)/ =~ s`: the match position, or nil) */
  case NK_TrueNode: return cf_bset(f, 0, 0, 0, CORE_TRUECLASS);
  case NK_FalseNode: return cf_bset(f, 0, 0, 0, CORE_FALSECLASS);
  case NK_RegularExpressionNode: case NK_InterpolatedRegularExpressionNode: return cf_bset(f, 0, 0, 0, CORE_REGEXP);
  case NK_SourceEncodingNode: return cf_bset(f, 0, 0, 0, CORE_ENCODING);
  case NK_MatchPredicateNode: {
    unsigned long long bk[CLS_BK_WORDS] = { 0 };
    cf_bk_bit(bk, CORE_TRUECLASS); cf_bk_bit(bk, CORE_FALSECLASS);
    return cf_bset_mask(f, 0, 0, 0, bk);
  }
  /* nil, or a node that has no value of its own, or one that seeds itself in
     its arm (a container, a Range, a Proc) or passes values on */
  default: {
    uint32_t t = nt_kind_traits(k);
    if (t & (NTK_NAMED_SLOT | NTK_CALL | NTK_JUMP | NTK_BLOCK | NTK_MOD_STMT |
             NTK_PARAM | NTK_LOOP | NTK_COND | NTK_LOGICAL | NTK_CONTAINER | NTK_TARGET))
      return CF_EMPTY;
    if ((t & (NTK_CALL_W | NTK_INDEX_W)) && k != NK_CallOperatorWriteNode)
      return CF_EMPTY;
    switch (k) {
    case NK_NilNode: case NK_NONE: case NK_RangeNode: case NK_SelfNode:
    case NK_AssocNode: case NK_AssocSplatNode: case NK_SplatNode: case NK_BlockArgumentNode:
    case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode: case NK_BeginNode:
    case NK_RescueNode: case NK_CaseNode: case NK_CaseMatchNode: case NK_RescueModifierNode:
    case NK_MultiWriteNode: case NK_ArgumentsNode: case NK_BlockLocalVariableNode:
    case NK_EnsureNode: case NK_FindPatternNode: case NK_ImplicitNode: case NK_ImplicitRestNode:
    case NK_ItParametersNode: case NK_ProgramNode: case NK_WhenNode: case NK_MatchRequiredNode:
    case NK_ParametersNode: case NK_BlockParametersNode: case NK_NumberedParametersNode:
    case NK_InNode: case NK_EmbeddedStatementsNode: case NK_PreExecutionNode:
    case NK_PostExecutionNode: case NK_PinnedExpressionNode: case NK_PinnedVariableNode:
      return CF_EMPTY;
    default:
      return cf_bk_any(f);   /* (a class or module body's value, `$1`, `it`, a kind no arm below knows) */
    }
  }
  }
}

/* The Class objects `x` can be in an if's then-branch whose value is x
   alone, where the predicate (or a conjunct of an `&&` chain) is `x < K` or
   `x <= K` on a class K of the program (`klass < Base ? klass : nil`): K's
   descendants (and K for `<=`), as `Module#<` answers true for no other
   value and no other value's `<` can pass without raising. -1 when the
   branch is not such a read, or a value may answer the test otherwise: a
   method `<`, `<=` or `<=>` of the program's (an instance's, through
   Comparable, or a class's own), a method_missing that may answer one,
   or a class made at run time. */
static int cf_subclass_test(CF *f, int pred, int stmts) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  if (pred < 0 || stmts < 0) return -1;
  int n = 0; const int *b = nt_kind(nt, stmts) == NK_StatementsNode ? nt_arr(nt, stmts, "body", &n) : NULL;
  int x = b && n == 1 ? b[0] : -1;
  if (x < 0 || nt_kind(nt, x) != NK_LocalVariableReadNode) return -1;
  const char *xn = nt_str(nt, x, "name");
  if (!xn || c->has_anonymous_classes || f->nanon || c->n_cext_extensions) return -1;
  /* (the predicate: a conjunct at a time, down the `&&` chain, left to
     right; a conjunct after the test runs after it, and one with an effect
     (a call, which a closure that rebinds x may answer) voids it) */
  int stack[32], ns = 0, test = -1, strict = 1;
  stack[ns++] = pred;
  while (ns > 0) {
    int p = stack[--ns];
    NodeKind pk = nt_kind(nt, p);
    /* (any conjunct after the test, a parenthesized sequence among them) */
    if (test >= 0) {
      if (subtree_has_side_effect(c, p)) return -1;
      continue;
    }
    if (pk == NK_ParenthesesNode) {
      int pb = nt_ref(nt, p, "body"), pn = 0;
      const int *pv = pb >= 0 && nt_kind(nt, pb) == NK_StatementsNode ? nt_arr(nt, pb, "body", &pn) : NULL;
      if (pv && pn == 1 && ns < 32) stack[ns++] = pv[0];
      continue;
    }
    if (pk == NK_AndNode) {
      if (ns < 31) { stack[ns++] = nt_ref(nt, p, "right"); stack[ns++] = nt_ref(nt, p, "left"); }
      continue;
    }
    const char *cn = pk == NK_CallNode ? nt_str(nt, p, "name") : NULL;
    if (!cn || !(sp_streq(cn, "<") || sp_streq(cn, "<="))) continue;
    int r = nt_ref(nt, p, "receiver"), a = nt_ref(nt, p, "arguments"), ac = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    if (r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, r, "name"), xn) ||
        nt_int(nt, r, "depth", 0) != nt_int(nt, x, "depth", 0) || ac != 1 || nt_ref(nt, p, "block") >= 0) continue;
    NodeKind ak = nt_kind(nt, av[0]);
    if (!nt_is_const_ref_kind(ak)) continue;
    int kc = const_node_class_index(c, av[0]);
    if (kc < 0 || comp_class_is_module(c, &c->classes[kc])) continue;
    test = kc; strict = sp_streq(cn, "<");
  }
  if (test < 0 || subtree_writes_var(c, pred, xn, VW_LOCAL)) return -1;
  for (int k = 0; k < c->nclasses; k++) {
    if (comp_method_in_chain(c, k, "<", NULL) >= 0 || comp_method_in_chain(c, k, "<=", NULL) >= 0 ||
        comp_method_in_chain(c, k, "<=>", NULL) >= 0 || comp_cmethod_in_chain(c, k, "<", NULL) >= 0 ||
        comp_cmethod_in_chain(c, k, "<=", NULL) >= 0 ||
        f->mm_mi[k] >= 0 ||
        comp_cmethod_in_chain(c, k, "method_missing", NULL) >= 0)
      return -1;
  }
  int t = cf_tb(f, 0);
  for (int k = 0; k < c->nclasses; k++)
    if ((!strict && k == test) || is_descendant(c, k, test)) cf_tb_bit(f, t, k + c->nclasses);
  return cf_pool_tb(f, t, 0, 0);
}
static unsigned cf_shd_slot(const CF *f, int k, const char *name) { return (sp_strhash(name) ^ (unsigned)k * 0x9E3779B1u) & f->shd_mask; }
/* A bare super v hands on method mi's own parameters: each goes where its kind can land in method t */
static void cf_bind_own_params(CF *f, int v, int mi, int t) {
  Scope *s = &f->c->scopes[mi], *ts = &f->c->scopes[t];
  int np = 0, tp = 0, tkw = ts->kwrest_idx >= 0, kw = s->kwrest_idx >= 0;
  for (int i = 0; i < s->nparams; i++) { if (cf_param_is_kw(f, s, i)) kw = 1; else if (i != s->kwrest_idx) np++; }
  for (int i = 0; i < ts->nparams; i++) { if (cf_param_is_kw(f, ts, i)) tkw = 1; else if (i != ts->kwrest_idx) tp++; }
  int in_order = np == tp && s->rest_idx < 0 && ts->rest_idx < 0;
  int hash = -1;   /* the keywords as the Hash a method with none takes */
  if (kw && !tkw) {
    hash = cf_entry(f, -(v + 2), "#zh");
    cf_add_set(f, hash, cf_bv_nil_set(f, CORE_HASH));
    if (f->directed) cf_el_obj(f, hash);
  }
  for (int p = 0, at = 0; p < s->nparams; p++) {
    int pe = cf_param_el(f, mi, p), is_kw = cf_param_is_kw(f, s, p);
    if (is_kw || p == s->kwrest_idx) {
      if (hash >= 0) { if (is_kw) cf_store(f, hash, pe); else cf_share(f, hash, pe); continue; }
      for (int q = 0; q < ts->nparams; q++) {
        int qe = cf_param_el(f, t, q);
        if (q == ts->kwrest_idx) { cf_flow(f, pe, qe); if (is_kw) cf_store(f, qe, pe); else cf_share(f, qe, pe); }
        else if (!cf_param_is_kw(f, ts, q)) continue;
        else if (!is_kw) cf_load(f, pe, qe);
        else if (s->pnames[p] && ts->pnames[q] && sp_streq(s->pnames[p], ts->pnames[q])) cf_flow(f, pe, qe);
      }
      continue;
    }
    for (int q = 0, to = 0; q < ts->nparams; q++) {
      if (q == ts->kwrest_idx || cf_param_is_kw(f, ts, q)) continue;
      if (in_order && to++ != at) continue;
      int qe = cf_param_el(f, t, q);
      cf_flow(f, pe, qe);
      if (q == ts->rest_idx) { if (p == s->rest_idx) cf_share(f, qe, pe); else cf_store(f, qe, pe); }
      else if (p == s->rest_idx) cf_load(f, pe, qe);
    }
    at++;
  }
  for (int q = 0; hash >= 0 && q < ts->nparams; q++) {
    cf_flow(f, hash, cf_param_el(f, t, q));
    if (q == ts->rest_idx) cf_store(f, cf_param_el(f, t, q), hash);
  }
}
/* A super v in method mi runs method t: t's value is its value, its arguments (argv; a bare super's, mi's own
   parameters) are t's, and its block, or mi's own, takes t's yields */
static void cf_super_bind(CF *f, int v, int mi, int t, const int *argv2, int argc2, int blk) {
  cf_flow(f, f->ret_el[t], v);
  if (nt_kind(f->nt, v) == NK_SuperNode) cf_bind_args(f, t, argv2, argc2);
  else cf_bind_own_params(f, v, mi, t);
  if (blk >= 0) cf_bind_block(f, t, blk);
  else if (f->yval_el[mi] >= 0) {
    /* the block handed on: the parent's yields reach this method's block */
    for (int y = 0; y < CF_YARGS; y++) cf_flow(f, cf_yarg_el(f, t, y), cf_yarg_el(f, mi, y));
    cf_flow(f, f->yval_el[mi], f->yval_el[t]);
    cf_add_set(f, f->yval_el[t], cf_bk_any(f));   /* (the child's block value is not read where it does not yield) */
  }
}
static void cf_self(CF *f, int v) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  if (cf_in_exec_block(f, v) || nt_int(nt, v, "ie_rself", 0)) {
    int own_exec = 0;
    int pr = cf_exec_self_recv_ex(f, v, &own_exec);
    if (pr >= 0) {
      cf_flow(f, pr, v);
      if (!own_exec) return;
    } else {
      /* (a define_method's in a reopened Array or Hash, or a module, is what the method is called on too) */
      int ok = cf_inst_class(f, cf_scope_of(f, v));
      cf_all(f, v);
      if (f->directed && ok >= 0 && cf_open_class(f, ok)) cf_flow(f, f->self_el[ok], v);
      return;
    }
  }
  int si = cf_scope_of(f, v);
  /* a self a pass gave a call as its receiver after the scopes were
     walked (`r` -> `self.r`) has none recorded: the call's is its */
  if (si == 0 && f->par && v < f->nnodes && f->par[v] >= 0) si = cf_scope_of(f, f->par[v]);
  /* `def (self.class).m`: the receiver is the enclosing scope's self */
  for (int x = v, q = f->par ? f->par[v] : -1; q >= 0; x = q, q = f->par[q]) {
    if (nt_kind(nt, q) != NK_DefNode) continue;
    if (nt_ref(nt, q, "receiver") == x && f->par[q] >= 0) si = cf_scope_of(f, f->par[q]);
    break;
  }
  int ik = cf_inst_class(f, si);
  if (ik >= 0) { cf_flow(f, f->self_el[ik], v); return; }
  Scope *s = &c->scopes[si];
  /* the Class object: of the class a class method runs for, or one below
     it; the class whose body this is */
  if (s->def_node >= 0 && s->is_cmethod && s->class_id >= 0) {
    /* a module's own (a module_function's, an `extend self`'s) runs for
       the module too, which its subtree does not list; a reopened
       runtime class's for its classes the program does not list */
    if (cf_open_self(f, s->class_id)) { cf_all(f, v); return; }
    cf_add_set(f, v, cf_classvals_of(f, f->desc[s->class_id]));
    if (f->mod[s->class_id]) cf_add_set(f, v, cf_classval(f, s->class_id));
  }
  else if (v < f->nnodes && c->node_cbody && c->node_cbody[v] >= 0) cf_add_set(f, v, cf_classval(f, c->node_cbody[v]));
  else if (s->def_node < 0 && cf_owner_block(f, v, 0) >= 0) cf_all(f, v);
  /* a top-level def is Object's, and runs for any object (a Kernel
     reopening's function copy is one): its self is anything */
  else if (s->def_node >= 0 && s->class_id < 0 && !s->is_cmethod) cf_all(f, v);
}

static void cf_container(CF *f, int v, NodeKind k) {
  const NodeTable *nt = f->nt;
  if (k == NK_RangeNode) {
    /* (a Range, whose ends it holds: no Class object) */
    int lv = nt_ref(nt, v, "left"), rv = nt_ref(nt, v, "right");
    cf_add_set(f, v, cf_bset(f, 1, 0, 0, CORE_RANGE));
    if (f->directed) cf_el_obj(f, v);
    cf_store(f, v, lv);
    cf_store(f, v, rv);
    /* a Range calls its ends' <=> and succ with the other end */
    if (f->rvis >= 0) { cf_edge(f, lv, f->rvis); cf_edge(f, rv, f->rvis); }
    return;
  }
  cf_add_set(f, v, cf_bv_nil_set(f, k == NK_ArrayNode ? CORE_ARRAY : CORE_HASH));   /* (a container, no Class object: #11154) */
  if (f->directed) cf_el_obj(f, v);
  int n = 0; const int *els = nt_arr(nt, v, "elements", &n);
  if (k == NK_ArrayNode) {
    for (int i = 0; i < n; i++) {
      if (nt_kind(nt, els[i]) == NK_SplatNode) {
        int sx = nt_ref(nt, els[i], "expression"), t = cf_entry(f, -(v + 2), "#ss");
        cf_share(f, v, sx);
        cf_splat_parts(f, sx, t);
        cf_store(f, v, t);
      }
      else cf_store(f, v, els[i]);
    }
    return;
  }
  for (int i = 0; i < n; i++) {
    NodeKind ek = nt_kind(nt, els[i]);
    if (ek == NK_AssocSplatNode) {
      cf_share(f, v, nt_ref(nt, els[i], "value"));
    } else {
      if (ek == NK_AssocNode) cf_store(f, v, nt_ref(nt, els[i], "key"));
      cf_store(f, v, nt_ref(nt, els[i], "value"));
    }
  }
}

static void cf_case(CF *f, int v) {
  const NodeTable *nt = f->nt;
  cf_flow(f, nt_ref(nt, v, "else_clause"), v);
  int wn = 0; const int *w = nt_arr(nt, v, "conditions", &wn);
  for (int i = 0; i < wn; i++) cf_flow(f, cf_tail(f, nt_ref(nt, w[i], "statements")), v);
  /* `when x` and `in x` ask `x === subject`, which the runtime answers by
     calling the subject's or x's protocol methods (==, <=>, eql?) with
     the subject: a value the runtime sees, as it does each `when x` (a
     class or module named there has its own `===` bound from the start) */
  int pred = nt_ref(nt, v, "predicate");
  if (f->rvis < 0) return;
  cf_edge(f, pred, f->rvis);
  if (pred < 0) return;
  for (int i = 0; i < wn; i++) {
    if (nt_kind(nt, w[i]) != NK_WhenNode) continue;
    int cn = 0; const int *cs = nt_arr(nt, w[i], "conditions", &cn);
    for (int j = 0; j < cn; j++) {
      int x = nt_kind(nt, cs[j]) == NK_SplatNode ? nt_ref(nt, cs[j], "expression") : cs[j];
      if (x >= 0 && cf_is_class_const(f, x) < 0) cf_edge(f, x, f->rvis);
    }
  }
}

static void cf_ivar_write(CF *f, int v, NodeKind k) {
  const NodeTable *nt = f->nt;
  int val = nt_ref(nt, v, "value");
  const char *name = nt_str(nt, v, "name");
  if (cf_in_exec_block(f, v)) {
    cf_unite(f, v, val);
    if (k != NK_InstanceVariableWriteNode) cf_all(f, v);
    cf_ivar_write_any(f, name, v);
    return;
  }
  int els[64];
  int n = cf_ivar_els(f, v, name, els, 64);
  if (k == NK_InstanceVariableOperatorWriteNode) {
    const char *op = nt_str(nt, v, "binary_operator");
    int argv1[1] = { val };
    if (!op || n == 0) cf_all(f, v);
    else {
      int any_all = 0, bound = 0;
      for (int i = 0; i < n; i++) {
        int pidx = cf_set_of(f, els[i]);
        if (pidx == CF_EMPTY) continue;
        bound = 1;
        if (pidx == CF_ALL) any_all = 1;
        else cf_call_known(f, v, pidx, els[i], op, argv1, 1, -1);
      }
      if (!bound) cf_call_known(f, v, CF_EMPTY, els[0], op, argv1, 1, -1);
      if (any_all) cf_all(f, v);
    }
  }
  else cf_flow(f, val, v);
  for (int i = 0; i < n; i++) {
    cf_flow(f, v, els[i]);
    /* (an operator write's receiver is what the ivar held, as for x op= y above) */
    if (k != NK_InstanceVariableWriteNode) cf_flow(f, els[i], v);
  }
  if (cf_ivars_reflected_at(f, v)) cf_all(f, v);
}

static void cf_var_write(CF *f, int v, NodeKind k) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  unsigned tr = nt_kind_traits(k);
  int key = (tr & NTK_CVAR) ? CF_K_CVAR : (tr & NTK_GVAR) ? CF_K_GVAR : CF_K_CONST;
  const char *nm;
  if (tr & NTK_CPATH) {
    int t = nt_ref(nt, v, "target");
    nm = t >= 0 ? const_key_at(c, t) : nt_str(nt, v, "name");
  } else if (key == CF_K_CONST) {
    nm = const_key_at(c, v);
  } else {
    nm = nt_str(nt, v, "name");
    if (key == CF_K_GVAR && nm && nm[0] == '$') nm = comp_resolve_gvar(c, nm + 1);
  }
  int val = nt_ref(nt, v, "value");
  if (tr & NTK_OP_W) cf_all(f, v); else cf_flow(f, val, v);
  if (key == CF_K_CONST && !nm) { cf_all(f, v); return; }
  int el = cf_entry(f, key, key == CF_K_CONST ? cf_const_key(nm) : nm);
  cf_flow(f, v, el);
  /* (puts and warn call the write of an object standing in for a stream) */
  if (f->rvis >= 0 && key == CF_K_GVAR && nm && (sp_streq(nm, "stdout") || sp_streq(nm, "stderr"))) cf_edge(f, val, f->rvis);
  if (tr & NTK_LOGICAL_W) cf_flow(f, el, v);
}

static void cf_const_read(CF *f, int v, NodeKind k) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  const char *nm = const_key_at(c, v);
  if (!nm) { cf_all(f, v); return; }
  int p = f->par && v < f->nnodes ? f->par[v] : -1;
  int as_recv = p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == v;
  /* a class body's `m` / `self.m`, which the body desugar sends to the
     class: in a block run under another self it is that self
     (ie_rself_cmethod_call). The self_call marker is receiver identity,
     not private-call permission (nt_ignore_visibility). */
  if (as_recv && nt_int(nt, p, "self_call", 0) && cf_in_exec_block(f, v)) {
    cf_all(f, v);
    return;
  }
  int kc = const_node_class_index(c, v);
  if (kc >= 0) { cf_add_set(f, v, cf_classval(f, kc)); return; }   /* the Class object */
  const char *key = cf_const_key(nm);
  int has_w = cf_entry_has(f, CF_K_CONSTW, key);
  /* a module whose methods hand out values from anywhere, held as a
     value (`m = Marshal`): a call on what holds it answers anything, as
     one on the constant itself does (the call rule above); as a call's
     own receiver it is read there */
  if (!as_recv && !has_w && (cf_poison_const(nm) || (key && cf_poison_const(key)))) {
    /* (the closed world) the namespace of a path (`Thread::Mutex`) is
       no value, and a class a test names (`v.is_a?(Method)`, `when
       Method`) is only its Class object: neither hands out values */
    if (CF_CLOSED(f) && p >= 0 && nt_kind(nt, p) == NK_ConstantPathNode && nt_ref(nt, p, "parent") == v) return;
    if (CF_CLOSED(f) && cf_class_test_arg(f, v)) { cf_add_set(f, v, cf_bv_set(f)); return; }
    cf_all(f, v);
    return;
  }
  if (!has_w) {
    /* a builtin class or module held as a value (`[Time, Stamp]`, `k =
       String`) is its Class object, which bc marks for the `new` or
       class method on what holds it (#11154); ARGV, Float::INFINITY are
       nothing of a class */
    if (is_builtin_class_name(nm) || is_builtin_module_name(nm) || is_exc_name(nm)) {
      /* (its builtin part: a Class object, or a Module's; Enumerator's is
         told apart, ec) */
      unsigned long long bk[CLS_BK_WORDS] = { 0 };
      cf_bk_bit(bk, CORE_CLASS); cf_bk_bit(bk, CORE_MODULE);
      ClsSet s; memset(&s, 0, sizeof s);
      s.bv = 1; s.bc = 1; memcpy(s.bk, bk, sizeof s.bk);
      s.ec = (unsigned char)sp_streq(nm, "Enumerator");
      cf_add_set(f, v, cf_pool(f, &s));
    }
    else cf_add_set(f, v, cf_bk_any(f));   /* (a constant the runtime holds: STDOUT, ENV, Float::INFINITY) */
    return;
  }
  cf_flow(f, cf_entry(f, CF_K_CONST, key), v);
  /* (a path into a builtin class or module, `Encoding::BINARY`, may be the runtime's constant, beside a constant of the program's by its leaf's name) */
  /* (a constant the runtime defines, STDERR, before or beside a write of the program's of the name) */
  if (is_runtime_const_name(nm)) cf_add_set(f, v, cf_bk_any(f));
  if (k == NK_ConstantPathNode) {
    int sc = nt_ref(nt, v, "parent");
    const char *sn = sc >= 0 ? const_key_at(c, sc) : NULL;
    if (sn && (is_builtin_class_name(sn) || is_builtin_module_name(sn))) cf_add_set(f, v, cf_bk_any(f));
  }
}

static void cf_yield(CF *f, int v) {
  const NodeTable *nt = f->nt;
  int mi = cf_owner_def(f, v, 0, NULL);
  if (mi < 0) { cf_all(f, v); return; }
  cf_flow(f, f->yval_el[mi], v);
  int an = 0; const int *av = nt_call_args(nt, v, &an);
  int spread = nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS);
  if (spread || an > CF_YARGS) {
    for (int i = 0; i < an; i++) {
      int is_splat = nt_kind(nt, av[i]) == NK_SplatNode;
      int src = is_splat ? nt_ref(nt, av[i], "expression") : av[i];
      int st = is_splat ? cf_splat_el(f, av[i]) : -1;
      for (int y = 0; y < CF_YARGS; y++) {
        int ye = cf_yarg_el(f, mi, y);
        cf_flow(f, src, ye);
        if (st >= 0) cf_flow(f, st, ye);
      }
    }
    /* (the arguments past the slots are not followed: any builtin) */
    for (int y = 0; y < CF_YARGS; y++) cf_add_set(f, cf_yarg_el(f, mi, y), cf_bk_any(f));
    return;
  }
  for (int i = 0; i < an; i++) cf_flow(f, av[i], cf_yarg_el(f, mi, i));
}

static void cf_jump(CF *f, int v, NodeKind k) {
  const NodeTable *nt = f->nt;
  int an = 0; const int *av = nt_call_args(nt, v, &an);
  if (an == 0) return;
  if (k == NK_ReturnNode) {
    int lam = -1;
    int mi = cf_owner_def(f, v, 1, &lam);
    int to = lam >= 0 ? lam : mi >= 0 ? f->ret_el[mi] : -1;
    if (to < 0) return;
    cf_jump_values(f, v, av, an, to);
    /* (and each value at its position, for a method every return of which has its arity) */
    if (lam < 0 && cf_ret_arity(f, mi) == an)
      for (int i = 0; i < an; i++) cf_flow(f, av[i], f->ret_pos[mi][i]);
    return;
  }
  int blk = cf_owner_block(f, v, 1);
  if (blk < 0) {
    /* a break is its loop's value; a next's argument in a loop goes nowhere */
    int loop = k == NK_BreakNode ? cf_owner_loop(f, v) : -1;
    if (loop >= 0) cf_jump_values(f, v, av, an, loop);
    return;
  }
  /* a next is the block's value; a break is the call's */
  int to = blk;
  if (k == NK_BreakNode) {
    to = f->par ? f->par[blk] : -1;
    if (to < 0 || nt_kind(nt, to) != NK_CallNode) { if (nt_kind(nt, blk) == NK_LambdaNode) to = blk; else return; }
  }
  cf_jump_values(f, v, av, an, to);
}

static void cf_super(CF *f, int v, NodeKind k) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  int mi = cf_owner_def(f, v, 0, NULL);
  if (mi < 0) { cf_all(f, v); return; }
  Scope *s = &c->scopes[mi];
  if (!s->name) { cf_all(f, v); return; }
  /* (a copy behind a class's own method, `__inc 0 m`, answers a super by its method's name) */
  const char *name = comp_scope_user_name(s);
  int blk = nt_ref(nt, v, "block");
  if (s->is_cmethod && sp_streq(name, "new") && s->class_id >= 0) cf_add_set(f, v, f->desc[s->class_id]);
  /* the ancestors' methods of the name: by name, which is a superset, narrowed to the chain of a class's own
     method, or class method (cf_super_chain): n classes' supers of a name, a guarded mixin's arms, bound n * n
     methods */
  CFByName *b = cf_byname(f, name);
  int ch[CF_SUPER_CHAIN], nch = cf_super_chain(f, s->class_id, ch, CF_SUPER_CHAIN);
  int argv2[256], argc2 = 0;
  if (k == NK_SuperNode) {
    int an = 0; const int *av = nt_call_args(nt, v, &an);
    for (int i = 0; i < an && argc2 < 256; i++) argv2[argc2++] = av[i];
  }
  const int *mis = s->is_cmethod ? b->cmi : b->mi;
  int nmis = s->is_cmethod ? b->ncm : b->n;
  /* A mixin's method behind the class's own is a copy under a hidden name, which no list of the name's methods
     holds: the super reaches it (cf_super_behind), and the one behind that where its extend or include may not
     have run. Passed over, the super answered no class, and a call on its value had no arm for the one it held:
     NoMethodError. */
  int hid[CF_SUPER_BEHIND], nhid = cf_super_behind(c, s, hid);
  for (int i = -nhid; i < nmis; i++) {
    int t = i < 0 ? hid[-i - 1] : mis[i];
    if (t == mi || (i >= 0 && nch && !cf_super_reaches(f, t, ch, nch))) continue;
    cf_super_bind(f, v, mi, t, argv2, argc2, blk);
  }
  /* the other hidden copies of the name on the class's chain: an included module's method behind the class's own */
  for (int a = f->shd_head ? s->class_id : -1; a >= 0 && a < c->nclasses; a = c->classes[a].parent)
    for (int t = f->shd_head[cf_shd_slot(f, a, name)]; t >= 0; t = f->shd_next[t]) {
      NT_WORK();
      int bound = 0;
      for (int i = 0; i < nhid; i++) if (hid[i] == t) bound = 1;
      if (!bound && t != mi && c->scopes[t].class_id == a && !c->scopes[t].is_cmethod == !s->is_cmethod && sp_streq(c->scopes[t].shadow_user, name))
        cf_super_bind(f, v, mi, t, argv2, argc2, blk);
    }
  /* The methods above are every method of the name, a superset of the
     ancestors'. When no ancestor of the program's own (the superclass
     chain, the modules the class includes) has the name, the super runs
     a builtin ancestor's method (Exception#initialize, Array#push, a
     Struct's): its value is its own, built from the arguments, and self
     is its receiver, as for a bare builtin call (Object#freeze answers
     it). A native class's binding answers as its declaration says. */
  int anc_user = nhid > 0;
  if (s->class_id >= 0 && s->class_id < c->nclasses) {
    ClassInfo *ci = &c->classes[s->class_id];
    int par = ci->parent;
    if (!anc_user && par >= 0 && par < c->nclasses)
      anc_user = (s->is_cmethod ? comp_cmethod_in_chain(c, par, name, NULL) : comp_method_in_chain(c, par, name, NULL)) >= 0;
    for (int m = 0; m < ci->nincluded_mods && !anc_user && !s->is_cmethod; m++) {
      int md = ci->included_mods[m];
      if (md >= 0 && md < c->nclasses && comp_method_in_chain(c, md, name, NULL) >= 0) anc_user = 1;
    }
  }
  /* a super in a class's own `exception` that reaches Exception's builds
     the receiving class as `new` does (desugar_exception_super_new, which
     runs after these facts, spells it `self.new`) */
  if (!anc_user && s->is_cmethod && s->class_id >= 0 && exc_super_in_exception_cmethod(c, v)) {
    cf_self_new(f, v, s->class_id, argv2, argc2, blk, "new", k == NK_ForwardingSuperNode ? mi : -1);
    return;
  }
  /* a super in a class's own `allocate` that reaches Class#allocate
     builds the receiving class, with no initialize */
  if (s->is_cmethod && s->class_id >= 0 && allocate_super_reaches_class(c, v)) {
    cf_self_new(f, v, s->class_id, NULL, 0, -1, "allocate", -1);
    return;
  }
  /* a super in a class method named subclasses, superclass, ancestors or
     included_modules that reaches Class's or Module's hands out Class
     objects, as the reflection called by name does (cf_opaque_answer;
     the typing's twin is subs_super / rel_super). The builtin rule below
     gave it builtin values and no class, so `super.reject(&:abstract?)`
     in a subclasses override asked its block's parameter a class method
     of the program's that no class value reached: the dispatch had no
     class-side arm, and raised NoMethodError for the first subclass. */
  if (!anc_user && s->is_cmethod && argc2 == 0 && blk < 0 &&
      (sp_streq(name, "subclasses") || sp_streq(name, "superclass") ||
       sp_streq(name, "ancestors") || sp_streq(name, "included_modules"))) {
    cf_class_reflection_answer(f, v, cf_every_class(f));
    return;
  }
  /* a super in a method_missing that reaches BasicObject's raises NoMethodError: it answers no value. (A subclass
     of a builtin that has one, OpenStruct or a Delegator, reaches that one, and a module's any class's.) */
  if (!anc_user && !s->is_cmethod && sp_streq(name, METHOD_MISSING_NAME) && s->class_id >= 0 && s->class_id < c->nclasses &&
      !comp_class_is_module(c, &c->classes[s->class_id])) {
    int own = 0;
    const char *root = comp_super_builtin_root(c, s->class_id, &own);
    if (root && !own && (sp_streq(root, "Object") || sp_streq(root, "BasicObject"))) return;
  }
  if (!anc_user && !(s->is_cmethod && sp_streq(name, "new"))) {
    int ik = s->is_cmethod ? -1 : cf_inst_class(f, mi);
    /* Object#freeze and #itself answer self, which a reopened Array, Hash or String does not hold as an object of
       the program: the value was typed as one (no sp_Array to cast to, a String that prints as nil) */
    const char *cn = ik >= 0 ? c->classes[ik].name : NULL;
    int is_freeze = sp_streq(name, "freeze");
    if (cn && (sp_streq(cn, "Array") || sp_streq(cn, "Hash") || sp_streq(cn, "String")) &&
        (is_freeze || (sp_streq(name, "itself") && sp_streq(cn, "String"))))
      unsupported_feature(c, v, is_freeze
                                    ? "`super` in a `freeze` method of a reopened Array, Hash or String is unsupported"
                                    : "`super` in an `itself` method of a reopened String is unsupported");
    int recv_el = ik >= 0 && !cf_selfless_fn(name) ? f->self_el[ik] : -1;
    /* (a bare super hands on the method's own parameters: a parent's
       method_missing takes them) */
    if (f->rvis >= 0 && k == NK_ForwardingSuperNode)
      for (int p = 0; p < s->nparams; p++) cf_edge(f, cf_param_el(f, mi, p), f->rvis);
    int nk = ik >= 0 ? comp_native_answer_class(c, ik, name) : -1;
    if (nk >= 0 && nk != ik) cf_native_answer(f, v, recv_el, nk, name, argc2);
    else cf_builtin_rule(f, v, recv_el, argv2, argc2, blk, name);
    /* a Struct's or Data's own initialize stores into the members */
    if (ik >= 0 && sp_streq(name, "initialize") && (c->classes[ik].is_struct || c->classes[ik].is_data)) {
      if (k == NK_SuperNode) cf_member_args(f, ik, argv2, argc2);
      else cf_member_params(f, ik, mi);
    }
  }
}

static void cf_node(CF *f, int v) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
#ifdef SP_EMIT_TRACE
  emit_trace_ask(c, v, 'k', f->round, !f->directed ? "unified" : f->closed ? "closed" : "open");
#endif
  NodeKind k = nt_kind(nt, v);
  /* (the builtin part a node's own value has; once, a seed is never taken back) */
  if (f->round == 0) { int own = cf_bk_own(f, k); if (own != CF_EMPTY) cf_add_set(f, v, own); }
  switch (k) {
  case NK_NONE:
  /* the kinds that had no enumerator while this arm read them as NK_NONE */
  case NK_ArgumentsNode: case NK_BlockLocalVariableNode: case NK_EnsureNode:
  case NK_FindPatternNode: case NK_ForwardingParameterNode: case NK_ImplicitNode: case NK_ImplicitRestNode:
  case NK_ItLocalVariableReadNode: case NK_ItParametersNode: case NK_MatchWriteNode:
  case NK_NoKeywordsParameterNode: case NK_ProgramNode: case NK_RequiredKeywordParameterNode:
  case NK_UnsupportedNode: case NK_WhenNode:
  case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_IntegerNode: case NK_FloatNode:
  case NK_RationalNode: case NK_ImaginaryNode: case NK_StringNode: case NK_SymbolNode:
  case NK_InterpolatedStringNode: case NK_InterpolatedSymbolNode: case NK_XStringNode:
  case NK_InterpolatedXStringNode: case NK_RegularExpressionNode: case NK_InterpolatedRegularExpressionNode:
  case NK_SourceFileNode: case NK_SourceLineNode: case NK_SourceEncodingNode: case NK_DefinedNode:
  case NK_DefNode: case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode: case NK_AliasMethodNode:
  case NK_AliasGlobalVariableNode: case NK_UndefNode: case NK_MatchPredicateNode: case NK_MatchRequiredNode:
  case NK_RedoNode: case NK_RetryNode: case NK_BackReferenceReadNode: case NK_NumberedReferenceReadNode:
  case NK_ParametersNode: case NK_BlockParametersNode: case NK_NumberedParametersNode:
  case NK_RequiredParameterNode: case NK_RestParameterNode: case NK_KeywordRestParameterNode:
  case NK_BlockParameterNode: case NK_InNode: case NK_EmbeddedStatementsNode:
  case NK_PreExecutionNode: case NK_PostExecutionNode: case NK_PinnedExpressionNode: case NK_PinnedVariableNode:
  case NK_CallTargetNode: case NK_IndexTargetNode:
  case NK_AssocNode: case NK_AssocSplatNode: case NK_BlockArgumentNode:
  case NK_WhileNode: case NK_UntilNode: case NK_MultiTargetNode:
    return;
  case NK_OptionalParameterNode: case NK_OptionalKeywordParameterNode: {
    /* a default: into the parameter it defaults */
    int owner = cf_owner_block(f, v, 0);
    int d = cf_owner_def(f, v, 1, NULL);
    SpSymId sym = nt_name_sym(nt, v);
    int el;
    if (owner >= 0 && nt_kind(nt, owner) == NK_BlockNode) {
      int body = nt_ref(nt, owner, "body");
      el = cf_lv_sym(f, body >= 0 ? body : owner, sym);
    }
    else el = d >= 0 ? cf_lv_in_sym(f, d, sym) : cf_lv_sym(f, v, sym);
    cf_flow(f, nt_ref(nt, v, "value"), el);
    return;
  }
  case NK_SelfNode:
    cf_self(f, v); return;
  case NK_ArrayNode: case NK_HashNode: case NK_KeywordHashNode: case NK_RangeNode:
    cf_container(f, v, k); return;
  case NK_SplatNode: {
    int ex = nt_ref(nt, v, "expression");
    cf_flow(f, ex, v);
    if (cf_splat_spreads(nt, v)) cf_splat_parts(f, ex, cf_splat_el(f, v));
    return;
  }
  case NK_ParenthesesNode: cf_flow(f, cf_tail(f, nt_ref(nt, v, "body")), v); return;
  case NK_StatementsNode: cf_flow(f, cf_tail(f, v), v); return;
  case NK_ElseNode: cf_flow(f, cf_tail(f, nt_ref(nt, v, "statements")), v); return;
  case NK_BeginNode: {
    cf_flow(f, cf_tail(f, nt_ref(nt, v, "statements")), v);
    cf_flow(f, nt_ref(nt, v, "else_clause"), v);
    for (int rc = nt_ref(nt, v, "rescue_clause"), d = 0; rc >= 0 && d < 64; rc = nt_ref(nt, rc, "subsequent"), d++)
      cf_flow(f, cf_tail(f, nt_ref(nt, rc, "statements")), v);
    return;
  }
  case NK_RescueNode: cf_rescue(f, v); return;
  case NK_IfNode: case NK_UnlessNode: {
    int stmts = nt_ref(nt, v, "statements");
    int narrow = k == NK_IfNode ? cf_subclass_test(f, nt_ref(nt, v, "predicate"), stmts) : -1;
    if (narrow >= 0) cf_add_set(f, v, narrow);
    else cf_flow(f, cf_tail(f, stmts), v);
    cf_flow(f, nt_ref(nt, v, k == NK_IfNode ? "subsequent" : "else_clause"), v);
    return;
  }
  case NK_CaseNode: case NK_CaseMatchNode:
    cf_case(f, v); return;
  case NK_AndNode: case NK_OrNode: cf_flow(f, nt_ref(nt, v, "left"), v); cf_flow(f, nt_ref(nt, v, "right"), v); return;
  case NK_RescueModifierNode: cf_flow(f, nt_ref(nt, v, "expression"), v); cf_flow(f, nt_ref(nt, v, "rescue_expression"), v); return;
  case NK_ForNode: {
    /* the collection it walked, or what a break hands it */
    int col = nt_ref(nt, v, "collection");
    cf_flow(f, col, v);
    int idx = nt_ref(nt, v, "index");
    if (idx >= 0 && nt_kind(nt, idx) == NK_LocalVariableTargetNode) cf_load(f, col, cf_lv_node(f, idx));
    return;
  }
  case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode: case NK_LocalVariableAndWriteNode: {
    int val = nt_ref(nt, v, "value");
    int el = cf_lv_node(f, v);
    cf_flow(f, val, v);
    if (el < 0) cf_all(f, v);
    else { cf_flow(f, val, el); if (k != NK_LocalVariableWriteNode) cf_flow(f, el, v); }
    return;
  }
  case NK_LocalVariableOperatorWriteNode: {
    /* `x op= y`: the operator's value, a builtin's or the class's own, and
       what x held, the operator's receiver: a pass asking which classes the
       operator is called on reads it from this node (a Struct's `+` that
       answers another class is still x's) */
    int val = nt_ref(nt, v, "value");
    int el = cf_lv_node(f, v);
    const char *op = nt_str(nt, v, "binary_operator");
    if (el < 0 || !op) { cf_all(f, v); return; }
    int argv1[1] = { val };
    int pidx = cf_set_of(f, el);
    if (pidx == CF_ALL) cf_all(f, v);
    else cf_call_known(f, v, pidx, el, op, argv1, 1, -1);
    cf_flow(f, v, el);
    cf_flow(f, el, v);
    return;
  }
  case NK_LocalVariableTargetNode: {
    int p = f->par ? f->par[v] : -1;
    if (p >= 0 && (nt_kind(nt, p) == NK_RescueNode || nt_kind(nt, p) == NK_ForNode)) return;
    if (cf_destructured_block_param(f, v)) return;   /* bound with the block's parameters */
    if (cf_masgn_target(f, v)) return;               /* bound by its multiple assignment */
    cf_all(f, cf_lv_node(f, v));
    return;
  }
  case NK_LocalVariableReadNode: {
    int el = cf_lv_node(f, v);
    if (el < 0) { cf_all(f, v); return; }
    cf_flow(f, el, v);
    return;
  }
  case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode:
  case NK_InstanceVariableAndWriteNode: case NK_InstanceVariableOperatorWriteNode:
    cf_ivar_write(f, v, k); return;
  case NK_InstanceVariableTargetNode: {
    int p = f->par ? f->par[v] : -1;
    if (p >= 0 && nt_kind(nt, p) == NK_RescueNode) return;
    if (cf_masgn_target(f, v)) return;               /* bound by its multiple assignment */
    int els[64]; int n = cf_ivar_els(f, v, nt_str(nt, v, "name"), els, 64);
    for (int i = 0; i < n; i++) cf_all(f, els[i]);
    return;
  }
  case NK_InstanceVariableReadNode: {
    if (cf_in_exec_block(f, v)) { cf_all(f, v); return; }
    int els[64]; int n = cf_ivar_els(f, v, nt_str(nt, v, "name"), els, 64);
    for (int i = 0; i < n; i++) cf_flow(f, els[i], v);
    if (cf_ivars_reflected_at(f, v)) cf_all(f, v);
    return;
  }
  case NK_ClassVariableWriteNode: case NK_ClassVariableOrWriteNode: case NK_ClassVariableAndWriteNode:
  case NK_ClassVariableOperatorWriteNode: case NK_GlobalVariableWriteNode: case NK_GlobalVariableOrWriteNode:
  case NK_GlobalVariableAndWriteNode: case NK_GlobalVariableOperatorWriteNode: case NK_ConstantWriteNode:
  case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode: case NK_ConstantOperatorWriteNode:
  case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
  case NK_ConstantPathOperatorWriteNode:
    cf_var_write(f, v, k); return;
  case NK_ClassVariableTargetNode: cf_all(f, cf_entry(f, CF_K_CVAR, nt_str(nt, v, "name"))); return;
  case NK_GlobalVariableTargetNode: {
    const char *nm = nt_str(nt, v, "name");
    if (nm && nm[0] == '$') nm = comp_resolve_gvar(c, nm + 1);
    cf_all(f, cf_entry(f, CF_K_GVAR, nm));
    return;
  }
  case NK_ConstantTargetNode: case NK_ConstantPathTargetNode:
    cf_all(f, cf_entry(f, CF_K_CONST, cf_const_key(const_key_at(c, v)))); return;
  case NK_ClassVariableReadNode:
    cf_flow(f, cf_entry(f, CF_K_CVAR, nt_str(nt, v, "name")), v); return;
  case NK_GlobalVariableReadNode: {
    const char *nm = nt_str(nt, v, "name");
    if (!nm) { cf_all(f, v); return; }
    /* `$!`, `$~`, `$1`: the runtime's own */
    /* (an alias, English's $ERROR_INFO, is its target: by the name it resolves to) */
    const char *gn = nm[0] == '$' ? comp_resolve_gvar(c, nm + 1) : nm;
    if (gn[0] == '!' || gn[0] == '@') { cf_all(f, v); return; }
    /* (the other punctuation globals hold no class of the program's, but
       the runtime's values: any builtin) */
    if (!((gn[0] >= 'a' && gn[0] <= 'z') || (gn[0] >= 'A' && gn[0] <= 'Z') || gn[0] == '_')) { cf_add_set(f, v, cf_bk_any(f)); return; }
    int ge = cf_entry(f, CF_K_GVAR, gn);
    /* a global the runtime sets (`$stdout`) holds its value before any write of the program's */
    if (is_runtime_gvar_name(gn)) cf_add_set(f, ge, cf_bk_any(f));
    cf_flow(f, ge, v);
    return;
  }
  case NK_ConstantReadNode: case NK_ConstantPathNode:
    cf_const_read(f, v, k); return;
  case NK_MultiWriteNode: {
    /* `a, (b, c), *d = value`: each name takes an element of the value, or
       the value itself when it is no Array (then the others take nil), or
       what a to_ary of the program's answers; the rest takes an Array */
    int val = nt_ref(nt, v, "value");
    cf_flow(f, val, v);
    cf_masgn_targets(f, v, val, 0, cf_masgn_positions(f, v, val));
    return;
  }
  case NK_YieldNode:
    cf_yield(f, v); return;
  case NK_ReturnNode: case NK_NextNode: case NK_BreakNode:
    cf_jump(f, v, k); return;
  case NK_BlockNode: {
    cf_flow(f, cf_tail(f, nt_ref(nt, v, "body")), v);
    int p = f->par ? f->par[v] : -1;
    /* a block whose call the walk does not bind (a super's) takes anything */
    if (p < 0 || (nt_kind(nt, p) != NK_CallNode && nt_kind(nt, p) != NK_LambdaNode)) cf_all_block_params(f, v);
    return;
  }
  case NK_LambdaNode:
    cf_add_set(f, v, cf_proc_set(f));
    cf_unite(f, v, cf_tail(f, nt_ref(nt, v, "body")));
    cf_dyn_block_params(f, v);
    return;
  case NK_CallNode:
    cf_call(f, v); return;
  case NK_CallOrWriteNode: case NK_CallAndWriteNode: case NK_CallOperatorWriteNode:
  case NK_IndexOrWriteNode: case NK_IndexAndWriteNode: case NK_IndexOperatorWriteNode:
    cf_call_write(f, v); return;
  case NK_SuperNode: case NK_ForwardingSuperNode:
    cf_super(f, v, k); return;
  default:
    cf_all(f, v);
    return;
  }
}

/* ---- the pass ---- */

/* the ivar a literal first argument names (`instance_variable_set(:@a, v)`,
   `instance_variable_get(:@a)`), else NULL: a splat, a block argument or a
   keyword hash may hand it other arguments than the ones written */
static const char *cf_ivar_lit(CF *f, int call) {
  const NodeTable *nt = f->nt;
  const char *cn = nt_str(nt, call, "name");
  int want = cn && sp_streq(cn, "instance_variable_set") ? 2 : cn && sp_streq(cn, "instance_variable_get") ? 1 : 0;
  int n; const int *av = nt_call_args(nt, call, &n);
  if (!want || n != want || nt_ref(nt, call, "block") >= 0) return NULL;
  for (int i = 0; i < n; i++) {
    NodeKind ak = nt_kind(nt, av[i]);
    if (nt_is_nonpos_arg_kind(ak)) return NULL;
  }
  NodeKind k = nt_kind(nt, av[0]);
  const char *nm = k == NK_SymbolNode ? nt_str(nt, av[0], "value") : k == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
  if (!nm || nm[0] != '@' || nm[1] == '@' || !nm[1]) return NULL;
  return nm;
}

/* The class whose objects a reflection call on self writes the ivars of: call id with no receiver (or self) in an
   instance method of a class, outside any block (an instance_exec rebinds a block's self); -1 for any other */
static int cf_ivr_self_class(CF *f, int id) {
  const NodeTable *nt = f->nt;
  int r = nt_ref(nt, id, "receiver");
  if ((r >= 0 && nt_kind(nt, r) != NK_SelfNode) || !f->par) return -1;
  for (int p = f->par[id]; p >= 0; p = f->par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_SingletonClassNode) return -1;
    if (k != NK_DefNode) continue;
    if (nt_ref(nt, p, "receiver") >= 0) return -1;
    const Scope *s = comp_scope_of(f->c, id);
    if (!s || s->is_cmethod || s->class_id < 0 || s->class_id >= f->c->nclasses || f->mod[s->class_id]) return -1;
    return s->class_id;
  }
  return -1;
}
/* May an ivar of an object of class cls (-1: not known) hold anything, through an ivar reflection? One on self of
   class k's instance methods reaches an object of k or a subclass, which a method of an ancestor of k reads too. */
static int cf_ivars_reflected(CF *f, int cls) {
  if (f->all_ivars) return 1;
  if (!f->ivr_cls) return 0;
  if (cls < 0 || cls >= f->c->nclasses || f->mod[cls]) return 1;
  for (int k = 0; k < f->c->nclasses; k++)
    if (f->ivr_cls[k] && (is_descendant(f->c, cls, k) || is_descendant(f->c, k, cls))) return 1;
  return 0;
}
/* ...for an ivar node v: the class of self where it stands. A class method's (or a class body's) are the class
   object's own, which a reflection reaches only from a method every class object runs: Object's, BasicObject's,
   Module's or Class's. */
static int cf_ivars_reflected_at(CF *f, int v) {
  if (f->all_ivars) return 1;
  if (!f->ivr_cls) return 0;
  const Scope *s = comp_scope_of(f->c, v);
  if (s && (s->is_cmethod || (s->def_node < 0 && s->class_id >= 0))) {
    for (int k = 0; k < f->c->nclasses; k++) {
      const char *kn = f->c->classes[k].name;
      if (f->ivr_cls[k] && kn && (sp_streq(kn, "Object") || sp_streq(kn, "BasicObject") || sp_streq(kn, "Module") || sp_streq(kn, "Class")))
        return 1;
    }
    return 0;
  }
  return cf_ivars_reflected(f, s ? s->class_id : -1);
}
static void cf_collect_dyn(CF *f) {
  const NodeTable *nt = f->nt;
  int ivr_spelled = -1;   /* (the program spells a reflection's name: asked once) */
  /* the constants the program writes: a read of any other names a builtin */
  static const NodeKind cw[] = { NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode,
    NK_ConstantOperatorWriteNode, NK_ConstantTargetNode };
  for (int q = 0; q < 5; q++)
    NT_FOREACH_KIND(nt, cw[q], id) { (void)cf_entry(f, CF_K_CONSTW, cf_const_key(const_key_at(f->c, id))); }
  static const NodeKind cpw[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode, NK_ConstantPathAndWriteNode,
    NK_ConstantPathOperatorWriteNode, NK_ConstantPathTargetNode };
  for (int q = 0; q < 5; q++)
    NT_FOREACH_KIND(nt, cpw[q], id) {
      int t = nt_ref(nt, id, "target");
      const char *nm = t >= 0 ? const_key_at(f->c, t) : const_key_at(f->c, id);
      if (nm) (void)cf_entry(f, CF_K_CONSTW, cf_const_key(nm)); else f->dyn_all = 1;
    }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn) continue;
    if (sp_streq(cn, "instance_variable_set") || sp_streq(cn, "instance_variable_get") || sp_streq(cn, "remove_instance_variable")) {
      /* (a literal name reads or writes that ivar alone, at the call; one on self in an instance method, the ivars of
         its class's objects alone) */
      if (sp_streq(cn, "remove_instance_variable") || !cf_ivar_lit(f, id)) {
        int k = cf_ivr_self_class(f, id);
        if (k < 0) f->all_ivars = 1;
        else {
          if (!f->ivr_cls) f->ivr_cls = sp_xcalloc((size_t)f->c->nclasses + 1, 1);
          f->ivr_cls[k] = 1;
        }
      }
    }
    /* (a send of one of them is no literal call of it) */
    if (is_send_family(cn)) {
      int n1; const int *v1 = nt_call_args(nt, id, &n1);
      NodeKind k1 = n1 > 0 ? nt_kind(nt, v1[0]) : NK_NilNode;
      const char *sn = k1 == NK_SymbolNode ? nt_str(nt, v1[0], "value") : k1 == NK_StringNode ? nt_str(nt, v1[0], "content") : NULL;
      if (sn && (sp_streq(sn, "instance_variable_set") || sp_streq(sn, "instance_variable_get") || sp_streq(sn, "remove_instance_variable"))) f->all_ivars = 1;
      /* nor is a computed name that may be one: its arms are made after this
         pass (desugar_dynamic_send), where the program spells one (an_ivar_reflection_spelled) */
      if (!sn && n1 > 0 && !f->all_ivars) {
        if (ivr_spelled < 0) ivr_spelled = an_ivar_reflection_spelled(f->c);
        if (ivr_spelled) f->all_ivars = 1;
      }
    }
    /* `inject(:m)`, `inject(init, :m)` and `each_with_object(x, &:m)` call m
       with arguments the pass does not see: m takes any class */
    {
      int n0; const int *v0 = nt_call_args(nt, id, &n0);
      int by_sym = is_reduce_alias(cn);
      for (int i = 0; by_sym && i < n0; i++)
        if (nt_kind(nt, v0[i]) == NK_SymbolNode) cf_dyn_add(f, nt_str(nt, v0[i], "value"));
      int blk0 = nt_ref(nt, id, "block");
      if ((by_sym || sp_streq(cn, "each_with_object")) && blk0 >= 0 &&
          nt_kind(nt, blk0) == NK_BlockNode && nt_pass_flag(nt, blk0, NT_PF_SYM_PROC_BLOCK))
        cf_dyn_add(f, nt_str(nt, blk0, "sym_proc"));
    }
    if (!is_method_name_reflection(cn)) continue;
    int a = nt_ref(nt, id, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    /* with no argument the call names no method: `req.method` is a reader
       the program defines (Object#method and the sends need a name) */
    if (an == 0) continue;
    int any = 0;
    /* a send of a literal name is that call (cf_call), and an alias_method
       of two literal names an alias the class table has: neither leaves a
       method to be called with arguments the pass does not see */
    int is_send = is_send_family(cn);
    if ((is_send || sp_streq(cn, "alias_method")) && an >= (is_send ? 1 : 2)) {
      int lits = 1;
      for (int i = 0; i < (is_send ? 1 : 2) && lits; i++) {
        NodeKind ak = nt_kind(nt, av[i]);
        lits = (ak == NK_SymbolNode && nt_str(nt, av[i], "value")) || (ak == NK_StringNode && nt_str(nt, av[i], "content"));
      }
      if (lits) continue;
    }
    /* (a respond_to? or method_defined? of a literal name asks after the
       method and calls nothing: the name is no method to be called with
       arguments the pass does not see) */
    int asks = sp_streq(cn, "respond_to?") || sp_streq(cn, "method_defined?");
    for (int i = 0; i < an; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      const char *s = ak == NK_SymbolNode ? nt_str(nt, av[i], "value") : ak == NK_StringNode ? nt_str(nt, av[i], "content") : NULL;
      if (!s) continue;
      if (!asks) cf_dyn_add(f, s);
      any = 1;
    }
    if (!any && !sp_streq(cn, "respond_to?") && !sp_streq(cn, "method_defined?")) {
      /* (directed) a send, or a Method it makes, reaches the methods its
         receiver's classes have: one with no receiver, its self's */
      if ((is_send || sp_streq(cn, "method") || sp_streq(cn, "public_method")) && f->directed) cf_push_int(&f->dsend, &f->ndsend, &f->cdsend, id);
      else f->dyn_all = 1;
    }
  }
  /* (their names reach only the methods their receivers have,
     cf_kdyn_method) */
  /* a dynamic name that is an alias names the method it stands for, which
     the class table keeps under its own name */
  for (int k = 0; k < f->c->nclasses && f->ndyn; k++) {
    ClassInfo *ci = &f->c->classes[k];
    for (int i = 0; i < ci->naliases; i++)
      if (anh_has(&f->dyn_names, ci->alias_new[i])) cf_dyn_add(f, comp_resolve_alias(f->c, k, ci->alias_new[i]));
  }
}

/* ---- blocks run under another self ---- */

/* a call that runs its block with another self (or as a method body) */
static int cf_exec_name(const char *nm) {
  return nm && (is_eval_exec_family(nm) ||
                sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method"));
}
/* a call that may hand its block to such a call: by name, or a method of
   the name whose block parameter does */
static int cf_exec_call(CF *f, const char *nm) {
  if (cf_exec_name(nm)) return 1;
  if (!nm) return 0;
  CFByName *b = cf_byname(f, nm);
  /* A missing call such as builder.top { mid.low } can hand its block
     to method_missing and on to instance_eval. Keep known names like
     each on their own path. */
  if (!b->n && !b->ncm && !bop_any_answers(nm) && !builtin_method_known_any(nm) && !builtin_cmethod_name_any(nm))
    b = cf_byname(f, METHOD_MISSING_NAME);
  for (int i = 0; i < b->n; i++) if (f->exec_esc[b->mi[i]]) return 1;
  for (int i = 0; i < b->ncm; i++) if (f->exec_esc[b->cmi[i]]) return 1;
  /* `new` hands its block to initialize */
  if (sp_streq(nm, "new")) {
    CFByName *ini = cf_byname(f, "initialize");
    for (int i = 0; i < ini->n; i++) if (f->exec_esc[ini->mi[i]]) return 1;
  }
  return 0;
}
/* May the block of `new` call id run under another self? On a constant naming a class of the program, where that
   class's initialize hands its block on (cf_exec_call's exec_esc); on a builtin, where the new makes a Proc of it
   that a block from elsewhere may be (procs: Proc.new, Hash.new's default_proc), except Enumerator, Thread and
   Fiber, which keep the block to themselves; on any other receiver, as cf_exec_call answers by name. Asked by name
   alone, any initialize that hands its block on made Enumerator.new's block (to_enum's helper) one too. */
static int cf_new_exec(CF *f, int id, int procs) {
  const NodeTable *nt = f->nt;
  Compiler *c = f->c;
  int r = nt_ref(nt, id, "receiver");
  if (r < 0 || !nt_is_const_ref_kind(nt_kind(nt, r))) return procs || cf_exec_call(f, "new");
  const char *rn = nt_str(nt, r, "name");
  if (!rn) return procs || cf_exec_call(f, "new");
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].name || !sp_streq(c->classes[k].name, rn) || c->classes[k].def_node < 0) continue;
    if (comp_cmethod_in_chain(c, k, "new", NULL) >= 0) return procs || cf_exec_call(f, "new");
    int im = comp_method_in_chain(c, k, "initialize", NULL);
    if (im >= 0) return f->exec_esc[im];
    break;
  }
  if (sp_streq(rn, "Enumerator") || sp_streq(rn, "Thread") || sp_streq(rn, "Fiber")) return 0;
  return procs;
}
/* Which blocks may run with a self that is not the scope's: one a call
   above hands to instance_exec and its kin, directly or through the
   block parameters of the program's methods (a fixpoint: `def check(&b) =
   new.instance_exec(&b)`), and every proc and lambda when one of those
   calls takes a block from elsewhere (`instance_exec(&pr)`). A method
   whose block parameter is stored or passed on as a value is taken as
   handing it on. */
static int cf_exec_call(CF *f, const char *nm);
/* does a C extension call by a literal name a method that runs a block under another self (its stubs) */
static int cf_cext_execs(CF *f) {
  for (int i = 0; i < f->c->n_cext_stubs; i++)
    if (f->c->cext_stubs[i].key && cf_exec_call(f, f->c->cext_stubs[i].key)) return 1;
  return 0;
}
static void cf_collect_exec(CF *f) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  int procs = 0;
  for (int changed = 1; changed; ) {
    changed = 0;
    int cext_free = -1;   /* (cf_cext_execs reads exec_esc, which a pass may grow: asked again the next) */
    NT_FOREACH_KIND(nt, NK_BlockArgumentNode, id) {
      int e = nt_ref(nt, id, "expression");
      if (e >= 0 && nt_kind(nt, e) == NK_SymbolNode) continue;
      int p = f->par ? f->par[id] : -1;
      while (p >= 0 && nt_kind(nt, p) == NK_ArgumentsNode) p = f->par[p];
      if (p < 0 || nt_kind(nt, p) != NK_CallNode || !cf_exec_call(f, nt_str(nt, p, "name"))) continue;
      int mi = cf_owner_def(f, id, 1, NULL);
      Scope *m = mi >= 0 ? &c->scopes[mi] : NULL;
      int own = m && m->blk_param && (e < 0 ? m->blk_param[0] == 0 :
                nt_kind(nt, e) == NK_LocalVariableReadNode && nt_str(nt, e, "name") && sp_streq(nt_str(nt, e, "name"), m->blk_param));
      if (own) { if (!f->exec_esc[mi]) { f->exec_esc[mi] = 1; changed = 1; } }
      else procs = 1;
    }
    /* a block parameter read as a value: stored, passed, returned */
    NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, id) {
      int mi = cf_owner_def(f, id, 1, NULL);
      if (mi < 0 || f->exec_esc[mi]) continue;
      Scope *m = &c->scopes[mi];
      const char *nm = nt_str(nt, id, "name");
      if (!m->blk_param || !m->blk_param[0] || !nm || !sp_streq(nm, m->blk_param)) continue;
      /* (a C extension's method hands its block to the C, which calls it with the block's own self where the
         host is closed and calls no instance_exec or kin by name; asked of a read of the block, once a pass) */
      if (cext_scope(c, mi)) {
        if (cext_free < 0) cext_free = cext_host_closed(c) && !cf_cext_execs(f);
        if (cext_free) continue;
      }
      int p = f->par ? f->par[id] : -1;
      if (p >= 0 && nt_kind(nt, p) == NK_BlockArgumentNode) continue;
      if (p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id) {
        const char *cn = nt_str(nt, p, "name");
        if (cn && (sp_streq(cn, "call") || sp_streq(cn, "()") || sp_streq(cn, "yield") || sp_streq(cn, "===") ||
                   sp_streq(cn, "[]") || sp_streq(cn, "arity") || sp_streq(cn, "nil?") || sp_streq(cn, "lambda?") ||
                   sp_streq(cn, "parameters"))) continue;
      }
      f->exec_esc[mi] = 1; changed = 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int blk = nt_ref(nt, id, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (nm && sp_streq(nm, "new") ? cf_new_exec(f, id, procs)
                                   : cf_exec_call(f, nm) || (procs && nm && (sp_streq(nm, "proc") || sp_streq(nm, "lambda"))))
      f->exec_blk[blk] = 1;
  }
  if (procs) NT_FOREACH_KIND(nt, NK_LambdaNode, id) f->exec_blk[id] = 1;
}
/* Which methods only call their block parameter: every read of it is the
   receiver of call, (), [], yield or === with plain arguments (or of
   arity, nil?, lambda?, parameters), it is never written, stored or
   passed on, and it does not run under another self. Such a parameter's
   calls are yields (cf_blk_call), and a literal block given to the method
   binds as a yielding method's does (cf_bind_block) rather than taking
   anything (#8837, stage 4). */
static int cf_blk_call_name(const char *cn) {
  return cn && (sp_streq(cn, "call") || sp_streq(cn, "()") || sp_streq(cn, "yield") || sp_streq(cn, "===") || sp_streq(cn, "[]"));
}
/* `proc { |a, b| ... }.call(x, y)` (or `lambda`, and `.()`, `[]`,
   `yield`): a literal proc of Kernel's called where it is made, with plain
   positional arguments, as many as its plain parameters. Its one call is
   known: its parameters take those arguments, and the call answers the
   block's value (cf_lit_proc_call), so `x = proc { |e| e }.call(a)` holds
   a's container itself. The call node for the proc made at v with block
   blk, -1 for any other. */
static int cf_lit_proc_called(CF *f, int v, int blk) {
  const NodeTable *nt = f->nt;
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !f->par || v < 0 || v >= f->nnodes) return -1;
  const char *vn = nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  if (!vn || !is_proc_constructor(vn) || nt_ref(nt, v, "receiver") >= 0 || nt_ref(nt, v, "block") != blk ||
      cf_byname(f, vn)->n)
    return -1;
  int p = f->par[v];
  if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != v || nt_ref(nt, p, "block") >= 0 ||
      !cf_blk_call_name(nt_str(nt, p, "name")) || nt_name_is(nt, p, SYM_CASE_EQ))
    return -1;
  const char *names[CF_YARGS], *rest = NULL;
  int plain = 1, np = cf_block_params(f, blk, names, CF_YARGS, &plain, &rest);
  if (!plain || rest) return -1;
  for (int i = 0; i < np; i++) if (!names[i]) return -1;
  int an = 0; const int *av = nt_call_args(nt, p, &an);
  if (an != np) return -1;
  for (int i = 0; i < an; i++) if (nt_is_nonpos_arg_kind(nt_kind(nt, av[i]))) return -1;
  return p;
}
static int cf_lit_proc_call(CF *f, int v, int r, const int *argv, int argc) {
  const NodeTable *nt = f->nt;
  if (r < 0 || nt_kind(nt, r) != NK_CallNode) return 0;
  int blk = nt_ref(nt, r, "block");
  if (cf_lit_proc_called(f, r, blk) != v) return 0;
  const char *names[CF_YARGS], *rest = NULL;
  int plain = 1, np = cf_block_params(f, blk, names, CF_YARGS, &plain, &rest);
  int body = nt_ref(nt, blk, "body");
  for (int i = 0; i < np && i < argc; i++) cf_flow(f, argv[i], cf_lv(f, body >= 0 ? body : blk, names[i]));
  cf_flow(f, blk, v);
  return 1;
}
static void cf_collect_blk_local(CF *f) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  f->blk_local = sp_xcalloc((size_t)c->nscopes + 1, 1);
  for (int mi = 1; mi < c->nscopes; mi++)
    f->blk_local[mi] = c->scopes[mi].blk_param && c->scopes[mi].blk_param[0] && !f->exec_esc[mi];
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, id) {
    int mi = cf_owner_def(f, id, 1, NULL);
    if (mi < 0 || !f->blk_local[mi]) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, c->scopes[mi].blk_param)) continue;
    int p = f->par ? f->par[id] : -1, ok = 0;
    /* handed on as the block of a receiverless call of a method of the
       class's own (`each_line(sep, &blk)`), or of a call on a receiver of a
       name some method of the program has (a tree's `left.each(&block)`
       walking its children): that method's yields are this one's
       (cf_bind_block, which binds the forwarded block to each callee the
       receiver's classes answer with) */
    if (p >= 0 && nt_kind(nt, p) == NK_BlockArgumentNode) {
      int pc = f->par[p];
      while (pc >= 0 && nt_kind(nt, pc) == NK_ArgumentsNode) pc = f->par[pc];
      const char *cn = pc >= 0 && nt_kind(nt, pc) == NK_CallNode ? nt_str(nt, pc, "name") : NULL;
      int k = c->scopes[mi].class_id;
      if (cn && nt_ref(nt, pc, "block") == p) {
        if (nt_ref(nt, pc, "receiver") < 0)
          ok = k >= 0 && !c->scopes[mi].is_cmethod && call_target(c, pc, k, cn, 0, NULL) >= 0;
        else
          ok = cf_byname(f, cn)->n > 0;
      }
    }
    if (p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id) {
      const char *cn = nt_str(nt, p, "name");
      if (cn && (sp_streq(cn, "arity") || sp_streq(cn, "nil?") || sp_streq(cn, "lambda?") || sp_streq(cn, "parameters"))) ok = 1;
      else if (cf_blk_call_name(cn) && nt_ref(nt, p, "block") < 0) {
        int an; const int *av = nt_call_args(nt, p, &an);
        ok = an <= CF_YARGS;
        for (int i = 0; i < an && ok; i++) {
          NodeKind k = nt_kind(nt, av[i]);
          if (nt_is_nonpos_arg_kind(k)) ok = 0;
        }
      }
    }
    if (!ok) f->blk_local[mi] = 0;
  }
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, id) {
    int mi = cf_owner_def(f, id, 1, NULL);
    const char *nm = nt_str(nt, id, "name");
    if (mi >= 0 && f->blk_local[mi] && nm && sp_streq(nm, c->scopes[mi].blk_param)) f->blk_local[mi] = 0;
  }
}
/* `blk.call(a, b)` on a block parameter that is only called: the yield
   `yield a, b` */
static int cf_blk_call(CF *f, int v, int r, const char *nm, const int *argv, int argc) {
  if (r < 0 || nt_kind(f->nt, r) != NK_LocalVariableReadNode || !cf_blk_call_name(nm)) return 0;
  /* a call whose value is read reads the blocks' values, as such a yield
     does, whether or not the parameter is only called: unmarked, a `set(k,
     blk.call)` stored a class the facts left out of every read of the store */
  int p = f->par ? f->par[v] : -1, used = 1;
  if (p >= 0 && nt_kind(f->nt, p) == NK_StatementsNode) {
    int n = 0; const int *b = nt_arr(f->nt, p, "body", &n);
    used = n > 0 && b[n - 1] == v;
  }
  if (used) cf_proc_value_ready(f, r);
  if (!f->blk_local) return 0;
  int mi = cf_owner_def(f, r, 1, NULL);
  const char *rn = nt_str(f->nt, r, "name");
  if (mi < 0 || !f->blk_local[mi] || !rn || !sp_streq(rn, f->c->scopes[mi].blk_param)) return 0;
  for (int i = 0; i < argc && i < CF_YARGS; i++) cf_flow(f, argv[i], cf_yarg_el(f, mi, i));
  cf_flow(f, f->yval_el[mi], v);
  return 1;
}
/* node v runs in a block that may have another self */
static int cf_in_exec_block(CF *f, int v) {
  for (int q = f->par ? f->par[v] : -1, d = 0; q >= 0 && d < 100000; q = f->par[q], d++) {
    NodeKind k = nt_kind(f->nt, q);
    if ((nt_is_block_kind(k)) && q < f->nnodes && f->exec_blk[q]) return 1;
    if (nt_is_scope_owner_kind(k)) return 0;
  }
  return 0;
}
/* an ivar written where self is unknown: into the ivar of the name of
   every class, the class-level ones and main's */
static void cf_ivar_write_any(CF *f, const char *name, int v) {
  if (!name) return;
  for (int k = 0; k < f->c->nclasses; k++) {
    if (!f->mod[k]) cf_flow(f, v, cf_entry(f, f->fam[k], name));
    cf_flow(f, v, cf_entry(f, -(k + 2), name));
  }
  cf_flow(f, v, cf_entry(f, CF_K_MAIN, name));
}

/* The scopes that hold a super that passes on the method's own block (a bare `super`, or one with arguments
   and no block of its own), by scope: read from the two kinds' nodes once. Asked per scope, each ask read
   every super of the program, the scopes times the supers (test/scale/explicit_mixins.sh). */
static unsigned char *cf_scopes_with_super(CF *f) {
  const NodeTable *nt = f->nt;
  int ns = f->c->nscopes;
  unsigned char *has = sp_xcalloc((size_t)ns + 1, 1);
  NT_FOREACH_KIND(nt, NK_ForwardingSuperNode, id) {
    int mi = f->c->nscope[id];
    if (mi >= 0 && mi < ns) has[mi] = 1;
  }
  NT_FOREACH_KIND(nt, NK_SuperNode, id) {
    int mi = f->c->nscope[id];
    if (mi >= 0 && mi < ns && !has[mi] && nt_ref(nt, id, "block") < 0) has[mi] = 1;
  }
  return has;
}

/* SPINEL_CLS_FACTS=why: for the receivers with no fact, what made their
   element every class (the source line of the rule here, or the cap),
   and the largest elements by node count with their reason */
static int cf_why_cmp(const void *a, const void *b) { return ((const int *)b)[1] - ((const int *)a)[1]; }
static int cf_seed_key_cmp(const void *a, const void *b) {
  const int *x = a, *y = b;
  return x[0] != y[0] ? (x[0] < y[0] ? -1 : 1) : x[1] != y[1] ? (x[1] < y[1] ? -1 : 1) : 0;
}
static int cf_seed_count_cmp(const void *a, const void *b) { return ((const int *)b)[2] - ((const int *)a)[2]; }
static void cf_why_report(CF *f) {
  const NodeTable *nt = f->nt;
  int maxl = 4096, *byline = sp_xcalloc((size_t)maxl + 2, sizeof *byline);
  int *size = sp_xcalloc((size_t)f->nel, sizeof *size), *recv_any = sp_xcalloc((size_t)f->nel, sizeof *recv_any);
  int total = 0;
  for (int v = 0; v < f->nnodes; v++) size[cf_find(f, v)]++;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int r = nt_ref(nt, id, "receiver");
    if (r < 0 || cf_set_of(f, r) != CF_ALL) continue;
    int root = cf_find(f, r), w = f->why[root];
    byline[w == CF_WHY_CAP ? maxl + 1 : w > 0 && w <= maxl ? w : 0]++;
    recv_any[root]++;
    total++;
  }
  fprintf(stderr, "cls-fact-why: %d receivers with no fact\n", total);
  for (int l = 0; l <= maxl + 1; l++)
    if (byline[l]) fprintf(stderr, "cls-fact-why: %6d %s%d\n", byline[l], l == maxl + 1 ? "cap " : l ? "analyze_cls.c:" : "unknown ", l == maxl + 1 ? 0 : l);
  int nr = 0, (*roots)[2] = sp_xmalloc(sizeof *roots * (size_t)f->nel);
  for (int x = 0; x < f->nel; x++) if (recv_any[x]) { roots[nr][0] = x; roots[nr][1] = recv_any[x]; nr++; }
  qsort(roots, (size_t)nr, sizeof *roots, cf_why_cmp);
  for (int i = 0; i < nr && i < 10; i++) {
    int x = roots[i][0];
    fprintf(stderr, "cls-fact-why: element %d: %d receivers, %d nodes, %s%d\n", x, roots[i][1], size[x],
            f->why[x] == CF_WHY_CAP ? "cap " : "analyze_cls.c:", f->why[x] == CF_WHY_CAP ? 0 : f->why[x]);
    /* back through the calls on a receiver with no fact, to where it began */
    for (int step = 0, root = x; step < 12; step++) {
      int e = f->why_el[root];
      if (e < 0 || e >= f->nnodes) { fprintf(stderr, "cls-fact-why:     <- element %d (not a node)\n", e); break; }
      int fid = (int)nt_int(nt, e, "node_file", 0);
      const char *fp = nt_file_path(nt, fid), *nm = nt_str(nt, e, "name");
      fprintf(stderr, "cls-fact-why:     <- %s:%d %s %s (rule %d)\n", fp ? fp : "?", (int)nt_int(nt, e, "node_line", 0),
              nt_type(nt, e), nm ? nm : "", f->why[root]);
      int r = nt_kind(nt, e) == NK_CallNode ? nt_ref(nt, e, "receiver") : -1;
      if (r < 0 || cf_set_of(f, r) != CF_ALL) break;
      int nroot = cf_find(f, r);
      if (nroot == root) { fprintf(stderr, "cls-fact-why:     (its receiver is in the same element)\n"); break; }
      root = nroot;
    }
  }
  /* each receiver with no fact, back to where its every-class began: the
     rule and the node (or element) it named */
  {
    int cap = f->nnodes + 1, nall = 0, ns = 0;
    int (*seed)[3] = sp_xcalloc((size_t)cap, sizeof *seed);   /* line, element, count */
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      int r = nt_ref(nt, id, "receiver");
      if (r < 0 || cf_set_of(f, r) != CF_ALL) continue;
      int root = cf_find(f, r), line = f->why[root], el = f->why_el[root];
      for (int step = 0; step < 200; step++) {
        int nxt = -1;
        if (el >= 0 && el < f->nnodes && nt_kind(nt, el) == NK_CallNode) {
          int rr = nt_ref(nt, el, "receiver");
          if (rr >= 0 && cf_set_of(f, rr) == CF_ALL) nxt = cf_find(f, rr);
        }
        if (nxt < 0 || nxt == root) break;
        root = nxt; line = f->why[root]; el = f->why_el[root];
      }
      if (nall < cap) { seed[nall][0] = line; seed[nall][1] = el; seed[nall][2] = 1; nall++; }
    }
    /* group equal seeds, then the largest groups first */
    qsort(seed, (size_t)nall, sizeof *seed, cf_seed_key_cmp);
    for (int i = 0; i < nall; i++) {
      if (ns > 0 && seed[ns - 1][0] == seed[i][0] && seed[ns - 1][1] == seed[i][1]) { seed[ns - 1][2]++; continue; }
      memcpy(seed[ns++], seed[i], sizeof seed[0]);
    }
    qsort(seed, (size_t)ns, sizeof *seed, cf_seed_count_cmp);
    for (int i = 0; i < ns && i < 25; i++) {
      int e = seed[i][1];
      if (e >= f->nnodes) {
        /* a slot: name the local or parameter */
        for (int mi = 0; mi < f->c->nscopes; mi++)
          for (int q = 0; q < f->nlv[mi]; q++)
            if (f->lv_el[mi] && f->lv_el[mi][q] == e) {
              Scope *sc = &f->c->scopes[mi];
              const char *ln = q < sc->nlocals ? sc->locals[q].name : "?";
              fprintf(stderr, "cls-fact-why: seed %5d receivers: rule %d at local %s of %s%s%s\n", seed[i][2], seed[i][0], ln ? ln : "?",
                      sc->class_id >= 0 ? f->c->classes[sc->class_id].name : "", sc->is_cmethod ? "." : "#", sc->name ? sc->name : "?");
              goto named;
            }
      }
      const char *fp = e >= 0 && e < f->nnodes ? nt_file_path(nt, (int)nt_int(nt, e, "node_file", 0)) : NULL;
      const char *nm = e >= 0 && e < f->nnodes ? nt_str(nt, e, "name") : NULL;
      fprintf(stderr, "cls-fact-why: seed %5d receivers: rule %d at %s:%d %s %s\n", seed[i][2], seed[i][0],
              fp ? fp : "(element)", e >= 0 && e < f->nnodes ? (int)nt_int(nt, e, "node_line", 0) : e,
              e >= 0 && e < f->nnodes ? nt_type(nt, e) : "", nm ? nm : "");
      named:;
    }
    free(seed);
  }
  /* the unions that built the largest element, by rule, weighted by the
     smaller side (what each union brought in) */
  if (nr > 0) {
    int big = roots[0][0];
    long *w = sp_xcalloc((size_t)maxl + 1, sizeof *w);
    int *cnt = sp_xcalloc((size_t)maxl + 1, sizeof *cnt);
    for (int i = 0; i < f->nuev; i++) {
      if (cf_find(f, f->uev[i][1]) != big) continue;
      int l = f->uev[i][0] > 0 && f->uev[i][0] <= maxl ? f->uev[i][0] : 0;
      w[l] += f->uev[i][2]; cnt[l]++;
    }
    for (int l = 0; l <= maxl; l++)
      if (w[l] >= 200) fprintf(stderr, "cls-fact-why: unions into element %d: analyze_cls.c:%d brought %ld (%d unions)\n", big, l, w[l], cnt[l]);
    free(w); free(cnt);
  }
  free(roots); free(byline); free(size); free(recv_any);
}

/* SPINEL_CLS_FACTS: each call's receiver fact, as the oracle reads it */
/* the builtin part of a fact: +builtin, and [the classes bk holds] when it names any ("any" for every one) */
static void cf_dump_builtin(const ClsSet *s) {
  fprintf(stderr, " +builtin");
  if (!cls_bk_any(s)) return;
  int all = 1;
  for (int i = 0; i < CLS_BK_WORDS; i++) all &= s->bk[i] == ~0ULL;
  fprintf(stderr, "[");
  if (all) fprintf(stderr, "any");
  else for (int k = 0, first = 1; k <= CLS_BK_OTHER; k++)
    if (cls_bk_has(s, k)) { fprintf(stderr, "%s%s", first ? "" : " ", k == CLS_BK_OTHER ? "other" : core_class_name(k)); first = 0; }
  fprintf(stderr, "]");
}
static void cf_dump_facts(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* SPINEL_CLS_FACTS=vals: each call's own value, with its node */
  if (sp_streq(getenv("SPINEL_CLS_FACTS"), "vals")) {
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      const ClsSet *s = cls_fact_node(c, id);
      int p = c->cls_fact && id < c->cls_fact_n ? c->cls_fact[id] : -1;
      const char *fp = nt_file_path(nt, (int)nt_int(nt, id, "node_file", 0));
      fprintf(stderr, "cls-val: %s:%d %s node %d value:%s", fp && *fp ? fp : "?", (int)nt_int(nt, id, "node_line", 0), nt_str(nt, id, "name") ? nt_str(nt, id, "name") : "?", id, p == 0 ? " ANY" : !s ? " ?" : s->n == 0 && !s->bv && !cls_bk_any(s) ? " none" : "");
      if (s) { for (int i = cls_set_next(s, -1); i >= 0; i = cls_set_next(s, i)) fprintf(stderr, " %d", i); if (s->bv || cls_bk_any(s)) cf_dump_builtin(s); if (s->os) fprintf(stderr, " +ostruct"); if (s->pr) fprintf(stderr, " +proc"); }
      fprintf(stderr, "\n");
    }
    return;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    /* a call on self has no fact of its own: a consumer holds every
       class there, and so does the dump */
    int r = nt_ref(nt, id, "receiver");
    const ClsSet *s = r >= 0 ? cls_fact_node(c, r) : NULL;
    const char *fp = nt_file_path(nt, (int)nt_int(nt, id, "node_file", 0));
    /* a send of a literal name is `send/name`: the method it reaches is that
       call's (tools/cls_fact_check.rb holds the receiver's builtin classes to it) */
    int an = 0; const int *av = nt_ref(nt, id, "arguments") >= 0 ? nt_call_args(nt, id, &an) : NULL;
    const char *lit = cf_send_literal(nt, nt_str(nt, id, "name"), av, an);
    if (lit && strpbrk(lit, " \t\n")) lit = NULL;   /* (a Socket's send(data) is no name) */
    fprintf(stderr, "cls-fact: %s:%d %s%s%s receiver:", fp && *fp ? fp : "?", (int)nt_int(nt, id, "node_line", 0), nt_str(nt, id, "name") ? nt_str(nt, id, "name") : "?", lit ? "/" : "", lit ? lit : "");
    if (!s) fprintf(stderr, r < 0 ? " ANY self" : " ANY");
    else if (s->n == 0) fprintf(stderr, " none");
    else for (int i = cls_set_next(s, -1); i >= 0; i = cls_set_next(s, i)) {
      int k = i >= c->nclasses ? i - c->nclasses : i;
      /* the Ruby name, as class_ruby_name builds it (a singleton
         subclass is its parent; a segment elab_prov_apply
         qualified is its leaf), without its cache: the name is not
         settled this early */
      char cn[512] = ""; int chain[16], d = 0;
      for (int e = singleton_visible_ci(c, k); e >= 0 && d < 16; e = c->classes[e].enclosing_class) chain[d++] = e;
      for (int q = d - 1; q >= 0; q--) {
        const char *seg = c->classes[chain[q]].name ? c->classes[chain[q]].name : "?";
        if (q < d - 1 && c->classes[chain[q]].name) seg = comp_class_ruby_leaf(c, chain[q]);
        size_t l = strlen(cn);
        snprintf(cn + l, sizeof cn - l, "%s%s", q < d - 1 ? "::" : "", seg);
      }
      fprintf(stderr, i >= c->nclasses ? " Class(%s)" : " %s", cn);
    }
    if (s && (s->bv || cls_bk_any(s))) cf_dump_builtin(s);
    fprintf(stderr, "\n");
  }
}



/* (#10930) The allocation sites (an Array or Hash literal, Array.new,
   Hash.new) whose containers two locals (parameters included) may hold:
   each such local keeps the list of them (LocalVar.ctr_sites), and the
   inference joins the kinds of the locals that share a site
   (join_container_alias_groups), or an assignment between two of them
   converts by copying and the program sees two containers. A local whose
   set went past the cap (a summary), a local that may hold an untracked
   container, whose set is the contents classes the flow joined rather
   than the containers it holds, and a rest parameter, whose Array is a
   new one at every call, are left out. So is a site in a scalar helper
   (cf_scal_bind): the walk hands its value to every call of the name, one
   the desugar leaves on the runtime's method too (a boxed receiver's
   `digits`, whose Array is the runtime's own), and joined there that
   call's local took a Bignum copy's boxed Array. */
static int cf_container_site(CF *f, int x) {
  const NodeTable *nt = f->nt;
  NodeKind k = nt_kind(nt, x);
  if (k == NK_ArrayNode || k == NK_HashNode) return 1;
  if (k != NK_CallNode) return 0;
  const char *nm = nt_str(nt, x, "name");
  int r = nt_ref(nt, x, "receiver");
  if (!nm || !sp_streq(nm, "new") || r < 0 || nt_kind(nt, r) != NK_ConstantReadNode) return 0;
  const char *cn = nt_str(nt, r, "name");
  return cn && (sp_streq(cn, "Array") || sp_streq(cn, "Hash"));
}
/* The walk's element of local `i` of scope `s` when the local may join an
   alias group, else -1: a summarized local, one that may hold an untracked
   container, and a rest or keyword-rest parameter join none (above). */
static int cf_alias_local_el(CF *f, int s, int i) {
  Compiler *c = f->c;
  if (!f->nlv || i >= f->nlv[s] || !f->lv_el[s]) return -1;
  int e = f->lv_el[s][i];
  if (e < 0 || e >= f->nel || f->summ[e] || (f->ptop && f->ptop[e])) return -1;
  const Scope *sc = &c->scopes[s];
  const char *ln = sc->locals[i].name;
  if (ln && ((sc->rest_idx >= 0 && sc->rest_idx < sc->nparams && sp_streq(ln, sc->pnames[sc->rest_idx])) ||
             (sc->kwrest_idx >= 0 && sc->kwrest_idx < sc->nparams && sp_streq(ln, sc->pnames[sc->kwrest_idx]))))
    return -1;
  return e;
}
static void cf_alias_groups(CF *f) {
  Compiler *c = f->c;
  int ns = c->nscopes;
  int *osite = sp_xmalloc(sizeof(int) * ((size_t)f->nobj + 1)), *nhold = sp_xcalloc((size_t)f->nobj + 1, sizeof(int)),
      *oidx = sp_xmalloc(sizeof(int) * ((size_t)f->nobj + 1));
  for (int o = 0; o < f->nobj; o++) { osite[o] = -1; oidx[o] = -1; }
  for (int x = 0; x < f->nnodes && x < f->nel; x++) {
    int eo = f->elobj[x] - 1;
    if (eo >= 0 && eo < f->nobj && cf_container_site(f, x) && !f->scal_mi[cf_scope_of(f, x)]) osite[eo] = x;
  }
  for (int s = 0; s < ns; s++)
    for (int i = 0; i < c->scopes[s].nlocals; i++) {
      int e = cf_alias_local_el(f, s, i);
      for (int j = 0; e >= 0 && j < f->npts[e]; j++) {
        int o = f->pts[e][j];
        if (o >= 0 && o < f->nobj && osite[o] >= 0 && o != f->gsum) nhold[o]++;
      }
    }
  free(c->ctr_site_node); free(c->ctr_site_kind); free(c->ctr_site_kind_of);
  free(c->ctr_site_why_scope); free(c->ctr_site_why_node);
  c->nctr_site = 0;
  for (int o = 0; o < f->nobj; o++) if (nhold[o] > 1) oidx[o] = c->nctr_site++;
  c->ctr_site_node = sp_xmalloc(sizeof(int) * ((size_t)c->nctr_site + 1));
  c->ctr_site_kind = sp_xcalloc((size_t)c->nctr_site + 1, sizeof(TyKind));
  c->ctr_site_cap = f->nnodes;
  c->ctr_site_kind_of = sp_xcalloc((size_t)f->nnodes + 1, sizeof(TyKind));
  c->ctr_site_why_scope = sp_xmalloc(sizeof(int) * ((size_t)c->nctr_site + 1));
  c->ctr_site_why_node = sp_xmalloc(sizeof(int) * ((size_t)c->nctr_site + 1));
  for (int x = 0; x <= c->nctr_site; x++) c->ctr_site_why_scope[x] = c->ctr_site_why_node[x] = -1;
  for (int o = 0; o < f->nobj; o++) if (oidx[o] >= 0) c->ctr_site_node[oidx[o]] = osite[o];
  for (int s = 0; s < ns; s++)
    for (int i = 0; i < c->scopes[s].nlocals; i++) {
      LocalVar *lv = &c->scopes[s].locals[i];
      free(lv->ctr_sites); lv->ctr_sites = NULL; lv->nctr_sites = 0;
      int e = cf_alias_local_el(f, s, i), n = 0;
      /* an --rbs-seeded local joins no group, and keeps its sites to be left
         out of them (join_container_alias_groups' excl), the seed copying
         what it takes: so also one whose set may hold an untracked
         container or went past the cap (#11133) */
      if (e < 0 && lv->rbs_seeded && f->nlv && i < f->nlv[s] && f->lv_el[s]) {
        int e2 = f->lv_el[s][i];
        if (e2 >= 0 && e2 < f->nel) e = e2;
      }
      for (int j = 0; e >= 0 && j < f->npts[e]; j++) { int o = f->pts[e][j]; if (o >= 0 && o < f->nobj && oidx[o] >= 0) n++; }
      if (!n) continue;
      lv->ctr_sites = sp_xmalloc(sizeof(int) * (size_t)n);
      for (int j = 0; j < f->npts[e]; j++) { int o = f->pts[e][j]; if (o >= 0 && o < f->nobj && oidx[o] >= 0) lv->ctr_sites[lv->nctr_sites++] = oidx[o]; }
    }
  /* An --rbs-pinned ivar keeps the pin's kind, and a store converts into it
     as the pin asks (#12009): a site it may hold is copied there, so no
     group holds that site (join_container_alias_groups), as for a seeded
     local. A local that reads the ivar holds the copy, not the site. */
  free(c->ctr_site_excl);
  c->ctr_site_excl = sp_xcalloc((size_t)c->nctr_site + 1, 1);
  for (int i = 0; i < f->ent_cap; i++) {
    const CFEntry *en = &f->ent[i];
    if (!en->name || en->cls < 0 || en->cls >= c->nclasses || en->name[0] != '@' || en->name[1] == '@') continue;
    if (!class_ivar_pinned(&c->classes[en->cls], en->name)) continue;
    int e = en->el;
    for (int j = 0; e >= 0 && e < f->nel && j < f->npts[e]; j++) {
      int o = f->pts[e][j];
      if (o >= 0 && o < f->nobj && oidx[o] >= 0) c->ctr_site_excl[oidx[o]] = 1;
    }
  }
  free(osite); free(nhold); free(oidx);
}

static void cf_shared_init(Compiler *c, CFShared *sh) {
  const NodeTable *nt = c->nt;
  memset(sh, 0, sizeof *sh);
  sh->c = c;
  mtab_enter(c);
  sh->par = du_parent_map(nt);
  if (sh->par)
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      int r = nt_ref(nt, id, "receiver");
      if (r >= 0 && r < nt->count && sh->par[r] < 0) sh->par[r] = id;
    }
  int ncl = c->nclasses;
  sh->mod = sp_xcalloc((size_t)ncl + 1, 1);
  sh->fam = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->each_mi = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->mm_mi = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->poison = sp_xcalloc((size_t)ncl + 1, 1);
  sh->has_native = sp_xcalloc((size_t)ncl + 1, 1);
  sh->new_cm = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->init_n = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->init_mi = sp_xmalloc(sizeof(*sh->init_mi) * ((size_t)ncl + 1));
  for (int i = 0; i < c->n_native_methods; i++) {
    int ck = c->native_methods[i].class_id;
    if (ck >= 0 && ck < ncl) sh->has_native[ck] = 1;
  }
  for (int k = 0; k <= ncl; k++) { sh->each_mi[k] = -1; sh->mm_mi[k] = -1; sh->new_cm[k] = -2; sh->init_n[k] = -1; }
  for (int k = 0; k < ncl; k++) {
    sh->mod[k] = (unsigned char)(comp_class_is_module(c, &c->classes[k]) != 0);
    int r = k, d = 0;
    while (c->classes[r].parent >= 0 && c->classes[r].parent < ncl && d++ < 1000) r = c->classes[r].parent;
    sh->fam[k] = r;
  }
  int caref = 0, cexc = 0, cmm = 0, cnat = 0, cpois = 0, cdata = 0, cstruct = 0, ceach = 0, copen = 0;
  for (int k = 0; k < ncl; k++) {
    const ClassInfo *ci = &c->classes[k];
    if (cf_open_self_cls(c, k)) cf_push_int(&sh->open, &sh->nopen, &copen, k);
    if (comp_class_builds_by_aref(c, k)) cf_push_int(&sh->aref_cls, &sh->naref_cls, &caref, k);
    if (class_is_exc_subclass(c, k) || (ci->name && is_builtin_reopen(ci->name) && is_builtin_exception_name(ci->name)))
      cf_push_int(&sh->exc_cls, &sh->nexc_cls, &cexc, k);
    int mm_k = comp_method_in_chain(c, k, "method_missing", NULL);
    sh->mm_mi[k] = mm_k;
    if (!sh->mod[k] && mm_k >= 0) cf_push_int(&sh->mm_cls, &sh->nmm_cls, &cmm, k);
    if (sh->has_native[k] || ci->is_native_class) cf_push_int(&sh->nat_cls, &sh->nnat_cls, &cnat, k);
    if (ci->name && cf_poison_const(ci->name)) { sh->poison[k] = 1; cf_push_int(&sh->poison_cls, &sh->npoison_cls, &cpois, k); }
    if (!sh->mod[k] && ci->is_data) cf_push_int(&sh->data_cls, &sh->ndata_cls, &cdata, k);
    if (!sh->mod[k] && ci->is_struct) cf_push_int(&sh->struct_cls, &sh->nstruct_cls, &cstruct, k);
    int em = !sh->mod[k] ? comp_method_in_chain(c, k, "each", NULL) : -1;
    sh->each_mi[k] = em;
    if (em >= 0) cf_push_int(&sh->each_cls, &sh->neach_cls, &ceach, k);
    for (int u = 0; u < ci->nundefs; u++) sp_strset_add_ref(&sh->ver_names, ci->undefs[u], 64);
    for (int u = 0; u < ci->nremoves; u++) sp_strset_add_ref(&sh->ver_names, ci->removes[u], 64);
    for (int u = 0; u < ci->nvis; u++) sp_strset_add_ref(&sh->ver_names, ci->vis_names[u], 64);
    for (int u = 0; u < ci->ncm_vis; u++) sp_strset_add_ref(&sh->ver_names, ci->cm_vis_names[u], 64);
    for (int u = 0; u < ci->nxcm_vis; u++) sp_strset_add_ref(&sh->ver_names, ci->xcm_vis_names[u], 64);
  }
  for (int mi = 1; mi < c->nscopes; mi++) {
    const Scope *s = &c->scopes[mi];
    if (s->versioned || s->version_n > 0 || s->entry != ENTRY_NONE || s->mixin_guarded) {
      if (s->name) sp_strset_add_ref(&sh->ver_names, s->name, 64);
      const char *un = comp_scope_user_name(s);
      if (un) sp_strset_add_ref(&sh->ver_names, un, 64);
    }
  }
  for (int i = 0; i < c->nver_entries; i++)
    if (c->ver_entries[i].name) sp_strset_add_ref(&sh->ver_names, c->ver_entries[i].name, 64);
  for (int i = 0; i < c->nver_guards; i++)
    sp_strset_add_ref(&sh->ver_names, c->ver_guards[i].name, 64);
  for (int i = 0; i < c->nver_pins; i++) {
    int sc = c->ver_pins[i].scope;
    if (sc >= 0 && sc < c->nscopes && c->scopes[sc].name)
      sp_strset_add_ref(&sh->ver_names, c->scopes[sc].name, 64);
    int pn = c->ver_pins[i].node;
    if (pn >= 0 && pn < nt->count && nt_kind(nt, pn) == NK_CallNode) {
      const char *pnm = nt_str(nt, pn, "name");
      if (pnm) sp_strset_add_ref(&sh->ver_names, pnm, 64);
    }
  }
  /* Close ver_names over aliases (and ct_version_named targets such as late prepends)
     so aliased access to a versioned/vis-changed method never takes the k_mi/k_cm shortcut. */
  for (int k = 0; k < ncl; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int ai = 0; ai < ci->naliases; ai++) {
      const char *onm = ci->alias_old[ai];
      if (onm && !sp_strset_has(&sh->ver_names, onm) && ct_version_named(c, onm))
        sp_strset_add_ref(&sh->ver_names, onm, 64);
    }
  }
  for (int more = 1; more; ) {
    more = 0;
    for (int k = 0; k < ncl; k++) {
      const ClassInfo *ci = &c->classes[k];
      for (int ai = 0; ai < ci->naliases; ai++) {
        const char *anm = ci->alias_new[ai], *onm = ci->alias_old[ai];
        if (anm && onm && sp_strset_has(&sh->ver_names, onm) && !sp_strset_has(&sh->ver_names, anm)) {
          sp_strset_add_ref(&sh->ver_names, anm, 64);
          more = 1;
        }
      }
    }
  }
  sh->kid_first = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->kid_next = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->sg_first = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->sg_next = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  int ninc = 0;
  for (int x = 0; x < ncl; x++) ninc += c->classes[x].nincluded_mods;
  sh->inc_first = sp_xmalloc(sizeof(int) * ((size_t)ncl + 1));
  sh->inc_cls = sp_xmalloc(sizeof(int) * ((size_t)ninc + 1));
  sh->inc_next = sp_xmalloc(sizeof(int) * ((size_t)ninc + 1));
  for (int k = 0; k < ncl; k++) sh->kid_first[k] = sh->sg_first[k] = sh->inc_first[k] = -1;
  for (int j = ncl - 1; j >= 0; j--) {
    int p = c->classes[j].parent;
    sh->kid_next[j] = -1;
    if (p >= 0 && p < ncl && p != j) { sh->kid_next[j] = sh->kid_first[p]; sh->kid_first[p] = j; }
    int so = c->classes[j].is_singleton_of - 1;
    sh->sg_next[j] = -1;
    if (so >= 0 && so < ncl) { sh->sg_next[j] = sh->sg_first[so]; sh->sg_first[so] = j; }
  }
  for (int x = 0, e = 0; x < ncl; x++)
    for (int m = 0; m < c->classes[x].nincluded_mods; m++, e++) {
      int mk = c->classes[x].included_mods[m];
      sh->inc_cls[e] = x; sh->inc_next[e] = -1;
      if (mk >= 0 && mk < ncl) { sh->inc_next[e] = sh->inc_first[mk]; sh->inc_first[mk] = e; }
    }
  mtab_leave(c);
}

static void cf_shared_free(CFShared *sh) {
  free(sh->par);
  free(sh->mod); free(sh->fam); free(sh->each_mi); free(sh->mm_mi); free(sh->poison); free(sh->has_native);
  free(sh->to_a_mi); free(sh->to_a_cm); free(sh->to_a_rd);
  free(sh->aref_cls); free(sh->exc_cls); free(sh->mm_cls); free(sh->nat_cls);
  free(sh->poison_cls); free(sh->data_cls); free(sh->struct_cls); free(sh->each_cls);
  free(sh->open);
  free(sh->kid_first); free(sh->kid_next); free(sh->sg_first); free(sh->sg_next);
  free(sh->inc_first); free(sh->inc_cls); free(sh->inc_next);
  free(sh->new_cm); free(sh->init_n); free(sh->init_mi);
  for (int k = 0; k < sh->bn_cap; k++) if (sh->bn[k]) {
    CFByName *e = sh->bn[k];
    free((char *)e->name); free(e->mi); free(e->cmi); free(e->rd); free(e->wr); free(e->sg);
    free(e->inst_mi); free(e->inst_rep); free(e->cm_rep); free(e->mod_mi); free(e->mod_rep);
    free(e->k_flags); free(e->k_mi); free(e->k_cm);
    free(e->open_cls); free(e->open_mi); free(e->ro_k);
    free(e);
  }
  free(sh->bn);
  sp_strset_free_refs(&sh->ver_names);
}

static int cf_bfs_kids(const CFShared *sh, int *walk, int *seen, int stamp, int start, int n) {
  const int *kid_first = sh->kid_first, *kid_next = sh->kid_next;
  for (int i = start; i < n; i++)
    for (int j = kid_first[walk[i]]; j >= 0; j = kid_next[j])
      if (seen[j] != stamp) { seen[j] = stamp; walk[n++] = j; }
  return n;
}

static void cf_init_state(CF *f, Compiler *c, int directed, CFShared *sh, const char **flow_env_out) {
  const NodeTable *nt = c->nt;
  memset(f, 0, sizeof *f);
  f->sh = sh;
  f->rt_obj = f->rtc = f->rvis = f->dynarg = f->throw_el = f->fwd_el = f->every = -1;   /* (made below, in directed mode: none until then) */
  f->all_data_hub = f->all_each_hub = f->all_user_each_hub = -1;
  f->directed = directed != 0;
  f->closed = directed == 1;
  f->c = c; f->nt = nt; f->nnodes = nt->count;
  f->par = sh->par;
  /* The pool: CF_ALL and CF_EMPTY are sentinel indices that cf_pool answers
     without a lookup, so their entries are written here, as the sets they
     stand for. The hash table's rebuild hashes every entry below npool;
     left unwritten, CF_ALL's entry was heap garbage, with a member count
     that read past the struct and a hash that could alias a real set. */
  f->nwu = (2 * c->nclasses + 63) / 64 + 1;
  for (int i = 0; i < 4; i++) {
    f->tb[i].d = sp_xcalloc((size_t)f->nwu, sizeof *f->tb[i].d);
    f->tb[i].t = sp_xmalloc(sizeof *f->tb[i].t * (size_t)f->nwu);
  }
  f->sw = sp_xmalloc(sizeof *f->sw * (size_t)f->nwu);
  f->swi = sp_xmalloc(sizeof *f->swi * (size_t)f->nwu);
  f->cpool = 256;
  f->pool = sp_xmalloc(sizeof *f->pool * (size_t)f->cpool);
  f->pool_hash = sp_xmalloc(sizeof *f->pool_hash * (size_t)f->cpool);
  memset(&f->pool[0], 0, sizeof f->pool[0] * 2);
  f->pool[CF_ALL].all = 1;
  for (int i = 0; i < 2; i++) { cf_words_own(&f->pool[i]); f->pool_hash[i] = cf_set_hash(&f->pool[i]); }
  f->npool = 2;
  /* the elements: the nodes first, sized for scope/class slots to avoid early reallocs */
  f->cel = nt->count + c->nscopes * 2 + c->nclasses * 2 + 4096;
  f->uf = sp_xmalloc(sizeof *f->uf * (size_t)f->cel);
  f->set = sp_xmalloc(sizeof *f->set * (size_t)f->cel);
  for (int i = 0; i < nt->count; i++) { f->uf[i] = i; f->set[i] = CF_EMPTY; }
  f->nel = nt->count;
  const char *flow_env = directed ? getenv("SPINEL_CLS_FLOW") : NULL;
  *flow_env_out = flow_env;
  f->want_orig = flow_env && sp_streq(flow_env, "why");
  if (directed) {
    cf_grow_directed(f); f->gsum = -1;
    /* (the closed walk's objects are its allocation kinds: no cap) */
    f->pts_max = CF_CLOSED(f) ? INT_MAX : CF_PTS_MAX;
    if (f->pts_max < 1) f->pts_max = CF_PTS_MAX;
  }
  const char *dump = getenv("SPINEL_CLS_FACTS");
  if (dump && sp_streq(dump, "why") && !directed) {
    f->why = sp_xcalloc((size_t)f->cel, sizeof *f->why);
    f->why_el = sp_xmalloc(sizeof *f->why_el * (size_t)f->cel);
    f->usz = sp_xmalloc(sizeof *f->usz * (size_t)f->cel);
    for (int i = 0; i < f->cel; i++) { f->why_el[i] = -1; f->usz[i] = 1; }
  }
  f->lv_el = sp_xcalloc((size_t)c->nscopes + 1, sizeof *f->lv_el);
  f->pm = sp_xcalloc((size_t)c->nscopes + 1, sizeof *f->pm);
  f->nlv = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
  f->ret_el = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
  f->yval_el = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
  f->yarg_el = sp_xcalloc((size_t)c->nscopes + 1, sizeof *f->yarg_el);
  f->has_super = sp_xcalloc((size_t)c->nscopes + 1, 1);
  f->protocol = sp_xcalloc((size_t)c->nscopes + 1, 1);
  f->dead = sp_xcalloc((size_t)c->nscopes + 1, 1);
  f->def_mi = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
  f->self_el = sp_xmalloc(sizeof(int) * ((size_t)c->nclasses + 1));
  f->own = sp_xmalloc(sizeof(int) * ((size_t)c->nclasses + 1));
  f->desc = sp_xmalloc(sizeof(int) * ((size_t)c->nclasses + 1));
  f->fam = sh->fam;
  f->mod = sh->mod;
  f->open = sh->open; f->nopen = sh->nopen;
  f->data_hub = sp_xmalloc(sizeof(int) * ((size_t)c->nclasses + 1));
  f->each_hub = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
  f->each_mi = sh->each_mi;
  f->mm_mi = sh->mm_mi;
  f->poison = sh->poison;
  f->has_native = sh->has_native;
  f->aref_cls = sh->aref_cls; f->naref_cls = sh->naref_cls;
  f->exc_cls = sh->exc_cls; f->nexc_cls = sh->nexc_cls;
  f->mm_cls = sh->mm_cls; f->nmm_cls = sh->nmm_cls;
  f->nat_cls = sh->nat_cls; f->nnat_cls = sh->nnat_cls;
  f->poison_cls = sh->poison_cls; f->npoison_cls = sh->npoison_cls;
  f->data_cls = sh->data_cls; f->ndata_cls = sh->ndata_cls;
  f->struct_cls = sh->struct_cls; f->nstruct_cls = sh->nstruct_cls;
  f->each_cls = sh->each_cls; f->neach_cls = sh->neach_cls;
  for (int k = 0; k <= c->nclasses; k++) f->data_hub[k] = -1;
  for (int mi = 0; mi <= c->nscopes; mi++) f->each_hub[mi] = -1;
  f->exec_esc = sp_xcalloc((size_t)c->nscopes + 1, 1);
  f->exec_blk = sp_xcalloc((size_t)nt->count + 1, 1);
  for (int k = 0; k < nt->count; k++) f->def_mi[k] = -1;
  for (int mi = 0; mi < c->nscopes; mi++) {
    Scope *s = &c->scopes[mi];
    f->nlv[mi] = s->nlocals;
    f->ret_el[mi] = cf_new_el(f);
    f->yval_el[mi] = cf_new_el(f);
    if (s->def_node >= 0 && s->def_node < nt->count && f->def_mi[s->def_node] < 0) f->def_mi[s->def_node] = mi;
    if (!s->shadow_user || s->class_id < 0 || s->class_id >= c->nclasses) continue;
    if (!f->shd_head) {
      for (f->shd_mask = 63; f->shd_mask < (unsigned)c->nscopes; ) f->shd_mask = f->shd_mask * 2 + 1;
      f->shd_head = sp_xmalloc(sizeof(int) * ((size_t)f->shd_mask + 1));
      f->shd_next = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1));
      memset(f->shd_head, -1, sizeof(int) * ((size_t)f->shd_mask + 1));
    }
    unsigned h = cf_shd_slot(f, s->class_id, s->shadow_user);
    f->shd_next[mi] = f->shd_head[h]; f->shd_head[h] = mi;
  }
  /* the closed world: a value from anywhere is one of the program's
     classes, Class objects or builtin kinds, never TOP (cf_add_set_at) */
  if (CF_CLOSED(f)) {
    int b = cf_tb(f, 0);
    for (int k = 0; k < c->nclasses; k++) {
      if (!f->mod[k]) cf_tb_bit(f, b, k);
      cf_tb_bit(f, b, k + c->nclasses);
    }
    int ev = cf_pool_tb(f, b, 0, 0);
    ev = cf_union(f, ev, cf_bv_set(f));
    f->every = cf_union(f, ev, cf_os_set(f));
  }
}

static void cf_init_class_sets(CF *f) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  const CFShared *sh = f->sh;
  int ncl = c->nclasses;
  const int *sg_first = sh->sg_first, *sg_next = sh->sg_next;
  const int *inc_first = sh->inc_first, *inc_cls = sh->inc_cls, *inc_next = sh->inc_next;
  int *walk = sp_xmalloc(sizeof(int) * (2 * (size_t)ncl + 2));
  int *seen = sp_xcalloc((size_t)ncl + 1, sizeof(int));
  int stamp = 0;
  for (int k = 0; k < ncl; k++) {
    int b = cf_tb(f, 1);
    cf_tb_bit(f, b, k);
    for (int j = sg_first[k]; j >= 0; j = sg_next[j]) cf_tb_bit(f, b, j);
    f->own[k] = cf_pool_tb(f, b, 0, 0);
  }
  for (int k = 0; k < ncl; k++) {
    int b = cf_tb(f, 1);
    if (!f->mod[k]) cf_tb_bit(f, b, k);
    /* a class j other than k is in k's set when its parent chain reaches
       k (is_descendant: not a class no reached code names) or a class of
       that chain, j itself or an ancestor, includes k */
    int n = 0;
    ++stamp;
    for (int e = inc_first[k]; e >= 0; e = inc_next[e])
      if (seen[inc_cls[e]] != stamp) { seen[inc_cls[e]] = stamp; walk[n++] = inc_cls[e]; }
    n = cf_bfs_kids(sh, walk, seen, stamp, 0, n);
    for (int i = 0; i < n; i++) {
      int j = walk[i];
      if (j != k && !f->mod[j]) cf_tb_bit(f, b, j);
    }
    /* the subtree of k itself, by the parent chain alone */
    int m0 = n;
    ++stamp;
    walk[n++] = k; seen[k] = stamp;
    n = cf_bfs_kids(sh, walk, seen, stamp, m0, n);
    for (int i = m0 + 1; i < n; i++) {
      int j = walk[i];
      if (!f->mod[j] && is_descendant(c, j, k)) cf_tb_bit(f, b, j);
    }
    f->desc[k] = cf_pool_tb(f, b, 0, 0);
    f->self_el[k] = cf_new_el(f);
    f->set[f->self_el[k]] = f->desc[k];
    /* self in a method an Array or Hash subclass runs is such a container
       (cf_construct) */
    const ClsSet *ds = &f->pool[f->desc[k]];
    int box = ds->all;
    for (int i = cls_set_next(ds, -1); i >= 0 && !box; i = cls_set_next(ds, i))
      box = cf_object_container_class(c, i);
    if (box) cf_untracked_container(f, f->self_el[k]);
    /* a class or module the compiler supplies, or one of the runtime's the
       program reopens, runs for any object */
    if (c->classes[k].def_node >= 0 && nt_int(nt, c->classes[k].def_node, "node_bi", 0) != 0)
      cf_all(f, f->self_el[k]);
    /* (of String or Integer: a builtin value, or an instance of a subclass the program defines, desc) */
    if (cf_open_self(f, k) && cf_scalar_builtin_class(c, k)) cf_add_set(f, f->self_el[k], cf_bv_set(f));
    else if (cf_open_self(f, k)) cf_all(f, f->self_el[k]);
  }
  f->fills = sp_xcalloc((size_t)ncl + 1, 1);
  for (int k = 0; k < ncl && f->directed; k++) f->fills[k] = cf_self_fills(f, k);
  free(walk); free(seen);
  {
    int b = cf_tb(f, 1);
    for (int k = 0; k < ncl; k++)
      if (!f->mod[k] && class_is_exc_subclass(c, k)) cf_tb_bit(f, b, k);
    f->exc_set = cf_pool_tb(f, b, 0, 0);
  }
}

static void cf_init_runtime_and_yields(CF *f, int directed) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  /* (directed) the runtime's object: its contents begin with the builtin
     values, and are escaped (an object they come to hold is reachable by
     the runtime) */
  if (directed) {
    f->dynarg = cf_new_el(f);
    f->throw_el = cf_new_el(f);
    f->fwd_el = cf_new_el(f);
    cf_add_set(f, f->dynarg, cf_bk_any(f));   /* (the runtime may call a Proc or a Method with any builtin value) */
  }
  if (CF_CLOSED(f)) f->rvis = cf_new_el(f);   /* every value the runtime may see */
  f->nerr_name = cf_new_el(f);
  if (directed) {
    f->rt_obj = cf_new_obj(f);
    f->rtc = f->obj_cont[f->rt_obj];
    f->esc[f->rtc] = 1;
    cf_add_set(f, f->rtc, cf_bv_set(f));
    if (f->rvis >= 0) cf_edge(f, f->rtc, f->rvis);
  }
  f->fiber_ch = cf_new_el(f);
  /* a yield whose value is read: not one in statement position ahead of
     another statement */
  f->yval_used = sp_xcalloc((size_t)c->nscopes + 1, 1);
  f->ysite = sp_xcalloc((size_t)c->nscopes + 1, sizeof *f->ysite);
  f->nysite = sp_xcalloc((size_t)c->nscopes + 1, sizeof *f->nysite);
  f->cysite = sp_xcalloc((size_t)c->nscopes + 1, sizeof *f->cysite);
  f->cur_site = -1;
  NT_FOREACH_KIND(nt, NK_YieldNode, id) {
    int mi = cf_owner_def(f, id, 0, NULL);
    if (mi < 0) continue;
    int p = f->par ? f->par[id] : -1;
    int used = 1;
    if (p >= 0 && nt_kind(nt, p) == NK_StatementsNode) {
      int n = 0; const int *b = nt_arr(nt, p, "body", &n);
      used = n > 0 && b[n - 1] == id;
    }
    if (used) f->yval_used[mi] = 1;
  }
  cf_collect_dyn(f);
  cf_nerr_names(f);   /* (after the constants the program writes, CF_K_CONSTW) */
  cf_collect_exec(f);
  cf_collect_blk_local(f);
  /* a block parameter stored, passed or returned as a value is called where
     the walk cannot follow it (`@last = blk`, `pr = blk; pr.call`), so its
     blocks' values are read */
  for (int mi = 1; mi < c->nscopes; mi++)
    if (f->exec_esc[mi] && c->scopes[mi].blk_param && c->scopes[mi].blk_param[0]) f->yval_used[mi] = 1;
  for (int k = 0; k < c->nclasses && !f->has_mm; k++)
    if (f->mm_mi[k] >= 0) f->has_mm = 1;
  /* the parameters a call the analysis cannot see binds: anything */
  f->byname = sp_xcalloc((size_t)c->nscopes + 1, 1);
  cf_scal_build(f);
  for (int mi = 1; CF_CLOSED(f) && mi < c->nscopes && !f->modfn_any; mi++) f->modfn_any = c->scopes[mi].is_module_function;
  for (int k = 0; k < c->nclasses; k++) f->nanon += c->classes[k].is_anon_struct != 0;
  cf_mark_dead_protocols(f);
}

static void cf_seed_scope_params(CF *f) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  unsigned char *sup = cf_scopes_with_super(f);
  f->draining = 1;
  for (int mi = 1; mi < c->nscopes; mi++) {
    Scope *s = &c->scopes[mi];
    f->has_super[mi] = (unsigned char)(s->body >= 0 && sup[mi]);
    /* a rest parameter is an Array and a keyword rest a Hash, built around the
       arguments: the set a literal of either has (NK_ArrayNode). With the
       builtin class alone and no bv, a call that a held Class object K answers
       too (`o[:r]` as `K[...]`, `o.values` beside a `def self.values`) was not
       taken for the container's own as well, and no element was read */
    if (s->rest_idx >= 0) cf_add_set(f, cf_param_el(f, mi, s->rest_idx), cf_bv_nil_set(f, CORE_ARRAY));
    if (s->kwrest_idx >= 0) cf_add_set(f, cf_param_el(f, mi, s->kwrest_idx), cf_bv_nil_set(f, CORE_HASH));
    if (!s->name || f->dead[mi]) continue;
    /* a method named like a call the analysis does not follow (`bind`,
       `send`, ...): such a call binds nothing, so its parameters are left
       to hold anything rather than nothing (#8720) */
    int sd_proto = cf_protocol_name(s->name);
    /* A stream read is an ordinary call in the tree. Only write has a
       runtime hook (sp_user_write_hook), installed for a reassigned
       stdout or stderr. Check stores before their types have settled.
       Keep opaque calls, dynamic sends and extension callbacks wide. */
    if (sd_proto && !c->n_cext_extensions && !cf_is_dyn(f, s->name) &&
        (sp_streq(s->name, "read") ||
         (sp_streq(s->name, "write") && !gvar_has_write(c, "stdout") && !gvar_has_write(c, "stderr"))))
      sd_proto = 0;
    int sd_prelude = cf_prelude_scope(f, mi) && !f->scal_mi[mi];
    /* (directed) a prelude method is called by the calls of its name the
       walk sees (cf_modfn_bind), and by code it does not see with what the
       runtime holds */
    if (sd_prelude && CF_CLOSED(f) && f->rtc >= 0 && !sd_proto && !cf_opaque_name(s->name) &&
        !cf_is_dyn(f, s->name)) {
      /* (a method of a builtin class or module is bound where its
         receivers' calls are; only a top-level helper by its name) */
      if (s->class_id < 0) { f->byname[mi] = 1; f->modfn_any = 1; }
      for (int i = 0; i < s->nparams; i++) cf_edge(f, f->rtc, cf_param_el(f, mi, i));
      if (s->blk_param && s->blk_param[0]) cf_add_set(f, cf_lv_in(f, mi, s->blk_param), cf_proc_set(f));
      cf_escape(f, f->ret_el[mi]);
      sd_prelude = 0;
    }
    /* a module_function is bound from every call of its name (cf_modfn_bind) */
    int sd_modfn = !CF_CLOSED(f) && s->is_module_function;
    int is_cext_stub = c->n_cext_extensions && s->def_node >= 0 && nt_int(c->nt, s->def_node, "cext_stub", 0);
    if (sd_proto || cf_opaque_name(s->name) || cf_is_dyn(f, s->name) ||
        scope_yields_by_proc(s) ||
        s->cs_synth || sd_modfn || sd_prelude || s->is_ext_entry || s->is_ext_method || is_cext_stub ||
        /* (a helper a later pass calls: no call of it is here to bind it) */
        (s->def_node >= 0 && nt_int(c->nt, s->def_node, "called_later", 0))) {
      f->protocol[mi] = 1;
      /* a C extension's method answers whatever VALUE its C returns (a
         stored object handed back by `get`) */
      if (is_cext_stub) cf_all(f, f->ret_el[mi]);
      /* a class's `inherited` hears of a subclass as it is defined: the
         runtime hands it that subclass, never another value it has seen. As a
         protocol name its parameter held every value the runtime had seen, so
         rack-attack's `proxies << klass` held every class and `proxy.new(store)`
         took File.new's arm. A send of a computed name still binds it, when one
         may reach it (cf_dyn_by_send). */
      if (s->def_node >= 0 && s->class_id >= 0 && s->is_cmethod && s->nparams >= 1 && sp_streq(s->name, "inherited") &&
          !comp_class_is_module(c, &c->classes[s->class_id]) && !f->dyn_all) {
        int pe = cf_param_el(f, mi, 0);
        if (pe >= 0) cf_add_set(f, pe, cf_classvals_of(f, f->desc[s->class_id]));
        for (int i = 1; i < s->nparams; i++) cf_all(f, cf_param_el(f, mi, i));
        if (s->blk_param && s->blk_param[0]) cf_all(f, cf_lv_in(f, mi, s->blk_param));
        if (cf_dyn_by_send(f, s->name)) cf_push_int(&f->dsend_pend, &f->ndsend_pend, &f->cdsend_pend, mi);
        continue;
      }
      /* a copy's initialize_copy / initialize_dup / initialize_clone takes
         the original: an instance of the class, or of a subclass */
      if (s->def_node >= 0 && s->class_id >= 0 && !s->is_cmethod && s->nparams >= 1 &&
          (sp_streq(s->name, "initialize_copy") || sp_streq(s->name, "initialize_dup") || sp_streq(s->name, "initialize_clone")) &&
          !cf_opaque_name(s->name) && !cf_is_dyn(f, s->name)) {
        int pi = arm_arg_param(c, s);
        for (int i = 0; i < s->nparams; i++) {
          int pe = cf_param_el(f, mi, i);
          if (i != pi) cf_all(f, pe);
          else if (pe >= 0) cf_add_set(f, pe, f->desc[s->class_id]);
        }
        if (s->blk_param && s->blk_param[0]) cf_all(f, cf_lv_in(f, mi, s->blk_param));
        continue;
      }
      /* the seeding's cause as a pseudo rule line (SPINEL_CLS_FLOW=why):
         90001 a protocol name, 90002 a prelude helper,
         90003 a module_function, 90004 an opaque or dynamic name, 90005 a
         proc form, a lowered yield or a synthesized scope, 90006 the rest
         (a C extension's stub, or an --ext-entry or --ext-class method,
         which the host calls with whatever it holds, but for a
         parameter whose C slot is a number or a bool: cf_host_params_at) */
      /* (ahead of a dynamic name: the host's call is not a send the walk
         sees, which cf_dsend_wake would wait for) */
      int sd_host = s->is_ext_entry || s->is_ext_method || is_cext_stub;
      int why = sd_proto ? 90001 : sd_prelude ? 90002 : sd_modfn ? 90003 : sd_host ? 90006 :
                (cf_opaque_name(s->name) || cf_is_dyn(f, s->name)) ? 90004 :
                (scope_yields_by_proc(s) || s->cs_synth) ? 90005 : 90006;
      if (why == 90001 && f->rvis >= 0) {
        /* the runtime calls a protocol method back with what it has seen,
           once it has seen an object the method answers for (cf_proto_wake).
           A Method object of it (`o.method(:call)`) or a send of a computed
           name calls it with what those hand on, seen or not */
        cf_push_int(&f->proto_pend, &f->nproto_pend, &f->cproto_pend, mi);
        if (f->dynarg >= 0 && cf_dyn_by_send(f, s->name)) cf_push_int(&f->dsend_pend, &f->ndsend_pend, &f->cdsend_pend, mi);
        else if (f->dynarg >= 0 && cf_is_dyn(f, s->name)) cf_dyn_takes(f, mi);
      } else if (why == 90004 && f->dynarg >= 0 && cf_dyn_by_send(f, s->name)) {
        cf_push_int(&f->dsend_pend, &f->ndsend_pend, &f->cdsend_pend, mi);
      } else if (why == 90004 && f->dynarg >= 0 && (!cf_opaque_name(s->name) || CF_CLOSED(f))) {
        cf_dyn_takes(f, mi);
      } else if (sd_host && why == 90006) {
        cf_host_params_at(f, mi, why);
      } else {
        cf_all_params_at(f, mi, why);
      }
    }
    if (s->blk_param && s->blk_param[0]) {
      int be = cf_lv_in(f, mi, s->blk_param);
      cf_unite(f, be, f->yval_el[mi]);
      cf_add_set(f, be, cf_proc_set(f));   /* a Proc: its own methods answer */
    }
  }
  /* The defaults of a method's copy (a module's in the class that includes it): the copy's own nodes, under a
     parameter node no list of the def holds (scope_own_defaults) */
  for (int mi = 1; mi < c->nscopes; mi++) {
    const Scope *s = &c->scopes[mi];
    if (!s->pdefault || s->def_node < 0 || s->def_node >= nt->count || f->def_mi[s->def_node] == mi) continue;
    for (int i = 0; i < s->nparams; i++) if (s->pdefault[i] >= 0) cf_flow(f, s->pdefault[i], cf_param_el(f, mi, i));
  }
  f->draining = 0;
  cf_drain(f);
  free(sup);
}

static void cf_run_fixpoint(CF *f) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  /* Children first (a node's id is below its children's), so a receiver's
     read has met its slot when its call asks for the classes. The rounds
     with the builtin answers held back run to a fixpoint first; a round
     that lets them in follows, and the two alternate until a round of each
     changes nothing. A third (phase 2), which stays until nothing changes,
     lets in the builtin answers of the calls nothing else has answered by
     then (cf_call_known). */
  f->phase = 0;
#ifndef SP_EMIT_TRACE
  int *dyn_nodes = NULL, ndyn = 0, cdyn = 0;
#endif
  for (int round = 0; round < CF_ROUNDS; round++) {
    f->changed = 0; f->pending = 0;
    f->round = round;
#ifndef SP_EMIT_TRACE
    if (!f->why && round > 0) {
      int keep = 0;
      for (int i = 0; i < ndyn; i++) {
        int v = dyn_nodes[i];
        if (nt_kind(nt, v) == NK_CallNode) {
          if (cf_call(f, v)) dyn_nodes[keep++] = v;
        } else {
          cf_node(f, v);
          dyn_nodes[keep++] = v;
        }
      }
      ndyn = keep;
    } else if (!f->why) {
      for (int v = nt->count - 1; v >= 0; v--) {
        if (f->dead[cf_scope_of(f, v)]) continue;
        NodeKind vk = nt_kind(nt, v);
        if (vk == NK_CallNode) {
          if (cf_call(f, v)) cf_push_int(&dyn_nodes, &ndyn, &cdyn, v);
          continue;
        }
        if (vk == NK_CallOrWriteNode || vk == NK_CallAndWriteNode ||
            vk == NK_CallOperatorWriteNode || vk == NK_IndexOrWriteNode || vk == NK_IndexAndWriteNode || vk == NK_IndexOperatorWriteNode ||
            vk == NK_LocalVariableOperatorWriteNode || vk == NK_InstanceVariableOperatorWriteNode ||
            vk == NK_MultiWriteNode || vk == NK_SuperNode || vk == NK_ForwardingSuperNode ||
            ((vk == NK_ArrayNode || vk == NK_YieldNode) && cf_has_splat(nt, v)) ||
            (vk == NK_SplatNode && cf_splat_spreads(nt, v)) ||
            (vk == NK_SelfNode && (cf_in_exec_block(f, v) || nt_int(nt, v, "ie_rself", 0))))
          cf_push_int(&dyn_nodes, &ndyn, &cdyn, v);
        cf_node(f, v);
      }
    } else
#endif
    {
      for (int v = nt->count - 1; v >= 0; v--) if (!f->dead[cf_scope_of(f, v)]) cf_node(f, v);
    }
    /* a method's value: its body's tail (static edge/unification, once on round 0) */
    if (round == 0 || f->why) {
      for (int mi = 1; mi < c->nscopes; mi++) {
        Scope *s = &c->scopes[mi];
        if (s->body >= 0 && !f->dead[mi]) cf_flow(f, cf_tail(f, s->body), f->ret_el[mi]);
        /* (a copy's defaults are clones no list of a def holds: the walk of the parameters passes them over) */
        if (s->pdefault && !f->dead[mi])
          for (int p = 0; p < s->nparams; p++) if (s->pdefault[p] >= 0) cf_flow(f, s->pdefault[p], cf_param_el(f, mi, p));
      }
    }
    if (f->nproto_pend && cf_proto_wake(f)) f->changed = 1;
    if (f->ndsend_pend && cf_dsend_wake(f)) f->changed = 1;
    if (f->changed) { if (f->phase < 2) f->phase = 0; continue; }
    if (f->phase == 2 || f->pending == 0) break;
    f->phase++;
  }
#ifndef SP_EMIT_TRACE
  free(dyn_nodes);
#endif
}

static void cf_publish_and_report(CF *f, int dump_facts) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  /* the node facts */
  free(c->cls_fact); cls_pool_free(c->cls_pool, c->ncls_pool);
  c->cls_fact = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
  for (int v = 0; v < nt->count; v++) c->cls_fact[v] = cf_set_of(f, v);
  c->cls_fact_n = nt->count;
  c->cls_pool = f->pool; c->ncls_pool = f->npool; c->cls_pool_gen++;
  c->cls_fact_ncls = c->nclasses;
#ifdef SP_EMIT_TRACE
  emit_trace_sets(c, f->closed ? "closed" : f->directed ? "open" : "unified");
#endif
  if (dump_facts) cf_dump_facts(c);
  if (f->directed && !f->closed) cf_alias_groups(f);
  if (f->why) cf_why_report(f);
  if (f->want_orig) {
    int cap = 100000; int *cnt = sp_xcalloc((size_t)cap * 2, sizeof(int));   /* (the seeding's 9000x lines too) */
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      int r = nt_ref(nt, id, "receiver");
      if (r < 0 || f->set[r] != CF_ALL) continue;
      int o = f->orig[r]; if (o < -cap || o > cap) o = 0;
      cnt[o + cap]++;
    }
    for (int o = 0; o < cap * 2; o++)
      if (cnt[o]) fprintf(stderr, "cls-flow-why: %s line %d: %d receivers\n", o - cap > 0 ? "every-class rule at" : o - cap < 0 ? "a set past the cap at" : "unknown", o - cap < 0 ? cap - o : o - cap, cnt[o]);
    free(cnt);
  }
}

static void cf_free_state(CF *f, const char *flow_env) {
  Compiler *c = f->c;
  /* the pass's own (shared tables live on sh and are freed in cf_shared_free) */
  free(f->uf); free(f->set); free(f->ph); free(f->pool_hash); free(f->umemo);
  for (int i = 0; i < f->site_n; i++) { free(f->site[i].nm); free(f->site[i].argv); }
  free(f->site); free(f->site_h);
  for (int i = 0; i <= c->nscopes; i++) free(f->ysite[i]);
  free(f->ysite); free(f->nysite); free(f->cysite);
  for (int i = 0; i < f->nscal; i++) free((char *)f->scal[i].base);
  free(f->scal); free(f->scal_mi); free(f->blk_local);
  for (int i = 0; i < 4; i++) { free(f->tb[i].d); free(f->tb[i].t); }
  free(f->sw); free(f->swi);
  for (int mi = 0; mi < c->nscopes; mi++) { free(f->lv_el[mi]); free(f->yarg_el[mi]); free(f->pm[mi].kw); free(f->pm[mi].el); }
  free(f->pm);
  if (f->ret_pos) for (int mi = 0; mi <= c->nscopes; mi++) free(f->ret_pos[mi]);
  free(f->ret_n); free(f->ret_pos);
  free(f->lv_el); free(f->nlv); free(f->ret_el); free(f->yval_el); free(f->yarg_el); free(f->has_super); free(f->protocol); free(f->dead); free(f->spl_at); free(f->spl_ops); free(f->spl_seen); free(f->byname); free(f->proto_pend); free(f->dsend); free(f->dsend_pend); free(f->bn_names);
  for (int q = 0; q < CF_PRN; q++) if (f->pr_built) { free(f->pr_mi[q]); free(f->pr_disp[q]); }
  sp_strint_free_owned(&f->okey);
  free(f->def_mi); free(f->shd_head); free(f->shd_next); free(f->why); free(f->why_el); free(f->usz); free(f->uev); free(f->exec_esc); free(f->exec_blk); free(f->self_el); free(f->fills); free(f->dm_open); free(f->own); free(f->desc); free(f->ivr_cls); free(f->dyn); anh_free(&f->dyn_names); free(f->yval_used);
  for (int k = 0; k < f->ent_cap; k++) free((char *)f->ent[k].name);
  free(f->ent);
  free(f->data_hub); free(f->each_hub); free(f->pool_dh); free(f->pool_eh); free(f->pool_pr); free(f->pool_pr_e);
  if (flow_env) fprintf(stderr, "cls-flow-stats: elements %d objects %d edges %ld pts-adds %ld drain-visits %ld rounds %d\n", f->nel, f->nobj, f->st_edges, f->st_pts, f->st_drain, f->round + 1);
  if (f->directed) {
    free(f->orig);
    for (int i = 0; i < f->dcap; i++) free(f->succ[i]);
    free(f->succ); free(f->nsucc); free(f->csucc); free(f->inwl); free(f->wl); free(f->eh);
    for (int i = 0; i < f->dcap; i++) { free(f->pts[i]); free(f->pdel[i]); free(f->ld[i]); free(f->st[i]); }
    free(f->sent); free(f->sentp);
    free(f->pdel); free(f->npdel); free(f->cpdel);
    free(f->pts); free(f->npts); free(f->cpts);
    free(f->ld); free(f->nld); free(f->cld); free(f->st); free(f->nst); free(f->cst); free(f->oe_out); free(f->oe_in); free(f->pts_mask);
    free(f->cont_obj);
    free(f->ptop); free(f->esc); free(f->elobj); free(f->summ); free(f->smc); free(f->obj_cont); free(f->obj_str); free(f->obj_gsum); free(f->fs);
  }
  free(f->exc_kw); free(f->xself);
}

static void cf_solve(Compiler *c, int directed, int dump_facts, CFShared *sh) {
  CF f;
  const char *flow_env = NULL;
  mtab_enter(c);   /* (the class facts ask every class, as the candidates do) */
  cf_init_state(&f, c, directed, sh, &flow_env);
  cf_init_class_sets(&f);
  cf_init_runtime_and_yields(&f, directed);
  cf_seed_scope_params(&f);
  cf_run_fixpoint(&f);
  cf_publish_and_report(&f, dump_facts);
  cf_free_state(&f, flow_env);
  mtab_leave(c);
}

/* SPINEL_CLS_FLOW: the directed sets beside the unified ones, per call
   receiver: how many are every class in each, and where they differ (the
   directed set must lie inside the unified one wherever that one is
   bounded). The unified facts are the ones kept. */
/* the program's methods a call of the name on a value of set s may run: one
   arm each (an instance method, or a class method for a Class object);
   every class's for ANY */
static int cf_arms(Compiler *c, const ClsSet *s, int any, const char *nm) {
  int ms[64], n = 0;
  for (int k = any ? 0 : cls_set_next(s, -1); k >= 0 && k < 2 * c->nclasses && n < 64; k = any ? k + 1 : cls_set_next(s, k)) {
    int mi = k < c->nclasses ? comp_method_in_chain(c, k, nm, NULL) : comp_cmethod_in_chain(c, k - c->nclasses, nm, NULL);
    if (mi < 0) continue;
    int dup = 0;
    for (int j = 0; j < n && !dup; j++) dup = ms[j] == mi;
    if (!dup) ms[n++] = mi;
  }
  return n;
}
static void cf_flow_compare(Compiler *c, const int *df, const ClsSet *dp, int dn) {
  const NodeTable *nt = c->nt;
  long calls = 0, any_u = 0, any_d = 0, same = 0, narrower = 0, wider = 0;
  /* the arms (cf_arms) of the calls a program's method may answer */
  long ucalls = 0, arms_u = 0, arms_d = 0, mono_u = 0, mono_d = 0;
  /* the same, the program's own files only (not builtins/) */
  long pcalls = 0, pany_d = 0, pucalls = 0, parms_d = 0, pmono_d = 0, parms_all = 0;
  struct { const char *nm; int n; } *amemo = sp_xcalloc(8192, sizeof *amemo);
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int r = nt_ref(nt, id, "receiver");
    if (r < 0 || r >= dn || r >= c->cls_fact_n) continue;
    calls++;
    const char *pfp = nt_file_path(nt, (int)nt_int(nt, id, "node_file", 0));
    int prog = !(pfp && strstr(pfp, "builtins/"));
    if (prog) { pcalls++; if (df[r] == 0) pany_d++; }
    int u = c->cls_fact[r], d = df[r];
    const ClsSet *us = &c->cls_pool[u], *ds = &dp[d];
    const char *anm = nt_str(nt, id, "name");
    if (anm && amemo) {
      unsigned h = sp_strhash(anm) & 8191u;
      while (amemo[h].nm && !sp_streq(amemo[h].nm, anm)) h = (h + 1) & 8191u;
      if (!amemo[h].nm) { amemo[h].nm = anm; amemo[h].n = cf_arms(c, NULL, 1, anm); }
      int all = amemo[h].n;
      if (all > 0) {
        int au = u == 0 ? all : cf_arms(c, us, 0, anm), ad = d == 0 ? all : cf_arms(c, ds, 0, anm);
        ucalls++; arms_u += au; arms_d += ad; mono_u += au <= 1; mono_d += ad <= 1;
        if (prog) { pucalls++; parms_d += ad; pmono_d += ad <= 1; parms_all += all; }
      }
    }
    if (u == 0) any_u++;
    if (d == 0) any_d++;
    if (u == 0 && d == 0) { same++; continue; }
    if (u == 0) { narrower++; continue; }
    if (d == 0) { wider++; goto report; }
    {
      int sub = 1;
      for (int i = cls_set_next(ds, -1); i >= 0 && sub; i = cls_set_next(ds, i)) {
        int in = 0;
        in = cls_set_has(us, i);
        sub = in;
      }
      NodeKind rk = nt_kind(nt, r);
      int lit = rk == NK_IntegerNode || rk == NK_FloatNode || rk == NK_StringNode || rk == NK_SymbolNode ||
                rk == NK_InterpolatedStringNode || rk == NK_ArrayNode || rk == NK_HashNode || rk == NK_RangeNode;
      if (!sub || (ds->bv && !us->bv && !lit)) { wider++; goto report; }
      if (ds->n == us->n && ds->bv == us->bv) same++; else narrower++;
      continue;
    }
  report:
    if (getenv("SPINEL_CLS_FLOW") && sp_streq(getenv("SPINEL_CLS_FLOW"), "wider")) {
      const char *fp = nt_file_path(nt, (int)nt_int(nt, id, "node_file", 0));
      fprintf(stderr, "cls-flow: wider %s:%d %s\n", fp && *fp ? fp : "?", (int)nt_int(nt, id, "node_line", 0),
              nt_str(nt, id, "name") ? nt_str(nt, id, "name") : "?");
    }
  }
  fprintf(stderr, "cls-flow: %ld receivers, ANY unified %ld (%.1f%%) directed %ld (%.1f%%); same %ld, narrower %ld, wider %ld\n",
          calls, any_u, calls ? 100.0 * any_u / calls : 0.0, any_d, calls ? 100.0 * any_d / calls : 0.0, same, narrower, wider);
  fprintf(stderr, "cls-flow-arms: %ld calls a program's method may answer; arms unified %ld directed %ld; at most one arm unified %ld (%.1f%%) directed %ld (%.1f%%)\n",
          ucalls, arms_u, arms_d, mono_u, ucalls ? 100.0 * mono_u / ucalls : 0.0, mono_d, ucalls ? 100.0 * mono_d / ucalls : 0.0);
  fprintf(stderr, "cls-flow-prog: %ld receivers, ANY %ld; %ld calls a program's method may answer, arms every-class %ld fact %ld, at most one arm %ld\n",
          pcalls, pany_d, pucalls, parms_all, parms_d, pmono_d);
  free(amemo);
}

/* The facts both walks hold: each is every class a value can be, so a
   class only one of them names is not one the value is. The directed walk
   is the narrower almost everywhere, but past its summary cap (CF_PTS_MAX)
   it joins contents the unified walk keeps apart. */
static void cf_meet(Compiler *c, const int *df, const ClsSet *dp, int dn, int **mf, ClsSet **mp, int *mn, int *mnp) {
  int n = c->cls_fact_n < dn ? c->cls_fact_n : dn;
  int cap = 256, np = 2, hcap = 1024;
  ClsSet *pool = sp_xmalloc(sizeof *pool * (size_t)cap);
  int *ht = sp_xmalloc(sizeof(int) * (size_t)hcap), *fact = sp_xmalloc(sizeof(int) * ((size_t)n + 1));
  int nwu = (2 * c->nclasses + 63) / 64 + 1;
  unsigned long long *mw = sp_xmalloc(sizeof *mw * (size_t)nwu);
  int *mwi = sp_xmalloc(sizeof *mwi * (size_t)nwu);
  memset(pool, 0, sizeof *pool * 2);
  pool[CF_ALL].all = 1;
  for (int i = 0; i < 2; i++) cf_words_own(&pool[i]);
  for (int i = 0; i < hcap; i++) ht[i] = -1;
  for (int v = 0; v < n; v++) {
    int u = c->cls_fact[v], d = df[v];
    const ClsSet *us = &c->cls_pool[u], *ds = &dp[d];
    if (u == CF_ALL && d == CF_ALL) { fact[v] = CF_ALL; continue; }
    ClsSet m; memset(&m, 0, sizeof m);
    m.w = mw; m.wi = mwi;
    if (u == CF_ALL || d == CF_ALL) {
      const ClsSet *o = u == CF_ALL ? ds : us;
      m.nw = o->nw;
      memcpy(mw, o->w, sizeof *mw * (size_t)o->nw); memcpy(mwi, o->wi, sizeof *mwi * (size_t)o->nw);
      m.bv = o->bv; m.os = o->os; m.pr = o->pr; m.bc = o->bc; m.ec = o->ec;
      memcpy(m.bk, o->bk, sizeof m.bk);
    }
    else {
      for (int i = 0, j = 0; i < us->nw && j < ds->nw; ) {
        if (us->wi[i] < ds->wi[j]) i++;
        else if (ds->wi[j] < us->wi[i]) j++;
        else { unsigned long long x = us->w[i] & ds->w[j]; if (x) { mwi[m.nw] = us->wi[i]; mw[m.nw++] = x; } i++; j++; }
      }
      m.bv = (unsigned char)(us->bv && ds->bv);
      m.os = (unsigned char)(us->os && ds->os);
      m.pr = (unsigned char)(us->pr && ds->pr);
      m.bc = (unsigned char)(us->bc && ds->bc);
      /* (a set of any builtin's Class object holds Enumerator's too) */
      m.ec = (unsigned char)((us->ec || cls_set_any_builtin_class(us)) && (ds->ec || cls_set_any_builtin_class(ds)));
      for (int i = 0; i < CLS_BK_WORDS; i++) m.bk[i] = us->bk[i] & ds->bk[i];
    }
    for (int i = 0; i < m.nw; i++) m.n += __builtin_popcountll(mw[i]);
    if (m.n == 0 && !m.bv && !m.os && !cls_bk_any(&m)) { fact[v] = CF_EMPTY; continue; }
    unsigned h = cf_set_hash(&m) & (unsigned)(hcap - 1);
    while (ht[h] >= 0 && !cf_set_eq(&pool[ht[h]], &m)) h = (h + 1) & (unsigned)(hcap - 1);
    if (ht[h] >= 0) { fact[v] = ht[h]; continue; }
    if (np == cap) { cap *= 2; pool = sp_xrealloc(pool, sizeof *pool * (size_t)cap); }
    pool[np] = m; cf_words_own(&pool[np]); ht[h] = np; fact[v] = np++;
    if (np * 2 > hcap) {
      hcap *= 2;
      ht = sp_xrealloc(ht, sizeof(int) * (size_t)hcap);
      for (int i = 0; i < hcap; i++) ht[i] = -1;
      for (int k = 2; k < np; k++) {
        unsigned g = cf_set_hash(&pool[k]) & (unsigned)(hcap - 1);
        while (ht[g] >= 0) g = (g + 1) & (unsigned)(hcap - 1);
        ht[g] = k;
      }
    }
  }
  free(ht); free(mw); free(mwi);
  *mf = fact; *mp = pool; *mn = n; *mnp = np;
}

/* the facts of the walk just solved, met with those held aside (df, dp):
   the meet becomes the facts, and what was held aside is freed */
static void cf_meet_into(Compiler *c, int *df, ClsSet *dp, int dn, int dnp) {
  int *mf, mn, mnp; ClsSet *mp;
  cf_meet(c, df, dp, dn, &mf, &mp, &mn, &mnp);
  free(df); cls_pool_free(dp, dnp); free(c->cls_fact); cls_pool_free(c->cls_pool, c->ncls_pool);
  c->cls_fact = mf; c->cls_fact_n = mn; c->cls_pool = mp; c->ncls_pool = mnp; c->cls_pool_gen++;
}
void an_cls_facts(Compiler *c) {
  const char *flow = getenv("SPINEL_CLS_FLOW");
  int dump = getenv("SPINEL_CLS_FACTS") != NULL;
  CFShared sh;
  cf_shared_init(c, &sh);
  /* SPINEL_CLS_FLOW=unified, =directed (the closed world's) or =open (the
     directed walk with TOP) takes one walk's facts, to tell them apart
     when a program's answer changes */
  if (flow && sp_streq(flow, "unified")) { cf_solve(c, 0, dump, &sh); cf_shared_free(&sh); return; }
  if (flow && sp_streq(flow, "directed")) { cf_solve(c, 1, dump, &sh); cf_shared_free(&sh); return; }
  if (flow && sp_streq(flow, "open")) { cf_solve(c, 3, dump, &sh); cf_shared_free(&sh); return; }
  /* the facts all three walks hold (#8837): the closed world's, whose
     objects are allocation kinds (precise where the runtime calls back),
     the directed walk's with an object per site (precise for a container's
     own elements), and the unified one's. Each is sound, so their meet is.
     Any other SPINEL_CLS_FLOW value compares the closed walk with the
     meet (cls-flow: lines) */
  cf_solve(c, 1, 0, &sh);
  int *df = c->cls_fact, dn = c->cls_fact_n, dnp = c->ncls_pool; ClsSet *dp = c->cls_pool;
  c->cls_fact = NULL; c->cls_pool = NULL; c->cls_fact_n = 0; c->ncls_pool = 0; c->cls_pool_gen++;
  int *cf_keep = NULL, cn_keep = 0, cnp_keep = 0; ClsSet *cp_keep = NULL;
  if (flow) {   /* (a copy of the closed walk's, for the comparison) */
    cf_keep = sp_xmalloc(sizeof(int) * ((size_t)dn + 1));
    memcpy(cf_keep, df, sizeof(int) * (size_t)dn); cn_keep = dn;
    cp_keep = sp_xmalloc(sizeof *cp_keep * (size_t)(dnp + 1));
    for (int i = 0; i < dnp; i++) { cp_keep[i] = dp[i]; cf_words_own(&cp_keep[i]); }
    cnp_keep = dnp;
  }
  cf_solve(c, 3, 0, &sh);
  cf_meet_into(c, df, dp, dn, dnp);
  df = c->cls_fact; dn = c->cls_fact_n; dnp = c->ncls_pool; dp = c->cls_pool;
  c->cls_fact = NULL; c->cls_pool = NULL; c->cls_fact_n = 0; c->ncls_pool = 0; c->cls_pool_gen++;
  cf_solve(c, 0, 0, &sh);
  cf_meet_into(c, df, dp, dn, dnp);
  cf_shared_free(&sh);
#ifdef SP_EMIT_TRACE
  emit_trace_sets(c, "meet");
#endif
  if (flow) {
    cf_flow_compare(c, cf_keep, cp_keep, cn_keep);
    free(cf_keep); cls_pool_free(cp_keep, cnp_keep);
  }
  if (dump) cf_dump_facts(c);
}


/* See compiler.h. */
const ClsSet *cls_fact_node(Compiler *c, int node) {
  if (!c->cls_fact || node < 0 || node >= c->cls_fact_n) return NULL;
  int p = c->cls_fact[node];
  if (p == CF_ALL || p < 0 || p >= c->ncls_pool) return NULL;
  return &c->cls_pool[p];
}

/* See compiler.h. */
int cls_fact_may_be_enum_class(Compiler *c, int node) {
  const ClsSet *s = cls_fact_node(c, node);
  return !s || s->all || s->ec || cls_set_any_builtin_class(s);
}
/* See compiler.h. */
int cls_fact_may_be_builtin_class(Compiler *c, int node) {
  const ClsSet *s = cls_fact_node(c, node);
  if (!s || s->all || s->ec || s->bc) return 1;
  /* (the Class object of one the program reopens is a member) */
  for (int k = cls_set_next(s, c->cls_fact_ncls - 1); k >= 0 && k - c->cls_fact_ncls < c->nclasses; k = cls_set_next(s, k))
    if (is_builtin_class_name(c->classes[k - c->cls_fact_ncls].name)) return 1;
  return 0;
}
/* See compiler.h. */
int cls_fact_may_hold_builtin(Compiler *c, int node, int core) {
  const ClsSet *s = cls_fact_node(c, node);
  if (!s || core == CORE_NILCLASS) return 1;
  /* a node no value reaches (code nothing runs, or a flow the pass lacks)
     rules nothing out, as cls_fact_excludes does */
  if (s->n == 0 && !s->bv && !s->os && !cls_bk_any(s)) return 1;
  /* a builtin class the core table lacks may be anything below Object */
  if (cls_bk_has(s, CLS_BK_OTHER) || s->os) return 1;
  /* a member that is a builtin class the program reopens stands for that class and its builtin subclasses
     (an exception or IO it makes or rescues), and is below any class that class is below */
  for (int k = cls_set_next(s, -1); k >= 0 && k < c->cls_fact_ncls; k = cls_set_next(s, k)) {
    int rk = c->classes[k].core_slot;
    if (rk >= 0 && (core < 0 || core >= CORE_N || builtin_core_is_a(core, rk) || builtin_core_is_a(rk, core))) return 1;
    /* an instance of a Range subclass is a Range */
    if (rk < 0 && core == CORE_RANGE && comp_ary_is_range(c, k)) return 1;
  }
  if (core < 0 || core >= CORE_N) return 0;
  const unsigned long long *sub = cls_bk_subtree(c, core);
  /* a Class object, of a class of the program's or a module's, is a Class's or a Module's */
  if (cls_set_next(s, c->cls_fact_ncls - 1) >= 0 && ((sub[CORE_CLASS >> 6] >> (CORE_CLASS & 63) & 1) || (sub[CORE_MODULE >> 6] >> (CORE_MODULE & 63) & 1))) return 1;
  for (int i = 0; i < CLS_BK_WORDS; i++)
    if (s->bk[i] & sub[i]) return 1;
  return 0;
}

/* See compiler.h. */
int cls_fact_may_hold_any_builtin(Compiler *c, int node) {
  const ClsSet *s = cls_fact_node(c, node);
  if (!s || s->all || s->bv || s->os || s->bc || cls_bk_any(s)) return 1;
  return cls_fact_may_hold_builtin(c, node, -1);
}

struct CfjSlot;

/* Per-Compiler class-fact caches owned by Compiler.an_cls and freed in
   analyze_cls_caches_free(c). Consolidates all file-static caches in
   analyze_cls.c so multiple compiles neither leak heap memory nor need
   pointer-identity ABA guards. */
typedef struct AnClsCaches {
  struct { signed char *v; int n; } cfb;
  struct { unsigned long long *req; int n, nw; } cfu;
  struct { int *seen, cap, stamp; } mx;
  struct { unsigned long gen; int n, nh, *head, *next; ElabEntry *e; } ent;
  struct { unsigned ver; unsigned long edits; signed char r; } rf;
  struct {
    int nscopes, nclasses;
    unsigned long hgen, mgen;
    unsigned shape, tgen;
    signed char *ok;
  } m;
  struct {
    unsigned ver;
    unsigned long edits;
    int valid, ndeny, opw_unfollowed;
    struct CfjSlot *sl;
    int nsl, held;
    unsigned char *deny, *seen;
    unsigned char *elem;   /* a join of the classes an object Array's stores put in (cls_fact_join_elems) */
  } us;
} AnClsCaches;

static AnClsCaches *an_cls_caches(Compiler *c) {
  if (!c->an_cls) {
    AnClsCaches *p = sp_xcalloc(1, sizeof *p);
    p->cfb.n = -1;
    p->cfu.n = -1;
    p->ent.nh = -1;
    p->rf.r = -1;
    p->m.nscopes = -1; p->m.nclasses = -1;
    c->an_cls = p;
  }
  return c->an_cls;
}

/* See compiler.h. The answer is the class's alone: kept per class (a
   consumer asks it of every class for each poly receiver) */
static int cls_fact_bounded_raw(Compiler *c, int k);
int cls_fact_bounded(Compiler *c, int k) {
  if (k < 0 || k >= c->nclasses) return 0;
  AnClsCaches *ac = an_cls_caches(c);
  if (ac->cfb.n != c->nclasses) {
    free(ac->cfb.v); ac->cfb.v = sp_xmalloc((size_t)c->nclasses + 1);
    memset(ac->cfb.v, -1, (size_t)c->nclasses + 1);
    ac->cfb.n = c->nclasses;
  }
  if (ac->cfb.v[k] < 0) ac->cfb.v[k] = (signed char)cls_fact_bounded_raw(c, k);
  return ac->cfb.v[k];
}
static int cls_fact_bounded_raw(Compiler *c, int k) {
  ClassInfo *ci = &c->classes[k];
  if (ci->is_native_class || !ci->name) return 0;
  /* a reopened builtin's instances are the runtime's values, an IO's and
     an exception's too */
  if (is_builtin_reopen_name(ci->name) || io_family_class(c, k) || class_has_exc_name(c, k)) return 0;
  if (comp_class_is_module(c, ci)) return 0;
  /* a class with no definition of its own: a Struct's, a singleton's, else
     the runtime's */
  if (ci->def_node < 0 && !ci->is_struct && !ci->is_data && !ci->is_singleton_of) return 0;
  return 1;
}

/* See compiler.h. */
/* (a class whose objects are not plain ones: a Struct or Data, one embedding
   a builtin value or a native struct, a value type, a reopened builtin. Not
   comp_plain_class, which also turns away a class whose objects answer a
   builtin's methods -- a core mixin's, an exception's, a builtin
   superclass's: a join keeps those, and cfj_name_breaks denies the names
   they answer) */
static int cfj_plain_chain(const Compiler *c, int k) {
  for (int h = 0; k >= 0 && h < c->nclasses; k = c->classes[k].parent, h++) {
    const ClassInfo *ci = &c->classes[k];
    if (ci->is_struct || ci->is_data || ci->is_anon_struct || ci->is_native_class ||
        ci->is_builtin_const || ci->is_value_type || ci->ary_root || ci->ary_hash ||
        ci->ary_str || ci->ary_time || ci->ary_range || ci->c_struct || ci->nsub_root ||
        ci->cext_layout || (ci->name && is_builtin_reopen_name(ci->name)))
      return 0;
  }
  return 1;
}
/* (the parent walk, not is_descendant: that one answers no for a class no
   reached code names, a mark compute_reachable moves as the types settle,
   and a join asked meanwhile must not move with it) */
static int cfj_below(const Compiler *c, int k, int anc) {
  for (int h = 0; k >= 0 && h < c->nclasses; k = c->classes[k].parent, h++)
    if (k == anc) return 1;
  return 0;
}
/* does class side j have an entry of name (a def, an attr form, an alias)? */
static int cfj_has(Compiler *c, int j, const char *name) {
  if (elab_defines(c, j, name)) return 1;
  int n = 0;
  const ElabSurface *sf = elab_class_surface(c, j, 0, &n);
  for (int i = 0; i < n; i++)
    if (sf[i].name && sp_streq(sf[i].name, name) && !sf[i].undef) return 1;
  return 0;
}
/* is class dc one of the join's chain (a reopened Object's aside) whose
   own entry of name the load record holds? */
static int cfj_chain_own(Compiler *c, int join, int dc, const char *name) {
  return dc >= 0 && dc < c->nclasses && cfj_below(c, join, dc) &&
         !(c->classes[dc].name && is_object_base_name(c->classes[dc].name)) && cfj_has(c, dc, name);
}
/* does the join's chain (its user classes, a reopened Object's aside)
   answer name: is the method or the attribute call_target finds for it on
   the join (a writer `x=` asked as x's) the entry of one of those classes,
   as the load record holds it? *attr (when asked): 1 an attr reader
   answers, 2 a writer, 0 a method or none. (Deny-first: an answer the
   record does not confirm -- a module's method, one the compiler made, a
   define_method's, an accessor an undef hides -- is no entry of the
   chain's, and is taken as an attribute's for the arity check.) */
static int cfj_chain_find(Compiler *c, int join, const char *name, int *attr) {
  const char *base = NULL;
  int wr = (base = setter_base(name)) != NULL;
  MethodLookup ml = { .def_class = -1 };
  int mi = call_target(c, -1, join, wr ? base : name, wr ? CT_WRITER : 0, &ml);
  int at = mi < 0 && ml.kind == ML_ATTR;
  int own = (mi >= 0 && cfj_chain_own(c, join, c->scopes[mi].class_id, name)) ||
            ((mi >= 0 || at) && cfj_chain_own(c, join, ml.def_class, name));
  if (attr) *attr = (own ? at : mi >= 0 || at) ? (wr ? 2 : 1) : 0;
  return own;
}
static int cfj_chain_has(Compiler *c, int join, const char *name) { return cfj_chain_find(c, join, name, NULL); }
/* does module or class k of the program, or a module mixed into it, have
   name: a module of the program by its own entries (with own, k's too), a
   builtin module by its table (one the program reopens keeps the builtin's
   methods), a mixin elab_mixin_module does not resolve taken to have every
   name? Without own only the builtin modules count: the join's call runs
   such a module's own method, which no override below the join reaches. */
/* (each module once per ask: modules that include each other's includes
   reach one module by many paths, and a walk per path grew with their
   number multiplied) */
static int cfj_mixins_walk(Compiler *c, int k, const char *name, int own) {
  AnClsCaches *ac = an_cls_caches(c);
  if (own && cfj_has(c, k, name)) return 1;
  int n = 0;
  const LrMixin *mx = elab_class_mixins(c, k, &n);
  for (int i = 0; i < n; i++) {
    int mod = elab_mixin_module(c, &mx[i]);
    if (mod >= 0 && mod < c->nclasses) {
      if (ac->mx.seen[mod] == ac->mx.stamp) continue;
      ac->mx.seen[mod] = ac->mx.stamp;
      const ClassInfo *mc = &c->classes[mod];
      if (mc->is_builtin_const && mc->name && builtin_owns_instance_method(mc->name, name)) return 1;
      if (cfj_mixins_walk(c, mod, name, own)) return 1;
    }
    /* (a builtin module the program does not reopen, by its id) */
    else if (mod < -1) {
      if (builtin_id_has_instance_method(mod, name)) return 1;
    }
    else return 1;
  }
  return 0;
}
static int cfj_mixins_have(Compiler *c, int k, const char *name, int own) {
  if (k < 0 || k >= c->nclasses) return 0;
  AnClsCaches *ac = an_cls_caches(c);
  if (ac->mx.cap < c->nclasses) {
    ac->mx.seen = sp_xrealloc(ac->mx.seen, sizeof *ac->mx.seen * (size_t)c->nclasses);
    for (int i = ac->mx.cap; i < c->nclasses; i++) ac->mx.seen[i] = 0;
    ac->mx.cap = c->nclasses;
  }
  if (++ac->mx.stamp <= 0) {
    for (int i = 0; i < ac->mx.cap; i++) ac->mx.seen[i] = 0;
    ac->mx.stamp = 1;
  }
  ac->mx.seen[k] = ac->mx.stamp;
  return cfj_mixins_walk(c, k, name, own);
}
/* ... a builtin one, for any class on the join's chain */
static int cfj_chain_mixin_owns(Compiler *c, int join, const char *name) {
  for (int j = join, h = 0; j >= 0 && h < c->nclasses; j = c->classes[j].parent, h++) {
    const char *cn = c->classes[j].name;
    if (cn && is_object_base_name(cn)) continue;
    if (cfj_mixins_have(c, j, name, 0)) return 1;
  }
  return 0;
}
/* does the program give every object name: a method or an attribute of
   Object, Kernel or BasicObject, or of a module mixed into one of them
   (cplan_object_side_answers)? The join's call reaches that method, and no
   override below the join. (A define_method or an alias_method on them is
   a reflection, which denies every join first: cfj_program_reflects.) */
static int cfj_object_side_has(Compiler *c, const char *name) {
  return cplan_object_side_answers(c, -1, name, 0, 1);
}
/* a name an object of class k defines that a held join may not send to it:
   a protocol the runtime calls with no call of the program's (to_str,
   coerce, ==, to_s, a case/in pattern's deconstruct, wherever the join's
   chain has it too), and one the join
   answers only from Object, Kernel or BasicObject (the program's own
   methods there included), or from a builtin class it sits on, the
   missing-method pair among them. Not initialize: new runs it on the class it builds, and no
   held object is sent it (a send or an instance_eval that could is a
   reflection, which denies the join itself: cfj_program_reflects) */
static int cfj_name_breaks(Compiler *c, int join, const char *name) {
  if (!name || is_initialize_name(name)) return 0;
  if (method_name_implicitly_invoked(name) || is_pattern_protocol_name(name)) return 1;
  if (cfj_chain_has(c, join, name)) return 0;
  /* (the program's own Object or Kernel method, and a builtin class's under
     Object that the join's chain sits on: an Exception's backtrace or
     detailed_message, a Numeric's) */
  if (cfj_object_side_has(c, name) || builtin_id_below_object_answers(class_builtin_parent(c, join), name)) return 1;
  /* (and a builtin one: Object's, Kernel's or BasicObject's, of any visibility) */
  return cfj_chain_mixin_owns(c, join, name) ||
         builtin_id_has_instance_method(builtin_class_id(core_class_name(CORE_OBJECT)), name) || is_method_missing_name(name);
}
/* does the join's chain answer name, at the nearest class that has it, by
   an attr form: 1 a reader, 2 a writer, 0 a def or nothing */
static int cfj_chain_attr(Compiler *c, int join, const char *name) {
  int a = 0;
  return cfj_chain_find(c, join, name, &a) ? a : 0;
}
/* a def of k overriding an attr form of the join's chain with parameters
   the attr's call does not take: the join's call is checked against the
   attr form's arity (none for a reader, one for a writer) */
static int cfj_attr_arity_breaks(Compiler *c, int join, const Scope *s) {
  int a = cfj_chain_attr(c, join, s->name);
  if (!a) return 0;
  int plain = s->rest_idx < 0 && s->kwrest_idx < 0 && s->nrequired == s->nparams;
  return !(plain && s->nparams == (a == 1 ? 0 : 1));
}
/* the load record's defs and define_methods, those under a run-time
   condition too (elab_entries), read again when its histories move */
/* (indexed by class: head[k] the first entry of class k, next[i] the one
   after entry i, in the record's order) */
static const ElabEntry *cfj_defs(Compiler *c, int *n) {
  AnClsCaches *ac = an_cls_caches(c);
  unsigned long gen = elab_hist_gen(c);
  if (ac->ent.gen != gen || !gen || ac->ent.nh != c->nclasses) {
    free(ac->ent.e); free(ac->ent.head); free(ac->ent.next);
    ac->ent.e = elab_entries(c, 1u << LR_DEF | 1u << LR_DEFINE_METHOD | ELAB_ENTRY_MAY, &ac->ent.n);
    ac->ent.gen = gen; ac->ent.nh = c->nclasses;
    ac->ent.head = sp_xmalloc(sizeof *ac->ent.head * (size_t)(c->nclasses + 1));
    ac->ent.next = sp_xmalloc(sizeof *ac->ent.next * (size_t)(ac->ent.n + 1));
    for (int k = 0; k <= c->nclasses; k++) ac->ent.head[k] = -1;
    for (int i = ac->ent.n - 1; i >= 0; i--) {
      int k = ac->ent.e[i].cls;
      ac->ent.next[i] = -1;
      if (k >= 0 && k < c->nclasses) { ac->ent.next[i] = ac->ent.head[k]; ac->ent.head[k] = i; }
    }
  }
  *n = ac->ent.n;
  return ac->ent.e;
}
/* does class k (below join) keep its objects from being held as join? Its
   defs are the load record's (cfj_defs), each with the method scope the
   scope walk made of it for the arity check */
static int cfj_class_breaks(Compiler *c, int k, int join) {
  int n = 0;
  elab_class_mixins(c, k, &n);
  if (n > 0) return 1;
  const ElabSurface *sf = elab_class_surface(c, k, 0, &n);
  for (int i = 0; i < n; i++)
    if (sf[i].undef || cfj_name_breaks(c, join, sf[i].name)) return 1;
  const ElabEntry *ent = cfj_defs(c, &n);
  AnClsCaches *ac = an_cls_caches(c);
  for (int i = ac->ent.head[k]; i >= 0; i = ac->ent.next[i]) {
    const ElabEntry *e = &ent[i];
    if (e->cls != k || e->sg || !e->name) continue;
    /* (a def with no method scope to read its parameters from overrides an
       attr form of the chain with parameters unknown: denied) */
    const Scope *s = e->scope > 0 && e->scope < c->nscopes ? &c->scopes[e->scope] : NULL;
    if (cfj_name_breaks(c, join, e->name) || (s ? cfj_attr_arity_breaks(c, join, s) : cfj_chain_attr(c, join, e->name) != 0))
      return 1;
  }
  return 0;
}
/* does the program reach objects in a way no call on the join shows: by a
   reflection, a send of a computed name, a definition of an unread name?
   (kept while the node table's names and nodes stay as they are, as
   an_ivar_reflection_spelled keeps its answer) */
/* Does name n reach an object a join may hold? respond_to? reaches none: it
   asks the object's class, and the classes below a live join answer alike
   (each has the join's methods and no hook of its own, cfj_class_breaks) */
static int cfj_reach_name(const char *n) {
  return is_object_reach_reflection(n) && !sp_streq(n, "respond_to?");
}
/* Does call v reach an object a join may hold? A method lookup on a
   constant naming a class or module hands on that module, no instance
   (a constant that may hold a value, reassigned or an alias, still
   counts: an_const_read_is_value; so does a builtin class's name, which
   that helper answers without asking whether it was reassigned) */
static int cfj_call_reaches(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  const char *n = nt_str(nt, v, "name");
  if (!cfj_reach_name(n)) return 0;
  if (sp_streq(n, "method") || sp_streq(n, "public_method") || sp_streq(n, "singleton_method")) {
    int r = nt_ref(nt, v, "receiver");
    const char *ck = r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) ? const_key_at(c, r) : NULL;
    if (ck && !is_builtin_class_name(ck) && const_node_class_index(c, r) >= 0 && !an_const_read_is_value(c, r)) return 0;
  }
  return 1;
}
static int cfj_program_reflects(Compiler *c) {
  const NodeTable *nt = c->nt;
  AnClsCaches *ac = an_cls_caches(c);
  if (ac->rf.r >= 0 && ac->rf.ver == nt->version && ac->rf.edits == nt->edits)
    return ac->rf.r;
  int r = c->names_by_value || elab_defines_unreadable(c, NULL) ||
          elab_names_method(c, METHOD_MISSING_NAME);
  static const NodeKind kinds[3] = { NK_CallNode, NK_SymbolNode, NK_StringNode };
  static const char *const fields[3] = { "name", "value", "content" };
  for (int pass = 0; pass < 3 && !r; pass++) {
    int n = 0;
    const int *v = nt_nodes_of_kind(nt, kinds[pass], &n);
    for (int i = 0; i < n && !r; i++)
      r = pass == 0 ? cfj_call_reaches(c, v[i]) : cfj_reach_name(nt_str(nt, v[i], fields[pass]));
  }
  ac->rf.ver = nt->version; ac->rf.edits = nt->edits; ac->rf.r = (signed char)r;
  return r;
}
/* (the answer so far per join class: ty_unify asks at every join of two
   classes, each answer walks the classes below and their methods. Kept
   while the classes, the methods, the load record's entries and mixins and
   the method tables stay as they are: a method added later may break a
   join) */
static void cfj_memo_check(Compiler *c) {
  AnClsCaches *ac = an_cls_caches(c);
  unsigned long hgen = elab_hist_gen(c), mgen = elab_mixin_gen(c);
  unsigned shape = comp_class_shape_gen(), tgen = comp_table_gen;
  if (ac->m.nscopes == c->nscopes && ac->m.nclasses == c->nclasses && ac->m.hgen == hgen &&
      ac->m.mgen == mgen && ac->m.shape == shape && ac->m.tgen == tgen)
    return;
  free(ac->m.ok);
  memset(&ac->m, 0, sizeof ac->m);
  ac->m.nscopes = c->nscopes; ac->m.nclasses = c->nclasses;
  ac->m.hgen = hgen; ac->m.mgen = mgen; ac->m.shape = shape; ac->m.tgen = tgen;
  ac->m.ok = sp_xmalloc((size_t)c->nclasses + 1);
  memset(ac->m.ok, -1, (size_t)c->nclasses + 1);
}
/* may an object of any class below class j be held as j? The answer is j's
   alone, whichever two classes meet there: every class below it is plain
   and keeps nothing a call on j would miss (cfj_class_breaks). So a join is
   the same however the classes are unified, two siblings or a sibling and
   the join itself. */
static int cfj_join_ok(Compiler *c, int j) {
  if (j < 0 || j >= c->nclasses || cfj_program_reflects(c)) return 0;
  cfj_memo_check(c);
  AnClsCaches *ac = an_cls_caches(c);
  if (ac->m.ok[j] >= 0) return ac->m.ok[j];
  int ok = cfj_plain_chain(c, j);
  for (int k = 0; ok && k < c->nclasses; k++)
    if (k != j && cfj_below(c, k, j) && (!cfj_plain_chain(c, k) || cfj_class_breaks(c, k, j))) ok = 0;
  ac->m.ok[j] = (signed char)ok;
  return ok;
}
/* the nearest class at or above both a and b, or -1 */
static int cfj_lca(const Compiler *c, int a, int b) {
  for (int k = a, h = 0; k >= 0 && h < c->nclasses; k = c->classes[k].parent, h++)
    if (cfj_below(c, b, k)) return k;
  return -1;
}

/* The uses of a joined value. A node whose class fact holds objects of two
   or more classes of one family is typed as their join, and every place
   its value goes is then compiled against the join: a call by the method
   the join's chain finds, an op-write by the operator the slot's own class
   finds, a missing method's error by the class held. Only the places below
   are known to send the value on by the class it is at run time; any other
   use of such a node, in the whole program, keeps the family boxed (the
   join is denied, and stays denied for the run):
   - a read of a local or an @ivar, a call's answer, a local's or an
     @ivar's write, a parameter, a branch of an if, unless, case, `and`,
     `or`, a begin or parentheses: as a node, each is itself such a use;
   - a statement whose value is dropped, the last of a method (its answer:
     each call of it is a node of its own), an if's or a loop's condition;
   - the value written to a local or an @ivar (its reads are nodes of
     their own), returned or yielded, a `super` call's answer;
   - a block's value, where the block's call is the program's method on
     every class of the receiver (its yield is a node of its own) or a
     builtin iterator that drops it (each, times and the like);
   - the receiver of a call that every class of the fact answers by the
     program's own public method or attribute, or of Object's `nil?`,
     `equal?`, `!`, `frozen?`, `is_a?`, `kind_of?`, `instance_of?` or
     `class`, which read the class at run time, where no class of the
     program defines it;
   - a positional argument of a call to the program's own method: one that
     every class of the receiver's fact answers so, one on self that every
     class at or below the enclosing class answers so (or its class method),
     a class method of one of its classes, `new` on one with an initialize
     of its own, a receiverless call elsewhere whose name only the program
     defines, or Object's `equal?`, `==`, `!=` where no class of the program
     has one;
   - an element of an Array literal, a value of a Hash literal, the value
     `<<`, `push`, `append`, `unshift` or `[]=` stores into a value that is
     only an Array or a Hash: the container boxes it with its class, and
     each read of it back out is a node of its own.
   Every other place denies: a case subject or a when, an op-write or a
   `||=` of any kind, interpolation, a builtin's argument, a block's value,
   a class variable or a global, a splat, a node of another kind. */
/* the join of every class of fact s, or -1: two or more classes, all of the
   program's, none a Class object, no builtin value beside them */
static int cfj_set_join(Compiler *c, const ClsSet *s) {
  if (s->all || s->bv || s->os || s->pr || s->bc || s->ec || cls_bk_any(s) || s->n < 2) return -1;
  int j = -1;
  for (int k = cls_set_next(s, -1); k >= 0; k = cls_set_next(s, k)) {
    if (k >= c->nclasses) return -1;
    j = j < 0 ? k : cfj_lca(c, j, k);
    if (j < 0) return -1;
  }
  return cfj_join_ok(c, j) ? j : -1;
}
/* is k a class of the program's own whose method may answer a held object
   (not Object, Kernel or a builtin reopened, not a module)? */
static int cfj_own_class(Compiler *c, int k) {
  return k >= 0 && k < c->nclasses && cls_fact_bounded(c, k) && cfj_plain_chain(c, k);
}
/* is call_target's answer t, ml a def or an attribute of a class of the
   program's own, one the class tables hold (not a version a run decides
   between, not Object's or a builtin's)? */
static int cfj_own_method(Compiler *c, int t, const MethodLookup *ml) {
  return ((t >= 0 && (ml->kind == ML_METHOD || ml->kind == ML_TABLE)) || ml->kind == ML_ATTR) && cfj_own_class(c, ml->def_class);
}
/* does class k answer `name`, called at node call, by a public method or
   attribute of the program's own? */
static int cfj_class_answers(Compiler *c, int call, int k, const char *name) {
  MethodLookup ml = { .def_class = -1 };
  int at = -1;
  if (k < 0 || k >= c->nclasses || cplan_method_vis(c, call, k, name, 0, &at) != SP_VIS_PUBLIC) return 0;
  /* (a writer `v=` is asked as v's, as the plan finds an attr_writer's) */
  const char *base = NULL;
  int wr = (base = setter_base(name)) != NULL;
  return cfj_own_method(c, call_target(c, call, k, wr ? base : name, wr ? CT_WRITER : 0, &ml), &ml);
}
/* is fact s a set of the program's classes alone (no Class object, no builtin)? */
static int cfj_fact_plain(const Compiler *c, const ClsSet *s) {
  if (!s || s->all || s->bv || s->os || s->pr || s->bc || s->ec || cls_bk_any(s) || s->n < 1) return 0;
  for (int k = cls_set_next(s, -1); k >= 0; k = cls_set_next(s, k))
    if (k >= c->nclasses) return 0;
  return 1;
}
/* ...does every class of fact s? For a node typed as join j whose fact is
   not such a set (the facts cannot follow an Array's elements), every class
   at or below j that can have an object: one no code builds (j itself, when
   only its subclasses are made) is no receiver, and the call's dispatch
   leaves its arm out too. A fact that has a builtin beside the classes
   (an element read out of an Array) still bounds the classes: the node is
   typed as j, so of the fact only its classes at or below j can be held
   (one with no class of the program, only builtins or Class objects, rules
   nothing out, as cls_fact_may_hold_builtin reads an empty one) */
static int cfj_fact_answers(Compiler *c, int call, const ClsSet *s, const char *name, int j) {
  if (elab_method_vis_varies(c, name)) return 0;
  if (!cfj_fact_plain(c, s) && j >= 0) {
    /* (asked with no call: the call's own receiver fact would leave a class
       out. Before the census every class counts) */
    int census = comp_instantiated_gen != 0;
    int bounded = s && !s->all && cls_set_next(s, -1) >= 0 && cls_set_next(s, -1) < c->nclasses;
    for (int k = bounded ? cls_set_next(s, -1) : 0; k >= 0 && k < c->nclasses; k = bounded ? cls_set_next(s, k) : k + 1)
      if (cfj_below(c, k, j) && (!census || an_class_live(c, k)) && !cfj_class_answers(c, -1, k, name)) return 0;
    return 1;
  }
  if (!cfj_fact_plain(c, s)) return 0;
  for (int k = cls_set_next(s, -1); k >= 0; k = cls_set_next(s, k))
    if (!cfj_class_answers(c, call, k, name)) return 0;
  return 1;
}
/* does class j sit on Object (not on BasicObject alone)? */
static int cfj_on_object(Compiler *c, int j) {
  return j >= 0 && j < c->nclasses && !class_is_blank_slate(c, j);
}
/* may a value of fact s (join j) be the receiver of call? */
static int cfj_recv_ok(Compiler *c, int call, const ClsSet *s, int j) {
  const char *m = nt_str(c->nt, call, "name");
  if (!m) return 0;
  /* (a call the join's class does not answer runs as its subclasses'
     dispatch, which the call plan builds only for a family on Object:
     under BasicObject alone the call would raise. Asked where the call is:
     a remove_method ahead of it leaves the class without one) */
  if (cfj_fact_answers(c, call, s, m, j)) return cfj_on_object(c, j) || cfj_class_answers(c, call, j, m);
  /* (Object's nil and class questions, which read the object or the class
     it is at run time, where no class of the program has one and the join
     sits on Object: BasicObject answers none of them. Not the identity
     questions, frozen?, equal? and object_id: on a value typed as an
     object that is nil they answer for no object) */
  if (is_kind_query(m) || is_class_query(m) || is_nil_query(m))
    return cfj_on_object(c, j) && !elab_names_method(c, m) && !cfj_object_side_has(c, m);
  return 0;
}
/* is node r's value only an Array (an Array or a Hash, with hash), of the
   builtins and of no class of the program's? */
static int cfj_fact_container(Compiler *c, int r, int hash) {
  const ClsSet *s = r >= 0 ? cls_fact_node(c, r) : NULL;
  if (!s || s->all || !s->bv || s->os || s->pr || s->bc || s->ec || s->n > 0) return 0;
  for (int k = 0; k <= CLS_BK_OTHER; k++)
    if (cls_bk_has(s, k) && k != CORE_ARRAY && !(hash && k == CORE_HASH)) return 0;
  return 1;
}
/* does class k (or a class above it) answer class method `name` by a
   public def of the program's own? */
static int cfj_cmethod_answers(Compiler *c, int k, const char *name) {
  MethodLookup ml = { .def_class = -1 };
  if (!cfj_own_class(c, k) || elab_method_vis_varies(c, name)) return 0;
  int mi = call_target(c, -1, k, name, CT_CMETHOD, &ml);
  if (mi < 0 || !cfj_own_class(c, c->scopes[mi].class_id)) return 0;
  int at = -1;
  return comp_cmethod_vis_declared(c, k, name, &at) == SP_VIS_PUBLIC;
}
/* may value v be a positional argument of call? */
static int cfj_arg_ok(Compiler *c, int call, int v) {
  const NodeTable *nt = c->nt;
  const char *m = nt_str(nt, call, "name");
  int r = nt_ref(nt, call, "receiver");
  if (!m) return 0;
  /* (stored into an Array or a Hash, boxed with the class it is: its reads
     back out are nodes of their own) */
  if (is_push_unshift(m))
    return cfj_fact_container(c, r, 0);
  if (is_index_assign(m)) {
    int n = 0;
    const int *av = call_args(nt, call, &n);
    return n >= 2 && av[n - 1] == v && cfj_fact_container(c, r, 1);
  }
  /* (Object's identity and equality, where no class of the program has one) */
  if (is_identity_query(m))
    return !elab_names_method(c, m) && !cfj_object_side_has(c, m);
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) {
    if (nt_is_const_ref_kind(nt_kind(nt, r))) {
      int k = const_node_class_index(c, r);
      /* (`Holder.new(x)`: the program's initialize takes it) */
      if (is_new_name(m)) {
        MethodLookup ml = { .def_class = -1 };
        return cfj_own_class(c, k) && cfj_own_method(c, call_target(c, -1, k, "initialize", 0, &ml), &ml);
      }
      return cfj_cmethod_answers(c, k, m);   /* (`Holder.wrap(x)`) */
    }
    return cfj_fact_answers(c, call, cls_fact_node(c, r), m, -1);
  }
  /* (a call on self: the method the enclosing class finds, on every class
     at or below it for an instance method; a class method's for one) */
  Scope *sc = comp_scope_of(c, call);
  if (sc && sc->class_id >= 0 && sc->class_id < c->nclasses && cfj_own_class(c, sc->class_id))
    return sc->is_cmethod ? cfj_cmethod_answers(c, sc->class_id, m) : cfj_fact_answers(c, call, NULL, m, sc->class_id);
  /* (else a name no builtin and no Object or Kernel method of the program's answers) */
  return elab_names_method(c, m) && !builtin_method_known_any(m) && !cfj_object_side_has(c, m);
}
/* may a block's value be a joined one: is the block call's method
   takes its value at a yield (a node of its own) -- the program's, on every
   class of the receiver -- or of a builtin iterator that drops it? */
static int cfj_block_ok(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *m = nt_str(nt, call, "name");
  int r = nt_ref(nt, call, "receiver");
  if (!m) return 0;
  const ClsSet *rs = r >= 0 ? cls_fact_node(c, r) : NULL;
  /* (a builtin's loop, which drops it: a receiver no class of the program's is) */
  if (is_block_loop_method(m) && rs && !rs->all && rs->n == 0 && (rs->bv || cls_bk_any(rs))) return 1;
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return cfj_fact_answers(c, call, rs, m, -1);
  return 0;
}
static int cfj_is_jump(const NodeTable *nt, int jump, void *ud) {
  (void)nt;
  return jump == *(const int *)ud;
}
/* does `return` ret leave its method, its value the method's answer (each
   call of it a node of its own)? Not one a lambda or a define_method's
   block binds (the jump fact), nor one written outside a def */
static int cfj_return_answers(Compiler *c, int ret) {
  Scope *sc = comp_scope_of(c, ret);
  int d = sc ? sc->def_node : -1;
  return d >= 0 && nt_kind(c->nt, d) == NK_DefNode && vp_each_jump(c->nt, d, elab_return_jumps(c), cfj_is_jump, &ret);
}
/* is the value of node v used only where a join is known to hold? (the
   node's own kind first, then where vp_climb says its value ends) */
static int cfj_node_ok(Compiler *c, const int *par, int v, int j, const VpUp *up) {
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, v)) {
  case NK_SelfNode: case NK_RequiredParameterNode: case NK_OptionalParameterNode:
    return 1;   /* (self is its method's class, as before; a parameter's reads are nodes of their own) */
  case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode: case NK_CallNode:
  case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode: case NK_IfNode: case NK_UnlessNode:
  case NK_CaseNode: case NK_AndNode: case NK_OrNode: case NK_ParenthesesNode: case NK_BeginNode:
  case NK_StatementsNode: case NK_ElseNode: case NK_SuperNode: case NK_ForwardingSuperNode: case NK_BlockNode:
    break;
  default:
    return 0;
  }
  if (up->kind == VPU_DROPPED || up->kind == VPU_ROOT) return 1;
  if (up->kind != VPU_ENDED) return 0;
  /* (a method's answer: each call of it is a node of its own; a loop's body,
     an effect clause: dropped) */
  if (vp_up_def(nt, up) >= 0 || vp_up_loop(nt, up) >= 0 || vp_up_effect_clause(nt, up)) return 1;
  int bc = vp_up_block_call(nt, par, up);
  if (bc >= 0) return cfj_block_ok(c, bc);
  int p = up->parent, n = up->node;
  switch (nt_kind(nt, p)) {
  case NK_ProgramNode:
    return 1;
  case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode:
    return 1;   /* (its reads are nodes of their own) */
  case NK_IfNode: case NK_UnlessNode: case NK_WhileNode: case NK_UntilNode:
    return nt_ref(nt, p, "predicate") == n;
  case NK_ArgumentsNode: {
    int q = par[p];
    NodeKind qk = q >= 0 ? nt_kind(nt, q) : NK_ProgramNode;
    /* (a method's answer, as its tail; a `return` a lambda binds reaches a
       caller whose facts do not hold it: denies) */
    if (qk == NK_ReturnNode) return cfj_return_answers(c, q);
    if (qk == NK_YieldNode) return 1;
    return qk == NK_CallNode && cfj_arg_ok(c, q, n);
  }
  case NK_CallNode:
    if (nt_ref(nt, p, "block") == n) return cfj_block_ok(c, p);
    return nt_ref(nt, p, "receiver") == n && cfj_recv_ok(c, p, cls_fact_node(c, n), j);
  case NK_ArrayNode: {
    /* (an element: as for `<<`; not a multiple write's values, which go to
       its targets, no node of the walk) */
    int g = par[p];
    return !(g >= 0 && nt_kind(nt, g) == NK_MultiWriteNode);
  }
  case NK_AssocNode: {
    int h = par[p];
    return nt_ref(nt, p, "value") == n && h >= 0 && nt_kind(nt, h) == NK_HashNode;
  }
  default:
    return 0;
  }
}
/* the deny and seen marks, one per class, for this compile (a deny stays) */
static void cfj_marks(Compiler *c) {
  AnClsCaches *ac = an_cls_caches(c);
  if (ac->us.ndeny < c->nclasses) {
    ac->us.deny = sp_xrealloc(ac->us.deny, (size_t)c->nclasses + 1);
    ac->us.seen = sp_xrealloc(ac->us.seen, (size_t)c->nclasses + 1);
    memset(ac->us.deny + ac->us.ndeny, 0, (size_t)(c->nclasses - ac->us.ndeny) + 1);
    memset(ac->us.seen + ac->us.ndeny, 0, (size_t)(c->nclasses - ac->us.ndeny) + 1);
    ac->us.elem = sp_xrealloc(ac->us.elem, (size_t)c->nclasses + 1);
    memset(ac->us.elem + ac->us.ndeny, 0, (size_t)(c->nclasses - ac->us.ndeny) + 1);
    ac->us.ndeny = c->nclasses;
  }
}
/* is a join at class j live: one a node's fact holds, or an object Array's stores make, and none denied? */
static int cfj_live(const AnClsCaches *ac, int j) {
  return (ac->us.seen[j] || ac->us.elem[j]) && !ac->us.deny[j];
}
static void cfj_deny(Compiler *c, int j) {
  an_cls_caches(c)->us.deny[j] = 1;
  comp_touch_global();   /* (every answer inference kept that a join gave goes) */
}
/* a variable's, an attribute's or a container's element slot a joined value
   is written into: kind 'l' a local, 'i' an @ivar, 'c' a @@cvar, 'g' a
   $global, 'a' an attribute (by its writer's name, `v=`), 'x' any element */
typedef struct CfjSlot { char kind; const char *name; int join; } CfjSlot;
static void cfj_slot_add(CfjSlot **v, int *n, int *cap, char kind, const char *name, int join) {
  if (!name && kind != 'x') return;
  for (int i = *n - 1; i >= 0; i--)
    if ((*v)[i].kind == kind && (*v)[i].join == join && ((*v)[i].name == name || (name && (*v)[i].name && !strcmp((*v)[i].name, name)))) return;
  if (*n == *cap) {
    *cap = *cap ? *cap * 2 : 16;
    *v = realloc(*v, sizeof **v * (size_t)*cap);
    if (!*v) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  }
  (*v)[(*n)++] = (CfjSlot){ kind, name, join };
}
/* does slot record r name the slot of kind k and name nm (an @ivar and the
   attribute of the same name, `@v` and `v=`, are one slot)? */
static int cfj_slot_is(const CfjSlot *r, char k, const char *nm) {
  if (r->kind == 'x' || k == 'x') return r->kind == k;
  if (!nm || !r->name) return 0;
  char rk = r->kind == 'a' ? 'i' : r->kind, kk = k == 'a' ? 'i' : k;
  if (rk != kk) return 0;
  const char *a = r->name, *b = nm;
  size_t la = strlen(a), lb = strlen(b);
  if (r->kind == 'i') { a++; la--; }
  if (r->kind == 'a') la--;
  if (k == 'i') { b++; lb--; }
  if (k == 'a') lb--;
  return la == lb && !strncmp(a, b, la);
}
/* the slot kind of a write node's kind: 'l', 'i', 'c', 'g', or 0; *rmw: an
   op-write, `||=` or `&&=`, which reads the slot before it writes */
static char cfj_write_slot(NodeKind k, int *rmw) {
  uint32_t t = nt_kind_traits(k);
  *rmw = 0;
  if (!(t & NTK_ASSIGN_W) || !(t & (NTK_VAR_SLOT | NTK_CALL_W | NTK_INDEX_W))) return 0;
  *rmw = (t & NTK_COMPOUND_W) != 0;
  if (t & NTK_LOCAL)   return 'l';
  if (t & NTK_IVAR)    return 'i';
  if (t & NTK_CVAR)    return 'c';
  if (t & NTK_GVAR)    return 'g';
  if (t & NTK_CALL_W)  return 'a';
  return 'x';
}
/* Do the facts follow node v's value? Not where they say every class, nor
   where they hold classes of the program's beside a builtin part: such a set
   is no join's, so no walk sees the node, though its type may be one */
static int cfj_value_followed(Compiler *c, int v) {
  const ClsSet *s = v >= 0 ? cls_fact_node(c, v) : NULL;
  if (!s || s->all) return 0;
  return s->n == 0 || !(s->bv || s->os || cls_bk_any(s));
}
/* is node w an operator write (`+=` and the like, not `||=` or `&&=`)? */
static int cfj_operator_write(NodeKind k) {
  return k == NK_LocalVariableOperatorWriteNode || k == NK_InstanceVariableOperatorWriteNode ||
         k == NK_ClassVariableOperatorWriteNode || k == NK_GlobalVariableOperatorWriteNode ||
         k == NK_CallOperatorWriteNode;
}
/* a slot's key, one per local / @ivar or attribute / @@cvar / $global name:
   its kind ('a' an attribute, as the @ivar of its name) and the bare name */
static int cfj_slot_key(char kind, const char *nm, char *out, size_t cap) {
  if (!nm || !kind || kind == 'x') return 0;
  size_t l = strlen(nm);
  if (kind == 'i' && l && nm[0] == '@') { nm++; l--; }
  if (kind == 'a' && l && nm[l - 1] == '=') l--;
  if (l + 2 > cap) return 0;
  out[0] = kind == 'a' ? 'i' : kind;
  memcpy(out + 1, nm, l); out[l + 1] = 0;
  return 1;
}
/* ...and a local's key: the scope that owns the local node v names (a
   block's own parameter is its block's, a local the block shares is the
   method's) beside the name, as the class facts keep one fact per local;
   0 when v's scope has no such local */
static int cfj_local_key(Compiler *c, int v, const char *nm, char *out, size_t cap) {
  if (!nm || v < 0 || v >= c->nt->count || !c->nscope) return 0;
  int si = c->nscope[v];
  if (si < 0 || si >= c->nscopes) return 0;
  LocalVar *lv = scope_local(&c->scopes[si], nm);
  if (!lv) return 0;
  int n = snprintf(out, cap, "l%d:%s", lv->owner >= 0 ? lv->owner : si, nm);
  return n > 0 && (size_t)n < cap;
}
/* Is some operator write's slot one that also takes a value of no class
   fact (a call's, an element's, a parameter's or a multiple write's target)?
   Such a slot may hold an object that left through a sink the facts do not
   follow, and the operator write calls the operator of the class the slot is
   typed as (codegen's op-write), not the object's. A local has one fact,
   which each of its reads carries: the slot takes such a value where a read
   of it is not followed, or where it is a parameter or a target that no
   read shows. An @ivar, a @@cvar, a $global or an attribute is asked by its
   name, in any class. A local node whose scope has no such local yet (a
   block parameter nothing reads is declared once inference binds it) is
   asked by its name alone: a local's name is its slot (comp_name_locals),
   so it is no operator write's unless one writes that name. */
static int cfj_opw_reads_unfollowed(Compiler *c) {
  const NodeTable *nt = c->nt;
  SpStrSet opw = {0}, opwn = {0}, seen = {0}, decl = {0};
  char key[SP_NAMES_BUF];
  int any = 0;
  for (int w = 0; w < nt->count; w++) {
    NodeKind k = nt_kind(nt, w);
    if (!cfj_operator_write(k)) continue;
    int rmw = 0;
    char sk = cfj_write_slot(k, &rmw);
    const char *nm = nt_str(nt, w, "name");
    if (sk == 'l' ? cfj_local_key(c, w, nm, key, sizeof key) : cfj_slot_key(sk, nm, key, sizeof key)) { sp_strset_add_copy(&opw, key, 64); any = 1; }
    else { sp_strset_free_owned(&opw); sp_strset_free_owned(&opwn); return 1; }   /* (a slot of no name: denies) */
    if (sk == 'l') sp_strset_add_copy(&opwn, nm, 64);
  }
  int hit = 0;
  for (int w = 0; any && !hit && w < nt->count; w++) {
    NodeKind k = nt_kind(nt, w);
    char sk = 0;
    const char *nm = nt_str(nt, w, "name");
    int rmw = 0;
    switch (k) {
    case NK_LocalVariableReadNode:
      /* (the local's fact: every value written to it, its parameter's too) */
      if (!cfj_local_key(c, w, nm, key, sizeof key)) { hit = !nm || sp_strset_has(&opwn, nm); continue; }   /* (a read of no local: by its name) */
      sp_strset_add_copy(&seen, key, 64);
      if (sp_strset_has(&opw, key) && !cfj_value_followed(c, w)) hit = 1;
      continue;
    case NK_LocalVariableTargetNode: case NK_RequiredParameterNode: case NK_OptionalParameterNode:
    case NK_RestParameterNode: case NK_RequiredKeywordParameterNode: case NK_OptionalKeywordParameterNode:
    case NK_KeywordRestParameterNode: case NK_BlockParameterNode:
      /* (asked by its reads, after the walk; one no read shows denies) */
      if (!cfj_local_key(c, w, nm, key, sizeof key)) hit = !nm || sp_strset_has(&opwn, nm);
      else if (sp_strset_has(&opw, key)) sp_strset_add_copy(&decl, key, 64);
      continue;
    case NK_InstanceVariableTargetNode: sk = 'i'; break;
    case NK_ClassVariableTargetNode: sk = 'c'; break;
    case NK_GlobalVariableTargetNode: sk = 'g'; break;
    case NK_CallNode: {
      /* (an attribute writer's argument) */
      int an = 0;
      const int *av = call_args(nt, w, &an);
      if (!nm || !name_is_plain_setter(nm) || an < 1 || cfj_value_followed(c, av[an - 1])) continue;
      sk = 'a'; break;
    }
    default:
      sk = cfj_write_slot(k, &rmw);
      if (!sk || rmw) continue;
      if (cfj_value_followed(c, nt_ref(nt, w, "value"))) continue;
    }
    if (sk == 'l') { if (cfj_local_key(c, w, nm, key, sizeof key) ? sp_strset_has(&opw, key) : !nm || sp_strset_has(&opwn, nm)) hit = 1; }
    else if (cfj_slot_key(sk, nm, key, sizeof key) && sp_strset_has(&opw, key)) hit = 1;
  }
  for (int i = 0; !hit && i < decl.cap; i++)
    if (decl.slots[i] && !sp_strset_has(&seen, decl.slots[i])) hit = 1;
  sp_strset_free_owned(&opw);
  sp_strset_free_owned(&opwn);
  sp_strset_free_owned(&seen);
  sp_strset_free_owned(&decl);
  return hit;
}
/* node v's value, typed as join j: deny j where a use of it is not one the
   join holds, and note the slots it is written into (*sl) */
static void cfj_use_one(Compiler *c, const int *par, int v, int j, CfjSlot **sl, int *nsl, int *csl) {
  const NodeTable *nt = c->nt;
  VpUp up;
  vp_climb(nt, par, v, VPS_ALL, &up);
  if (!cfj_node_ok(c, par, v, j, &up)) cfj_deny(c, j);
  /* (where the value is written: a variable it is or reaches, an element, an attribute) */
  int rmw = 0, e = up.kind == VPU_ENDED ? up.parent : -1;
  NodeKind vk = nt_kind(nt, v), pk = e >= 0 ? nt_kind(nt, e) : NK_NONE;
  char sk = cfj_write_slot(vk, &rmw);
  char rk = vk == NK_LocalVariableReadNode ? 'l' : vk == NK_InstanceVariableReadNode ? 'i'
          : vk == NK_ClassVariableReadNode ? 'c' : vk == NK_GlobalVariableReadNode ? 'g' : 0;
  if (rk) sk = rk;
  if (sk == 'l' || sk == 'i' || sk == 'c' || sk == 'g') cfj_slot_add(sl, nsl, csl, sk, nt_str(nt, v, "name"), j);
  int wk = 0;
  char ws = e >= 0 ? cfj_write_slot(pk, &wk) : 0;
  if (ws == 'l' || ws == 'i' || ws == 'c' || ws == 'g') cfj_slot_add(sl, nsl, csl, ws, nt_str(nt, e, "name"), j);
  if (pk == NK_ArrayNode || pk == NK_AssocNode) cfj_slot_add(sl, nsl, csl, 'x', NULL, j);
  if (pk == NK_ArgumentsNode && par[e] >= 0 && nt_kind(nt, par[e]) == NK_CallNode) {
    const char *cm = nt_str(nt, par[e], "name");
    if (cm && (is_push_unshift(cm) || is_store_alias(cm))) cfj_slot_add(sl, nsl, csl, 'x', NULL, j);
    else if (name_is_plain_setter(cm)) cfj_slot_add(sl, nsl, csl, 'a', cm, j);   /* (by the writer's name) */
  }
}
/* does an object of class k compare by an == of the program's (its own ==
   or ===, or Comparable's from its <=>)? A typed Array's or Hash's search
   (count, include?, index, delete, value?) has no arm for such a value:
   only a boxed one is asked through its == */
static int cfj_class_compares(Compiler *c, int k) {
  return cfj_class_answers(c, -1, k, "==") || cfj_class_answers(c, -1, k, "===") ||
         (cfj_class_answers(c, -1, k, "<=>") && class_is_comparable(c, k));
}
/* the class node v's settled type is an object of, or -1 */
static int cfj_typed_cls(Compiler *c, int v) {
  if (v < 0) return -1;
  TyKind t = infer_type(c, v);
  return ty_is_object(t) ? ty_object_class(t) : -1;
}
/* is node v's settled type one no object has: a number, a String, a
   Symbol, a boolean, nil, a typed container? A slot that takes it unifies
   to a box or keeps that type, and no read of it is typed as a join */
static int cfj_scalar_typed(Compiler *c, int v) {
  if (v < 0) return 0;
  TyKind t = infer_type(c, v);
  return t != TY_UNKNOWN && t != TY_POLY && !ty_is_object(t);
}
/* is class k a class (not a module) neither at or below class j nor above
   it? */
static int cfj_class_apart(Compiler *c, int k, int j) {
  return k >= 0 && k < c->nclasses && !comp_class_is_module(c, &c->classes[k]) &&
         !cfj_below(c, k, j) && !cfj_below(c, j, k);
}
/* the class of the objects an element store's receiver r holds, when its
   settled type is an object Array, or -1 */
static int cfj_obj_array_cls(Compiler *c, int r) {
  if (r < 0) return -1;
  TyKind t = infer_type(c, r);
  return ty_is_obj_array(t) ? ty_obj_array_class(t) : -1;
}
/* is node v's type one the fixpoint may hold for a while, which the
   re-narrow after it resets and derives again: a box, a boxed Array, none
   yet? */
static int cfj_type_open(Compiler *c, int v) {
  if (v < 0) return 1;
  TyKind t = infer_type(c, v);
  return t == TY_UNKNOWN || t == TY_POLY || t == TY_POLY_ARRAY;
}
/* is node r, an element store's receiver, typed as a boxed Array on the
   settled types (by_type 2)? Its elements are boxes, read back as boxes:
   no read of one is typed as a join, whatever is stored. (Not a value's
   own box: an object Array that takes a box keeps its type) */
static int cfj_box_container(Compiler *c, int r, int by_type) {
  return by_type == 2 && r >= 0 && infer_type(c, r) == TY_POLY_ARRAY;
}
/* is node r's settled type an Array or a Hash whose elements (values) are
   of a type no object has: an Integer, Float or String Array, a Hash of
   such values? */
static int cfj_elems_scalar(Compiler *c, int r) {
  if (r < 0) return 0;
  TyKind t = infer_type(c, r);
  TyKind e = ty_is_hash(t) ? ty_hash_val(t) : ty_array_elem(t);
  return e != TY_UNKNOWN && e != TY_POLY && !ty_is_object(e);
}
/* A read-modify-write of a slot a joined value is written into reads the
   slot before it writes: the facts do not follow its answer, so the slot's
   other reads are no node the walk sees. Each such write denies. (By name,
   in any scope or class: a local or an @ivar of another of the same name
   denies too.) And a write of a value the facts do not follow -- every
   class -- into such a slot: its reads then hold every class. That write
   is asked only with by_type (once inference has settled, in
   cls_fact_join_verify): a value typed as the slot's join or a class below
   it is one the verify walk sees, as are the slot's reads, and a value of a
   type no object has (cfj_scalar_typed) leaves no read typed as a join, so
   neither denies; nor does a value typed as a class apart from the join
   (cfj_class_apart) stored into an object Array of a class apart from it
   (no read of that Array is typed as the join), nor any value stored into
   a container typed as a
   boxed Array on the settled types (cfj_box_container). Every element store
   is one slot ('x'), so a scalar, another class's object or a box pushed
   into any container would otherwise deny;
   for the same reason an element's
   read-modify-write (`h[k] += 1`) is asked by its container's settled type,
   with by_type: a container of elements no object has (cfj_elems_scalar)
   reads no joined value. by_type 1 is asked at the end of the fixpoint,
   where a value or a container may still be typed as a box the re-narrow
   then narrows (a parameter read before its callers settled): such a write
   is held (c->an_cls->us.held) and asked again, by_type 2, on the types the
   re-narrow settles (cls_fact_join_settle). */
static void cfj_slot_writes(Compiler *c, const CfjSlot *sl, int nsl, int by_type) {
  const NodeTable *nt = c->nt;
  for (int v = 0; v < nt->count && nsl > 0; v++) {
    int rmw = 0;
    NodeKind vk = nt_kind(nt, v);
    char sk = cfj_write_slot(vk, &rmw);
    const char *nm = nt_str(nt, v, "name");
    char *wn = NULL;
    if (sk == 'a' && nm) {
      /* (an attribute op-write, by its writer's name) */
      size_t l = strlen(nm);
      wn = sp_xmalloc(l + 2);
      memcpy(wn, nm, l); wn[l] = '='; wn[l + 1] = 0;
      nm = wn;
    }
    int vcls = -1, open = 0, rcls = -1;
    if (sk == 'x' && rmw) {
      int r = nt_ref(nt, v, "receiver");
      if (!by_type || cfj_elems_scalar(c, r)) { free(wn); continue; }
      open = cfj_type_open(c, r);
    }
    if (sk && !rmw) {
      int val = nt_ref(nt, v, "value");
      if (val >= 0 && cfj_value_followed(c, val)) { free(wn); continue; }
      if (!by_type) { free(wn); continue; }
      if (cfj_scalar_typed(c, val)) { free(wn); continue; }
      vcls = cfj_typed_cls(c, val);
      open = cfj_type_open(c, val);
    }
    else if (!sk && vk == NK_CallNode && nm) {
      /* (a writer's or a store's argument) */
      int an = 0;
      const int *av = call_args(nt, v, &an);
      if (an < 1 || cfj_value_followed(c, av[an - 1])) continue;
      if (!by_type || cfj_scalar_typed(c, av[an - 1])) continue;
      vcls = cfj_typed_cls(c, av[an - 1]);
      open = cfj_type_open(c, av[an - 1]);
      if (is_push_unshift(nm) || is_store_alias(nm)) sk = 'x';
      else if (name_is_plain_setter(nm)) sk = 'a';
      else continue;
      if (sk == 'x' && cfj_box_container(c, nt_ref(nt, v, "receiver"), by_type)) continue;
      /* (not the value's own type: an Array may keep its element type
         where a parenthesized object of another class is pushed) */
      if (sk == 'x') {
        rcls = cfj_obj_array_cls(c, nt_ref(nt, v, "receiver"));
        /* (a container still typed as a box there is held too) */
        open |= cfj_type_open(c, nt_ref(nt, v, "receiver"));
      }
    }
    else if (!sk) continue;
    AnClsCaches *ac = an_cls_caches(c);
    for (int i = 0; i < nsl; i++)
      if (cfj_slot_is(&sl[i], sk, nm) && sl[i].join < ac->us.ndeny && !ac->us.deny[sl[i].join] &&
          !(vcls >= 0 && (is_descendant(c, vcls, sl[i].join) ||
                          (cfj_class_apart(c, vcls, sl[i].join) && cfj_class_apart(c, rcls, sl[i].join))))) {
        if (by_type == 1 && open) ac->us.held = 1;
        else cfj_deny(c, sl[i].join);
      }
    free(wn);
  }
}
/* the settled type of operator write w's slot, the class codegen's op-write
   calls the operator of (*one: the slot is one holder's); TY_UNKNOWN with
   *one 0 where it is not: an attribute's (`a.b += 1`), a class-level
   @ivar's, an @ivar a boxed instance_eval receiver may hold in several
   classes, a slot the holder has no entry for */
static TyKind cfj_opw_slot_ty(Compiler *c, int w, int *one) {
  HolderRef h;
  *one = 0;
  if (!holder_of_node_slot(c, w, &h)) return TY_UNKNOWN;
  switch (h.kind) {
  case HK_LOCAL: case HK_GVAR:
    if (!h.lv) return TY_UNKNOWN;
    *one = 1;
    return h.lv->type;
  case HK_IVAR: {
    int cls[2], poly = 0;
    if (h.cls_slot || h.cid < 0 || h.idx < 0 || ivar_node_classes(c, w, cls, 2, NULL, &poly) != 1 || poly)
      return TY_UNKNOWN;
    *one = 1;
    return ivar_value_ty(&c->classes[h.cid], h.idx);
  }
  case HK_CVAR:
    if (h.cid < 0 || h.idx < 0) return TY_UNKNOWN;
    *one = 1;
    return c->classes[h.cid].cvar_types[h.idx];
  default:
    return TY_UNKNOWN;
  }
}
/* Where an operator write may read a value the class facts do not follow
   (cfj_opw_reads_unfollowed), each one is asked by its slot's settled type:
   codegen's op-write calls the operator of the class the slot is typed as,
   so a slot typed an object of class k may hold an object of any class a
   join at or below k unified into it, and denies those joins. A slot of
   another type (a number, a String, a box, one nothing reached) calls no
   class's operator by its type and denies none. A slot that is not one
   holder's denies every join. */
static void cfj_opw_slot_types(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int w = 0; w < nt->count; w++) {
    if (!cfj_operator_write(nt_kind(nt, w))) continue;
    int one = 0;
    TyKind t = cfj_opw_slot_ty(c, w, &one);
    if (one && !ty_is_object(t)) continue;
    int k = one ? ty_object_class(t) : -1;
    AnClsCaches *ac = an_cls_caches(c);
    for (int j = 0; j < ac->us.ndeny; j++)
      if (cfj_live(ac, j) && (k < 0 || cfj_below(c, j, k))) cfj_deny(c, j);
  }
}
static void cfj_use_scan(Compiler *c) {
  const NodeTable *nt = c->nt;
  cfj_marks(c);
  AnClsCaches *ac = an_cls_caches(c);
  if (ac->us.valid && ac->us.ver == nt->version && ac->us.edits == nt->edits) return;
  /* (once the analysis is sealed the uses are settled: codegen's ty_unify
     reads the joins the analysis made and changes none of its answers) */
  if (ac->us.valid && c->repr_sealed) return;
  ac->us.ver = nt->version; ac->us.edits = nt->edits; ac->us.valid = 1;
  int np = c->ncls_pool, n = c->cls_fact_n < nt->count ? c->cls_fact_n : nt->count;
  if (!c->cls_fact || np <= 0) return;
  int *pj = sp_xmalloc(sizeof *pj * (size_t)np);
  for (int i = 0; i < np; i++) pj[i] = -2;
  CfjSlot *sl = NULL;
  int nsl = 0, csl = 0;
  const int *par = comp_parent_map(c);
  for (int v = 0; v < n; v++) {
    int p = c->cls_fact[v];
    if (p == CF_ALL || p < 0 || p >= np) continue;
    if (pj[p] == -2) pj[p] = cfj_set_join(c, &c->cls_pool[p]);
    int j = pj[p];
    if (j >= 0 && j < ac->us.ndeny) ac->us.seen[j] = 1;
    if (j < 0 || j >= ac->us.ndeny || ac->us.deny[j]) continue;
    cfj_use_one(c, par, v, j, &sl, &nsl, &csl);
  }
  /* A join over classes that compare by an == of the program's denies: the
     joined value may be a typed container's needle where no fact follows
     it (an element read back into an @ivar), and the container's search
     has no arm for it (cfj_class_compares) */
  for (int j = 0; j < ac->us.ndeny; j++) {
    if (!cfj_live(ac, j)) continue;
    for (int k = 0; k < c->nclasses; k++)
      if (cfj_below(c, k, j) && cfj_class_compares(c, k)) { cfj_deny(c, j); break; }
  }
  /* A value of no fact -- one that left through such a sink, or any other
     value two of a join's classes unify to (a join is the class's, not the
     node's) -- is no node the walk above sees: where an operator write may
     read it, its slot's settled type says which joins it denies
     (cfj_opw_slot_types, from cls_fact_join_verify) */
  { int any = 0;
    for (int j = 0; j < ac->us.ndeny && !any; j++) any = cfj_live(ac, j);
    ac->us.opw_unfollowed = any && cfj_opw_reads_unfollowed(c);
  }
  cfj_slot_writes(c, sl, nsl, 0);
  free(ac->us.sl);
  ac->us.sl = sl; ac->us.nsl = nsl;
  free(pj);
}
/* cls_fact_join_verify's check; by_type 2 asks the writes it held on the
   settled types */
static int cfj_verify(Compiler *c, int by_type) {
  const NodeTable *nt = c->nt;
  AnClsCaches *ac = c->an_cls;
  if (!c->cls_fact || !ac || !ac->us.valid || c->repr_sealed) return 0;
  int before = 0;
  for (int j = 0; j < ac->us.ndeny; j++) before += ac->us.deny[j];
  /* (the scan's slots below are this table's: a deny the rescan makes is
     a change too) */
  cfj_use_scan(c);
  int live = 0;
  for (int j = 0; j < ac->us.ndeny && !live; j++) live = cfj_live(ac, j);
  if (!live) {
    int after = 0;
    for (int j = 0; j < ac->us.ndeny; j++) after += ac->us.deny[j];
    return after > before;
  }
  CfjSlot *sl = NULL;
  int nsl = 0, csl = 0;
  const int *par = comp_parent_map(c);
  for (int v = 0; v < nt->count; v++) {
    TyKind t = infer_type(c, v);
    if (!ty_is_object(t)) continue;
    int j = ty_object_class(t);
    if (j < 0 || j >= ac->us.ndeny || !cfj_live(ac, j)) continue;
    /* (a node whose fact is this class alone holds no other class's object;
       one whose fact is a join's set the scan walked) */
    const ClsSet *s = cls_fact_node(c, v);
    if (s && cfj_fact_plain(c, s)) {
      int k = cls_set_next(s, -1);
      if ((s->n == 1 && k == j) || cfj_set_join(c, s) == j) continue;
    }
    cfj_use_one(c, par, v, j, &sl, &nsl, &csl);
  }
  cfj_slot_writes(c, sl, nsl, by_type);
  free(sl);
  /* (and the slots the scan's walk noted: their writes of a value the facts
     do not follow are asked here, by the value's type) */
  cfj_slot_writes(c, ac->us.sl, ac->us.nsl, by_type);
  if (ac->us.opw_unfollowed) cfj_opw_slot_types(c);
  int after = 0;
  for (int j = 0; j < ac->us.ndeny; j++) after += ac->us.deny[j];
  return after > before;
}
/* See compiler.h. */
int cls_fact_join_verify(Compiler *c) { return cfj_verify(c, 1); }
/* See compiler.h. */
int cls_fact_join_settle(Compiler *c) {
  if (!c->an_cls || !c->an_cls->us.held) return 0;
  c->an_cls->us.held = 0;
  return cfj_verify(c, 2);
}
/* See compiler.h. */
int cls_family_base(Compiler *c, const int *cls, int n) {
  if (!c || !cls || n < 2) return -1;
  int j = -1;
  for (int i = 0; i < n; i++) {
    int k = cls[i];
    if (k < 0 || k >= c->nclasses || comp_class_is_module(c, &c->classes[k]) ||
        class_is_exc_subclass(c, k) || !cfj_plain_chain(c, k)) return -1;
    j = j < 0 ? k : cfj_lca(c, j, k);
    if (j < 0) return -1;
  }
  return j;
}
int cls_fact_join(Compiler *c, int a, int b) {
  if (!c || a < 0 || b < 0 || a >= c->nclasses || b >= c->nclasses) return -1;
  /* (before the class facts are made, no use is known: no join) */
  if (!c->cls_fact) return -1;
  if (a == b) return a;
  int join = cfj_lca(c, a, b);
  if (!cfj_join_ok(c, join)) return -1;
  cfj_use_scan(c);
  AnClsCaches *ac = an_cls_caches(c);
  /* (only a join some node's fact holds: the walk saw its uses. Two classes
     that meet only where the facts do not follow -- an op-write's answer --
     stay apart) */
  if (join >= ac->us.ndeny || ac->us.deny[join] || !ac->us.seen[join]) return -1;
  return join;
}
/* See compiler.h. */
int cls_fact_join_elems(Compiler *c, int a, int b) {
  if (!c || a < 0 || b < 0 || a >= c->nclasses || b >= c->nclasses || !c->cls_fact) return -1;
  if (a == b) return a;
  int join = cfj_lca(c, a, b);
  if (!cfj_join_ok(c, join)) return -1;
  cfj_use_scan(c);
  AnClsCaches *ac = an_cls_caches(c);
  if (join >= ac->us.ndeny || ac->us.deny[join]) return -1;
  if (ac->us.elem[join]) return join;
  if (c->repr_sealed) return -1;
  /* (no fact of a node holds it yet: what the scan asks of a join it saw is asked here) */
  for (int k = 0; k < c->nclasses; k++)
    if (cfj_below(c, k, join) && cfj_class_compares(c, k)) return -1;
  ac->us.elem[join] = 1;
  comp_touch_global();   /* (a literal of a subclass's objects takes the parent's kind from here on) */
  if (!ac->us.opw_unfollowed) ac->us.opw_unfollowed = cfj_opw_reads_unfollowed(c);
  return join;
}

/* See compiler.h. */
int cls_fact_joined_elems(const Compiler *c, int a, int b) {
  const AnClsCaches *ac = c ? c->an_cls : NULL;
  if (!ac || a < 0 || b < 0 || a >= c->nclasses || b >= c->nclasses) return -1;
  int join = a == b ? a : cfj_lca(c, a, b);
  return join >= 0 && join < ac->us.ndeny && ac->us.elem[join] && !ac->us.deny[join] ? join : -1;
}

/* See compiler.h. */
int cls_fact_may_ostruct(Compiler *c, int node) {
  if (!sp_feature_required("ostruct")) return 0;
  /* no fact (every class, or a node made after the pass): it may */
  if (!c->cls_fact || node < 0 || node >= c->cls_fact_n) return 1;
  int p = c->cls_fact[node];
  if (p == CF_ALL || p < 0 || p >= c->ncls_pool) return 1;
  return c->cls_pool[p].os;
}

/* See compiler.h. */
int cls_fact_excludes(Compiler *c, int recv, int k) {
  const ClsSet *s = cls_fact_node(c, recv);
  if (!s || !cls_fact_bounded(c, k)) return 0;
  /* A receiver no value reaches (a call in code nothing runs) excludes no
     class: its call keeps binding every method of the name, as it did
     while the facts were every class. Left unbound, such a method's
     parameters are untyped, and an untyped argument it hands on widens a
     live method's parameter to a box (#9514). */
  if (s->n == 0 && !s->bv && !s->os) return 0;
  /* (a class registered after the facts are solved is in no set, and its
     number is a Class object's member there: cls_fact_ncls) */
  if (k >= c->cls_fact_ncls || cls_set_has(s, k)) return 0;
  return 1;
}
/* See compiler.h. */
int cls_fact_never_holds(Compiler *c, int node, int k) {
  const ClsSet *s = cls_fact_node(c, node);
  return s && cls_fact_bounded(c, k) && k < c->cls_fact_ncls && !cls_set_has(s, k);
}
/* See compiler.h. */
int cls_fact_excludes_instance(Compiler *c, int recv, int k) {
  if (cls_fact_excludes(c, recv, k)) return 1;
  const ClsSet *s = cls_fact_node(c, recv);
  if (!s || k < 0 || k >= c->nclasses || k >= c->cls_fact_ncls) return 0;
  const ClassInfo *ci = &c->classes[k];
  if (!ci->is_native_class || comp_class_is_module(c, ci)) return 0;
  /* (a receiver no value reaches excludes none, as in cls_fact_excludes) */
  if (s->n == 0 && !s->bv && !s->os && !cls_bk_any(s)) return 0;
  if (s->all || s->os) return 0;
  return !cls_set_has(s, k);
}
/* See compiler.h. */
int cls_fact_excludes_class_value(Compiler *c, int recv, int k) {
  const ClsSet *s = cls_fact_node(c, recv);
  if (!s || k < 0 || k >= c->nclasses) return 0;
  /* (a module of the program's, a native one too, is left out of cls_fact_bounded for its
     instances, which are its includers'; its own object is a value its constant reads give,
     counted as a class's is. A reopened builtin module's may come from the runtime.) */
  const ClassInfo *ci = &c->classes[k];
  int own_module = comp_class_is_module(c, ci) && ci->name && !is_builtin_reopen_name(ci->name);
  if (!own_module && !cls_fact_bounded(c, k)) return 0;
  /* (a receiver no value reaches excludes none, as in cls_fact_excludes;
     nor one a builtin's answer may be a Class object in, bc, where a Class
     object of the program's handed to the runtime comes back, #10303) */
  if ((s->n == 0 && !s->bv && !s->os) || s->bc) return 0;
  /* (a Class object's member is counted from the class table the pass
     saw: a class made since, the top level's ivar holder, shifts
     c->nclasses past it; one made since is in no set) */
  if (k >= c->cls_fact_ncls) return 0;
  return !cls_set_has(s, k + c->cls_fact_ncls);
}

/* See compiler.h. */
int cls_fact_idx(Compiler *c, int node) {
  if (!c->cls_fact || node < 0 || node >= c->cls_fact_n) return -1;
  int p = c->cls_fact[node];
  return p <= 0 || p >= c->ncls_pool ? -1 : p;
}

/* See compiler.h. The nodes between the pass's last and node have no fact
   (every class), as they had none before. */
void cls_fact_same(Compiler *c, int node, int as) {
  if (!c->cls_fact || as < 0 || as >= c->cls_fact_n || node < c->cls_fact_n) return;
  int *g = sp_xrealloc(c->cls_fact, sizeof(int) * ((size_t)node + 1));
  for (int v = c->cls_fact_n; v < node; v++) g[v] = CF_ALL;
  g[node] = g[as];
  c->cls_fact = g; c->cls_fact_n = node + 1;
}

/* See compiler.h. The closed world's value from anywhere (f->every): each
   class of the program's, each Class object and a builtin */
/* The members such a set has, as words: each class but a module, and each
   class's Class object. Kept per class count (it is asked at every poly
   call, and member by member it searched the set's words twice a class). */
int cls_fact_unbounded(Compiler *c, int node) {
  const ClsSet *s = cls_fact_node(c, node);
  if (!s || s->all) return 1;
  /* (counted from the class table the pass saw, as the Class objects' members are: a class made since, the top
     level's ivar holder, is in no set, and against c->nclasses every such set read as bounded) */
  int n = c->cls_fact_ncls;
  if (!s->bv || s->n < n) return 0;
  AnClsCaches *ac = an_cls_caches(c);
  if (ac->cfu.n != n) {
    free(ac->cfu.req);
    ac->cfu.nw = (2 * n + 63) / 64;
    ac->cfu.req = sp_xcalloc((size_t)ac->cfu.nw + 1, sizeof *ac->cfu.req);
    for (int k = 0; k < n; k++) {
      if (!comp_class_is_module(c, &c->classes[k])) ac->cfu.req[k >> 6] |= 1ULL << (k & 63);
      ac->cfu.req[(k + n) >> 6] |= 1ULL << ((k + n) & 63);
    }
    ac->cfu.n = n;
  }
  for (int q = 0, p = 0; q < ac->cfu.nw; q++) {
    if (!ac->cfu.req[q]) continue;
    while (p < s->nw && s->wi[p] < q) p++;
    if (p >= s->nw || s->wi[p] != q || (ac->cfu.req[q] & ~s->w[p])) return 0;
  }
  return 1;
}

const ClsSet *forwarded_record_new_classes(Compiler *c, int recv, const int *argv, int argc, int *rest_out) {
  const NodeTable *nt = c->nt;
  if (argc != 3 || !argv) return NULL;
  if (nt_kind(nt, argv[0]) == NK_SplatNode ||
      nt_kind(nt, argv[1]) != NK_SplatNode ||
      nt_kind(nt, argv[2]) != NK_KeywordHashNode ||
      !nt_kwh_splats_only(nt, argv[2]))
    return NULL;
  int rest = nt_ref(nt, argv[1], "expression");
  if (rest < 0) return NULL;
  const ClsSet *rc = cls_fact_node(c, recv);
  if (!rc || rc->all || rc->bc) return NULL;
  if (rest_out) *rest_out = rest;
  return rc;
}

int cls_fact_names_record_class(Compiler *c, const ClsSet *rc, int id, int ci) {
  if (!rc || rc->all || rc->bc || ci < 0 || ci >= c->nclasses || ci >= c->cls_fact_ncls) return 0;
  ClassInfo *k = &c->classes[ci];
  return k->is_struct && !k->is_anon_struct &&
         cls_set_has(rc, ci + c->cls_fact_ncls) &&
         dynamic_new_may_reach(c, id, ci);
}

void analyze_cls_caches_free(Compiler *c) {
  if (!c || !c->an_cls) return;
  AnClsCaches *ac = c->an_cls;
  free(ac->cfb.v);
  free(ac->cfu.req);
  free(ac->mx.seen);
  free(ac->ent.e); free(ac->ent.head); free(ac->ent.next);
  free(ac->m.ok);
  free(ac->us.deny); free(ac->us.seen); free(ac->us.elem); free(ac->us.sl);
  free(ac);
  c->an_cls = NULL;
}
