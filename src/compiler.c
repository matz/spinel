#define SP_NODE_FACT_OWNER 1
#include <assert.h>
#include "compiler.h"
#include "sp_strtab.h"
#include "repr.h"
#include "order_plan.h"
#include "analyze.h"
#include "analyze_internal.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "value_pos.h"
#include "value_origin.h"
#include "call_plan.h"
#include "implicit_calls.h"
#include "holder.h"
#include "method_table_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ---- per-Compiler lookup and query caches (owned by Compiler.comp_caches) ---- */

typedef struct { const char *name; int id; } IvwEntry;
typedef struct { const char *name; int own, id, fixed; } IvoEntry;
typedef struct { int *node, n, cap, deep; } RangeSrcs;
typedef struct { unsigned h; int s, next; } SmxEnt;
typedef struct { int nb, n, cap; int *head; SmxEnt *e; } SmxTab;
typedef struct { const char *name; unsigned hash; unsigned char def_mask, aliased, is_pf; int sid[8], shead; } CmcSlot;
typedef struct { int *resp; int n, gkey; } CmcResp;
typedef struct { int sid, k, mi, dc; } CmcPair;
typedef struct { SpStrIntMap map; unsigned tgen, shape; int ncls; } NameBoolCache;
typedef struct { unsigned long key, shape; const char *name; int fi, left; } FactsLeft;
enum { CMC_PCACHE_N = 4096 };

typedef struct CompCaches {
  /* const_index_raw */
  struct { int *idx; int cap, n; const LocalVar *base; } cst;
  /* ivar_writes_named */
  struct { const NodeTable *nt; unsigned ver, kver; int count; IvwEntry *e; int n, cap; } ivw;
  /* ivar_def_owner */
  struct { const NodeTable *nt; unsigned sgen; unsigned long sedit; int count, nscopes, nclasses; int *own, cap; } iv_def_own;
  /* ivar_owner_write_ids */
  struct { const NodeTable *nt; unsigned ver, kver, sgen; unsigned long sedit, edits; int count, nscopes, nclasses; IvoEntry *e; int n, cap; } ivo;
  /* ivar_range_srcs */
  struct {
    const NodeTable *nt; unsigned long edits;
    unsigned ver, kver, sgen, sedit, rehomed, lgen; int count, nscopes;
    ANameHash names; RangeSrcs *of; int cap;
  } iv_rsrcs;
  /* ivar_range_writes */
  struct { const NodeTable *nt; unsigned long edits; char name[256]; int *v, n, cap; const char *written; } iv_rwrites;
  /* index_may_be_enum */
  struct { int *seen, cap, gen, depth; } ime;
  /* smx / smk */
  struct { int upto; SmxTab by_name, by_cls; } smx;
  struct { int ncls; unsigned shape; unsigned char *kid; int *head, *next; } smk;
  /* chain lookup memo (cmc + cab) */
  struct {
    CmcSlot *slots;
    int *snext;
    unsigned char *sbits, *acc_mask;
    CmcResp *resp;
    int cap, nnames, n, resp_cap;
    unsigned epoch;
    uint64_t sym_id;
    unsigned gen, shape_at, table_at, vis_at, mixin_at, scope_name_at;
    int nscopes, nclasses, any_alias;
    struct { const char *name; int j; unsigned epoch; } pcache[CMC_PCACHE_N];
    CmcPair *pair;
    int pcap, pn;
    int **cab_below, *cab_n, cab_ncl;
  } cmc;
  /* comp_name_reader_any / comp_name_writer_any / comp_name_reader_owners */
  NameBoolCache rda;
  NameBoolCache wra;
  struct { char **name; int **list; int *n; int cap, cnt; unsigned tgen, shape; int ncls; } rdo;
  /* comp_strsub_own_classes / comp_bsub_own_classes */
  struct { int *ks, cap; } strsub_own, bsub_own;
  /* comp_any_class_accessor */
  struct { char **list; int n, cap; NameIdx ix; int ncls; unsigned gen; } any_acc;
  /* cv_leaf */
  struct { int on, nk; ANameHash leaf; int *first, *next; } cvl;
  /* comp_facts_leave_name */
  struct { FactsLeft *tab; int cap; } fl;
  /* bare_gets_facts */
  struct { const NodeTable *nt; unsigned ver; int count, settled, ans; } bare_gets;
  /* bare_def_on_main: its answers by def, and the names a Symbol or a String spells */
  struct { const NodeTable *nt; unsigned ver; int count; signed char *ans; SpStrSet spelled; } on_main;
  /* class_is_blank_slate */
  struct { unsigned shape, ver; int nclasses, cap, any; signed char *val; } bs;
  /* comp_name_is_shadow_copy */
  struct { int *tab, cap, n, scopes; unsigned gen; } shn;
} CompCaches;

static CompCaches *comp_caches(Compiler *c) {
  if (!c->comp_caches) {
    CompCaches *cc = sp_xcalloc(1, sizeof *cc);
    cc->cst.n = -1;
    cc->cmc.nscopes = -1;
    cc->cmc.nclasses = -1;
    cc->cmc.cab_ncl = -1;
    cc->rda.ncls = -1;
    cc->wra.ncls = -1;
    cc->rdo.ncls = -1;
    cc->any_acc.ncls = -1;
    cc->bs.nclasses = -1;
    c->comp_caches = cc;
  }
  return c->comp_caches;
}

int comp_ternary_arms(const NodeTable *nt, int id, int *then_node, int *else_node) {
  NodeKind k = nt_kind(nt, id);
  if (k != NK_IfNode) return 0;
  int then_b = nt_ref(nt, id, "statements");
  int sub = nt_ref(nt, id, "subsequent");
  if (then_b < 0 || sub < 0) return 0;
  NodeKind subk = nt_kind(nt, sub);
  if (subk != NK_ElseNode) return 0;
  int else_stmts = nt_ref(nt, sub, "statements");
  if (else_stmts < 0) return 0;
  int tn = 0, en = 0;
  const int *tb = nt_arr(nt, then_b, "body", &tn);
  const int *eb = nt_arr(nt, else_stmts, "body", &en);
  if (tn != 1 || en != 1 || !tb || !eb) return 0;
  *then_node = tb[0];
  *else_node = eb[0];
  return 1;
}

int comp_nil_chain_bottom(const NodeTable *nt, int v) {
  /* `a = b = ... = nil` writes nil to EVERY target, but a nested write node
     evaluates to its slot's unified type, so the inner slot's other writes
     would leak into the outer target's type. Detect the chain so analyze can
     treat the outer write as a nil write and codegen can give each target its
     own typed nil. Only plain local/ivar writes chain; or-/and-/op-writes
     have their own value semantics. Returns the terminal NilNode, or -1. */
  int depth = 0;
  while (v >= 0 && depth < 64) {
    NodeKind k = nt_kind(nt, v);
    if (k == NK_NONE) return -1;
    if (k == NK_NilNode) return depth > 0 ? v : -1;
    if (k != NK_LocalVariableWriteNode &&
        k != NK_InstanceVariableWriteNode) return -1;
    v = nt_ref(nt, v, "value");
    depth++;
  }
  return -1;
}

/* In @a = @b = nil each target stores the terminal nil using its
   own representation. The inner slot is never the outer store's input. */
int comp_ivar_write_value(const NodeTable *nt, int id) {
  int v = nt_ref(nt, id, "value");
  int nil = comp_nil_chain_bottom(nt, v);
  return nil >= 0 ? nil : v;
}

/* The same chain, ending in any literal whose identity a program cannot
   observe -- a number, a symbol, nil or a boolean. `a = b = 0` writes 0 to
   both, so each target should take it in its OWN slot type; taking the inner
   write's value instead assigns b's slot to a, and where b widened to Bignum
   that is an sp_Bigint * going into a's sp_int. A String literal is left out
   on purpose: `a = b = "x"` makes a and b the same object, which re-emitting
   the literal per target would not preserve. Returns the terminal literal
   node, or -1. */
int comp_scalar_literal_chain_bottom(const NodeTable *nt, int v) {
  int depth = 0;
  while (v >= 0 && depth < 64) {
    NodeKind k = nt_kind(nt, v);
    if (k == NK_NONE) return -1;
    if (k == NK_IntegerNode || k == NK_FloatNode ||
        k == NK_SymbolNode || k == NK_NilNode ||
        k == NK_TrueNode || k == NK_FalseNode)
      return depth > 0 ? v : -1;
    if (k != NK_LocalVariableWriteNode &&
        k != NK_InstanceVariableWriteNode) return -1;
    v = nt_ref(nt, v, "value");
    depth++;
  }
  return -1;
}

/* see compiler.h: slot-owner versions and table generation counters */
CompVerState g_cver;
static void comp_ver_grow(unsigned long **ver, int *cap, int need) {
  if (need <= *cap) return;
  int ncap = *cap ? *cap : 256;
  while (ncap < need) ncap *= 2;
  unsigned long *nv = sp_xrealloc(*ver, sizeof(unsigned long) * (size_t)ncap);
  memset(nv + *cap, 0, sizeof(unsigned long) * (size_t)(ncap - *cap));
  *ver = nv; *cap = ncap;
}

static void comp_node_ords(Compiler *c);
static void comp_node_pbases_walk(Compiler *c, int *stack, int sp, int *capp, int **stackp, int froot);

/* Single source of truth for Compiler's per-node zero-initialized parallel
   arrays (TY_UNKNOWN == 0). Shared by comp_resize_node_arrays() and
   comp_free_node_arrays() so allocation, growth, and teardown cannot drift. */
#define COMP_NODE_ZERO_ARRAYS(X) \
  X(ntype_view,           NodeTypeView) \
  X(ntype,                TyKind) \
  X(nilnarrow,            TyKind) \
  X(ffi_str_raw,          unsigned char) \
  X(nscope,               int) \
  X(empty_arr_recv,       char) \
  X(empty_hash_recv,      char) \
  X(empty_hash_arg,       char) \
  X(pow_signed,           char) \
  X(store_misfit_arg,     char) \
  X(ivar_widen_src,       char) \
  X(box_lift_arr,         char) \
  X(hash_want,            TyKind) \
  X(arr_want,             TyKind) \
  X(poly_builtin_ty,      TyKind) \
  X(nonnil_str_ty,        TyKind) \
  X(lw_joined,            TyKind) \
  X(bop_inf,              const struct BuiltinOp *) \
  X(ucall_inf,            UCallInf)

static void comp_resize_node_arrays(Compiler *c, int min_n) {
  int old = c->node_cap;
  if (min_n <= old) return;
  /* Exact size on initial allocation from comp_new (old == 0); geometric 1.5x
     growth on subsequent desugar appends so repeated comp_grow_node_arrays()
     calls do not trigger O(N^2) realloc traffic across all per-node arrays. */
  int n = min_n;
  if (old > 0) {
    n = old + (old >> 1);
    if (n < 64) n = 64;
    while (n < min_n) n += n >> 1;
  }
  (void)sizeof(char[TY_UNKNOWN == 0 ? 1 : -1]);
#define GROW_ZERO(f, T) do { \
    T *_p = sp_xrealloc((T *)c->f, sizeof(T) * (size_t)n); \
    memset(_p + old, 0, sizeof(T) * (size_t)(n - old)); \
    c->f = _p; \
  } while (0);
  COMP_NODE_ZERO_ARRAYS(GROW_ZERO)
#undef GROW_ZERO
  c->norigin = sp_xrealloc(c->norigin, sizeof(int) * (size_t)n);
  c->node_cbody = sp_xrealloc(c->node_cbody, sizeof(int) * (size_t)n);
  c->node_class = sp_xrealloc(c->node_class, sizeof(int) * (size_t)n);
  c->node_class_epoch = sp_xrealloc(c->node_class_epoch, sizeof(uint32_t) * (size_t)n);
  for (int i = old; i < n; i++) {
    c->norigin[i] = -1;
    c->node_cbody[i] = -1;
    c->node_class[i] = CLASS_REF_NONE;
    c->node_class_epoch[i] = 0;
  }
  c->node_cap = n;
}

static void comp_free_node_arrays(Compiler *c) {
#define FREE_ARR(f, T) free((T *)c->f);
  COMP_NODE_ZERO_ARRAYS(FREE_ARR)
#undef FREE_ARR
  free(c->norigin);
  free(c->node_cbody);
  free(c->node_class);
  free(c->node_class_epoch);
  free(c->node_repr);
  free(c->node_repr_ver);
  c->node_repr = NULL;
  c->node_repr_ver = NULL;
  c->node_repr_cap = 0;
  for (int i = 0; i < 3; i++) { free(c->node_class_rec[i].v); free(c->node_class_rec[i].ep); }
}

Compiler *comp_new(const NodeTable *nt) {
  Compiler *c = calloc(1, sizeof(Compiler));
  if (!c) return NULL;
  c->nt = nt;
  if (g_method_table_check) c->mtab = mtab_new();
  c->io_builtin_node = -1;
  c->dedit_open_node = -1;
  c->sn_hide_node = -1;
  c->toplevel_class = -1;
  ty_ref_set(ty_ref_argv(c), TY_STR_ARRAY);
  c->node_class_gen = 1;
  c->an.yvt_mi_init = -1;
  c->an.yvt_mi_init_mi = -1;
  int n = nt->count > 0 ? nt->count : 1;
  comp_resize_node_arrays(c, n);
  for (int k = 0; k < CORE_N; k++) c->core_cls[k] = -1;
  comp_node_pbases(c);
  comp_node_ords(c);   /* the parsed nodes, before any rewrite */
  comp_name_locals(c, 0);   /* each local of a block, lambda or class body by its slot, tagged as the nodes are */
  nt_track_origins((NodeTable *)nt);   /* the appended ones, by origin */
  return c;
}

/* The number a name the compiler invents from a node carries (`__fwdc_12`,
   `__cap_12_x`), in place of the node id. The builtins are spliced into the
   source ahead of the program, so every node a builtin gained or lost moved
   the id of every node after it, and with it a name in programs that never
   call that builtin. A program node is numbered by its place in table order
   among the program's nodes. A node the parser stamped as spliced from
   builtins/ (`node_bi`, which a clone carries along) is numbered by its place
   among the nodes of its base, the builtin method it sits in, so an edit to
   one builtin method renames nothing outside it. A program node counts the
   same way within the def, class or module it is in (comp_node_pbases), so
   an edit to one method renames nothing in another; a node outside every
   def and class counts within its file (the entry's among the program's
   such nodes, a required file's within the file's root). A node a
   rewrite appends is named after its origin instead (appended_tag). */
static void bi_base_reserve(Compiler *c, int b) {
  if (b < c->ntag.bi_base_cap) return;
  int cap = c->ntag.bi_base_cap ? c->ntag.bi_base_cap : 64;
  while (cap <= b) cap *= 2;
  int *gc = sp_xrealloc(c->ntag.bi_base_cnt, sizeof(int) * (size_t)cap);
  char **gk = sp_xrealloc(c->ntag.bi_base_key, sizeof(char *) * (size_t)cap);
  for (int j = c->ntag.bi_base_cap; j < cap; j++) { gc[j] = 0; gk[j] = NULL; }
  c->ntag.bi_base_cnt = gc; c->ntag.bi_base_key = gk; c->ntag.bi_base_cap = cap;
}

/* A C-safe spelling of `nm` of at most `max` characters, into key; returns
   the length the whole spelling takes, so a larger one says it was cut. */
static size_t key_spell(char *key, size_t max, size_t o, const char *nm) {
  size_t whole = o;
  for (const char *q = nm; *q; q++) {
    if ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_') {
      if (o == whole && o < max) key[o++] = *q;
      whole++;
    } else {
      if (o == whole && o + 3 <= max) o += (size_t)snprintf(key + o, 4, "x%02x", (unsigned char)*q);
      whole += 3;
    }
  }
  key[o] = '\0';
  return whole;
}

/* How many times `key` has been given to a program base before this one:
   a reopened class, a method defined twice. */
static int pbase_key_count(Compiler *c, const char *key) {
  if (c->ntag.pbase_key_slots == 0 || (c->ntag.pbase_key_n + 1) * 2 > c->ntag.pbase_key_slots) {
    int ns = c->ntag.pbase_key_slots ? c->ntag.pbase_key_slots * 2 : 1024;
    char **nk = sp_xcalloc((size_t)ns, sizeof(char *));
    int *nc = sp_xcalloc((size_t)ns, sizeof(int));
    for (int i = 0; i < c->ntag.pbase_key_slots; i++) {
      if (!c->ntag.pbase_keys[i]) continue;
      unsigned h = sp_strhash(c->ntag.pbase_keys[i]);
      int j = (int)(h & (unsigned)(ns - 1));
      while (nk[j]) j = (j + 1) & (ns - 1);
      nk[j] = c->ntag.pbase_keys[i]; nc[j] = c->ntag.pbase_key_cnt[i];
    }
    free(c->ntag.pbase_keys); free(c->ntag.pbase_key_cnt);
    c->ntag.pbase_keys = nk; c->ntag.pbase_key_cnt = nc; c->ntag.pbase_key_slots = ns;
  }
  unsigned h = sp_strhash(key);
  int j = (int)(h & (unsigned)(c->ntag.pbase_key_slots - 1));
  while (c->ntag.pbase_keys[j]) {
    if (!strcmp(c->ntag.pbase_keys[j], key)) return c->ntag.pbase_key_cnt[j]++;
    j = (j + 1) & (c->ntag.pbase_key_slots - 1);
  }
  c->ntag.pbase_keys[j] = sp_xstrdup(key); c->ntag.pbase_key_cnt[j] = 1;
  c->ntag.pbase_key_n++;
  return 0;
}

/* The program's bases and their keys: one walk of the parsed tree from the
   root. A def's key is its class's key and its name (`Model_label`,
   `Model_s_make` for a class method), a class's its name under its outer
   one, so two methods of one name in two classes never share a base. A key
   longer than 24 characters keeps its head and a hash of the whole; a key
   given twice (a reopened class, a redefinition) gets `_dN`. */
void comp_node_pbases(Compiler *c) {
  const NodeTable *nt = c->nt;
  int n = nt->count;
  c->ntag.pbase = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
  c->ntag.tbase = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
  /* -2 until walked: a top-level node's -1 then also says it was */
  for (int i = 0; i < n; i++) c->ntag.tbase[i] = -2;
  c->ntag.pbase_n = n;
  if (n <= 0) { c->ntag.pbase[0] = c->ntag.tbase[0] = -1; return; }
  int cap = n * 2;
  int *stack = sp_xmalloc(sizeof(int) * (size_t)cap);
  /* the tree from node 0 first (the entry file), then each other file's from
     its root (nt_root): a required file's tree hangs off no node of another,
     so its nodes were all numbered among the program's top-level ones and an
     edit to one file renamed every block local of every file after it. A
     required file's root is a base of its own (`f<file number>`), so its
     top-level nodes count within it; a def or class directly in it is keyed
     as one at the entry's top level is, without the file's key. pbase, which
     the analysis reads, keeps what the walk from node 0 alone gives (-1 for
     the other files' nodes); tbase is the base the tags count in. */
  int nf = nt->nfile_roots, reached0 = 0;
  for (int f = 0; f < (nf > 0 ? nf : 1); f++) {
    int r = f == 0 ? 0 : nt_root(nt, f);
    if (r < 0 || r >= n || c->ntag.tbase[r] != -2) continue;
    int sp = 0, root_base = -1;
    if (f > 0) {
      char key[32];
      snprintf(key, sizeof key, "f%d", f);
      int dup = pbase_key_count(c, key);
      char root[32];
      snprintf(root, sizeof root, "%s", key);
      while (dup) { snprintf(key, sizeof key, "%s_d%d", root, dup++); if (!pbase_key_count(c, key)) break; }
      bi_base_reserve(c, r);
      c->ntag.bi_base_key[r] = sp_xstrdup(key);
      root_base = r;
    }
    stack[sp++] = r; stack[sp++] = root_base;   /* node, base */
    comp_node_pbases_walk(c, stack, sp, &cap, &stack, root_base);
    if (f == 0) {
      reached0 = 1;
      for (int i = 0; i < n; i++) c->ntag.pbase[i] = c->ntag.tbase[i] == -2 ? -1 : c->ntag.tbase[i];
    }
  }
  if (!reached0) for (int i = 0; i < n; i++) c->ntag.pbase[i] = -1;
  free(stack);
  for (int i = 0; i < n; i++) if (c->ntag.tbase[i] == -2) c->ntag.tbase[i] = -1;   /* not reached: no base */
}

/* The walk of comp_node_pbases from the nodes on its stack: each node's base
   into tbase, each def and class a base keyed under its own (a file root,
   `froot`, lends no key). */
static void comp_node_pbases_walk(Compiler *c, int *stack, int sp, int *capp, int **stackp, int froot) {
  const NodeTable *nt = c->nt;
  int n = nt->count, cap = *capp;
  while (sp > 0) {
    int base = stack[--sp], k = stack[--sp];
    if (k < 0 || k >= n || c->ntag.tbase[k] != -2) continue;
    NodeKind kk = nt_kind(nt, k);
    int is_def = kk == NK_DefNode;
    int is_cls = nt_is_module_body_kind(kk);
    if ((is_def || is_cls) && nt_int(nt, k, "node_bi", 0) == 0) {
      /* the base's key, `_`, then the name after its length in the source
         (5Cloud_3sum, 2ax3f for a?): a name holds `_` and `x` too, no name
         starts with a digit, and the length tells an `x3f` spelled for one
         byte from three, so no two definitions spell one key */
      char key[128]; size_t o = 0;
      if (base >= 0 && base != froot && c->ntag.bi_base_key[base]) o = (size_t)snprintf(key, 64, "%s_", c->ntag.bi_base_key[base]);
      if (o > 63) o = 63;
      const char *nm = NULL;
      if (is_def) {
        nm = nt_str(nt, k, "name");
        if (nt_ref(nt, k, "receiver") >= 0) key[o++] = 's';
      }
      else if (kk == NK_SingletonClassNode) nm = "sclass";
      else {
        nm = class_def_key(c, k);
      }
      const char *nw = nm && *nm ? nm : nt_type(nt, k);
      char sp[64];
      /* cut at 60, the spelling can lose all that tells two names apart */
      int cut = key_spell(sp, 60, 0, nw) > 60;
      /* an escaped byte in a name that also holds a literal `x` can spell
         like another name of its length (éxc3xa9 and xc3xa9é both spell
         xc3xa9xc3xa9): the key then takes a hash of the name itself */
      int odd = nw[strspn(nw, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")] && strchr(nw, 'x');
      o += (size_t)snprintf(key + o, sizeof key - o, "%zu%s", strlen(nw), sp);
      if (o > 24 || odd) {
        unsigned h = 2166136261u;
        for (const char *q = key; *q; q++) h = (h ^ (unsigned char)*q) * 16777619u;
        if (cut || odd) for (const char *q = nw; *q; q++) h = (h ^ (unsigned char)*q) * 16777619u;
        if (o > 15) o = 15;
        snprintf(key + o, sizeof key - o, "_%08x", h);
      }
      int dup = pbase_key_count(c, key);
      if (dup) {
        /* the whole key (at most 24 here) and a `_dN` no key has taken */
        char root[sizeof key];
        snprintf(root, sizeof root, "%s", key);
        do snprintf(key, sizeof key, "%s_d%d", root, dup++);
        while (pbase_key_count(c, key));
      }
      bi_base_reserve(c, k);
      c->ntag.bi_base_key[k] = sp_xstrdup(key);
      base = k;
    }
    c->ntag.tbase[k] = base;
    /* a child two nodes share is pushed by each */
    int nr = nt_num_refs(nt, k), na = nt_num_arrs(nt, k), need = nr;
    for (int i = 0; i < na; i++) { int cnt = 0; nt_arr_at(nt, k, i, &cnt); need += cnt; }
    if (sp + need * 2 > cap) {
      while (sp + need * 2 > cap) cap *= 2;
      stack = sp_xrealloc(stack, sizeof(int) * (size_t)cap);
      *stackp = stack; *capp = cap;
    }
    for (int i = nr - 1; i >= 0; i--) { int r = nt_ref_at(nt, k, i); if (r >= 0 && r < n) { stack[sp++] = r; stack[sp++] = base; } }
    for (int i = na - 1; i >= 0; i--) {
      int cnt = 0; const int *ids = nt_arr_at(nt, k, i, &cnt);
      for (int j = cnt - 1; j >= 0; j--) if (ids[j] >= 0 && ids[j] < n) { stack[sp++] = ids[j]; stack[sp++] = base; }
    }
  }
}

static void comp_node_base_key(Compiler *c, int b) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, b, "name");
  if (!nm || !*nm) nm = nt_type(nt, b) ? nt_type(nt, b) : "node";
  /* a C-safe spelling of at most 24 characters, so the names stay short */
  char key[40]; size_t o = 0;
  for (const char *q = nm; *q && o < 24; q++) {
    if ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_')
      key[o++] = *q;
    else if (o + 3 <= 24) o += (size_t)snprintf(key + o, 4, "x%02x", (unsigned char)*q);
    else break;
  }
  key[o] = '\0';
  /* a second base of the same name (a reopened module, a method defined
     twice) is told apart by how many came before it */
  int dup = 0;
  for (int k = 0; k < b; k++)
    if (c->ntag.bi_base_key[k] && !strncmp(c->ntag.bi_base_key[k], key, o) &&
        (c->ntag.bi_base_key[k][o] == '\0' || !strncmp(c->ntag.bi_base_key[k] + o, "_d", 2))) dup++;
  if (dup) snprintf(key + o, sizeof key - o, "_d%d", dup);
  c->ntag.bi_base_key[b] = sp_xstrdup(key);
}

/* The base a parsed node counts in, or -1 for a program node outside every
   def and class: its builtin stamp, or its program base. */
static int comp_node_base(Compiler *c, int k) {
  const NodeTable *nt = c->nt;
  int b = (int)nt_int(nt, k, "node_bi", 0) - 1;
  if (b < 0 && k < c->ntag.pbase_n) b = c->ntag.tbase[k];
  return b >= 0 && b < nt->count ? b : -1;
}

/* The parsed nodes, numbered in table order when the compiler is made */
static void comp_node_ords(Compiler *c) {
  int n = c->nt->count;
  c->ntag.ord = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
  c->ntag.base = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
  for (int k = 0; k < n; k++) {
    int b = comp_node_base(c, k);
    c->ntag.base[k] = b;
    if (b < 0) { c->ntag.ord[k] = c->ntag.ord_prog++ << 1; continue; }
    bi_base_reserve(c, b);
    if (!c->ntag.bi_base_key[b]) comp_node_base_key(c, b);
    c->ntag.ord[k] = (c->ntag.bi_base_cnt[b]++ << 1) | 1;
  }
  c->ntag.ord_parsed = n;
}

/* A subtree of a parsed snippet imported into the program (nt_import_subtree), its locals named by their scope. */
int comp_import_subtree(Compiler *c, const NodeTable *src, int root) {
  return comp_import_subtree_from(c, src, root, -1, 0, 0);
}
/* ...the subtree's root given its origin (`from`, how, a) before its locals
   are named: a name invented for a node without one takes the next free
   number, in the order the nodes are asked, so a root linked only after its
   locals are named (a grafted text's statement) is named by what made it. */
int comp_import_subtree_from(Compiler *c, const NodeTable *src, int root, int from, char how, int a) {
  NodeTable *nt = (NodeTable *)c->nt;
  int first = nt->count, id = nt_import_subtree(nt, src, root);
  if (id >= 0 && from >= 0) nt_origin_set(nt, id, from, how, a);
  if (id >= 0) comp_name_locals(c, first);
  return id;
}
static int decl_is_frame_root(const NodeTable *nt, int d) {
  NodeKind k = nt_kind(nt, d);
  return k == NK_ProgramNode || k == NK_DefNode || nt_int(nt, d, "frame_root", 0);   /* (a define_method block, a method's body: nt_rekey_scope) */
}
/* Does a node of kind k bind or read a local variable (a write, read, parameter or block-local)? */
static int comp_is_local_node(NodeKind k) {
  return comp_is_local_write(k) || k == NK_LocalVariableReadNode || k == NK_RequiredParameterNode ||
         k == NK_OptionalParameterNode || k == NK_RestParameterNode || k == NK_BlockParameterNode ||
         k == NK_KeywordRestParameterNode || k == NK_RequiredKeywordParameterNode ||
         k == NK_OptionalKeywordParameterNode || k == NK_BlockLocalVariableNode;
}
/* The nodes from `from` on that bind or read a local variable name it by the scope that declares it. The bridge
   wrote the names as the program did and each node's `decl`; a local of a scope that is no frame root (a block,
   lambda, class or module body; the roots are the program and a def) takes `B<n>_<tag of its scope>_<written>`
   (nt_slot_name), the name written kept as `wname`. So do the scope's own `locals` and the `_1`.. names of a
   numbered-parameters node (a lambda's on the lambda). A name is then one variable wherever a pass sees it,
   before any of them runs; a snippet's nodes, appended since, are named the same way (sce_graft). */
void comp_name_locals(Compiler *c, int from) {
  NodeTable *nt = (NodeTable *)c->nt;
  for (int id = from; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (nt_kind(nt, id) == NK_NONE) continue;
    if (comp_is_local_node(k)) {
      int d = (int)nt_int(nt, id, "decl", -1);
      const char *w = nt_str(nt, id, "name");
      if (d < 0 || !w || nt_str(nt, id, "wname") || decl_is_frame_root(nt, d)) continue;
      char *wr = sp_xstrdup(w);
      nt_node_set_str(nt, id, "wname", wr);
      nt_node_set_str(nt, id, "name", nt_slot_name(nt, wr, comp_node_tag(c, d)));
      free(wr);
    }
    else if (nt_str(nt, id, "dead_locals") && nt_int(nt, id, "decl", -1) >= 0 &&
             !decl_is_frame_root(nt, (int)nt_int(nt, id, "decl", -1))) {
      /* the locals a pruned branch wrote (spinel_parse.c) are the scope's: by their slots */
      int d = (int)nt_int(nt, id, "decl", -1);
      const char *tag = comp_node_tag(c, d);
      char *dl = strdup(nt_str(nt, id, "dead_locals")), *out = NULL;
      size_t cap = strlen(nt_str(nt, id, "dead_locals")) * 2 + strlen(tag) * 8 + 64, ol = 0;
      if (dl) out = sp_xmalloc(cap);
      if (!dl || !out) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
      out[0] = 0;
      for (char *p = dl, *sv = NULL, *nm = strtok_r(p, ",", &sv); nm; nm = strtok_r(NULL, ",", &sv)) {
        const char *slot = nt_slot_written(nt, nm) ? nm : nt_slot_name(nt, nm, tag);
        size_t sl = strlen(slot), need = ol + (ol ? 1 : 0) + sl + 1;
        if (need > cap) { cap = need * 2; out = realloc(out, cap); if (!out) exit(1); }
        if (ol) out[ol++] = ',';
        memcpy(out + ol, slot, sl);
        ol += sl;
        out[ol] = '\0';
      }
      nt_node_set_str(nt, id, "dead_locals", out);
      free(dl); free(out);
    }
    if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_ClassNode || k == NK_ModuleNode) {
      int n = 0;
      const char *const *ls = nt_scope_locals(nt, id, &n);
      char *tag = n > 0 || nt_is_block_kind(k) ? sp_xstrdup(comp_node_tag(c, id)) : NULL;
      if (n > 0) {   /* each entry on its own: a list may hold slots (an import's) beside written names */
        const char **out = sp_xmalloc((size_t)n * sizeof *out);
        for (int i = 0; i < n; i++) out[i] = nt_slot_written(nt, ls[i]) ? ls[i] : nt_slot_name(nt, ls[i], tag);
        nt_scope_locals_set(nt, id, out, n);
        free(out);
      }
      int np = -1, max = 0;
      if (k == NK_LambdaNode) { np = id; max = (int)nt_int(nt, id, "numbered_max", 0); }
      else if (k == NK_BlockNode) {
        int pn = nt_ref(nt, id, "parameters");
        if (pn >= 0 && nt_kind(nt, pn) == NK_NumberedParametersNode) { np = pn; max = (int)nt_int(nt, pn, "maximum", 0); }
      }
      for (int q = 1; np >= 0 && q <= max && q <= 9; q++) {
        char key[8], w2[8];
        snprintf(key, sizeof key, "n%d", q); snprintf(w2, sizeof w2, "_%d", q);
        nt_node_set_str(nt, np, key, nt_slot_name(nt, w2, tag));
      }
      free(tag);
    }
  }
}

/* A parsed node's tag: "12" for a program node outside every def and class,
   "p5Model_5label_3" for one in a method (its base's key and its number
   there), and for a builtin's "q", its method's name and its number there
   ("qmin_by_12"), so no two name the same thing. */
static void parsed_tag(Compiler *c, int id, char *t, size_t n) {
  int v = id >= 0 && id < c->ntag.ord_parsed ? c->ntag.ord[id] : 0;
  int base = (v & 1) ? c->ntag.base[id] : -1;
  if (base >= 0 && base < c->ntag.bi_base_cap && c->ntag.bi_base_key[base])
    snprintf(t, n, "%c%s_%d", nt_int(c->nt, base, "node_bi", 0) > 0 ? 'q' : 'p', c->ntag.bi_base_key[base], v >> 1);
  else snprintf(t, n, "%d", v >> 1);
}

/* An appended node's tag: its origin's (nt_origin), the step from there,
   the pass that appended it in four characters (a hash of its name, "0000"
   for none) and which of that pass's nodes of this origin it is:
   "qcount_34c3e822" for desugar_builtins' second copy of count's node 34,
   "12r1p3e821" for its first node first linked as node 12's second ref,
   "12a0p3e823" for its third first linked in node 12's first array. The
   text is a function of where the node came from and of which pass made
   it, so neither the order passes run and append nodes in nor the order
   names are asked in moves it. One past 32 characters keeps its head and a
   hash of the whole, as a long base key does, and one another node already
   has takes `dN`. A node linked nowhere when it is named has no origin and
   is numbered by when it is asked ("u4"). */
static const char *appended_tag(Compiler *c, int id, int depth) {
  int i = id - c->ntag.ord_parsed;
  if (i >= c->ntag.tag_cap) {
    int cap = c->ntag.tag_cap ? c->ntag.tag_cap : 256;
    while (cap <= i) cap *= 2;
    char **g = sp_xrealloc(c->ntag.tag, sizeof(char *) * (size_t)cap);
    for (int k = c->ntag.tag_cap; k < cap; k++) g[k] = NULL;
    c->ntag.tag = g; c->ntag.tag_cap = cap;
  }
  if (c->ntag.tag[i]) return c->ntag.tag[i];
  c->ntag.tag[i] = "";   /* in progress: an origin that leads back here has none */
  char t[256], ft[64], pid[5], how = 0;
  int a = 0, k = 0;
  unsigned pass = 0;
  int from = depth < 64 ? nt_origin(c->nt, id, &how, &a, &pass, &k) : -1;
  const char *f = NULL;
  if (from >= 0 && from < c->ntag.ord_parsed) { parsed_tag(c, from, ft, sizeof ft); f = ft; }
  else if (from >= 0) f = appended_tag(c, from, depth + 1);
  unsigned pv = pass ? 1 + pass % (36u * 36 * 36 * 36 - 1) : 0;
  for (int q = 3; q >= 0; q--, pv /= 36) pid[q] = "0123456789abcdefghijklmnopqrstuvwxyz"[pv % 36];
  pid[4] = 0;
  if (!f || !*f) snprintf(t, sizeof t, "u%d", c->ntag.tag_lost++);
  else if (how == 'c') snprintf(t, sizeof t, "%sc%s%d", f, pid, k);
  else snprintf(t, sizeof t, "%s%c%dp%s%d", f, how, a, pid, k);
  if (strlen(t) > 32) {
    unsigned h = sp_strhash(t);
    snprintf(t + 20, sizeof t - 20, "h%08x", h);
  }
  int dup = pbase_key_count(c, t);
  if (dup) { size_t o = strlen(t); snprintf(t + o, sizeof t - o, "d%d", dup); }
  c->ntag.tag[i] = sp_xstrdup(t);
  return c->ntag.tag[i];
}

/* The text a name the compiler invents from node `id` carries. A parsed
   node's lives until eight more have been asked for, an appended node's
   as long as the compiler. */
const char *comp_node_tag(Compiler *c, int id) {
  if (id >= c->ntag.ord_parsed && id < c->nt->count) return appended_tag(c, id, 0);
  char *t = c->ntag.tag_ring[c->ntag.tag_next++ & 7];
  parsed_tag(c, id, t, sizeof c->ntag.tag_ring[0]);
  return t;
}

/* SPINEL_TAG_CHECK=1: are the tags distinct? Every name the compiler
   invents from a node (a block's local, a temporary of a desugar pass) is
   unique in its scope because no two nodes share a tag; a name a pass
   reads back by its spelling would then name another node's value. Each
   parsed node's tag and each appended node's named so far (after the C is
   made, every one a name was made from), one set: the count of each kind
   and of the tags given twice, the first few spelled, on stderr. */
void comp_node_tag_check(Compiler *c) {
  int np = c->ntag.ord_parsed, na = 0;
  for (int i = 0; i < c->ntag.tag_cap; i++) if (c->ntag.tag[i] && *c->ntag.tag[i]) na++;
  int slots = 1024;
  while (slots < (np + na) * 2) slots *= 2;
  char **set = sp_xcalloc((size_t)slots, sizeof(char *));
  int *who = sp_xcalloc((size_t)slots, sizeof(int));
  int dups = 0;
  for (int pass = 0; pass < 2; pass++) {
    int n = pass ? c->ntag.tag_cap : np;
    for (int i = 0; i < n; i++) {
      char t[64];
      const char *tag;
      if (pass) { tag = c->ntag.tag[i]; if (!tag || !*tag) continue; }
      else { parsed_tag(c, i, t, sizeof t); tag = t; }
      int id = pass ? c->ntag.ord_parsed + i : i;
      unsigned j = sp_strhash(tag) & (unsigned)(slots - 1);
      while (set[j] && strcmp(set[j], tag)) j = (j + 1) & (unsigned)(slots - 1);
      if (set[j]) {
        if (dups++ < 10) fprintf(stderr, "spinel-tag-check: tag %s of node %d and of node %d\n", tag, who[j], id);
        continue;
      }
      set[j] = sp_xstrdup(tag); who[j] = id;
    }
  }
  fprintf(stderr, "spinel-tag-check: parsed=%d appended=%d duplicates=%d\n", np, na, dups);
  for (int j = 0; j < slots; j++) free(set[j]);
  free(set); free(who);
}

/* Resize the per-node arrays after the node table grew (e.g. an AST subtree
   was cloned). New entries default to TY_UNKNOWN / scope 0. */
void comp_grow_node_arrays(Compiler *c) {
  comp_resize_node_arrays(c, c->nt->count);
}

static void free_str_vec(char **v, int n) {
  if (!v) return;
  for (int i = 0; i < n; i++) free(v[i]);
  free(v);
}
static void free_lv_vec(LocalVar *v, int n) {
  if (!v) return;
  for (int i = 0; i < n; i++) {
    free(v[i].name);
    free(v[i].wname);
    free(v[i].ctr_sites);
  }
  free(v);
}
/* Single source of truth for ClassInfo's per-ivar parallel arrays
   (TY_UNKNOWN == 0). Shared by comp_ivar_intern(), ivar_entry_swap(), and
   comp_class_free() so growth, swapping, and teardown cannot drift. */
#define CLASS_IVAR_ARRAYS(X) \
  X(ivar_types,               TyKind) \
  X(ivar_int_table,           unsigned char) \
  X(ivar_oa_type,             TyKind) \
  X(ivar_oa_seed,             int) \
  X(ivar_oa_conflict,         unsigned char) \
  X(ivar_nullable_int,        unsigned char) \
  X(ivar_nullable_int_elem,   unsigned char) \
  X(ivar_arr_elem_arr_or_nil, unsigned char) \
  X(ivar_alias_wide,          unsigned char) \
  X(ivar_side,                unsigned char)

static void comp_class_free(ClassInfo *ci) {
  free(ci->name);
  free(ci->c_name);
  free(ci->ruby_name_cache);
  free(ci->c_struct);
  free(ci->native_free);
  free(ci->native_sub_header);
  free(ci->native_sub_scan);
  free_str_vec(ci->ivars, ci->nivars);
#define FREE_IVAR_ARR(f, T) free((T *)ci->f);
  CLASS_IVAR_ARRAYS(FREE_IVAR_ARR)
#undef FREE_IVAR_ARR
  free(ci->ivars_ix.slot);
  free(ci->ivar_obj_may_nil);
  free(ci->ivar_elem_may_nil);
  free_str_vec(ci->rbs_pin_ivars, ci->n_rbs_pin_ivars);
  free_str_vec(ci->rbs_nil_ivars, ci->n_rbs_nil_ivars);
  free_str_vec(ci->rbs_orig_ivars, ci->n_rbs_orig_ivars);
  free(ci->rbs_orig_ivar_types);
  free(ci->rbs_orig_ivar_cls);
  free(ci->rbs_orig_ivar_parsed);
  free_str_vec(ci->cvars, ci->ncvars);
  free((TyKind *)ci->cvar_types);
  free(ci->cvar_nullable_int);
  free(ci->cvar_nullable_int_elem);
  free_str_vec(ci->readers, ci->nreaders); free(ci->readers_ix.slot);
  free_str_vec(ci->own_readers, ci->nown_readers); free(ci->own_readers_ix.slot);
  free_str_vec(ci->writers, ci->nwriters); free(ci->writers_ix.slot);
  free_str_vec(ci->undefs, ci->nundefs);
  free_str_vec(ci->mod_undefs, ci->nmod_undefs);
  free(ci->inherited_mods);
  free_str_vec(ci->removes, ci->nremoves);
  free_str_vec(ci->vis_names, ci->nvis); free(ci->vis_kinds); free(ci->vis_ix);
  free_str_vec(ci->cm_vis_names, ci->ncm_vis); free(ci->cm_vis_kinds);
  free_str_vec(ci->xcm_vis_names, ci->nxcm_vis); free(ci->xcm_vis_kinds); free(ci->xcm_vis_ix);
  free_str_vec(ci->sg_readers, ci->nsg_readers);
  free_str_vec(ci->sg_writers, ci->nsg_writers);
  free_str_vec(ci->sg_civ, ci->nsg_civ);
  free_str_vec(ci->sg_inh, ci->nsg_inh);
  free_str_vec(ci->sg_decl, ci->nsg_decl); free(ci->sg_decl_node);
  free_str_vec(ci->alias_new, ci->naliases);
  free_str_vec(ci->alias_old, ci->naliases);
  free(ci->alias_cls); free(ci->alias_node); free(ci->alias_sg); free(ci->alias_builtin);
  free_str_vec(ci->prep_from, ci->nprep_chain);
  free_str_vec(ci->prep_to, ci->nprep_chain);
  free(ci->included_mods); free(ci->prepended_mods); free(ci->extended_mods);
  free_str_vec(ci->included_mod_names, ci->nincluded_mod_names);
}
static void comp_static_caches_free(Compiler *c);
int (*sp_yield_site_type_hook)(const Compiler *c, int id, TyKind *out) = NULL;
int g_scopes_settled = 0;
const char *g_ext_init_name = NULL;
const char *g_ext_entries = NULL;
const char *g_ext_classes = NULL;      /* --ext-class: classes whose instance methods the library exports by name */
static unsigned char *g_breopen;
static int g_breopen_n = -1;
static unsigned g_breopen_gen, g_breopen_pgen;
static const Compiler *g_breopen_c;
static unsigned char *g_excsub;
static int g_excsub_n = -1;
static unsigned g_excsub_gen;
static const Compiler *g_excsub_c;

static void (*g_comp_cleanups[16])(Compiler *);
static int g_ncomp_cleanups = 0;

void comp_register_cleanup(void (*fn)(Compiler *)) {
  if (!fn) return;
  for (int i = 0; i < g_ncomp_cleanups; i++)
    if (g_comp_cleanups[i] == fn) return;
  if (g_ncomp_cleanups < 16) g_comp_cleanups[g_ncomp_cleanups++] = fn;
}

void comp_free(Compiler *c) {
  if (!c) return;
  mtab_report(c);   /* (--method-table-check: the end of the program) */
  mtab_free(c->mtab);
  comp_static_caches_free(c);
  psb_no_drop();   /* (a later Compiler may be at this one's address) */
  free(c->exc_classes.flags);
  free(c->exc_classes.reopen);
  free(c->cvar_unset.names);
  free(c->cvar_written.names);
  for (int i = 0; i < g_ncomp_cleanups; i++) g_comp_cleanups[i](c);
  poll_plan_free(c);
  analyze_cls_caches_free(c);
  analyze_util_caches_free(c);
  an_new_call_idx_free(c);
  free(c->ts_site);
  free(c->hook_defs);
  for (int i = 0; i < 8; i++) free(c->mc_ring[i]);
  free_str_vec(c->rsc_names, c->n_rsc_names);
  for (int i = 0; i < c->n_cext_extensions; i++) { free(c->cext_extensions[i].name); free(c->cext_extensions[i].init);
    free_str_vec(c->cext_extensions[i].slot_names, c->cext_extensions[i].slots);
    free_str_vec(c->cext_extensions[i].constant_names, c->cext_extensions[i].constants);
    for (int k = 0; k < c->cext_extensions[i].nhost_paths; k++) free(c->cext_extensions[i].host_paths[k]);
    free(c->cext_extensions[i].host_paths); }
  free(c->cext_extensions);
  for (int i = 0; i < c->n_cext_stubs; i++) free(c->cext_stubs[i].key);
  free(c->cext_stubs);
  for (int i = 0; i < c->n_cext_classes; i++) free(c->cext_classes[i].path);
  free(c->cext_classes);
  dsn_free(c);
  for (int i = 0; i < c->enum_again.n; i++) free((char *)c->enum_again.key[i]);
  anh_free(&c->enum_again);
  order_facts_free(c);
  arm_facts_free(c);
  free(c->ie_map.cls); free(c->ie_map.nonobj); free(c->ie_map.own); free(c->ie_map.pending);
  free(c->ie_map.rb); free(c->ie_map.prm); free(c->ie_map.ccls);
  builtin_given_free(c);
  ic_free(c);
  cplan_to_ary_entries_free(c);
  free(c->bvi.held);
  c->bvi.held = NULL; c->bvi.held_cap = c->bvi.nheld = 0;
  yvt_free(c);
  free(c->shadow.tab);
  for (int i = 0; i < c->method_leaves.cap; i++) free(c->method_leaves.entries[i].leaves);
  free(c->method_leaves.entries);
  memset(&c->method_leaves, 0, sizeof c->method_leaves);
  pivs_facts_free(c);
  free(c->vs.head); free(c->vs.tail); free(c->vs.site); free(c->vs.var); free(c->vs.next); free(c->vs.kind);
  free(c->vs.rparent); free(c->vs.whead); free(c->vs.wnext);
  c->vs.head = c->vs.tail = c->vs.site = c->vs.var = c->vs.next = c->vs.rparent = NULL;
  c->vs.whead = c->vs.wnext = NULL;
  c->vs.kind = NULL;
  c->vs.count = c->vs.cap = 0;
  c->vs.built = 0;
  free(c->hdr_cp);
  c->hdr_cp = NULL; c->hdr_cp_n = 0;
  free(c->cbs_memo.ans);
  c->cbs_memo.ans = NULL; c->cbs_memo.ncls = 0;
  free(c->class_inherited);
  c->class_inherited = NULL; c->class_inherited_n = 0;
  free(c->lazy_hoist);
  c->lazy_hoist = NULL;
  c->lazy_hoist_n = 0;
  free(c->missing_order);
  c->missing_order = NULL;
  c->missing_order_n = 0;
  free(c->unrouted_warned);
  c->unrouted_warned = NULL;
  c->unrouted_warned_n = 0;
  free_str_vec(c->unrouted_sites, c->unrouted_nsites);
  c->unrouted_sites = NULL;
  c->unrouted_nsites = 0;
  free(c->hash_default_arg_memo);
  c->hash_default_arg_memo = NULL;
  free(c->blk_body_map);
  free_str_vec(c->pres.names, c->pres.n);
  free(c->pres.flags); free(c->pres.dyn); free(c->pres.obs);
  c->pres.obs = NULL; c->pres.obs_n = 0;
  free(c->pres.sup_site); free(c->pres.sup_own); free(c->pres.sup_sc);
  free(c->pres.reach_cls); free(c->pres.reach_sc); free(c->pres.reach_tab);
  free(c->pres.edge_from); free(c->pres.edge_to); free(c->pres.edge_pin);
  c->pres.sup_site = c->pres.sup_own = c->pres.sup_sc = NULL;
  c->pres.reach_cls = c->pres.reach_sc = NULL; c->pres.reach_tab = NULL;
  c->pres.edge_from = c->pres.edge_to = NULL; c->pres.edge_pin = NULL;
  c->pres.nsup = c->pres.csup = c->pres.nreach = c->pres.creach = 0;
  c->pres.nedge = c->pres.cedge = 0;
  ivar_order_forget(c);
  ivs_index_free(c);
  free(c->splat_views); c->splat_views = NULL; c->nsplat_views = 0;
  for (int i = 0; i < c->nver_entries; i++) free(c->ver_entries[i].name);
  free(c->ver_entries); c->ver_entries = NULL; c->nver_entries = 0;
  free(c->ver_scope_entry); c->ver_scope_entry = NULL;
  free(c->ver_scope_next); c->ver_scope_next = NULL;
  free(c->ver_scope_face); c->ver_scope_face = NULL; c->ver_scope_face_n = c->ver_scope_face_ns = 0;
  ver_memo_drop(c);
  for (int i = 0; i < c->nver_late; i++) free(c->ver_late[i].name);
  free(c->ver_late); c->ver_late = NULL; c->nver_late = 0;
  for (int i = 0; i < c->nmm_late; i++) free(c->mm_late[i].l.name);
  free(c->mm_late); c->mm_late = NULL; c->nmm_late = c->cap_mm_late = 0;
  ver_hold_free(c);
  ver_active_free(c);
  name_owners_free(c);
  main_chain_free(c);
  ver_chain_free(c);
  new_inits_free(c);
  new_sites_free(c);
  attr_facts_free(c);
  exc_writers_free(c);
  exc_responds_free(c);
  exc_order_free(c);
  free(c->ver_ix); free(c->ver_ix_next); free(c->ver_names); free(c->ver_names_next); free(c->ver_init_cls);
  c->ver_ix = c->ver_ix_next = c->ver_names = c->ver_names_next = NULL; c->ver_init_cls = NULL;
  c->ver_ix_nb = 0; c->ver_ix_n = c->ver_init_ncls = 0;
  free(c->ver_pins); c->ver_pins = NULL; c->nver_pins = 0;
  free(c->ver_pin_bits); c->ver_pin_bits = NULL; c->ver_pin_bits_cap = 0;
  free(c->presence_reads); c->presence_reads = NULL; c->npresence_reads = c->presence_reads_cap = 0;
  free(c->ver_cell_dropped); c->ver_cell_dropped = NULL; c->nver_cell_dropped = 0;
  free(c->top_self_marks); c->top_self_marks = NULL; c->top_self_stamp = 0;
  free(c->ver_vis_after); c->ver_vis_after = NULL; c->nver_vis_after = 0;
  free(c->ver_kern_after); c->ver_kern_after = NULL; c->nver_kern_after = c->ver_kern_made = 0;
  free(c->ver_kern_has); c->ver_kern_has = NULL;
  for (int i = 0; i < c->nver_guards; i++) {
    free(c->ver_guards[i].name);
    free(c->ver_guards[i].hook);
  }
  free(c->ver_guards); c->ver_guards = NULL; c->nver_guards = 0;
  for (int i = 0; i < c->nver_vis_reads; i++) free(c->ver_vis_reads[i].name);
  free(c->ver_vis_reads); c->ver_vis_reads = NULL; c->nver_vis_reads = c->ver_vis_read_new = 0;
  free(c->ver_vis_call_cell); c->ver_vis_call_cell = NULL; c->ver_vis_call_cap = 0;
  free(c->ver_vis_scope_mark); c->ver_vis_scope_mark = NULL; c->ver_vis_scope_cap = 0;
  free(c->ver_vis_hist_seen); c->ver_vis_hist_seen = NULL; c->ver_vis_hist_cap = 0; c->ver_vis_guard_stamp = 0;
  free_str_vec(c->def_asked, c->ndef_asked);
  c->def_asked = NULL; c->ndef_asked = c->cdef_asked = 0;
  c->pres.names = NULL; c->pres.flags = NULL; c->pres.n = c->pres.cap = 0;
  c->pres.dyn = NULL; c->pres.ndyn = c->pres.cdyn = 0;
  c->pres.removes_any = c->pres.removes_unbounded = 0;
  free(c->nil_fact);
  free(c->unset_key_lit);
  free(c->nil_elem_fact);
  free(c->scope_may_raise);
  free(c->node_elide_setjmp);
  free(c->cls_fact); cls_pool_free(c->cls_pool, c->ncls_pool); free(c->cls_bk_sub); free(c->cls_bk_sub_ok); cplan_send_owners_free(c); cplan_root_ahead_free(c); cplan_memo_free(c); attr_call_index_free(c); ivar_walk_memo_free(c); slot_write_index_free(c); container_memo_free(c); an_psb_idx_free(c);
  for (int i = 0; i < c->nbmt_cls; i++) free(c->bmt_cls[i].name);
  free(c->bmt_cls); c->bmt_cls = NULL; c->nbmt_cls = 0;
  free(c->send_param_memo);
  free(c->ntag.ord); free(c->ntag.base); free(c->ntag.pbase); free(c->ntag.tbase);
  for (int k = 0; k < c->ntag.tag_cap; k++) if (c->ntag.tag[k] && *c->ntag.tag[k]) free(c->ntag.tag[k]);
  free(c->ntag.tag);
  free_str_vec(c->ntag.pbase_keys, c->ntag.pbase_key_slots); free(c->ntag.pbase_key_cnt);
  free_str_vec(c->ntag.bi_base_key, c->ntag.bi_base_cap); free(c->ntag.bi_base_cnt);
  c->blk_body_map = NULL; c->blk_body_map_n = 0;
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    free(sc->name);
    free(sc->c_name);
    free(sc->alias_of);
    free(sc->shadow_user);
    free(sc->blk_param);
    free(sc->env_names);
    free_lv_vec(sc->locals, sc->nlocals);
    free(sc->lidx);
    free_str_vec(sc->pnames, sc->nparams);
    free(sc->pdefault);
    free(sc->entry_arms);
  }
  free(c->scopes);
  free(c->scope_super_facts);
  free(c->def_oldest);
  free(c->def_newest);
  free(c->def_older);
  free(c->def_newer);
  free(c->def_owners.kd); free(c->def_owners.kc); free(c->def_owners.head); free(c->def_owners.tail); free(c->def_owners.next);
  free(c->shadow_copies);
  free(c->file_scope);
  free(c->file_tops_has);
  free(c->load_sets_flag);
  elab_free(c);
  free_str_vec(c->symbols, c->nsymbols);
  free(c->symbol_lens);
  for (int i = 0; i < c->nclasses; i++) comp_class_free(&c->classes[i]);
  free(c->classes);
  free(c->capt_names);
  free(c->capt_open);
  free(c->anon_struct_ids);
  free(c->class_head);
  free(c->class_next);
  free(c->class_def_head);
  free(c->class_def_next);
  free(c->class_cname_slots);
  free(c->cls_value);
  free(c->cls_nonval);
  free_lv_vec(c->gvars, c->ngvars);
  free_str_vec(c->gvar_alias_from, c->ngvar_aliases);
  free_str_vec(c->gvar_alias_to, c->ngvar_aliases);
  free(c->gvar_ix);
  gvar_writes_free(c);
  const_pairs_free(c);
  free(c->mih.head);
  free(c->mih.first);
  free(c->mih.nodes);
  free(c->mih.calls);
  free(c->mih.bound);
  free(c->mih.arms);
  free_lv_vec(c->consts, c->nconsts);
  const_writes_free(c);
  free(c->toplevel_includes);
  free(c->toplevel_extends);
  free(c->ary_viewed);
  for (int i = 0; i < c->n_ffi_sources; i++) {
    free(c->ffi_sources[i].mod);
    free(c->ffi_sources[i].val);
  }
  free(c->ffi_sources);
  if (c->stmt_wr.names)
    for (int i = 0; i < c->stmt_wr.cap; i++) free(c->stmt_wr.names[i]);
  free(c->stmt_wr.names); free(c->stmt_wr.state); free(c->stmt_wr.mark);
  comp_free_node_arrays(c);
  free(c->cmp_reach);
  free(c->ctr_site_node); free(c->ctr_site_kind); free(c->ctr_site_kind_of);
  free(c->ctr_site_why_scope); free(c->ctr_site_why_node);
  free(c->oa_walked_node);
  free(c->oa_walked_kind);
  free(c->arr_want_ptr_ids);
  free(c->oa_buf.read_slot); free(c->oa_buf.call_ret);
  free(c->oa_buf.claimed); free(c->oa_buf.flags);
  free(c->lvw.head); free(c->lvw.next);
  free(c->lvws.head); free(c->lvws.next); free(c->lvws.ws); free(c->lvws.ws_sc);
  free(c->kind_ix.head); free(c->kind_ix.tail); free(c->kind_ix.next);
  free(c->scall.head); free(c->scall.next);
  free(c->bcall.head); free(c->bcall.next);
  free(c->ret_ix.head); free(c->ret_ix.next);
  free(c->yield_ix.head); free(c->yield_ix.next);
  free(c->cell_writes.w); free(c->cell_writes.seed); free(c->cell_writes.at);
  analyze_caches_free(c);
  an_rat_rw_free(c);
  analyze_infer_caches_free(c);
  analyze_scope_caches_free(c);
  analyze_desugar_caches_free(c);
  analyze_pass_caches_free(c);
  free(c);
}

static LocalVar *lv_find(LocalVar *arr, int n, const char *name) {
  for (int i = 0; i < n; i++) if (sp_streq(arr[i].name, name)) return &arr[i];
  return NULL;
}
static LocalVar *lv_add(LocalVar **arr, int *n, int *cap, const char *name) {
  LocalVar *lv;
  if (*n >= *cap) { *cap = *cap ? *cap * 2 : 8; *arr = sp_xrealloc(*arr, sizeof(LocalVar) * (size_t)*cap); }
  lv = &(*arr)[(*n)++];
  memset(lv, 0, sizeof(*lv));
  lv->name = sp_xstrdup(name);
  lv->owner = -1;     /* the program's, until a scope claims it (scope_local_intern) */
  *(TyKind *)&lv->type = TY_UNKNOWN;
  comp_touch_global_r(4);    /* a new slot is a change of the table */
  return lv;
}
static LocalVar *lv_intern(LocalVar **arr, int *n, int *cap, const char *name) {
  LocalVar *lv = lv_find(*arr, *n, name);
  return lv ? lv : lv_add(arr, n, cap, name);
}
/* The globals are found by name through an index of their slots: a slot in
   the table is its name's only one (comp_gvar_intern), and none is removed. */
static int gvar_probe(const Compiler *c, const char *name) {
  if (!c->gvar_ix || !name) return -1;
  unsigned mask = (unsigned)c->gvar_ix_cap - 1, j = sp_strhash(name) & mask;
  while (c->gvar_ix[j] >= 0 && !sp_streq(c->gvars[c->gvar_ix[j]].name, name)) j = (j + 1) & mask;
  return (int)j;
}
LocalVar *comp_gvar(Compiler *c, const char *name) {
  /* (as comp_const: a global's slot is the program's) */
  int j = gvar_probe(c, name);
  return j >= 0 && c->gvar_ix[j] >= 0 ? &c->gvars[c->gvar_ix[j]] : NULL;
}
LocalVar *comp_gvar_intern(Compiler *c, const char *name) {
  LocalVar *lv = comp_gvar(c, name);
  if (lv) return lv;
  lv = lv_add(&c->gvars, &c->ngvars, &c->cgvars, name);
  if (c->ngvars * 2 > c->gvar_ix_cap) {   /* the index grows with the table: rebuilt over every slot */
    int cap = c->gvar_ix_cap ? c->gvar_ix_cap * 2 : 64;
    free(c->gvar_ix);
    c->gvar_ix = sp_xmalloc(sizeof(int) * (size_t)cap);
    for (int i = 0; i < cap; i++) c->gvar_ix[i] = -1;
    c->gvar_ix_cap = cap;
    for (int i = 0; i < c->ngvars; i++) {
      unsigned j = sp_strhash(c->gvars[i].name) & (unsigned)(cap - 1);
      while (c->gvar_ix[j] >= 0) j = (j + 1) & (unsigned)(cap - 1);
      c->gvar_ix[j] = i;
    }
  }
  else {
    unsigned j = sp_strhash(name) & (unsigned)(c->gvar_ix_cap - 1);
    while (c->gvar_ix[j] >= 0) j = (j + 1) & (unsigned)(c->gvar_ix_cap - 1);
    c->gvar_ix[j] = c->ngvars - 1;
  }
  return &c->gvars[c->ngvars - 1];
}
const char *comp_resolve_gvar(Compiler *c, const char *name) {
  for (int i = 0; i < c->ngvar_aliases; i++)
    if (sp_streq(c->gvar_alias_from[i], name)) return c->gvar_alias_to[i];
  return name;
}
int comp_gvar_is_interp_flag(const char *name) {
  return name && (sp_streq(name, "VERBOSE") || sp_streq(name, "DEBUG"));
}
void comp_add_gvar_alias(Compiler *c, const char *from, const char *to) {
  for (int i = 0; i < c->ngvar_aliases; i++)
    if (sp_streq(c->gvar_alias_from[i], from)) return; /* already recorded */
  c->gvar_alias_from = sp_xrealloc(c->gvar_alias_from, sizeof(char*) * (size_t)(c->ngvar_aliases + 1));
  c->gvar_alias_to   = sp_xrealloc(c->gvar_alias_to,   sizeof(char*) * (size_t)(c->ngvar_aliases + 1));
  c->gvar_alias_from[c->ngvar_aliases] = sp_xstrdup(from);
  c->gvar_alias_to[c->ngvar_aliases]   = sp_xstrdup(to);
  c->ngvar_aliases++;
}
/* A typed constant write answers the value in its slot. A guarded class
   builder still has its separate placement rules. */
int comp_const_write_valued(const LocalVar *cv) {
  return cv && cv->type != TY_UNKNOWN && !cv->init_guarded;
}
/* A `klass::NM` read on a class value names whichever constant the runtime
   class owns: the one keyed "<c_name>__NM", or "<...>__<c_name>__NM" under an
   owner's qualified spelling. Asking each class meant walking every constant
   per class, classes x constants per read. Only a constant keyed "<...>__NM"
   can match, so those are listed once (ascending, in a malloc'd *out the
   caller frees), and each class looks among them. */
int comp_const_tail_cands(Compiler *c, const char *nm, int **out) {
  *out = NULL;
  if (!nm) return 0;
  size_t nl = strlen(nm);
  int n = 0, cap = 0;
  for (int i = 0; i < c->nconsts; i++) {
    const char *cn = c->consts[i].name;
    size_t l = strlen(cn);
    if (l < nl + 2 || strcmp(cn + l - nl, nm) != 0 || strncmp(cn + l - nl - 2, "__", 2) != 0) continue;
    if (n == cap) {
      cap = cap ? cap * 2 : 8;
      *out = sp_xrealloc(*out, sizeof(int) * (size_t)cap);
    }
    (*out)[n++] = i;
  }
  return n;
}
/* Class k's Ruby leaf name, for a name it prints: the leaf its header or
   constant write spells (`class Foo__Bar` inside `module M` is Foo__Bar,
   not Bar), when its key ends in that leaf; else the last part of its key
   ("M" for A__M). A top-level class's name is its leaf. */
const char *comp_class_ruby_leaf(const Compiler *c, int k) {
  const char *nm = c->classes[k].name;
  if (!nm || c->classes[k].enclosing_class < 0) return nm;
  const NodeTable *nt = c->nt;
  int dn = c->classes[k].def_node;
  /* the node that carries the name: a header's path, a builder write, or
     the target of a path write (`A::Foo__Bar = Class.new`) */
  int nn = dn >= 0 ? class_def_path(nt, dn) : -1;
  if (nn >= 0 && !nt_kind_is_constant(nt_kind(nt, nn)) && nt_kind(nt, nn) != NK_ConstantWriteNode) nn = -1;
  /* (a Struct.new or Data.define write is no builder there) */
  if (nn < 0 && dn >= 0 && nt_kind(nt, dn) == NK_ConstantWriteNode) nn = dn;
  if (nn < 0 && dn >= 0 && nt_kind(nt, dn) == NK_ConstantPathWriteNode) nn = nt_ref(nt, dn, "target");
  /* (a name elab_prov_apply qualified keeps the leaf written) */
  const char *src = nn >= 0 ? nt_str(nt, nn, "name") : NULL;
  if (src && strstr(src, "__")) {
    size_t l = strlen(nm), sl = strlen(src);
    if (l == sl && sp_streq(nm, src)) return nm;
    if (l > sl + 1 && sp_streq(nm + l - sl, src) && strncmp(nm + l - sl - 2, "__", 2) == 0) return nm + l - sl;
  }
  const char *leaf = nm;
  for (const char *q = leaf; (q = strstr(q, "__")) != NULL; q += 2) leaf = q + 2;
  return leaf;
}
/* Class k's leaf name, the last part of its key ("M" for A__M) */
static const char *class_key_leaf(const Compiler *c, int k) {
  const char *leaf = c->classes[k].name;
  if (leaf && c->classes[k].enclosing_class >= 0) for (const char *q = leaf; (q = strstr(q, "__")) != NULL; q += 2) leaf = q + 2;
  return leaf;
}
/* Class k's whole path as constant keys spell it (A__M for A::M, M for a
   top-level M): the leaves of k and of the classes it is written in. 0 when
   it does not fit or a name is missing. */
static int class_path_key(Compiler *c, int k, char *out, size_t cap) {
  const char *lv[32]; int nl = 0;
  for (int e = k; e >= 0 && e < c->nclasses; e = c->classes[e].enclosing_class) {
    const char *leaf = class_key_leaf(c, e);
    if (!leaf || nl == 32) return 0;
    lv[nl++] = leaf;
  }
  out[0] = 0;
  for (int i = nl - 1; i >= 0; i--) {
    size_t l = strlen(out);
    if (snprintf(out + l, cap - l, "%s%s", lv[i], i ? "__" : "") >= (int)(cap - l)) return 0;
  }
  return nl > 0;
}
/* Which class's whole path is key P (-1 for none): a table of every
   class's path, made again when classes are added or move. A hit is
   checked against the class's path as it is now. A class whose
   enclosing class is set after it is added (header_parent_encloses)
   moves it: comp_class_path_moved marks the table old. */
static struct { const ClassInfo *base; int n, cap; unsigned epoch; int *slot; } cpk_tab = { NULL, -1, 0, 0, NULL };
static unsigned cpk_epoch, cpk_moves;
void comp_class_path_moved(void) { cpk_epoch++; cpk_moves++; }
void comp_class_path_moved_at(int ci) { if (ci < cpk_tab.n) cpk_epoch++; cpk_moves++; }
unsigned comp_class_path_gen(void) { return cpk_moves; }
static void ruby_path_to_key(const char *path, char *out, size_t cap) {
  if (path[0] == ':' && path[1] == ':') path += 2;
  size_t j = 0;
  for (const char *p = path; *p && j + 2 < cap; ) {
    if (p[0] == ':' && p[1] == ':') { out[j++] = '_'; out[j++] = '_'; p += 2; }
    else out[j++] = *p++;
  }
  out[j] = 0;
}
static void cpk_insert_one(int *slot, int cap, const char *key, int k) {
  unsigned j = sp_strhash(key) & (unsigned)(cap - 1);
  while (slot[j] >= 0) {
    if (slot[j] == k) return;
    j = (j + 1) & (unsigned)(cap - 1);
  }
  slot[j] = k;
}
/* (a class no path of the program names) */
static int cpk_hidden(const Compiler *c, int k) {
  return c->classes[k].is_singleton_of || (c->object_standin > 0 && k == c->object_standin - 1) ||
         comp_basic_standin(c, k);
}
static void cpk_insert_class(Compiler *c, int k) {
  if (cpk_hidden(c, k)) return;
  char kp[512];
  int have_kp = class_path_key(c, k, kp, sizeof kp);
  if (have_kp) cpk_insert_one(cpk_tab.slot, cpk_tab.cap, kp, k);
  const char *rnc = c->classes[k].ruby_name_cache;
  if (rnc && *rnc) {
    char rk[512];
    ruby_path_to_key(rnc, rk, sizeof rk);
    if (rk[0] && (!have_kp || !sp_streq(rk, kp)))
      cpk_insert_one(cpk_tab.slot, cpk_tab.cap, rk, k);
  }
}
static void cpk_ensure(Compiler *c) {
  if (cpk_tab.base == c->classes && cpk_tab.epoch == cpk_epoch &&
      cpk_tab.n >= 0 && cpk_tab.n <= c->nclasses && c->nclasses * 4 <= cpk_tab.cap) {
    if (cpk_tab.n < c->nclasses) {
      for (int k = cpk_tab.n; k < c->nclasses; k++) cpk_insert_class(c, k);
      cpk_tab.n = c->nclasses;
    }
    return;
  }
  int cap = 64;
  while (cap < c->nclasses * 4) cap *= 2;
  free(cpk_tab.slot);
  cpk_tab.slot = sp_xmalloc(sizeof(int) * (size_t)cap);
  for (int i = 0; i < cap; i++) cpk_tab.slot[i] = -1;
  cpk_tab.base = c->classes; cpk_tab.n = c->nclasses; cpk_tab.cap = cap; cpk_tab.epoch = cpk_epoch;
  for (int k = 0; k < c->nclasses; k++) cpk_insert_class(c, k);
}
static int class_with_path_key(Compiler *c, const char *p) {
  cpk_ensure(c);
  for (unsigned j = sp_strhash(p) & (unsigned)(cpk_tab.cap - 1); cpk_tab.slot[j] >= 0; j = (j + 1) & (unsigned)(cpk_tab.cap - 1)) {
    char kp[512];
    int k = cpk_tab.slot[j];
    if (class_path_key(c, k, kp, sizeof kp) && sp_streq(kp, p)) return k;
  }
  return -1;
}
/* See compiler.h. */
int comp_class_at_ruby_path(Compiler *c, const char *path) {
  if (!path || !*path) return -1;
  if (path[0] == ':' && path[1] == ':') path += 2;   /* `::A::B` is A::B */
  /* a class written where its path is spelled out (`module A; class B`) by
     the key of its leaves; a class keyed with no enclosing link (a native
     class declared as "IO::Buffer", a class under a builtin) by the Ruby
     name it carries */
  char key[512];
  ruby_path_to_key(path, key, sizeof key);
  cpk_ensure(c);
  int fallback = -1;
  for (unsigned j = sp_strhash(key) & (unsigned)(cpk_tab.cap - 1); cpk_tab.slot[j] >= 0; j = (j + 1) & (unsigned)(cpk_tab.cap - 1)) {
    int k = cpk_tab.slot[j];
    if (cpk_hidden(c, k)) continue;
    char kp[512];
    if (class_path_key(c, k, kp, sizeof kp) && sp_streq(kp, key)) {
      const char *rn = class_ruby_name(c, k);
      if (rn && sp_streq(rn, path)) return k;
    }
    if ((fallback < 0 || k < fallback) && c->classes[k].ruby_name_cache &&
        sp_streq(c->classes[k].ruby_name_cache, path))
      fallback = k;
  }
  return fallback;
}
int comp_class_for_ext_entry(Compiler *c, const char *cls) {
  int ci2 = comp_class_at_ruby_path(c, cls);
  if (ci2 < 0 && cls && !strstr(cls, "::")) {
    for (int k = 0; k < c->nclasses && ci2 < 0; k++)
      if (c->classes[k].name && sp_streq(c->classes[k].name, cls)) ci2 = k;
  }
  if (ci2 < 0 && cls && !strstr(cls, "::")) {
    int hit = -1, nhits = 0;
    for (int k = 0; k < c->nclasses; k++) {
      const char *rn = class_ruby_name(c, k);
      const char *lf = rn ? strrchr(rn, ':') : NULL;
      lf = lf ? lf + 1 : rn;
      if (lf && sp_streq(lf, cls)) {
        hit = k;
        nhits++;
      }
    }
    if (nhits == 1) ci2 = hit;
  }
  return ci2;
}
/* The constant class k owns under NM (comp_const_tail_cands above), or -1:
   the one keyed by k's whole path (A__M__NM) first. Otherwise the first, in
   table order, whose key is "<c_name>__NM" or ends in "__<c_name>__NM"
   (a header written through an alias, `module AliasA::M2`, keys its
   constants by the alias), unless that key is another class's whole path
   (A__M__NM is A::M's, not a top-level M's). A key too long for the
   buffer is matched as it was before the list, against every constant. */
static int const_index_raw(Compiler *c, const char *name);
int comp_class_owned_const(Compiler *c, int k, const char *nm, const int *cands, int ncands) {
  const char *kn = c->classes[k].c_name;
  if (!kn || !nm) return -1;
  char kp[512], full[600];
  int have_kp = class_path_key(c, k, kp, sizeof kp);
  if (have_kp) {
    snprintf(full, sizeof full, "%s__%s", kp, nm);
    int own = const_index_raw(c, full);
    if (own >= 0) return own;
  }
  char tail[512];
  snprintf(tail, sizeof tail, "%s__%s", kn, nm);
  size_t tl = strlen(tail), nl = strlen(nm);
  int all = strlen(kn) + 2 + strlen(nm) >= sizeof tail;
  int n = all ? c->nconsts : ncands;
  for (int j = 0; j < n; j++) {
    int ci = all ? j : cands[j];
    const char *cn = c->consts[ci].name;
    size_t l = strlen(cn);
    if (l < tl || strcmp(cn + l - tl, tail) != 0) continue;
    /* either the whole key, or a component edge before it */
    if (l > tl && strncmp(cn + l - tl - 2, "__", 2) != 0) continue;
    /* (not one keyed by another class's whole path) */
    if (l > nl + 2 && l - nl - 2 < 512) {
      char pre[512];
      memcpy(pre, cn, l - nl - 2); pre[l - nl - 2] = 0;
      int o = class_with_path_key(c, pre);
      if (o >= 0 && o != k) continue;
    }
    return ci;
  }
  return -1;
}
/* The slot of a constant NM a write through a value held aside (desugar_value_path_write), or its _sp_of, _sp_on */
const LocalVar *const_aside_slot(Compiler *c, const char *nm, const char *tail) {
  int k = nm ? comp_class_at_ruby_path(c, "SpinelPathConst") : -1;
  if (k < 0) return NULL;
  char leaf[300];
  snprintf(leaf, sizeof leaf, "%s%s", nm, tail);
  int *cands, n = comp_const_tail_cands(c, leaf, &cands);
  int is_cls = 0, ci = const_path_value_or_class(c, k, leaf, cands, n, &is_cls);
  free(cands);
  return ci >= 0 && !is_cls ? &c->consts[ci] : NULL;
}
/* Constants are looked up by name on every read the analysis types, and a
   large program has thousands: a hash over the names, rebuilt when the table
   grows or moves (its names are unique, interned by comp_const_intern). */
/* (the lookup itself; comp_const below is the memo's view of it) */
static int const_index_raw(Compiler *c, const char *name) {
  if (c->nconsts < 16) { for (int i = 0; i < c->nconsts; i++) if (sp_streq(c->consts[i].name, name)) return i; return -1; }
  CompCaches *cc = comp_caches(c);
  if (cc->cst.n != c->nconsts || cc->cst.base != c->consts) {
    int cap = 64;
    while (cap < c->nconsts * 2) cap *= 2;
    free(cc->cst.idx);
    cc->cst.idx = sp_xmalloc(sizeof(int) * (size_t)cap);
    for (int i = 0; i < cap; i++) cc->cst.idx[i] = -1;
    for (int i = 0; i < c->nconsts; i++) {
      unsigned j = sp_strhash(c->consts[i].name) & (unsigned)(cap - 1);
      while (cc->cst.idx[j] >= 0) j = (j + 1) & (unsigned)(cap - 1);
      cc->cst.idx[j] = i;
    }
    cc->cst.cap = cap; cc->cst.n = c->nconsts; cc->cst.base = c->consts;
  }
  unsigned j = sp_strhash(name) & (unsigned)(cc->cst.cap - 1);
  for (; cc->cst.idx[j] >= 0; j = (j + 1) & (unsigned)(cc->cst.cap - 1))
    if (sp_streq(c->consts[cc->cst.idx[j]].name, name)) return cc->cst.idx[j];
  return -1;
}
LocalVar *comp_const(Compiler *c, const char *name) {
  if (!name) return NULL;
  /* (no read of the whole program: a constant's slot is the program's, so
     its writes and a new constant move comp_global_ver, which every kept
     answer is checked against) */
  int i = const_index_raw(c, name);
  return i >= 0 ? &c->consts[i] : NULL;
}
LocalVar *comp_const_intern(Compiler *c, const char *name) {
  int prev = c->nconsts;
  LocalVar *lv = lv_intern(&c->consts, &c->nconsts, &c->cconsts, name);
  if (c->nconsts != prev) comp_node_class_invalidate(c);
  return lv;
}

/* Intern a symbol name of a known BYTE length. A symbol's name may hold a NUL
   -- `:"a\0b"` -- and the node table carries it, so the compiler has to as
   well: strdup and sp_streq would both end the name at that byte, conflating
   `:"a\0b"` with `:a` and emitting the short form. */
int comp_sym_intern_n(Compiler *c, const char *name, size_t len) {
  for (int i = 0; i < c->nsymbols; i++)
    if (c->symbol_lens[i] == len && memcmp(c->symbols[i], name, len) == 0) return i;
  if (c->nsymbols >= c->csymbols) {
    c->csymbols = c->csymbols ? c->csymbols * 2 : 8;
    c->symbols = sp_xrealloc(c->symbols, sizeof(char *) * (size_t)c->csymbols);
    c->symbol_lens = sp_xrealloc(c->symbol_lens, sizeof(size_t) * (size_t)c->csymbols);
  }
  char *cp = sp_xmalloc(len + 1);
  memcpy(cp, name, len); cp[len] = 0;
  c->symbols[c->nsymbols] = cp;
  c->symbol_lens[c->nsymbols] = len;
  return c->nsymbols++;
}
/* The name is a plain C string (a method name, a kind label): no NUL by
   construction. */
int comp_sym_intern(Compiler *c, const char *name) {
  return comp_sym_intern_n(c, name, name ? strlen(name) : 0);
}

/* scope s, the newest, onto the chain of def node d (Compiler.def_oldest) */
static void scope_link_def(Compiler *c, int s, int d) {
  c->def_older[s] = c->def_newer[s] = -1;
  if (d < 0) return;
  if (d >= c->ndef_nodes) {
    int n = c->ndef_nodes ? c->ndef_nodes : 64;
    while (n <= d) n *= 2;
    c->def_oldest = sp_xrealloc(c->def_oldest, sizeof(int) * (size_t)n);
    c->def_newest = sp_xrealloc(c->def_newest, sizeof(int) * (size_t)n);
    for (int i = c->ndef_nodes; i < n; i++) c->def_oldest[i] = c->def_newest[i] = -1;
    c->ndef_nodes = n;
  }
  int last = c->def_newest[d];
  c->def_older[s] = last;
  if (last >= 0) c->def_newer[last] = s;
  else c->def_oldest[d] = s;
  c->def_newest[d] = s;
}

Scope *comp_scope_new(Compiler *c, const char *name, int def_node) {
  if (c->nscopes >= c->cscopes) {
    c->cscopes = c->cscopes ? c->cscopes * 2 : 8;
    c->scopes = sp_xrealloc(c->scopes, sizeof(Scope) * (size_t)c->cscopes);
    c->def_older = sp_xrealloc(c->def_older, sizeof(int) * (size_t)c->cscopes);
    c->def_newer = sp_xrealloc(c->def_newer, sizeof(int) * (size_t)c->cscopes);
  }
  Scope *s = &c->scopes[c->nscopes++];
  memset(s, 0, sizeof(*s));
  s->idx = c->nscopes - 1;
  comp_ver_grow(&comp_scope_ver, &comp_scope_ver_cap, c->nscopes);
  s->name = name ? sp_xstrdup(name) : NULL;
  { s->def_node = def_node; comp_touch_scope(s->idx); }
  { s->body = -1; comp_touch_scope(s->idx); }
  { s->class_id = -1; comp_touch_scope_shape(c, s->idx); }
  s->rest_idx = -1;
  s->kwrest_idx = -1;
  *(TyKind *)&s->ret = TY_UNKNOWN;
  comp_touch_global_r(5);    /* a new scope is a change of the tables */
  scope_set_ret_noblock(s, TY_UNKNOWN);
  scope_set_ret_pin_guard(s, -1);
  why_reset(&s->ret_why);
  scope_link_def(c, s->idx, def_node);
  return s;
}

int comp_def_newest(const Compiler *c, int d) {
  return d >= 0 && d < c->ndef_nodes ? c->def_newest[d] : -1;
}
int comp_def_older(const Compiler *c, int s) { return c->def_older[s]; }
int comp_def_oldest(const Compiler *c, int d) {
  return d >= 0 && d < c->ndef_nodes ? c->def_oldest[d] : -1;
}
int comp_def_newer(const Compiler *c, int s) { return c->def_newer[s]; }

int g_infer_round = 0;

int ty_degraded(TyKind t) {
  return t == TY_POLY || t == TY_POLY_ARRAY || t == TY_POLY_POLY_HASH ||
         t == TY_SYM_POLY_HASH || t == TY_STR_POLY_HASH;
}

void why_reset(SlotWhy *w) {
  w->node = -1; w->other = -1; w->prev = TY_UNKNOWN; w->then = TY_UNKNOWN; w->round = 0; w->reason = NULL;
}

void why_value(SlotWhy *w, int node, int other, TyKind prev, TyKind then) {
  w->node = node; w->other = other; w->prev = prev; w->then = then; w->round = g_infer_round; w->reason = NULL;
}

void slot_rule(Compiler *c, LocalVar *lv, TyKind t, int node, const char *reason) {
  (void)c;
  if (ty_degraded(t) && !ty_degraded(lv->type) && lv->why.node < 0 && !lv->why.reason) {
    lv->why.node = node; lv->why.other = -1; lv->why.prev = lv->type; lv->why.then = t;
    lv->why.round = g_infer_round; lv->why.reason = reason;
  }
  lv_set_type(lv, t);
}

int slot_set(Compiler *c, LocalVar *lv, TyKind merged, TyKind t, int node) {
  int held = 0;
  if (!lv->range_held && !c->range_unheld && (t == TY_RANGE || comp_ty_is_rangesub(c, t) || value_may_be_range(c, node))) {
    lv->range_held = 1; held = 1; comp_touch_scope(lv->owner);
  }
  /* Integer walks with different endpoint types share TY_RANGE. A new
     endpoint possibility changes the readers even if the slot type stays. */
  if (t == TY_RANGE && !lv->range_float_end && range_may_end_float(c, node)) {
    lv->range_float_end = 1;
    comp_touch_scope(lv->owner);
    held = 1;
  }
  if (merged == lv->type) {
    if (!ty_degraded(merged) && merged != TY_UNKNOWN && node >= 0) lv->last_src = node;
    return held;
  }
  if (ty_degraded(merged) && !ty_degraded(lv->type))
    why_value(&lv->why, node, lv->last_src, lv->type, t);   /* a value did this, whatever rule did before a reset */
  else if (!ty_degraded(merged)) {
    /* re-derived concrete (the round's reset, or the re-narrow): the old
       why is stale */
    why_reset(&lv->why);
    if (node >= 0) lv->last_src = node;
  }
  lv_set_type(lv, merged);
  return 1;
}

int slot_take(Compiler *c, LocalVar *lv, TyKind t, int node) {
  return slot_set(c, lv, ty_unify(lv->type, t), t, node);
}

/* A proc-form clone is called through dispatch arms while bind_call_params
   records the argument facts on its source scope. */
static LocalVar *range_param_source(Compiler *c, Scope *s, LocalVar *lv) {
  if (!lv->is_param || !s->is_proc_form || s->pf_source <= 0 || s->pf_source > c->nscopes) return NULL;
  return scope_local(&c->scopes[s->pf_source - 1], lv->name);
}

/* The iteration type says nothing about a Range's original upper bound.
   Follow value positions and the slot facts recorded by the fixpoint.
   An opaque Range producer needs a reader that can return either kind. */
static int range_float_end_leaf(const VpLeaf *leaf, void *ud) {
  if (leaf->kind != VPK_EXPR) return leaf->kind == VPK_GAVE_UP;
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  int id = leaf->node;
  if (nt_kind(nt, id) == NK_LocalVariableReadNode) {
    Scope *s = comp_scope_of(c, id);
    LocalVar *lv = scope_local_node(nt, s, id);
    if (!lv || lv->range_float_end) return 1;
    LocalVar *src = range_param_source(c, s, lv);
    return src && src->range_float_end;
  }
  /* desugar_class_literal_ctors already lowers Range.new. A user
     constructor can return a Range unrelated to its arguments. */
  if (nt_kind(nt, id) != NK_RangeNode) return 1;
  int hi = nt_ref(nt, id, "right");
  if (hi < 0 || nt_kind(nt, hi) == NK_NilNode || nt_kind(nt, hi) == NK_IntegerNode) return 0;
  TyKind t = comp_ntype(c, hi);
  return t == TY_FLOAT || t == TY_POLY || t == TY_UNKNOWN;
}

int range_may_end_float(Compiler *c, int node) {
  return node < 0 || for_each_value_position(c->nt, node, VPS_ALL | VP_WRITES, range_float_end_leaf, c);
}

/* Check whether local or parameter `sym` in scope `s` may be a Range. */
static int local_slot_range_held(Compiler *c, Scope *s, SpSymId sym) {
  LocalVar *lv = s && sym ? scope_local_sym(c->nt, s, sym) : NULL;
  if (!lv) return 0;
  /* (the marks are their scopes' slots: noted for infer_type's memo) */
  if (imemo_dep_on) imemo_dep_scope(lv->owner);
  if (lv->range_held) return 1;
  LocalVar *src = range_param_source(c, s, lv);
  if (src && imemo_dep_on) imemo_dep_scope(src->owner);
  return src && src->range_held;
}

/* Is node a read of a local or parameter that a Range was written into? */
static int local_range_held(Compiler *c, int node) {
  if (node < 0 || nt_kind(c->nt, node) != NK_LocalVariableReadNode) return 0;
  return local_slot_range_held(c, comp_scope_of(c, node), nt_name_sym(c->nt, node));
}

/* The InstanceVariableWriteNodes of one name, in the table's order: an index by name, built again whenever a
   node is added, a name rewritten or a kind changed (the table's version and kind_retype_ver), so a walk that
   follows many reads of instance variables reads only each one's writes, not every write of the program */
static int ivw_entry_cmp(const void *a, const void *b) {
  const IvwEntry *x = a, *y = b;
  int r = strcmp(x->name, y->name);
  return r ? r : (x->id > y->id) - (x->id < y->id);
}
static const IvwEntry *ivar_writes_named(Compiler *c, const NodeTable *nt, const char *iv, int *n_out) {
  CompCaches *cc = comp_caches(c);
  if (cc->ivw.nt != nt || cc->ivw.ver != nt->version || cc->ivw.kver != nt->kind_retype_ver || cc->ivw.count != nt->count) {
    int nw = 0;
    const int *ws = nt_nodes_of_kind(nt, NK_InstanceVariableWriteNode, &nw);
    cc->ivw.n = 0;
    for (int i = 0; i < nw; i++) {
      const char *wn = nt_str(nt, ws[i], "name");
      if (!wn) continue;
      SP_VEC_ENSURE(cc->ivw.e, cc->ivw.cap, cc->ivw.n + 1, 64);
      cc->ivw.e[cc->ivw.n].name = wn; cc->ivw.e[cc->ivw.n].id = ws[i]; cc->ivw.n++;
    }
    if (cc->ivw.n > 1) qsort(cc->ivw.e, (size_t)cc->ivw.n, sizeof *cc->ivw.e, ivw_entry_cmp);
    cc->ivw.nt = nt; cc->ivw.ver = nt->version; cc->ivw.kver = nt->kind_retype_ver; cc->ivw.count = nt->count;
  }
  int lo = 0, hi = cc->ivw.n;
  while (lo < hi) { int mid = (lo + hi) / 2; if (strcmp(cc->ivw.e[mid].name, iv) < 0) lo = mid + 1; else hi = mid; }
  int end = lo;
  while (end < cc->ivw.n && sp_streq(cc->ivw.e[end].name, iv)) end++;
  *n_out = end - lo;
  return cc->ivw.e + lo;
}
/* ...their ids, copied (the walk over them may build the index again): free the result */
static int *ivar_write_ids(Compiler *c, const NodeTable *nt, const char *iv, int *n_out) {
  int n = 0;
  const IvwEntry *e = ivar_writes_named(c, nt, iv, &n);
  int *ids = n ? sp_xmalloc(sizeof(int) * (size_t)n) : NULL;
  for (int i = 0; i < n; i++) ids[i] = e[i].id;
  *n_out = n;
  return ids;
}

/* Is class k anc or below it, one no reached code names too (is_descendant leaves those out)? */
int comp_class_at_or_below(const Compiler *c, int k, int anc) {
  for (int g = 0; k >= 0 && k != anc && g <= c->nclasses; g++) k = c->classes[k].parent;
  return k == anc && anc >= 0;
}
/* The owner (ivar_owner) of the instance variables of class or module k's instances or, cside, of k itself; -1 where its
   ancestors or the objects its methods run on are not known */
static int ivar_class_owner(Compiler *c, int k, int cside) {
  const NodeTable *nt = c->nt;
  if (k < 0 || k >= c->nclasses || c->classes[k].is_singleton_of || is_builtin_reopen(c->classes[k].name) ||
      (!cside && comp_class_is_module(c, &c->classes[k]))) return -1;
  int top = k;
  while (c->classes[top].parent >= 0) top = c->classes[top].parent;
  int sup = class_def_super(nt, c->classes[top].def_node);
  if (sup >= 0) {
    const char *sn = nt_is_const_ref_kind(nt_kind(nt, sup)) ? nt_key_name(nt, sup) : NULL;
    if (!sn || !is_builtin_class_name(sn) || sp_streq(sn, "Module") || sp_streq(sn, "Class")) return -1;
  }
  return 2 * k + (cside != 0);
}
/* ...of those a method's scope names, by that scope alone */
static int ivar_scope_owner(Compiler *c, const Scope *s) {
  return s->is_module_function ? -1 : ivar_class_owner(c, s->class_id, s->is_cmethod);
}
/* ...of the def at node d: the scopes that share it, a class's and its subclasses' copies, have the topmost class's.
   -1 where they have none in common, -2 for a def no scope has. */
static int ivar_def_owner(Compiler *c, int d) {
  CompCaches *cc = comp_caches(c);
  const NodeTable *nt = c->nt;
  if (cc->iv_def_own.nt != nt || cc->iv_def_own.sgen != comp_scope_index_gen() || cc->iv_def_own.sedit != c->scope_edit_gen ||
      cc->iv_def_own.count != nt->count || cc->iv_def_own.nscopes != c->nscopes || cc->iv_def_own.nclasses != c->nclasses) {
    if (nt->count > cc->iv_def_own.cap) {
      cc->iv_def_own.cap = nt->count + nt->count / 2;
      cc->iv_def_own.own = sp_xrealloc(cc->iv_def_own.own, sizeof *cc->iv_def_own.own * (size_t)cc->iv_def_own.cap);
    }
    for (int i = 0; i < nt->count; i++) cc->iv_def_own.own[i] = -2;
    for (int i = 0; i < c->nscopes; i++) {
      int sd = c->scopes[i].def_node;
      if (sd < 0 || sd >= nt->count) continue;
      NT_WORK();
      int was = cc->iv_def_own.own[sd], o = was == -1 ? -1 : ivar_scope_owner(c, &c->scopes[i]);
      if (was < 0 || o < 0) cc->iv_def_own.own[sd] = o;
      else if (was != o) cc->iv_def_own.own[sd] = (was & 1) != (o & 1) ? -1 : comp_class_at_or_below(c, o / 2, was / 2) ? was : comp_class_at_or_below(c, was / 2, o / 2) ? o : -1;
    }
    cc->iv_def_own.nt = nt; cc->iv_def_own.sgen = comp_scope_index_gen(); cc->iv_def_own.sedit = c->scope_edit_gen;
    cc->iv_def_own.count = nt->count; cc->iv_def_own.nscopes = c->nscopes; cc->iv_def_own.nclasses = c->nclasses;
  }
#ifdef SP_IVC_CHECK
  { int own = -2;
    for (int i = 0; i < c->nscopes; i++) {
      if (c->scopes[i].def_node != d) continue;
      int o = own == -1 ? -1 : ivar_scope_owner(c, &c->scopes[i]);
      if (own < 0 || o < 0) own = o;
      else if (own != o) own = (own & 1) != (o & 1) ? -1 : comp_class_at_or_below(c, o / 2, own / 2) ? own : comp_class_at_or_below(c, own / 2, o / 2) ? o : -1;
    }
    if (own != cc->iv_def_own.own[d]) { fprintf(stderr, "spinel: ivar def owner: def %d: %d for %d\n", d, cc->iv_def_own.own[d], own); abort(); } }
#endif
  return cc->iv_def_own.own[d];
}
/* Whose instance variable an `@x` at node is: 2k for one of class k's instances, 2k + 1 for class or module k itself,
   -1 where the object may be of another class: in a module's method, a block (which may run on another self), a
   singleton class, a reopened builtin (its methods run on the program's objects, and Module's on classes) or a class
   whose superclass is not known. (*fixed: it is -1 for where the node stands, whatever scope it gets) */
static int ivar_owner(Compiler *c, int node, int *fixed) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int top = node;
  for (int q = par ? par[node] : -1; q >= 0; top = q, q = par[q]) {
    NodeKind k = nt_kind(nt, q);
    if (k == NK_DefNode) { int own = ivar_def_owner(c, q); return own < 0 ? -1 : own; }
    if (nt_is_block_kind(k) || k == NK_LambdaNode || k == NK_SingletonClassNode) { if (fixed) *fixed = 1; return -1; }
    if (k == NK_ClassNode || k == NK_ModuleNode)
      return c->node_cbody && node < c->node_cap ? ivar_class_owner(c, c->node_cbody[node], 1) : -1;
  }
  /* (the body of a copy, a module's method in what extends it, hangs on no def: its scope holds it) */
  const Scope *s = par ? comp_scope_of(c, node) : NULL;
  return s && s->def_node >= 0 && s->body == top && top != node ? ivar_scope_owner(c, s) : -1;
}
/* May owners a and b (ivar_owner) name one object: a class's methods run on its subclasses' objects too, so one class
   is above the other */
static int ivar_owners_meet(Compiler *c, int a, int b) {
  if (a < 0 || b < 0 || a == b) return 1;
  return (a & 1) == (b & 1) && (comp_class_at_or_below(c, a / 2, b / 2) || comp_class_at_or_below(c, b / 2, a / 2));
}
/* The writes of iv that an `@x` of owner own may read (ivar_owners_meet), their ids to free: kept by name and owner, so
   that N classes that each write one name and read it look at N writes and not N x N. */
static int ivo_entry_cmp(const void *a, const void *b) {
  const IvoEntry *x = a, *y = b;
  int r = strcmp(x->name, y->name);
  return r ? r : x->own != y->own ? (x->own > y->own) - (x->own < y->own) : (x->id > y->id) - (x->id < y->id);
}
static int *ivar_owner_write_ids(Compiler *c, const char *iv, int own, int *n_out) {
  const NodeTable *nt = c->nt;
  if (own < 0) return ivar_write_ids(c, nt, iv, n_out);
  CompCaches *cc = comp_caches(c);
  if (cc->ivo.nt != nt || cc->ivo.ver != nt->version || cc->ivo.kver != nt->kind_retype_ver || cc->ivo.sgen != comp_scope_index_gen() ||
      cc->ivo.sedit != c->scope_edit_gen || cc->ivo.edits != nt->edits - nt->int_edits || cc->ivo.count != nt->count ||
      cc->ivo.nscopes != c->nscopes || cc->ivo.nclasses != c->nclasses) {
    int nw = 0;
    const int *ws = nt_nodes_of_kind(nt, NK_InstanceVariableWriteNode, &nw);
    cc->ivo.n = 0;
    for (int i = 0; i < nw; i++) {
      const char *wn = nt_str(nt, ws[i], "name");
      if (!wn) continue;
      SP_VEC_ENSURE(cc->ivo.e, cc->ivo.cap, cc->ivo.n + 1, 64);
      int fixed = 0, o = ivar_owner(c, ws[i], &fixed);
      cc->ivo.e[cc->ivo.n++] = (IvoEntry){ wn, o, ws[i], fixed };
    }
    if (cc->ivo.n > 1) qsort(cc->ivo.e, (size_t)cc->ivo.n, sizeof *cc->ivo.e, ivo_entry_cmp);
    cc->ivo.nt = nt; cc->ivo.ver = nt->version; cc->ivo.kver = nt->kind_retype_ver; cc->ivo.sgen = comp_scope_index_gen();
    cc->ivo.sedit = c->scope_edit_gen; cc->ivo.edits = nt->edits - nt->int_edits; cc->ivo.count = nt->count;
    cc->ivo.nscopes = c->nscopes; cc->ivo.nclasses = c->nclasses;
  }
  int *ids = NULL, n = 0, cap = 0, nd = 0;
  const int *ds = comp_descendants(c, own / 2, &nd);
  int up = own / 2, q = -1;   /* (the unknown owner, then the class and those above it, then those below) */
  while (q < 0 || up >= 0 || q < nd) {
    int o;
    if (q < 0) { o = -1; q = 0; }
    else if (up >= 0) { o = 2 * up + (own & 1); up = c->classes[up].parent; }
    else o = 2 * ds[q++] + (own & 1);
    IvoEntry key = { iv, o, -1, 0 };
    int lo = 0, hi = cc->ivo.n;
    while (lo < hi) { int mid = (lo + hi) / 2; if (ivo_entry_cmp(&cc->ivo.e[mid], &key) < 0) lo = mid + 1; else hi = mid; }
    for (; lo < cc->ivo.n && cc->ivo.e[lo].own == o && sp_streq(cc->ivo.e[lo].name, iv); lo++) {
      NT_WORK();
      /* (a write a rewrite had made and not yet linked when the index was built has no owner there) */
      if (o < 0 && !cc->ivo.e[lo].fixed && !ivar_owners_meet(c, own, ivar_owner(c, cc->ivo.e[lo].id, NULL))) continue;
      SP_VEC_ENSURE(ids, cap, n + 1, 8);
      ids[n++] = cc->ivo.e[lo].id;
    }
  }
#ifdef SP_IVC_CHECK
  { int nw = 0, m = 0; int *ws = ivar_write_ids(c, nt, iv, &nw);
    for (int i = 0; i < nw; i++) {
      int want = ivar_owners_meet(c, own, ivar_owner(c, ws[i], NULL)), in = 0;
      for (int j = 0; j < n; j++) in += ids[j] == ws[i];
      if (in != want) { fprintf(stderr, "spinel: ivar write index: %s of %d, write %d: %d for %d\n", iv, own, ws[i], in, want); abort(); }
      m += want;
    }
    if (m != n) { fprintf(stderr, "spinel: ivar write index: %d writes for %d\n", n, m); abort(); }
    free(ws); }
#endif
  *n_out = n;
  return ids;
}

/* Where an instance variable's Array (or Hash) comes from, for array_src_holds_range: the literals, calls and
   rest parameters its writes lead to through locals, positional parameters (the arguments their calls pass)
   and other instance variables. The way there reads the program's shape alone, never a type or a mark, so a
   list is kept while the shape holds and each ask reads only the sources, whose answers do move with the
   types. Walked again at each ask, a program whose N methods write one variable and N read it paid N x N.
   `deep` is how many steps the way goes down, as the walk counts them for its depth cap. A literal whose
   elements are all literals that are no Range is no source. */
enum { RANGE_SRC_STEPS = 64 };
static int range_never_lit(const NodeTable *nt, int v) {
  switch (nt_kind(nt, v)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode: case NK_NilNode:
    case NK_TrueNode: case NK_FalseNode: case NK_ArrayNode: case NK_HashNode:
      return 1;
    default:
      return 0;
  }
}
static int range_never_held(const NodeTable *nt, int lit) {
  int ne = 0;
  const int *el = nt_arr(nt, lit, "elements", &ne);
  for (int k = 0; k < ne; k++) {
    int v = nt_kind(nt, el[k]) == NK_AssocNode ? nt_ref(nt, el[k], "value") : el[k];
    if (v < 0 || !range_never_lit(nt, v)) return 0;
  }
  return 1;
}
/* the position of local `sym`/`vn` among sc's positional parameters, -1 for a local that is none */
static int range_src_param(const NodeTable *nt, Scope *sc, SpSymId sym, const char *vn) {
  if (!sc->name || sc->def_node < 0 || !sc->nparams) return -1;
  LocalVar *plv = scope_local_sym(nt, sc, sym);
  int pi = -1;
  if (plv && plv->is_param)
    for (int k = 0; k < sc->nparams; k++)
      if (sc->pnames[k] && sp_streq(sc->pnames[k], vn)) { pi = k; break; }
  if (pi >= 0 && ((sc->rest_idx >= 0 && pi >= sc->rest_idx) || (sc->kwrest_idx >= 0 && pi >= sc->kwrest_idx))) pi = -1;
  return pi;
}
static void range_srcs_walk(Compiler *c, int node, int rel, VoMemo *seen, RangeSrcs *out) {
  const NodeTable *nt = c->nt;
  if (node < 0 || node >= nt->count) return;
  if (rel + 1 > out->deep) out->deep = rel + 1;   /* (an element is one step more) */
  if (rel > RANGE_SRC_STEPS) return;
  NodeKind k = nt_kind(nt, node);
  int src = 0;
  if (k == NK_ArrayNode || k == NK_HashNode) src = !range_never_held(nt, node);
  else if (k == NK_CallNode) src = nt_ref(nt, node, "arguments") < 0 && nt_ref(nt, node, "block") < 0;
  else if (k == NK_InstanceVariableReadNode) {
    const char *iv = nt_str(nt, node, "name");
    int own = iv ? ivar_owner(c, node, NULL) : -1;
    if (!iv || vo_seen_2d(seen, vo_key_slot(VOK_IVAR, own + 1, iv), 0, 0)) return;
    int nw = 0, *ws = ivar_owner_write_ids(c, iv, own, &nw);
    for (int i = 0; i < nw; i++) range_srcs_walk(c, nt_ref(nt, ws[i], "value"), rel + 1, seen, out);
    free(ws);
    return;
  }
  else if (k == NK_LocalVariableReadNode) {
    SpSymId vsym = nt_name_sym(nt, node);
    const char *vn = nt_sym_cstr(nt, vsym);
    Scope *sc = vn ? comp_scope_of(c, node) : NULL;
    if (!sc) return;
    if (comp_scope_rest_param_is(sc, vn)) src = 1;   /* (its range_held mark) */
    else {
      int si = (int)(sc - c->scopes), pi = range_src_param(nt, sc, vsym, vn);
      if (pi >= 0) {
        if (vo_seen_2d(seen, vo_key_param(si, pi), 0, 0)) return;
        const char *cnames[2] = { sc->name, sp_streq(sc->name, "initialize") ? "new" : NULL };
        for (int ci = 0; ci < 2 && cnames[ci]; ci++)
          for (int id = an_calls_named_first(c, cnames[ci]); id >= 0; id = an_calls_named_next(id)) {
            int an = 0; const int *av = nt_call_args(nt, id, &an);
            if (pi >= an || nt_is_nonpos_arg_kind(nt_kind(nt, av[pi]))) continue;
            range_srcs_walk(c, av[pi], rel + 1, seen, out);
          }
        return;
      }
      if (vo_seen_2d(seen, vo_key_local(si, vn), 0, 0)) return;
      for (int wi = comp_lvw_first_sc(c, si, vn); wi >= 0; wi = comp_lvw_next_sc(c, wi)) {
        if (nt_kind(nt, wi) != NK_LocalVariableWriteNode || comp_scope_of(c, wi) != sc) continue;
        const char *wn = nt_str(nt, wi, "name");
        int v = nt_ref(nt, wi, "value");
        NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NilNode;
        if (wn && sp_streq(wn, vn) && (vk == NK_ArrayNode || vk == NK_HashNode || vk == NK_LocalVariableReadNode))
          range_srcs_walk(c, v, rel + 1, seen, out);
      }
      return;
    }
  }
  if (!src || vo_seen_2d(seen, vo_key_node(node), 0, 0)) return;
  SP_VEC_ENSURE(out->node, out->cap, out->n + 1, 4);
  out->node[out->n++] = node;
}
/* ...instance variable iv's, read by owner own (ivar_owner), kept while the node table, the scopes and their locals
   hold. Read before the next ask: an ask may build the lists again. */
static const RangeSrcs *ivar_range_srcs(Compiler *c, const char *iv, int own) {
  CompCaches *cc = comp_caches(c);
  const NodeTable *nt = c->nt;
  if (cc->iv_rsrcs.nt != nt || cc->iv_rsrcs.edits != nt->edits || cc->iv_rsrcs.ver != nt->version || cc->iv_rsrcs.kver != nt->kind_retype_ver ||
      cc->iv_rsrcs.sgen != comp_scope_index_gen() || cc->iv_rsrcs.sedit != c->scope_edit_gen || cc->iv_rsrcs.rehomed != c->nscope_rewrites ||
      cc->iv_rsrcs.lgen != comp_locals_gen() || cc->iv_rsrcs.count != nt->count || cc->iv_rsrcs.nscopes != c->nscopes) {
    for (int i = 0; i < cc->iv_rsrcs.names.n; i++) { free(cc->iv_rsrcs.of[i].node); free((char *)cc->iv_rsrcs.names.key[i]); }
    anh_free(&cc->iv_rsrcs.names);
    memset(&cc->iv_rsrcs.names, 0, sizeof cc->iv_rsrcs.names);
    cc->iv_rsrcs.nt = nt; cc->iv_rsrcs.edits = nt->edits; cc->iv_rsrcs.ver = nt->version; cc->iv_rsrcs.kver = nt->kind_retype_ver;
    cc->iv_rsrcs.sgen = comp_scope_index_gen(); cc->iv_rsrcs.sedit = c->scope_edit_gen; cc->iv_rsrcs.rehomed = c->nscope_rewrites;
    cc->iv_rsrcs.lgen = comp_locals_gen(); cc->iv_rsrcs.count = nt->count; cc->iv_rsrcs.nscopes = c->nscopes;
  }
  char key[320], *long_key = NULL;
  int need = snprintf(key, sizeof key, "%d %s", own, iv);
  if (need < 0 || (size_t)need >= sizeof key) {
    size_t cap = need > 0 ? (size_t)need + 1 : strlen(iv) + 32;
    long_key = sp_xmalloc(cap);
    snprintf(long_key, cap, "%d %s", own, iv);
  }
  const char *nm = long_key ? long_key : key;
  int at = anh_find(&cc->iv_rsrcs.names, nm);
  if (at >= 0) { free(long_key); return &cc->iv_rsrcs.of[at]; }
  RangeSrcs got = { 0 };
  VoMemo seen = { 0 };
  vo_seen_2d(&seen, vo_key_slot(VOK_IVAR, own + 1, iv), 0, 0);
  int nw = 0, *ws = ivar_owner_write_ids(c, iv, own, &nw);
  for (int i = 0; i < nw; i++) range_srcs_walk(c, nt_ref(nt, ws[i], "value"), 1, &seen, &got);
  free(ws);
  vo_memo_free(&seen);
  at = cc->iv_rsrcs.names.n;
  anh_add(&cc->iv_rsrcs.names, sp_xstrdup(nm));
  free(long_key);
  SP_VEC_ENSURE(cc->iv_rsrcs.of, cc->iv_rsrcs.cap, at + 1, 16);
  cc->iv_rsrcs.of[at] = got;
  return &cc->iv_rsrcs.of[at];
}

/* Can the Array (or the Hash) `recv` names hold a Range, by its own sources: a literal
   with an element (a pair's value) that may be one, a local written such a literal in its
   scope, or a rest parameter a call passed one (range_held) -- a builtin's
   Method wrapper's rest takes the Method's calls, which no site shows, so
   any argument. Memoized on VoWalk's VOK_ELEM / VOK_LOCAL keys so a local
   written an Array of its own elements terminates cleanly. */
static int array_src_holds_range(VoWalk *w, Compiler *c, int recv, int depth) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || recv >= nt->count) return 0;
  NodeKind rk = nt_kind(nt, recv);
  /* (parentheses: their last statement's, `(nil; h)[:k]`) */
  if (rk == NK_ParenthesesNode) {
    int body = nt_ref(nt, recv, "body"), cnt = 0;
    const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &cnt) : NULL;
    return cnt > 0 && depth < 64 && array_src_holds_range(w, c, st[cnt - 1], depth + 1);
  }
  if (rk == NK_ArrayNode) {
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_elem(recv, 0), depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr;
    int r = 0, ne = 0;
    const int *el = nt_arr(nt, recv, "elements", &ne);
    for (int k = 0; k < ne && !r; k++)
      r = nt_kind(nt, el[k]) != NK_SplatNode && vo_walk_node(w, el[k], depth + 1);
    return vo_pred_leave(vo_walk_memo(w), &fr, r);
  }
  /* (a Hash literal: a value of one of its pairs, `{ k: 0..1, j: 2 }[:k]`) */
  if (rk == NK_HashNode) {
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_elem(recv, 0), depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr;
    int r = 0, ne = 0;
    const int *el = nt_arr(nt, recv, "elements", &ne);
    for (int k = 0; k < ne && !r; k++) {
      int v = nt_kind(nt, el[k]) == NK_AssocNode ? nt_ref(nt, el[k], "value") : -1;
      r = v >= 0 && vo_walk_node(w, v, depth + 1);
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, r);
  }
  /* (an instance variable: what its writes store, `@h = h` read back by a
     reader `def h = @h`) */
  if (rk == NK_InstanceVariableReadNode) {
    const char *iv = nt_str(nt, recv, "name");
    if (!iv) return 0;
    VoFrame fr;
    int own = ivar_owner(c, recv, NULL);
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_slot(VOK_IVAR, own + 1, iv), depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr;
    int r = 0;
    const RangeSrcs *rs = ivar_range_srcs(c, iv, own);
    if (depth + rs->deep <= vo_walk_memo(w)->max_depth) {
      int n = rs->n;
      int *src = n ? sp_xmalloc(sizeof *src * (size_t)n) : NULL;   /* (an ask below may build the lists again) */
      if (n) memcpy(src, rs->node, sizeof *src * (size_t)n);
      for (int i = 0; i < n && !r; i++) r = array_src_holds_range(w, c, src[i], depth + 1);
      free(src);
    }
    else {   /* (the way down may meet the depth cap, which answers yes) */
      int nw = 0;
      int *ws = ivar_owner_write_ids(c, iv, own, &nw);
      for (int i = 0; i < nw && !r; i++) r = array_src_holds_range(w, c, nt_ref(nt, ws[i], "value"), depth + 1);
      free(ws);
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, r);
  }
  /* (a call of a program method with no argument: the values it answers,
     a reader's instance variable) */
  if (rk == NK_CallNode && nt_ref(nt, recv, "arguments") < 0 && nt_ref(nt, recv, "block") < 0) {
    const char *nm = nt_str(nt, recv, "name");
    int rr = nt_ref(nt, recv, "receiver"), mi = -1;
    if (!nm) return 0;
    if (rr < 0 || nt_kind(nt, rr) == NK_SelfNode) mi = comp_self_call_mi(c, recv, nm);
    else if (ty_is_object(comp_ntype(c, rr))) mi = call_target(c, recv, ty_object_class(comp_ntype(c, rr)), nm, 0, NULL);
    if (mi < 0 || mi >= c->nscopes) return 0;
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_method(mi), depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr;
    int lv[16], nl = method_value_leaves(c, mi, lv, 16), r = 0;
    if (nl > 16) nl = 16;
    for (int i = 0; i < nl && !r; i++) r = array_src_holds_range(w, c, lv[i], depth + 1);
    return vo_pred_leave(vo_walk_memo(w), &fr, r);
  }
  /* (a call of a program method that answers a positional parameter: the
     argument the call passes, `def id(v) = v` of `id(h)[:k]`; its other
     answers as above) */
  if (rk == NK_CallNode && nt_ref(nt, recv, "block") < 0 && depth < 64) {
    const char *nm = nt_str(nt, recv, "name");
    int rr = nt_ref(nt, recv, "receiver");
    int mi = nm && (rr < 0 || nt_kind(nt, rr) == NK_SelfNode) ? comp_self_call_mi(c, recv, nm) : -1;
    if (mi < 0 || mi >= c->nscopes) return 0;
    const Scope *ms = &c->scopes[mi];
    int an = 0; const int *av = nt_call_args(nt, recv, &an);
    if (ms->rest_idx >= 0 || ms->kwrest_idx >= 0 || nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING))
      return 0;
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_elem(recv, 0), depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr;
    int lv[16], nl = method_value_leaves(c, mi, lv, 16), r = 0;
    if (nl > 16) nl = 16;
    for (int i = 0; i < nl && !r; i++) {
      const char *pn = nt_kind(nt, lv[i]) == NK_LocalVariableReadNode && nt_int(nt, lv[i], "depth", 0) == 0 ? nt_str(nt, lv[i], "name") : NULL;
      int pi = -1;
      for (int q = 0; pn && q < ms->nparams; q++)
        if (ms->pnames[q] && sp_streq(ms->pnames[q], pn)) { pi = q; break; }
      r = pi >= 0 ? pi < an && array_src_holds_range(w, c, av[pi], depth + 1) : array_src_holds_range(w, c, lv[i], depth + 1);
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, r);
  }
  if (rk == NK_LocalVariableReadNode) {
    SpSymId vsym = nt_name_sym(nt, recv);
    const char *vn = nt_sym_cstr(nt, vsym);
    Scope *sc = vn ? comp_scope_of(c, recv) : NULL;
    if (!vn || !sc) return 0;
    if (comp_scope_rest_param_is(sc, vn)) {
      if (bam_is_wrapper(c, sc->idx) || local_slot_range_held(c, sc, vsym)) return 1;
    }
    int si = (int)(sc - c->scopes);
    /* (a positional parameter of a method: the arguments its calls pass,
       an initialize's those of `new`) */
    int pi = range_src_param(nt, sc, vsym, vn);
    if (pi >= 0) {
      VoFrame pfr;
      VoProbe pp = vo_pred_enter(vo_walk_memo(w), vo_key_param(si, pi), depth, &pfr);
      if (pp != VOR_EXPLORE) return (int)pp;
      int r = 0;
      const char *cnames[2] = { sc->name, sp_streq(sc->name, "initialize") ? "new" : NULL };
      for (int ci = 0; ci < 2 && cnames[ci] && !r; ci++)
        for (int id = an_calls_named_first(c, cnames[ci]); id >= 0 && !r; id = an_calls_named_next(id)) {
          int an = 0; const int *av = nt_call_args(nt, id, &an);
          if (pi >= an || nt_is_nonpos_arg_kind(nt_kind(nt, av[pi]))) continue;
          r = array_src_holds_range(w, c, av[pi], depth + 1);
        }
      return vo_pred_leave(vo_walk_memo(w), &pfr, r);
    }
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_local(si, vn), depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr;
    int r = 0;
    for (int wi = comp_lvw_first_sc(c, si, vn); wi >= 0 && !r; wi = comp_lvw_next_sc(c, wi)) {
      if (nt_kind(nt, wi) != NK_LocalVariableWriteNode || comp_scope_of(c, wi) != sc) continue;
      const char *wn = nt_str(nt, wi, "name");
      int v = nt_ref(nt, wi, "value");
      if (wn && sp_streq(wn, vn) && v >= 0 &&
          (nt_kind(nt, v) == NK_ArrayNode || nt_kind(nt, v) == NK_HashNode || nt_kind(nt, v) == NK_LocalVariableReadNode) &&
          array_src_holds_range(w, c, v, depth + 1))
        r = 1;
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, r);
  }
  return 0;
}

/* The writes of `iv` that can store a Range: a literal of another kind cannot. The list of the last name asked
   is kept while the node table stands, so K reads through one reader do not walk its K writes each. */
static int ivar_range_writes(Compiler *c, const NodeTable *nt, const char *iv, const int **out, const char **stable) {
  CompCaches *cc = comp_caches(c);
  if (cc->iv_rwrites.nt != nt || cc->iv_rwrites.edits != nt->edits || !sp_streq(cc->iv_rwrites.name, iv)) {
    cc->iv_rwrites.nt = nt; cc->iv_rwrites.edits = nt->edits; cc->iv_rwrites.n = 0;
    int nw = 0;
    const IvwEntry *e = ivar_writes_named(c, nt, iv, &nw);
    snprintf(cc->iv_rwrites.name, sizeof cc->iv_rwrites.name, "%s", iv);
    cc->iv_rwrites.written = nw ? nt_str(nt, e[0].id, "name") : NULL;
    for (int i = 0; i < nw; i++) {
      int val = nt_ref(nt, e[i].id, "value");
      if (val < 0 || range_never_lit(nt, val)) continue;
      SP_VEC_ENSURE(cc->iv_rwrites.v, cc->iv_rwrites.cap, cc->iv_rwrites.n + 1, 8);
      cc->iv_rwrites.v[cc->iv_rwrites.n++] = val;
    }
  }
  *out = cc->iv_rwrites.v;
  *stable = cc->iv_rwrites.written;
  return cc->iv_rwrites.n;
}

static VoAction range_value_node(VoWalk *w, int node, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  /* (an instance of a Range subclass is a Range) */
  TyKind nt_t = comp_ntype(c, node);
  if (nt_t == TY_RANGE || comp_ty_is_rangesub(c, nt_t)) return VO_STOP_1;
  switch (nt_kind(nt, node)) {
  case NK_LocalVariableReadNode:
    return local_range_held(c, node) ? VO_STOP_1 : VO_STOP_0;
  case NK_RangeNode:
    return VO_STOP_1;
  /* (an assignment answers the value it stores, `def f = u = (q ? 0..1 : 2)`) */
  case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode:
    return vo_walk_node(w, nt_ref(nt, node, "value"), depth + 1) ? VO_STOP_1 : VO_STOP_0;
  case NK_InstanceVariableReadNode: {
    /* an instance variable holds what its writes store (`@v = v` in
       initialize, read back by a reader `def v = @v`) */
    const char *iv = nt_str(nt, node, "name");
    if (!iv) return VO_STOP_0;
    VoFrame fr;
    int own = ivar_owner(c, node, NULL);
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_slot(VOK_IVAR, own + 1, iv), depth, &fr);
    if (pr != VOR_EXPLORE) return pr ? VO_STOP_1 : VO_STOP_0;
    int nw = 0, res = 0;
    int *ws = ivar_owner_write_ids(c, iv, own, &nw);
    for (int i = 0; i < nw && !res; i++)
      if (vo_walk_node(w, nt_ref(nt, ws[i], "value"), depth + 1)) res = 1;
    free(ws);
    return vo_pred_leave(vo_walk_memo(w), &fr, res) ? VO_STOP_1 : VO_STOP_0;
  }
  case NK_CallNode: {
    const char *nm = nt_str(nt, node, "name");
    int recv = nt_ref(nt, node, "receiver"), mi = -1;
    static const char *const elem_rd[] = { "[]", "at", "fetch", "first", "last", "sample", "dig", "find", "detect", "pop",
                                           "shift", "delete", "delete_at", NULL };
    /* (an object whose class is under no builtin holds no elements: `@svc.find(1)` runs its own method, below) */
    TyKind rt = recv >= 0 ? comp_ntype(c, recv) : TY_UNKNOWN;
    int plain = ty_is_object(rt) && comp_ty_ary_root(c, rt) < 0;
    if (recv >= 0 && nm && !plain && str_in(nm, elem_rd) && array_src_holds_range(w, c, recv, depth + 1))
      return VO_STOP_1;
    /* (a send of a name only the run gives may be any of them) */
    if (recv >= 0 && nm && !plain && is_send_family(nm)) {
      int an = 0; const int *av = nt_call_args(nt, node, &an);
      if (an && nt_kind(nt, av[0]) != NK_SymbolNode && nt_kind(nt, av[0]) != NK_StringNode &&
          array_src_holds_range(w, c, recv, depth + 1)) return VO_STOP_1;
    }
    if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) mi = comp_self_call_mi(c, node, nm);
    else if (ty_is_object(comp_ntype(c, recv))) {
      int k = ty_object_class(comp_ntype(c, recv));
      mi = call_target(c, node, k, nm, 0, NULL);
      int an = 0; nt_call_args(nt, node, &an);
      /* an attribute reader has no scope: what its variable's writes store */
      if (mi < 0 && nm && !an && call_attr_target(c, node, k, nm, 0, NULL)) {
        char iv[256];
        const int *vals = NULL;
        const char *wn = NULL;
        if (snprintf(iv, sizeof iv, "@%s", nm) >= (int)sizeof iv) return VO_STOP_0;
        int nv = ivar_range_writes(c, nt, iv, &vals, &wn), hit = 0;
        if (!nv) return VO_STOP_0;
        VoFrame fr;
        VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_slot(VOK_IVAR, 0, wn), depth, &fr);
        if (pr != VOR_EXPLORE) return pr ? VO_STOP_1 : VO_STOP_0;
        /* (a copy: the walk may ask for another name) */
        int *own = sp_xmalloc(sizeof(int) * (size_t)nv);
        memcpy(own, vals, sizeof(int) * (size_t)nv);
        for (int i = 0; i < nv && !hit; i++) hit = vo_walk_node(w, own[i], depth + 1) != 0;
        free(own);
        if (vo_pred_leave(vo_walk_memo(w), &fr, hit)) return VO_STOP_1;
      }
    }
    else mi = class_recv_user_cmethod(c, node, recv, nm);
    if (mi >= 0 && mi < c->nscopes && imemo_dep_on) imemo_dep_scope(mi);   /* (its ret_range) */
    return (mi >= 0 && mi < c->nscopes && c->scopes[mi].ret_range) ? VO_STOP_1 : VO_STOP_0;
  }
  default:
    return VO_CONT;
  }
}

static int walk_range_source(Compiler *c, int node, VoNodeFn visit) {
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT,
    .max_depth = 16,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 1,
    .cycle_val = 0,
    .on_node = visit,
    .on_vp_special = vo_special_gave_up
  };
  return vo_walk_run(c, &cfg, node, c);
}

/* (a builtin's Method wrapper, `def __bam_N(__bam_r, __bam_a) = __bam_r[__bam_a]`: its boxed argument is whatever a
   `.call` of the Method passes, which no write in the program shows) */
static int bam_boxed_arg(Compiler *c, int node) {
  const char *vn = comp_ntype(c, node) == TY_POLY ? nt_str(c->nt, node, "name") : NULL;
  if (!vn || strncmp(vn, "__bam_a", 7) != 0) return 0;
  const Scope *s = comp_scope_of(c, node);
  return s && s->def_node >= 0 && nt_str(c->nt, s->def_node, "bam_sym") != NULL;
}
/* Can node's value be a Range, by its form: a Range-typed value, a read of
   a slot one was written into, an arm of a conditional, or a call of a
   method whose value can be one (Scope.ret_range)? Read through VoWalk
   with every VP shape (if, unless, case, case/in, begin, the rescue
   modifier and `||`/`&&`, both sides). */
int value_may_be_range(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || node >= nt->count) return 0;
  TyKind t = comp_ntype(c, node);
  if (t == TY_RANGE || comp_ty_is_rangesub(c, t)) return 1;
  switch (nt_kind(nt, node)) {
  case NK_RangeNode:
    return 1;
  case NK_LocalVariableReadNode:
    return local_range_held(c, node) || bam_boxed_arg(c, node);
  case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_InterpolatedStringNode:
  case NK_SymbolNode: case NK_InterpolatedSymbolNode: case NK_NilNode: case NK_TrueNode:
  case NK_FalseNode: case NK_ArrayNode: case NK_HashNode: case NK_SelfNode:
  case NK_ConstantReadNode: case NK_ConstantPathNode:
  case NK_ClassVariableReadNode: case NK_GlobalVariableReadNode:
    return 0;
  default:
    break;
  }
  return walk_range_source(c, node, range_value_node);
}

/* ...or an Enumerator (an ArithmeticSequence selects every step-th
   element, as a Range selects a span): its static type, or a local one of
   whose writes in its scope is one, or an element read out of an Array
   literal holding one (`[s, 1][0]`) */
static int index_value_enum(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  if (comp_ntype(c, v) == TY_ENUMERATOR) return 1;
  if (nt_kind(nt, v) == NK_ArrayNode) {
    int ne = 0; const int *el = nt_arr(nt, v, "elements", &ne);
    for (int k = 0; k < ne; k++) if (comp_ntype(c, el[k]) == TY_ENUMERATOR) return 1;
  }
  return 0;
}
/* (each walk visits a node once: a local written from a program method's answer on itself, `v = id(v)`, comes
   back to the same read, and a node seen again adds nothing) */
static int index_may_be_enum_at(Compiler *c, int node);
static int index_may_be_enum(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || node >= nt->count) return 0;
  CompCaches *cc = comp_caches(c);
  if (cc->ime.depth) return index_may_be_enum_at(c, node);
  if (cc->ime.cap < nt->count) {
    cc->ime.seen = sp_xrealloc(cc->ime.seen, sizeof(int) * (size_t)nt->count);
    memset(cc->ime.seen, 0, sizeof(int) * (size_t)nt->count);
    cc->ime.cap = nt->count; cc->ime.gen = 0;
  }
  cc->ime.gen++;
  cc->ime.depth++;
  int r = index_may_be_enum_at(c, node);
  cc->ime.depth--;
  return r;
}
static int index_may_be_enum_at(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || node >= nt->count) return 0;
  CompCaches *cc = comp_caches(c);
  if (node < cc->ime.cap) { if (cc->ime.seen[node] == cc->ime.gen) return 0; cc->ime.seen[node] = cc->ime.gen; }
  if (comp_ntype(c, node) == TY_ENUMERATOR) return 1;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, node, "name");
    int r = nt_ref(nt, node, "receiver");
    if (nm && sp_streq(nm, "[]") && r >= 0 && nt_kind(nt, r) == NK_ArrayNode && index_value_enum(c, r)) return 1;
    /* (a program method's answer: an Enumerator it answers, or the argument of this call a parameter it answers
       holds, `def id(v) = v` of `id((1..).step(2))`) */
    if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
      int mi = nm ? comp_self_call_mi(c, node, nm) : -1;
      if (mi >= 0 && mi < c->nscopes) {
        int lv[32], nl = method_value_leaves(c, mi, lv, 32);
        int an = 0; const int *av = nt_call_args(nt, node, &an);
        const Scope *ms = &c->scopes[mi];
        for (int l = 0; l < nl; l++) {
          if (comp_ntype(c, lv[l]) == TY_ENUMERATOR) return 1;
          if (nt_kind(nt, lv[l]) != NK_LocalVariableReadNode || ms->rest_idx >= 0) continue;
          const char *pn = nt_str(nt, lv[l], "name");
          for (int p = 0; pn && p < ms->nparams && p < an; p++)
            if (ms->pnames[p] && sp_streq(ms->pnames[p], pn) && nt_kind(nt, av[p]) != NK_SplatNode &&
                index_may_be_enum(c, av[p]))
              return 1;
        }
      }
    }
    /* (a Range's blockless step or %, on a receiver that may be one) */
    return nm && (sp_streq(nm, "step") || sp_streq(nm, "%")) && r >= 0 && nt_ref(nt, node, "block") < 0 &&
           value_may_be_range(c, r);
  }
  if (k != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, node, "name");
  Scope *sc = vn ? comp_scope_of(c, node) : NULL;
  if (!sc) return 0;
  int si = (int)(sc - c->scopes);
  for (int wi = comp_lvw_first_sc(c, si, vn); wi >= 0; wi = comp_lvw_next_sc(c, wi)) {
    if (nt_kind(nt, wi) != NK_LocalVariableWriteNode || comp_scope_of(c, wi) != sc) continue;
    const char *wn = nt_str(nt, wi, "name");
    int v = nt_ref(nt, wi, "value");
    if (wn && sp_streq(wn, vn) && v >= 0 && (comp_ntype(c, v) == TY_ENUMERATOR ||
        (nt_kind(nt, v) == NK_CallNode && index_may_be_enum(c, v)))) return 1;
  }
  return 0;
}
int index_may_be_range(Compiler *c, int node) {
  return value_may_be_range(c, node) || index_may_be_enum(c, node);
}

/* ---- may a boxed value be other than an Integer? -----------------------
   The question narrow_poly_int_locals asks of a boxed local's writes before
   it reads the local as an Integer: an Array index converts an object
   through its #to_int, truncates a Float or a Rational and raises for a
   String, and arithmetic beside it sees the value itself, so a value of any
   of those kinds keeps the local boxed. Answered like value_may_be_range,
   from positive evidence: a value whose static type is a kind other than
   Integer (or nil, which an index refuses either way) reaching the node by
   form -- an arm of a conditional, a local's write, an element read out of
   an Array literal holding one. */
static int array_src_holds_non_int(VoWalk *w, Compiler *c, int recv, int depth) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || recv >= nt->count) return 0;
  NodeKind rk = nt_kind(nt, recv);
  if (rk == NK_ArrayNode) {
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_elem(recv, 0), depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr;
    int r = 0, ne = 0;
    const int *el = nt_arr(nt, recv, "elements", &ne);
    for (int k = 0; k < ne && !r; k++) {
      if (nt_kind(nt, el[k]) != NK_SplatNode) { r = vo_walk_node(w, el[k], depth + 1); continue; }
      /* `[*src]` holds src's elements */
      int src = nt_ref(nt, el[k], "expression");
      if (src < 0) continue;
      TyKind st = comp_ntype(c, src);
      if (!ty_is_array(st)) {
        /* a value other than an Array is held itself (nil, none) */
        r = vo_walk_node(w, src, depth + 1);
        continue;
      }
      TyKind et = ty_array_elem(st);
      r = (et != TY_INT && et != TY_NIL && et != TY_POLY && et != TY_UNKNOWN) ||
          array_src_holds_non_int(w, c, src, depth + 1);
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, r);
  }
  if (rk == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, recv, "name");
    Scope *sc = vn ? comp_scope_of(c, recv) : NULL;
    if (!vn || !sc) return 0;
    int si = (int)(sc - c->scopes);
    VoFrame fr;
    /* keyed apart from the value walk's own entry for this local (sub 0):
       `x = [x]` reads x as an element, and that read must still reach x's
       other writes rather than meet this walk as a cycle */
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), (VoKey){ VOK_LOCAL, si, 1, vn }, depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr;
    int r = 0;
    for (int wi = comp_lvw_first_sc(c, si, vn); wi >= 0 && !r; wi = comp_lvw_next_sc(c, wi)) {
      if (nt_kind(nt, wi) != NK_LocalVariableWriteNode || comp_scope_of(c, wi) != sc) continue;
      const char *wn = nt_str(nt, wi, "name");
      int v = nt_ref(nt, wi, "value");
      if (wn && sp_streq(wn, vn) && v >= 0 && nt_kind(nt, v) == NK_ArrayNode &&
          array_src_holds_non_int(w, c, v, depth + 1))
        r = 1;
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, r);
  }
  return 0;
}

/* Does a `next` the block body `n` owns answer a non-Integer? A `next` in
   a nested block, method or loop answers that one instead. */
static int block_next_non_int(VoWalk *w, const NodeTable *nt, int n, int depth) {
  if (n < 0 || depth > 200) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_callable_kind(k) || nt_is_while_or_until_kind(k) || k == NK_ForNode) return 0;
  if (k == NK_NextNode) {
    int an; const int *av = nt_call_args(nt, n, &an);
    if (an == 0) return 0;  /* nil */
    if (an > 1 || nt_kind(nt, av[0]) == NK_SplatNode) return 1;  /* an Array */
    return vo_walk_node(w, av[0], depth + 1);
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (block_next_non_int(w, nt, ch, depth + 1)) return 1;
  return 0;
}

static VoAction non_int_value_node(VoWalk *w, int node, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  TyKind t = comp_ntype(c, node);
  if (t == TY_INT || t == TY_NIL) return VO_STOP_0;
  if (t != TY_POLY && t != TY_UNKNOWN) return VO_STOP_1;
  if (nt_kind(nt, node) == NK_CallNode) {
    const char *nm = nt_str(nt, node, "name");
    int recv = nt_ref(nt, node, "receiver");
    static const char *const elem_rd[] = { "[]", "at", "fetch", "first", "last", "sample", NULL };
    /* A boxed call result can still be an object even if every use
       expects an integer. Only element reads have a source proof below. */
    if (recv < 0 || !nm || !str_in(nm, elem_rd)) return VO_STOP_1;
    if (array_src_holds_non_int(w, c, recv, depth + 1)) return VO_STOP_1;
    if (sp_streq(nm, "fetch")) {
      /* a miss answers the default or the block's value */
      int na = 0;
      const int *args = nt_call_args(nt, node, &na);
      if (na >= 2 && vo_walk_node(w, args[1], depth + 1)) return VO_STOP_1;
      int blk = nt_ref(nt, node, "block");
      int body = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1;
      if (body >= 0 && (vo_walk_node(w, body, depth + 1) ||
                        block_next_non_int(w, nt, body, depth + 1))) return VO_STOP_1;
    }
    return VO_STOP_0;
  }
  return VO_CONT;
}

int value_may_be_non_int(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || node >= nt->count) return 0;
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT | VO_FOLLOW_LOCALS,
    .max_depth = 16,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 1,
    .cycle_val = 0,
    .on_node = non_int_value_node,
    .on_vp_special = vo_special_gave_up
  };
  return vo_walk_run(c, &cfg, node, c);
}

static VoAction range_element_node(VoWalk *w, int node, int depth, void *ud) {
  if (depth == 0) return array_src_holds_range(w, ud, node, depth) ? VO_STOP_1 : VO_STOP_0;
  return range_value_node(w, node, depth, ud);
}

int array_may_yield_range(Compiler *c, int recv) {
  return walk_range_source(c, recv, range_element_node);
}

/* Runtime typedefs `sp_<X>` a user class name could redefine. A user class whose
   name matches one gets a `u_`-prefixed C stem (`sp_u_<name>`) so its emitted
   struct/typedef/methods never collide with the runtime's own type. (Builtin
   class names like Range/Complex are reopened via the __oc_ path and never emit
   a fresh sp_<name> struct, so listing them here is merely harmless.) */
static int sp_name_collides_runtime(const char *n) {
  /* ONLY runtime-internal type names that are NOT Ruby classes. A builtin class
     (String, Range, Complex, Proc, ...) is reopened via the primitive/__oc_ path
     and never emits a fresh `sp_<name>` struct, so it does not collide -- and it
     must NOT be mangled, or the builtin-name checks (`sp_streq(dcn,"String")`)
     that share the C stem would stop matching. */
  static const char *const reserved[] = {
    "RbVal", "Val", "Bigint",
    "IntArray", "FloatArray", "StrArray", "PolyArray", "PtrArray",
    "IntIntHash", "IntStrHash", "StrIntHash", "StrStrHash", "SymPolyHash",
    "StrPolyHash", "PolyPolyHash", "BoundMethod", "Curry", "ProcCompose",
    "StrBuf", "Argf", "Argv", "condvar", "mutex", "queue", "thread",
    /* Random is a builtin handled specially (TY_RANDOM), never a user
       ClassInfo; a USER class/module named Random (`OpenSSL::Random`) would
       emit sp_Random_s and clash with the runtime sp_Random typedef. */
    "Random",
    /* runtime value types with no Ruby class of the same name: Process.times'
       struct (a `Benchmark::Tms` is a user class of that name), the range,
       rational and socket-option carriers, IO::Buffer's and Process::Status's */
    "Tms", "StrRange", "FloatRange", "BigRational", "RbValue", "SockOpt",
    "ProcessStatus", "IOBuffer",
    /* the runtime's own carriers, named after no Ruby class: a frozen
       literal's handle, Enumerable#sum's state, an eql? set, a require's
       candidate file, a wide proc call's arguments, a String enumerator */
    "StringLiteral", "SumState", "EqlSet", "LoadCand", "ProcWide", "EnumStr",
    "Addrinfo", "ChunkKeyRole", "CondVar", "CplxPart", "CplxWord", "DsendClass", "DsendRow", "DsendTable",
    "DsymTab", "EnumDirect", "EnumRunStep", "FiberStorageHashOps", "GsubWalk", "HOrd", "InjectOp",
    "IntBsearch", "MethodDef", "ObjPtrArray", "ObjRange", "PolyModeOps", "RangeSub", "RtClass",
    "StringLineWalk", "SymArray", "TimeFrac", "TimeMar", "TimeRange",
    "IntArrayPtrArray", "FloatArrayPtrArray", "StrArrayPtrArray", "SymArrayPtrArray", "PolyArrayPtrArray",
    /* Classes the runtime builds in C. A reopening is refused, but a NEW class
       of that name (`App::Mutex`, or OpenStruct without require "ostruct")
       would clash with the runtime's C names. The builtin-name checks read
       the Ruby name, not this stem, so mangling is safe here. */
    "Monitor", "Mutex", "Queue", "SizedQueue", "ConditionVariable", "Encoding",
    "OpenStruct",
    NULL };
  for (int i = 0; reserved[i]; i++) if (sp_streq(n, reserved[i])) return 1;
  return 0;
}
/* The C-identifier stem for a class: the name, disambiguated if it would clash
   with a runtime typedef. A stem past SP_CLASS_C_NAME_MAX keeps its first
   characters and a hash of the whole (salted past another class's stem):
   the emitters build casts and calls of a stem in fixed buffers, and a long
   (namespaced) name cut them short, so the C did not compile. Caller owns
   the returned string. */
#define SP_CLASS_C_NAME_MAX 40
static char *sp_class_c_name(const Compiler *c, const char *name) {
  if (!name) return NULL;
  char *m;
  if (!sp_name_collides_runtime(name)) m = sp_xstrdup(name);
  else {
    size_t n = strlen(name);
    m = malloc(n + 3);
    if (!m) return sp_xstrdup(name);
    m[0] = 'u'; m[1] = '_'; memcpy(m + 2, name, n + 1);
  }
  for (char *p = m; p && *p; p++) if (*p == ':') *p = '_';   /* (`Errno::ENOENT`) */
  if (!m || strlen(m) <= SP_CLASS_C_NAME_MAX) return m;
  char *s = malloc(SP_CLASS_C_NAME_MAX + 1);
  if (!s) return m;
  /* the cut backs up to a character's first byte: a C identifier is UTF-8 */
  int keep = SP_CLASS_C_NAME_MAX - 9;
  while (keep > 0 && ((unsigned char)m[keep] & 0xC0) == 0x80) keep--;
  for (unsigned salt = 0;; salt++) {
    snprintf(s, SP_CLASS_C_NAME_MAX + 1, "%.*s_%08x", keep, m, sp_strhash(m) + salt);
    int clash = 0;
    for (int k = 0; k < c->nclasses && !clash; k++)
      clash = c->classes[k].c_name && sp_streq(c->classes[k].c_name, s) && !sp_streq(c->classes[k].name, name);
    if (!clash) break;
  }
  free(m);
  return s;
}
/* name -> class index: chains over the classes' names, each name linked
   once, at its lowest index. The lookups by name (comp_class_c_name_lookup,
   comp_class_c_name_exists) run during the walk and the passes, and a scan
   over the classes made each O(classes). A class keeps the name comp_class_new
   gives it, so each class is linked as it is made, and the chains are
   relinked, ascending, when the classes outgrow the buckets. */
static int class_hash_find(const Compiler *c, const char *name) {
  if (!c->class_buckets || !name) return -1;
  int best = -1;
  for (int i = c->class_head[sp_strhash(name) % (unsigned)c->class_buckets]; i >= 0; i = c->class_next[i])
    if (c->classes[i].name && sp_streq(c->classes[i].name, name)) best = i;
  return best;
}
static void class_hash_link(Compiler *c, int i) {
  const char *n = c->classes[i].name;
  if (!n) return;
  unsigned b = sp_strhash(n) % (unsigned)c->class_buckets;
  c->class_next[i] = c->class_head[b];
  c->class_head[b] = i;
}
/* def node -> class index: chains over the classes' def_node, in the name
   chains' buckets. A def_node is not unique (a builder write makes several
   classes, Toplevel and the made-up classes have none), so each chain is
   kept in ascending index and walked for the node's classes in turn. A
   class is linked once comp_class_new has set its def_node, and moved by
   comp_class_set_def, the one writer after it. */
static void class_def_link(Compiler *c, int i) {
  int d = c->classes[i].def_node, *p;
  c->class_def_next[i] = -1;
  if (d < 0) return;
  for (p = &c->class_def_head[(unsigned)d % (unsigned)c->class_buckets]; *p >= 0 && *p < i; p = &c->class_def_next[*p]) {}
  c->class_def_next[i] = *p;
  *p = i;
}
static void class_def_unlink(Compiler *c, int i) {
  int d = c->classes[i].def_node, *p;
  if (d < 0) return;
  for (p = &c->class_def_head[(unsigned)d % (unsigned)c->class_buckets]; *p >= 0 && *p != i; p = &c->class_def_next[*p]) {}
  if (*p == i) *p = c->class_def_next[i];
}
static void class_hash_add(Compiler *c, int i) {
  if (c->nclasses > c->class_buckets) {
    if (!c->class_buckets) c->class_hash_check = elab_check_on(c);
    int nb = c->class_buckets ? c->class_buckets * 2 : 64;
    free(c->class_head);
    free(c->class_def_head);
    c->class_head = sp_xmalloc(sizeof(int) * (size_t)nb);
    c->class_next = sp_xrealloc(c->class_next, sizeof(int) * (size_t)nb);
    c->class_def_head = sp_xmalloc(sizeof(int) * (size_t)nb);
    c->class_def_next = sp_xrealloc(c->class_def_next, sizeof(int) * (size_t)nb);
    for (int b = 0; b < nb; b++) c->class_head[b] = c->class_def_head[b] = -1;
    c->class_buckets = nb;
    for (int k = 0; k < i; k++) { class_hash_link(c, k); class_def_link(c, k); }
  }
  class_hash_link(c, i);
}

/* Class k lies inside class encl (a header under another's body, or
   `class A::B`). comp_class_new gave it the builtin flag and core slot its
   leaf names when it was registered, but a nested `Foo::Process` is not
   Process: both are cleared and the slot is left to the top-level class
   (made later or never: Process, GC and Random have none of the program's). */
void comp_node_class_invalidate(Compiler *c) {
  if (!c) return;
  if (++c->node_class_gen >= UINT32_MAX - 1u) {
    for (int i = 0; i < c->node_cap; i++)
      if (c->node_class_epoch[i] != UINT32_MAX) c->node_class_epoch[i] = 0;
    c->node_class_gen = 1;
  }
}

void comp_node_set_class(Compiler *c, int id, int ref) {
  if (!c || id < 0) return;
  if (id >= c->node_cap) comp_resize_node_arrays(c, c->nt && c->nt->count > id ? c->nt->count : id + 1);
  int changed = c->node_class_epoch[id] != UINT32_MAX || c->node_class[id] != ref;
  c->node_class[id] = ref;
  c->node_class_epoch[id] = UINT32_MAX;
  if (changed) c->node_class_sets++;
  if (changed && c->node_class_ready) comp_node_class_invalidate(c);
}

int comp_class_ref_from_core(const Compiler *c, int core) {
  if (core < 0 || core >= CORE_N) return CLASS_REF_NONE;
  int ci = c->core_cls[core];
  return ci >= 0 ? ci : CLASS_REF_CORE(core);
}

int comp_class_ref_core(const Compiler *c, int ref) {
  if (CLASS_REF_IS_CORE(ref)) {
    int core = CLASS_REF_TO_CORE(ref);
    return core >= 0 && core < CORE_N ? core : -1;
  }
  if (ref >= 0 && ref < c->nclasses) return c->classes[ref].core_slot;
  return -1;
}

const char *comp_class_ref_name(const Compiler *c, int ref) {
  if (ref >= 0 && ref < c->nclasses) return c->classes[ref].name;
  if (CLASS_REF_IS_CORE(ref)) return core_class_name(CLASS_REF_TO_CORE(ref));
  return NULL;
}

void comp_class_nested(Compiler *c, int k, int encl) {
  c->classes[k].enclosing_class = encl;
  comp_class_path_moved_at(k);
  if (comp_class_in_namespace(c, k)) {
    int core = c->classes[k].core_slot;
    if (core >= 0 && c->core_cls[core] == k) c->core_cls[core] = -1;
    if (!c->classes[k].name || !strstr(c->classes[k].name, "::")) {
      c->classes[k].is_builtin_const = 0;
      c->classes[k].core_slot = -1;
    }
  }
  comp_node_class_invalidate(c);
}

/* See compiler.h. Object's body is the top level's: CRuby's Object holds
   the top-level constants, so `class Object; module Process` reopens the
   builtin Process, though the class records Object as its enclosure. */
int comp_class_in_namespace(const Compiler *c, int k) {
  int e = c->classes[k].enclosing_class;
  return e >= 0 && e != comp_core_class(c, CORE_OBJECT);
}

const char *comp_class_sym(const ClassInfo *ci) { return ci->name && ci->c_name && strchr(ci->name, ':') ? ci->c_name : ci->name; }
ClassInfo *comp_class_new(Compiler *c, const char *name, int def_node) {
  SP_VEC_ENSURE(c->classes, c->cclasses, c->nclasses + 1, 8);
  ClassInfo *ci = &c->classes[c->nclasses++];
  c->anon_struct_ids_valid = 0;
  memset(ci, 0, sizeof(*ci));
  ci->idx = c->nclasses - 1;
  comp_ver_grow(&comp_class_ver, &comp_class_ver_cap, c->nclasses);
  comp_touch_global_r(5);    /* a new class is a change of the tables */
  { ci->ctor_reachable = 1; comp_touch_class(ci->idx); }   /* conservatively, until compute_instantiated's early pass has looked */
  ci->ctor_site = 1;
  ci->name = name ? sp_xstrdup(name) : NULL;
  class_hash_add(c, ci->idx);
  ci->c_name = sp_class_c_name(c, name);
  ci->is_builtin_const = is_builtin_class_name(name) || is_builtin_module_const_name(name) || is_builtin_exception_name(name);
  /* Creation is where a builtin's name becomes a class id. The fill moves
     to the class entity later (#9898); the first class of this name answers
     until then. */
  int core = builtin_core_class_slot(name);
  ci->core_slot = (short)core;
  if (core >= 0 && c->core_cls[core] < 0) c->core_cls[core] = ci->idx;
  { ci->def_node = def_node; comp_touch_class(ci->idx); }
  class_def_link(c, ci->idx);
  if (nt_int(c->nt, def_node, "class_new_anonymous", 0) || class_def_builder(c->nt, def_node) >= 0) c->has_anonymous_classes = 1;
  ci->parent = -1;
  ci->enclosing_class = -1;
  comp_node_class_invalidate(c);
  return ci;
}

/* The name chains, linked again after comp_class_rename */
void comp_class_relink(Compiler *c) {
  for (int b = 0; b < c->class_buckets; b++) c->class_head[b] = -1;
  for (int k = 0; k < c->nclasses; k++) class_hash_link(c, k);
  comp_node_class_invalidate(c);
}
/* Class i takes the name `name` in place of the one comp_class_new gave it,
   and the C name made of it. A lookup by name finds it under the new
   name once comp_class_relink has run (one relink for many renames). */
void comp_class_rename(Compiler *c, int i, const char *name) {
  ClassInfo *ci = &c->classes[i];
  free(ci->name);
  ci->name = sp_xstrdup(name);
  free(ci->c_name);
  ci->c_name = NULL;
  ci->c_name = sp_class_c_name(c, name);
  c->class_cname_n = 0;
  int nested_leaf = comp_class_in_namespace(c, i) && (!name || !strstr(name, "::"));
  ci->is_builtin_const = !nested_leaf && (is_builtin_class_name(name) || is_builtin_module_const_name(name));
  ci->core_slot = nested_leaf ? -1 : (short)builtin_core_class_slot(name);
  comp_class_path_moved_at(i);
  comp_touch_class(i);
  c->node_class_sets++;
  comp_node_class_invalidate(c);
}

/* The compiler's top-level pseudo-class is made only when first needed.
   Its name is lowercase, which no Ruby constant is, so a program's own
   class Toplevel stays a class of its own. */
int comp_toplevel_class_make(Compiler *c) {
  if (c->toplevel_class < 0) c->toplevel_class = comp_class_new(c, "toplevel", -1)->idx;
  return c->toplevel_class;
}

/* can a computed instance_variable_set reach an instance of some class (or
   main)? Then names no class declares live in the object-keyed table, and
   the by-name reads consult it (#8219) */
int comp_any_computed_ivar_set(Compiler *c) {
  for (int k = 0; k < c->nclasses; k++) if (c->classes[k].computed_ivar_set) return 1;
  return 0;
}

int comp_class_c_name_exists(Compiler *c, const char *name) {
  if (!c || !name || !c->class_buckets) return 0;
  for (int i = c->class_head[sp_strhash(name) % (unsigned)c->class_buckets]; i >= 0; i = c->class_next[i])
    if (c->classes[i].name && sp_streq(c->classes[i].name, name)) return 1;
  return 0;
}

int comp_class_c_name_lookup(const Compiler *c, const char *name) {
  return c && name ? class_hash_find(c, name) : -1;
}

int comp_class_mangled_name_exists(Compiler *c, const char *mangled) {
  if (!c || !mangled || c->nclasses <= 0) return 0;
  if (c->class_cname_n != c->nclasses) {
    int start = 0;
    if (c->class_cname_n > 0 && c->class_cname_n < c->nclasses && c->nclasses * 2 <= c->class_cname_cap) {
      start = c->class_cname_n;
    } else {
      int need = 16;
      while (need < c->nclasses * 2) need *= 2;
      if (need > c->class_cname_cap) {
        free(c->class_cname_slots);
        c->class_cname_slots = sp_xmalloc(sizeof(int) * (size_t)need);
        c->class_cname_cap = need;
      }
      memset(c->class_cname_slots, 0, sizeof(int) * (size_t)c->class_cname_cap);
    }
    unsigned mask = (unsigned)(c->class_cname_cap - 1);
    for (int i = start; i < c->nclasses; i++) {
      const char *cn = c->classes[i].c_name;
      if (!cn) continue;
      unsigned h = sp_strhash(cn) & mask;
      while (c->class_cname_slots[h]) {
        if (sp_streq(c->classes[c->class_cname_slots[h] - 1].c_name, cn)) break;
        h = (h + 1) & mask;
      }
      if (!c->class_cname_slots[h]) c->class_cname_slots[h] = i + 1;
    }
    c->class_cname_n = c->nclasses;
  }
  unsigned mask = (unsigned)(c->class_cname_cap - 1);
  for (unsigned h = sp_strhash(mangled) & mask; c->class_cname_slots[h]; h = (h + 1) & mask)
    if (sp_streq(c->classes[c->class_cname_slots[h] - 1].c_name, mangled)) return 1;
  return 0;
}

/* The lowest-index class whose def_node is node, -1 for none, and the next
   class of the same def_node after k. SPINEL_ELAB_CHECK=1 also scans the
   classes and reports where the chains answer otherwise. */
static int class_def_scan(const Compiler *c, int node, int from) {
  int k = from;
  while (k < c->nclasses && c->classes[k].def_node != node) k++;
  return k < c->nclasses ? k : -1;
}
static int class_def_from(const Compiler *c, int node, int i) {
  for (; i >= 0 && c->classes[i].def_node != node; i = c->class_def_next[i]) {}
  return i;
}
int comp_class_of_def(const Compiler *c, int node) {
  if (node < 0 || !c->class_buckets) return -1;
  int i = class_def_from(c, node, c->class_def_head[(unsigned)node % (unsigned)c->class_buckets]);
  if (c->class_hash_check && class_def_scan(c, node, 0) != i)
    fprintf(stderr, "spinel: class index check: def node %d is class %d, the scan finds %d\n", node, i, class_def_scan(c, node, 0));
  return i;
}
int comp_class_def_next(const Compiler *c, int k) {
  int node = c->classes[k].def_node;
  if (node < 0) return -1;
  int i = class_def_from(c, node, c->class_def_next[k]);
  if (c->class_hash_check && class_def_scan(c, node, k + 1) != i)
    fprintf(stderr, "spinel: class index check: def node %d after class %d is class %d, the scan finds %d\n", node, k, i, class_def_scan(c, node, k + 1));
  return i;
}
void comp_class_set_def(Compiler *c, int k, int node) {
  class_def_unlink(c, k);
  { c->classes[k].def_node = node; comp_touch_class(c->classes[k].idx); }
  class_def_link(c, k);
}

/* The first-created class of core slot k, or -1 before it is made. */
int comp_core_class(const Compiler *c, int k) {
  return k < 0 ? -1 : c->core_cls[k];
}
/* See compiler.h */
int comp_basic_standin(const Compiler *c, int k) {
  return c->basic_standin_def && k >= 0 && k < c->nclasses && c->classes[k].def_node == c->basic_standin_def - 1;
}
/* See compiler.h */
const char *comp_queue_wrapper(const Compiler *c, int ci) {
  const char *b = ci >= 0 && ci < c->nclasses ? queue_base_builtin(c->classes[ci].name) : NULL;
  int def = b ? c->classes[ci].def_node : -1;
  if (def < 0) return NULL;
  int tier = nt_file_tier(c->nt, (int)nt_int(c->nt, def, "node_file", 0));
  return tier == (sp_streq(b, "OpenStruct") ? SP_LIB_LIB : SP_LIB_BUILTIN) ? b : NULL;
}
/* See compiler.h */
int comp_queue_base(const Compiler *c, const char *builtin) {
  for (int k = 0; builtin && k < c->nclasses; k++) {
    const char *b = comp_queue_wrapper(c, k);
    if (b && sp_streq(b, builtin)) return k;
  }
  return -1;
}
/* The class of a builtin's name, through its core slot; a name no slot
   has is looked up by name as before (#10793) */
int comp_builtin_class_named(Compiler *c, const char *name) {
  int k = builtin_core_class_slot(name);
  return k >= 0 ? comp_core_class(c, k) : comp_class_at_ruby_path(c, name);
}

/* A class method specialized from a core reopening still supers from
   the source table. Kernel's definitions are filed on Object and main. */
int comp_replaced_class_core(Compiler *c, const Scope *s, const char *name) {
  if (!name || s->def_node < 0 || (s->is_cmethod && !s->is_cmethod_copy)) return -1;
  if (s->is_cmethod_copy) {
    int src = comp_def_oldest(c, s->def_node);
    if (src < 0 || c->scopes[src].is_cmethod) return -1;
    s = &c->scopes[src];
  }
  const char *owner = NULL;
  core_method_vis("Class", name, 1, &owner);
  int slot = owner ? builtin_core_class_slot(owner) : -1;
  if (slot < 0) return -1;
  if (nt_int(c->nt, s->def_node, "kernel_def", 0)) return slot == CORE_KERNEL ? slot : -1;
  return s->class_id >= 0 && s->class_id == comp_core_class(c, slot) ? slot : -1;
}

static unsigned name_idx_hash(const char *s) { return sp_strhash(s); }

/* The probe alone, over the entries already in the table */
static int name_idx_find_in(const NameIdx *x, char *const *list, const char *name) {
  if (!x->cap) return -1;
  unsigned m = (unsigned)x->cap - 1;
  for (unsigned k = name_idx_hash(name) & m; x->slot[k]; k = (k + 1) & m)
    if (sp_streq(list[x->slot[k] - 1], name)) return x->slot[k] - 1;
  return -1;
}

static void name_idx_put(NameIdx *x, const char *name, int i) {
  unsigned m = (unsigned)x->cap - 1;
  for (unsigned k = name_idx_hash(name) & m; ; k = (k + 1) & m)
    if (!x->slot[k]) { x->slot[k] = i + 1; return; }
}

/* The position of name in list[0..n), or -1 */
int name_idx_find(NameIdx *x, char *const *list, int n, const char *name) {
  if (!name || n <= 0) return -1;
  if (x->list != list || x->n > n) { x->list = list; x->n = 0; if (x->slot) memset(x->slot, 0, sizeof(int) * (size_t)x->cap); }
  if (n * 2 > x->cap) {
    int cap = x->cap ? x->cap : 16;
    while (n * 2 > cap) cap *= 2;
    free(x->slot);
    x->slot = sp_xcalloc((size_t)cap, sizeof(int));
    x->cap = cap;
    x->n = 0;
  }
  for (; x->n < n; x->n++)
    if (name_idx_find_in(x, list, list[x->n]) < 0) name_idx_put(x, list[x->n], x->n);
  return name_idx_find_in(x, list, name);
}

int comp_ivar_index(ClassInfo *ci, const char *name) {
  IMEMO_DEP_CLASS(ci->idx);
  return name_idx_find(&ci->ivars_ix, ci->ivars, ci->nivars, name);
}

/* Resolve the backing slot with the same spelling in inference and emission. */
int comp_attr_ivar_index(ClassInfo *ci, const char *base) {
  char local[258];
  size_t len = strlen(base);
  char *ivar = len + 2 <= sizeof local ? local : sp_xmalloc(len + 2);
  ivar[0] = '@';
  memcpy(ivar + 1, base, len + 1);
  int idx = comp_ivar_index(ci, ivar);
  if (ivar != local) free(ivar);
  return idx;
}

static unsigned g_ivar_gen = 0;
unsigned comp_ivar_gen(void) { return g_ivar_gen; }

int comp_ivar_intern(ClassInfo *ci, const char *name, int side) {
  int idx = comp_ivar_index(ci, name);
  if (idx >= 0) {
    if (side & ~ci->ivar_side[idx]) { ci->ivar_side[idx] |= (unsigned char)side; g_ivar_gen++; comp_touch_class(ci->idx); }
    return idx;
  }
  if (ci->nivars >= ci->civars) {
    ci->civars = ci->civars ? ci->civars * 2 : 8;
    ci->ivars = sp_xrealloc(ci->ivars, sizeof(char *) * (size_t)ci->civars);
#define GROW_IVAR_ARR(f, T) ci->f = sp_xrealloc((T *)ci->f, sizeof(T) * (size_t)ci->civars);
    CLASS_IVAR_ARRAYS(GROW_IVAR_ARR)
#undef GROW_IVAR_ARR
  }
  ci->ivars[ci->nivars] = sp_xstrdup(name);
#define ZERO_IVAR_ARR(f, T) ((T *)ci->f)[ci->nivars] = 0;
  CLASS_IVAR_ARRAYS(ZERO_IVAR_ARR)
#undef ZERO_IVAR_ARR
  ci->ivar_side[ci->nivars] = (unsigned char)side;
  g_ivar_gen++;
  comp_touch_class(ci->idx);    /* a new ivar is a change of the table */
  return ci->nivars++;
}

int comp_ivar_on(const ClassInfo *ci, int iv, int side) {
  IMEMO_DEP_CLASS(ci->idx);
  return iv >= 0 && iv < ci->nivars && (ci->ivar_side[iv] & side) != 0;
}

int comp_inst_ivar_index(ClassInfo *ci, const char *name) {
  int iv = comp_ivar_index(ci, name);
  return comp_ivar_on(ci, iv, IVS_INST) ? iv : -1;
}

int comp_class_ivar_index(ClassInfo *ci, const char *name) {
  int iv = comp_ivar_index(ci, name);
  return comp_ivar_on(ci, iv, IVS_CLASS) ? iv : -1;
}

int comp_inst_ivar_count(const ClassInfo *ci) {
  int n = 0;
  for (int i = 0; i < ci->nivars; i++) n += comp_ivar_on(ci, i, IVS_INST);
  return n;
}

/* Swap ivars a and b of ci with every per-ivar fact. */
static void ivar_entry_swap(ClassInfo *ci, int a, int b) {
  g_ivar_gen++;
  char *nm = ci->ivars[a]; ci->ivars[a] = ci->ivars[b]; ci->ivars[b] = nm;
#define SWAP_IVAR_ARR(f, T) do { T *_p = (T *)ci->f, _t = _p[a]; _p[a] = _p[b]; _p[b] = _t; } while (0);
  CLASS_IVAR_ARRAYS(SWAP_IVAR_ARR)
#undef SWAP_IVAR_ARR
}

/* Intern a Struct/Data member's backing ivar as the next member: members sit
   at ivars[0..nmembers), in declaration order, ahead of any other ivar the
   class already interned (an attr's, or one a method assigns). */
int comp_member_intern(ClassInfo *ci, const char *name) {
  int idx = comp_ivar_intern(ci, name, IVS_INST);
  if (idx < ci->nmembers) return idx;
  int m = ci->nmembers;
  if (idx != m) {
    comp_touch_class(ci->idx);  /* the ivars are renumbered */
    ivar_entry_swap(ci, idx, m);
  }
  return ci->nmembers++;
}

/* The member index of a Struct/Data's `@name`, or -1 for a name that is no
   member (an attr's or a method's own ivar is not one). */
int comp_member_index(ClassInfo *ci, const char *name) {
  int idx = comp_ivar_index(ci, name);
  return idx < ci->nmembers ? idx : -1;
}

int comp_cvar_index(ClassInfo *ci, const char *name) {
  IMEMO_DEP_CLASS(ci->idx);
  for (int i = 0; i < ci->ncvars; i++)
    if (sp_streq(ci->cvars[i], name)) return i;
  return -1;
}

/* A subclass shares the class variable a superclass declares, so the slot (one
   file-scope static per declaring class) belongs to the topmost ancestor that
   has an entry for `name`, or to `cid` itself when none does. Every reader and
   writer of a class variable goes through here before it looks the entry up or
   builds the slot's name. */
/* Is `n` a class variable name: `@@` and an identifier (a letter, an
   underscore or a byte of a non-ASCII character first, digits after)? A
   class_variable_get / _set / _defined? with a literal name that is not one
   raises CRuby's NameError when it runs, and declares nothing. */
int cvar_name_ok(const char *n) {
  if (!n || n[0] != '@' || n[1] != '@') return 0;
  const unsigned char *p = (const unsigned char *)n + 2;
  if (!(*p == '_' || isalpha(*p) || *p >= 0x80)) return 0;
  for (p++; *p; p++) if (!(*p == '_' || isalnum(*p) || *p >= 0x80)) return 0;
  return 1;
}
/* Is `n` an instance variable name: `@` and an identifier, as
   cvar_name_ok asks of `@@`? An instance_variable_get / _set / _defined?
   with a literal name that is not one (`"bad"`, `:@1`, `:@@x`) raises
   CRuby's NameError when it runs. */
int ivar_name_ok(const char *n) {
  if (!n || n[0] != '@') return 0;
  const unsigned char *p = (const unsigned char *)n + 1;
  if (!(*p == '_' || isalpha(*p) || *p >= 0x80)) return 0;
  for (p++; *p; p++) if (!(*p == '_' || isalnum(*p) || *p >= 0x80)) return 0;
  return 1;
}
/* Does `n` begin as a constant's name does: an ASCII capital, or a non-ASCII
   capital or titlecase letter (`Ü`)? The rest of the name is not read. */
int sp_re_char_const_initial(uint32_t cp);   /* lib/regexp/re_spinel.c */
int const_initial_ok(const char *n) {
  const unsigned char *p = (const unsigned char *)n;
  if (!p || !*p) return 0;
  if (*p < 0x80) return *p >= 'A' && *p <= 'Z';
  uint32_t cp; int len;
  if ((*p & 0xE0) == 0xC0)      { cp = *p & 0x1F; len = 2; }
  else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; len = 3; }
  else if ((*p & 0xF8) == 0xF0) { cp = *p & 0x07; len = 4; }
  else return 0;
  for (int i = 1; i < len; i++) {
    if ((p[i] & 0xC0) != 0x80) return 0;
    cp = (cp << 6) | (p[i] & 0x3F);
  }
  return sp_re_char_const_initial(cp);
}
int ivar_compiler_private(const char *n) {
  return n && n[0] == '@' && (unsigned char)n[1] == SP_IVAR_PRIVATE_MARK;
}
/* The module among those cid includes, or that they include in turn, that declares name (name NULL: that is module
   `only`), the most recent include first. -1 for none. */
static int cvar_included_owner(const Compiler *c, int cid, const char *name, int only, int depth) {
  const ClassInfo *ci = &c->classes[cid];
  for (int i = ci->nincluded_mods - 1; i >= 0 && depth < 64; i--) {
    int m = ci->included_mods[i];
    if (m < 0 || m >= c->nclasses) continue;
    if (name ? comp_cvar_index(&c->classes[m], name) >= 0 : m == only) return m;
    int r = cvar_included_owner(c, m, name, only, depth + 1);
    if (r >= 0) return r;
  }
  return -1;
}
int comp_includes_module(const Compiler *c, int cid, int m) { return cvar_included_owner(c, cid, NULL, m, 0) >= 0; }
int comp_cvar_owner(const Compiler *c, int cid, const char *name) {
  int owner = cid;
  if (cid < 0 || !name) return cid;
  for (int p = c->classes[cid].parent; p >= 0; p = c->classes[p].parent)
    if (comp_cvar_index(&c->classes[p], name) >= 0) owner = p;
  if (owner != cid || comp_cvar_index(&c->classes[cid], name) >= 0) return owner;
  /* No class in the chain declares it: a module included along it may. A
     module's method is copied into each class including it, and a class
     variable it reads (a parameter default `x = @@x`) is the module's,
     which the copy's own class does not name (the most recent include
     first, as Ruby's ancestors run) */
  for (int p = cid; p >= 0; p = c->classes[p].parent) {
    int m = cvar_included_owner(c, p, name, -1, 0);
    if (m >= 0) return m;
  }
  /* A module it extends gives the class none of its variables. Under a
     prepended module, which is not looked up here, the extended one's is
     still taken. */
  int prepends = 0;
  for (int p = cid; p >= 0; p = c->classes[p].parent) prepends |= c->classes[p].nprepended_mods > 0;
  for (int p = cid; prepends && p >= 0; p = c->classes[p].parent) {
    const ClassInfo *ci = &c->classes[p];
    for (int i = ci->nextended_mods - 1; i >= 0; i--) {
      int m = ci->extended_mods[i];
      if (m >= 0 && m < c->nclasses && comp_cvar_index(&c->classes[m], name) >= 0) return m;
    }
  }
  return owner;
}

int comp_cvar_intern(ClassInfo *ci, const char *name) {
  int idx = comp_cvar_index(ci, name);
  if (idx >= 0) return idx;
  if (ci->ncvars >= ci->ccvars) {
    ci->ccvars = ci->ccvars ? ci->ccvars * 2 : 8;
    ci->cvars = sp_xrealloc(ci->cvars, sizeof(char *) * (size_t)ci->ccvars);
    ci->cvar_types = sp_xrealloc((TyKind *)ci->cvar_types, sizeof(TyKind) * (size_t)ci->ccvars);
    ci->cvar_nullable_int = sp_xrealloc(ci->cvar_nullable_int, (size_t)ci->ccvars);
    ci->cvar_nullable_int_elem = sp_xrealloc(ci->cvar_nullable_int_elem, (size_t)ci->ccvars);
  }
  comp_table_gen++;
  ci->cvars[ci->ncvars] = sp_xstrdup(name);
  ((TyKind *)ci->cvar_types)[ci->ncvars] = TY_UNKNOWN;
  comp_touch_class(ci->idx);    /* a new cvar is a change of the table */
  ci->cvar_nullable_int[ci->ncvars] = 0;
  ci->cvar_nullable_int_elem[ci->ncvars] = 0;
  return ci->ncvars++;
}

/* Scopes moved to another class for an instance_exec block, each with the
   class it was defined in (comp_scope_move_begin). The move is for the
   block's self and ivars; which methods a class defines does not change
   with it. The index below is dropped on every comp_scope_index_set_frozen,
   frozen or not, so it can be rebuilt during a move, and keyed by the
   current class it filed a moved Evaluator.label under Plain#label's key: a
   poly dispatch of `label` in the block then called the class method for a
   Plain and raised ArgumentError. So the index keys every scope by its own
   class, and a lookup skips a scope while it is moved: under its own class
   it would be named by the class it was moved to. A scope moved twice (a
   block in a block) keeps its first record. */
static int *mv_s = NULL, *mv_cls = NULL, *mv_cm = NULL;
static int mv_n = 0, mv_cap = 0;
/* Is a scope moved for an instance_exec block right now (comp_scope_move_begin)?
   A memo keyed on the scopes' classes is not filled while one is. */
int comp_scope_moving(void) { return mv_n > 0; }
static Compiler *mv_c = NULL;
void comp_scope_move_begin(Compiler *c, int s) {
  if (mv_n == mv_cap) {
    mv_cap = mv_cap ? mv_cap * 2 : 8;
    mv_s = sp_xrealloc(mv_s, sizeof(int) * (size_t)mv_cap);
    mv_cls = sp_xrealloc(mv_cls, sizeof(int) * (size_t)mv_cap);
    mv_cm = sp_xrealloc(mv_cm, sizeof(int) * (size_t)mv_cap);
  }
  mv_s[mv_n] = s; mv_cls[mv_n] = c->scopes[s].class_id; mv_cm[mv_n] = c->scopes[s].is_cmethod;
  mv_n++; mv_c = c;
}
void comp_scope_move_end(void) { if (mv_n > 0) mv_n--; }
int comp_scope_move_depth(void) { return mv_n; }
/* A refusal longjmps out of the emission (a unit abandoned, a probe's arm
   dropped) past the code that moves a scope back, which left the scope in
   the other class: the class method a later unit called was then not found
   and refused as well. The recovery puts back every move made since the
   depth it saved, the latest first, so each scope ends with the class it had
   before its first move. */
void comp_scope_move_unwind(int depth) {
  while (mv_n > depth && mv_n > 0) {
    mv_n--;
    mv_c->scopes[mv_s[mv_n]].class_id = mv_cls[mv_n];
    mv_c->scopes[mv_s[mv_n]].is_cmethod = mv_cm[mv_n];
    comp_touch_scope_shape(mv_c, mv_s[mv_n]);
  }
}
int comp_scope_own_class(const Compiler *c, int s, int *is_cmethod) {
  for (int i = 0; i < mv_n; i++)
    if (mv_s[i] == s) { if (is_cmethod) *is_cmethod = mv_cm[i]; return mv_cls[i]; }
  if (is_cmethod) *is_cmethod = c->scopes[s].is_cmethod;
  return c->scopes[s].class_id;
}
static int sm_moved(int s) {
  for (int i = 0; i < mv_n; i++) if (mv_s[i] == s) return 1;
  return 0;
}
/* scope `s` is a method of (class_id, is_cm) a lookup may answer: not while
   it is moved, and not a version entry, which only the calls call_target
   binds to it reach. A general guard (entry == ENTRY_TABLE) is the table answer. */
static int sm_owns(const Compiler *c, int s, int class_id, int is_cm) {
  return c->scopes[s].class_id == class_id && (int)c->scopes[s].is_cmethod == is_cm &&
         c->scopes[s].entry != ENTRY_DISPATCH && (!mv_n || !sm_moved(s));
}
/* the same for a top-level method (a named entry is the method by name) */
static int sm_toplevel(const Compiler *c, int s) {
  return c->scopes[s].class_id < 0 && (!c->scopes[s].entry || c->scopes[s].entry == ENTRY_NAMED) &&
         (!mv_n || !sm_moved(s));
}

/* (class_id, name, is_cmethod) -> scope index, cached per scope count. Both
   lookups below otherwise scan all scopes in reverse, and they are called many
   times per node during the inference fixpoint (O(lookups * scopes)). The chain
   is head-inserted in ascending scope order, so it is in descending order and
   the first matching entry is the highest scope index -- the same "later
   definition wins" semantics as the reverse linear scan. Rebuilt when the scope
   count changes (no scopes are added during the fixpoint). */
static unsigned sm_hash(int class_id, const char *name, int is_cm) {
  unsigned h = sp_strhash(name);
  h ^= (unsigned)class_id * 2654435761u;
  h ^= (unsigned)(is_cm ? 0x9e3779b9u : 0);
  return h;
}
static int sm_nscopes = -1, sm_buckets = 0, sm_frozen = 0, sm_cap = 0;
static int *sm_next = NULL, *sm_head = NULL;
/* Parallel index for top-level methods (class_id < 0), keyed by name. Built in
   descending scope order so the chain head is the lowest scope index -- matching
   comp_method_index's "first definition wins" forward scan. */
static int *tm_next = NULL, *tm_head = NULL;
/* The index is only safe once scope shape (count + each scope's class_id/name/
   is_cmethod) stops changing: walk_scope and the register_* / prepend passes
   create and *rename* scopes, and a rename leaves the count unchanged, so a
   count-keyed cache would go stale. analyze_program freezes the index just
   before the inference fixpoint (where lookups are hottest and scope shape is
   fixed) and unfreezes at entry. While unfrozen, fall back to the linear scan. */
/* Bumped on every freeze/unfreeze transition so consumers that cache a result
   which is only stable while scope shape is fixed (e.g. hash_new_default_arg's
   per-node memo) can stamp their cache and discard it when the epoch changes. */
static unsigned sm_gen = 0;
void comp_scope_index_set_frozen(int f) { if (sm_frozen != f) { sm_gen++; comp_touch_global(); } sm_frozen = f; sm_nscopes = -1; }
int comp_scope_index_is_frozen(void) { return sm_frozen; }
unsigned comp_scope_index_gen(void) { return sm_gen; }
/* Scopes from `from` on into the chains, ascending so the highest scope
   index ends at the head: a redefined method is its LAST def, for a class
   and at the top level alike */
static int tm_count[2];
static void sm_add(Compiler *c, int from, int ns) {
  unsigned mask = (unsigned)(sm_buckets - 1);
  for (int s = from; s < ns; s++) {
    if (!c->scopes[s].name) continue;
    int cm, cls = comp_scope_own_class(c, s, &cm);
    if (cls >= 0) {
      unsigned b = sm_hash(cls, c->scopes[s].name, cm) & mask;
      sm_next[s] = sm_head[b]; sm_head[b] = s;
    }
    else {
      unsigned b = sm_hash(-1, c->scopes[s].name, 0) & mask;
      tm_next[s] = tm_head[b]; tm_head[b] = s;
      if (c->scopes[s].class_id < 0 && (!c->scopes[s].entry || c->scopes[s].entry == ENTRY_NAMED))
        tm_count[c->scopes[s].is_cmethod ? 1 : 0]++;
    }
  }
  sm_nscopes = ns;
}
static void sm_build(Compiler *c) {
  int ns = c->nscopes;
  /* While the index is frozen a scope is only ever appended -- the builtins'
     rewrites add a method per site, each followed by a lookup -- and the
     scopes already indexed keep their names and classes: the new ones go
     onto the chains. Rebuilt from nothing when the table was reset, shrank,
     or outgrew its bucket count. */
  if (sm_nscopes >= 0 && sm_buckets > 0 && ns > sm_nscopes && ns <= sm_buckets) {
    if (ns > sm_cap) {
      int cap = sm_buckets;
      int *n1 = realloc(sm_next, (size_t)cap * sizeof(int)), *n2 = n1 ? sp_xrealloc(tm_next, (size_t)cap * sizeof(int)) : NULL;
      if (n1) sm_next = n1;
      if (n2) tm_next = n2;
      if (!n1 || !n2) { sm_buckets = 0; sm_nscopes = ns; return; }
      sm_cap = cap;
    }
    sm_add(c, sm_nscopes, ns);
    return;
  }
  free(sm_next); free(sm_head); free(tm_next); free(tm_head);
  tm_count[0] = tm_count[1] = 0;
  int nb = 16;
  while (nb < ns * 2) nb <<= 1;
  sm_buckets = nb;
  sm_cap = nb;
  sm_next = malloc((size_t)sm_cap * sizeof(int));
  sm_head = malloc((size_t)sm_buckets * sizeof(int));
  tm_next = malloc((size_t)sm_cap * sizeof(int));
  tm_head = malloc((size_t)sm_buckets * sizeof(int));
  sm_nscopes = ns;
  if (!sm_next || !sm_head || !tm_next || !tm_head) { sm_buckets = 0; return; }
  for (int i = 0; i < sm_buckets; i++) { sm_head[i] = -1; tm_head[i] = -1; }
  sm_add(c, 0, ns);
}
/* scope s answers (class_id, side): a method of that side (0 the instance,
   1 the class side), or, for side 2, a receiverless call's in an instance
   of the class: an instance method or a module function of the module,
   which is also its private instance method (the later of the two
   answers); never by name a method only a bound call reaches
   (scope_by_name_hidden), which its version's lookup by def finds */
static int sm_owns_side(const Compiler *c, int s, int class_id, int side) {
  if (c->scopes[s].attr_version) return 0;
  if (side < 2) return sm_owns(c, s, class_id, side);
  return sm_owns(c, s, class_id, 0) || (scope_on_side(&c->scopes[s], 0) && sm_owns(c, s, class_id, 1));
}
static int sm_name_matches(const Compiler *c, int s, const char *name) {
  return c->scopes[s].name && (sp_streq(c->scopes[s].name, name) ||
         (!c->ver_built && comp_guard_named(&c->scopes[s]) && sp_streq(comp_scope_user_name(&c->scopes[s]), name)));
}
#ifdef SP_SMX_CHECK
/* The reverse scan: the highest scope that answers (class_id, name, side),
   so a later (reopened / transplanted) definition wins, matching the frozen
   index's ordering. Side 3 + side asks a top-level method's (sm_top_last). */
static int sm_scan(Compiler *c, int class_id, const char *name, int side) {
  for (int s = c->nscopes - 1; s >= 0; s--)
    if ((NT_WORK(), 0) || side >= 3 ? sm_toplevel(c, s) && !c->scopes[s].is_cmethod == !(side - 3) && c->scopes[s].name &&
                    sp_streq(c->scopes[s].name, name)
                  : sm_owns_side(c, s, class_id, side) && sm_name_matches(c, s, name)) return s;
  return -1;
}
#endif
/* The scopes by name for sm_scan's asks while the index is not frozen
   (smx): each scope under every name it has carried, its name and its
   shadow user name (comp_scope_user_name, which sm_name_matches reads for a
   mixin-guarded copy), so an ask reads the scopes of its name's bucket and
   not every scope of the program. A scope is entered when an ask first
   finds the scope count grown past the ones entered, and again under a new
   name where it is renamed (comp_scope_note_name; comp_scope_set_shadow
   for the user name). An entry is a candidate only: the ask checks the
   scope as sm_scan does (sm_owns_side, sm_name_matches), so a name the
   scope no longer carries answers nothing. A copy's class, side, entry or
   move changes no entry: they are read when asked. register_extends asked
   every scope per lookup of each copy's class methods, which grew with the
   square of the modules a program extends with (test/scale/module_functions.sh). */
/* (by_cls: the same scopes under each (name, class) they have carried, for an ask of one class's, smx_scan:
   a name every class defines, as each class's own `self.v` over an extend's copy, had the ask of one class
   read the scopes of all of them. A scope's class is written beside comp_touch_scope_shape, which enters it
   again here, comp_scope_note_name) */
static void smx_reset(CompCaches *cc) {
  free(cc->smx.by_name.head); free(cc->smx.by_name.e); free(cc->smx.by_cls.head); free(cc->smx.by_cls.e);
  memset(&cc->smx, 0, sizeof cc->smx);
}
static void smx_put(SmxTab *t, unsigned h, int s) {
  SP_VEC_ENSURE(t->e, t->cap, t->n + 1, 1024);
  if (2 * (t->n + 1) > t->nb) {   /* (rehash over twice the entries) */
    int nb = t->nb ? 2 * t->nb : 2048;
    int *hd = sp_xmalloc(sizeof(int) * (size_t)nb);
    for (int k = 0; k < nb; k++) hd[k] = -1;
    for (int k = 0; k < t->n; k++) { int b = (int)(t->e[k].h & (unsigned)(nb - 1)); t->e[k].next = hd[b]; hd[b] = k; }
    free(t->head); t->head = hd; t->nb = nb;
  }
  int b = (int)(h & (unsigned)(t->nb - 1));
  t->e[t->n] = (SmxEnt){ h, s, t->head[b] };
  t->head[b] = t->n++;
}
/* s under the name of hash h, unless it is there already (a shape write
   that kept the name enters nothing) */
static void smx_put_new(SmxTab *t, unsigned h, int s) {
  if (t->nb)
    for (int k = t->head[h & (unsigned)(t->nb - 1)]; k >= 0; k = t->e[k].next)
      if (t->e[k].s == s && t->e[k].h == h) return;
  smx_put(t, h, s);
}
/* the key of a name's hash and a class in by_cls */
static unsigned smx_cls_key(unsigned h, int class_id) { return (h ^ ((unsigned)class_id * 0x9E3779B1u)) * 0x85EBCA6Bu; }
static void smx_enter(Compiler *c, int s) {
  CompCaches *cc = comp_caches(c);
  const Scope *sc = &c->scopes[s];
  int cid = sc->class_id < 0 ? -1 : sc->class_id;
  if (sc->name) {
    unsigned h = sp_strhash(sc->name);
    smx_put_new(&cc->smx.by_name, h, s);
    smx_put_new(&cc->smx.by_cls, smx_cls_key(h, cid), s);
  }
  if (sc->shadow_user && (!sc->name || !sp_streq(sc->shadow_user, sc->name))) {
    unsigned h = sp_strhash(sc->shadow_user);
    smx_put_new(&cc->smx.by_name, h, s);
    smx_put_new(&cc->smx.by_cls, smx_cls_key(h, cid), s);
  }
}
static void smx_sync(Compiler *c) {
  CompCaches *cc = comp_caches(c);
  if (c->nscopes < cc->smx.upto) smx_reset(cc);
  for (; cc->smx.upto < c->nscopes; cc->smx.upto++) smx_enter(c, cc->smx.upto);
}
/* See compiler.h. */
void comp_scope_note_name(Compiler *c, int s) {
  CompCaches *cc = c->comp_caches;
  if (cc && s >= 0 && s < cc->smx.upto) smx_enter(c, s);   /* (a scope not entered yet is entered under its names then) */
}
/* sm_scan over the entries of the name and the class (every side's answer is a scope of class_id, sm_owns):
   the highest scope that answers */
static int smx_scan(Compiler *c, int class_id, const char *name, int side) {
  smx_sync(c);
  CompCaches *cc = comp_caches(c);
  if (!cc->smx.by_cls.nb) return -1;
  unsigned h = smx_cls_key(sp_strhash(name), class_id);
  int best = -1;
  for (int k = cc->smx.by_cls.head[h & (unsigned)(cc->smx.by_cls.nb - 1)]; k >= 0; k = cc->smx.by_cls.e[k].next) {
    NT_WORK();
    int s = cc->smx.by_cls.e[k].s;
    if (cc->smx.by_cls.e[k].h != h || s <= best) continue;
    if (sm_owns_side(c, s, class_id, side) && sm_name_matches(c, s, name)) best = s;
  }
  return best;
}
/* sm_scan of a top-level method's (side 3 + side) over the (name, -1) entries: the highest scope that answers */
static int smx_scan_top(Compiler *c, const char *name, int side) {
  smx_sync(c);
  CompCaches *cc = comp_caches(c);
  if (!cc->smx.by_cls.nb) return -1;
  unsigned h = smx_cls_key(sp_strhash(name), -1);
  int best = -1;
  for (int k = cc->smx.by_cls.head[h & (unsigned)(cc->smx.by_cls.nb - 1)]; k >= 0; k = cc->smx.by_cls.e[k].next) {
    NT_WORK();
    int s = cc->smx.by_cls.e[k].s;
    if (cc->smx.by_cls.e[k].h != h || s <= best) continue;
    if (sm_toplevel(c, s) && !c->scopes[s].is_cmethod == !side && c->scopes[s].name && sp_streq(c->scopes[s].name, name)) best = s;
  }
  return best;
}
/* See compiler.h. */
static int *smx_scopes_named(Compiler *c, const char *name, int *n, int user) {
  *n = 0;
  if (!name) return NULL;
  smx_sync(c);
  CompCaches *cc = comp_caches(c);
  if (!cc->smx.by_name.nb) return NULL;
  unsigned h = sp_strhash(name);
  int *out = NULL, cap = 0;
  for (int k = cc->smx.by_name.head[h & (unsigned)(cc->smx.by_name.nb - 1)]; k >= 0; k = cc->smx.by_name.e[k].next) {
    NT_WORK();
    int s = cc->smx.by_name.e[k].s;
    const char *un = cc->smx.by_name.e[k].h != h ? NULL : user ? comp_scope_user_name(&c->scopes[s]) : c->scopes[s].name;
    if (!un || !sp_streq(un, name)) continue;
    SP_VEC_ENSURE(out, cap, *n + 1, 8);
    out[(*n)++] = s;
  }
  /* (a scope is entered once per name, so none is listed twice) */
  if (*n > 1) qsort(out, (size_t)*n, sizeof *out, sp_int_cmp);
  return out;
}
/* See compiler.h. */
int *comp_scopes_user_named(Compiler *c, const char *name, int *n) { return smx_scopes_named(c, name, n, 1); }
int *comp_scopes_named(Compiler *c, const char *name, int *n) { return smx_scopes_named(c, name, n, 0); }
/* See compiler.h. */
int comp_any_scope_named(Compiler *c, const char *name, int (*answers)(const Compiler *, int)) {
  if (!name) return 0;
  smx_sync(c);
  CompCaches *cc = comp_caches(c);
  if (!cc->smx.by_name.nb) return 0;
  unsigned h = sp_strhash(name);
  for (int k = cc->smx.by_name.head[h & (unsigned)(cc->smx.by_name.nb - 1)]; k >= 0; k = cc->smx.by_name.e[k].next) {
    NT_WORK();
    int s = cc->smx.by_name.e[k].s;
    if (cc->smx.by_name.e[k].h != h || s < 1 || !c->scopes[s].name || !sp_streq(c->scopes[s].name, name)) continue;
    if (answers(c, s)) return 1;
  }
  return 0;
}
/* The classes some class inherits from (a parent link's, whatever is_descendant then says of a class no
   code names: more than it answers, never fewer), of the class count and shape they were read at */
/* (and each class's direct subclasses by parent link, a list from head[]
   through next[]) */
static void smk_sync(Compiler *c) {
  CompCaches *cc = comp_caches(c);
  if (cc->smk.ncls == c->nclasses && cc->smk.shape == comp_class_shape_gen() && cc->smk.kid) return;
  free(cc->smk.kid); free(cc->smk.head); free(cc->smk.next);
  cc->smk.kid = sp_xcalloc((size_t)c->nclasses + 1, 1);
  cc->smk.head = sp_xmalloc(((size_t)c->nclasses + 1) * sizeof *cc->smk.head);
  cc->smk.next = sp_xmalloc(((size_t)c->nclasses + 1) * sizeof *cc->smk.next);
  for (int k = 0; k < c->nclasses; k++) cc->smk.head[k] = -1;
  for (int k = c->nclasses - 1; k >= 0; k--) {
    int p = c->classes[k].parent;
    cc->smk.next[k] = -1;
    if (p >= 0 && p < c->nclasses && p != k) { cc->smk.next[k] = cc->smk.head[p]; cc->smk.head[p] = k; }
  }
  for (int k = 0; k < c->nclasses; k++)
    for (int x = c->classes[k].parent; x >= 0 && x < c->nclasses && !cc->smk.kid[x]; x = c->classes[x].parent) cc->smk.kid[x] = 1;
  cc->smk.ncls = c->nclasses; cc->smk.shape = comp_class_shape_gen();
}
static int sm_class_has_kid(Compiler *c, int cls) {
  smk_sync(c);
  CompCaches *cc = comp_caches(c);
  return cls >= 0 && cls < c->nclasses && cc->smk.kid[cls];
}
/* See compiler.h. */
int comp_class_first_kid(Compiler *c, int cls) {
  smk_sync(c);
  CompCaches *cc = comp_caches(c);
  return cls >= 0 && cls < c->nclasses ? cc->smk.head[cls] : -1;
}
int comp_class_next_kid(Compiler *c, int kid) {
  smk_sync(c);
  CompCaches *cc = comp_caches(c);
  return kid >= 0 && kid < c->nclasses ? cc->smk.next[kid] : -1;
}
/* See compiler.h. */
int comp_scope_has_other_body(Compiler *c, int mi) {
  const Scope *m = &c->scopes[mi];
  if (!m->name) return 0;
  smx_sync(c);
  CompCaches *cc = comp_caches(c);
  if (!cc->smx.by_cls.nb) return 0;
  unsigned nh = sp_strhash(m->name);
  int desc = m->class_id >= 0 && sm_class_has_kid(c, m->class_id);
  const SmxTab *t = desc ? &cc->smx.by_name : &cc->smx.by_cls;
  unsigned h = desc ? nh : smx_cls_key(nh, m->class_id);
  for (int k = t->head[h & (unsigned)(t->nb - 1)]; k >= 0; k = t->e[k].next) {
    NT_WORK();
    int s = t->e[k].s;
    if (t->e[k].h != h || s < 1 || s == mi) continue;
    const Scope *o = &c->scopes[s];
    if (!o->name || !sp_streq(o->name, m->name) || o->is_cmethod != m->is_cmethod) continue;
    if (o->class_id == m->class_id || (desc && o->class_id >= 0 && is_descendant(c, o->class_id, m->class_id))) return 1;
  }
  return 0;
}
static int sm_lookup(Compiler *c, int class_id, const char *name, int is_cm) {
  if (!name) return -1;
  if (!sm_frozen) {
    /* scope shape may still change: incremental (name, class) index (smx) */
    int r = smx_scan(c, class_id, name, is_cm);
#ifdef SP_SMX_CHECK
    int r2 = sm_scan(c, class_id, name, is_cm);
    if (r != r2) { fprintf(stderr, "spinel: scope name index answered %d for %d/%s/%d, the scan %d\n", r, class_id, name, is_cm, r2); abort(); }
#endif
    return r;
  }
  if (sm_nscopes != c->nscopes) sm_build(c);
  if (!sm_buckets) return -1;
  unsigned mask = (unsigned)(sm_buckets - 1);
  int found = -1;
  for (int side = is_cm & 1; side < (is_cm ? 2 : 1); side++) {   /* (a receiverless ask reads the class side's chain too) */
    unsigned b = sm_hash(class_id, name, side) & mask;
    for (int s = sm_head[b]; s > found; s = sm_next[s])
      if (sm_owns_side(c, s, class_id, is_cm) && c->scopes[s].name && sp_streq(c->scopes[s].name, name)) { found = s; break; }
  }
  return found;
}

int comp_method_in_class(Compiler *c, int class_id, const char *name) {
  if (g_method_table_check) mtab_read(c, MT_METHOD_IN_CLASS, class_id, MTS_INST, name);
  int mi = sm_lookup(c, class_id, name, 0);
  if (mi >= 0) IMEMO_DEP_SCOPE(mi);
  return mi;
}

int comp_cmethod_in_class(Compiler *c, int class_id, const char *name) {
  name = cls_side_plain(name);
  if (g_method_table_check) mtab_read(c, MT_CMETHOD_IN_CLASS, class_id, MTS_CMETH, name);
  int mi = sm_lookup(c, class_id, name, 1);
  if (mi >= 0) IMEMO_DEP_SCOPE(mi);
  return mi;
}
/* (name, instance or class side) -> per class, the method a chain lookup
   answers and the class that defines it. A poly dispatch, an arity plan and
   the instance_eval forwarding map ask it for every class of the program in
   turn, and each ask walked the class's whole superclass chain, resolving
   the name's aliases at every level: about a fifth of a large program's
   inference fixpoint. The answer is shape alone (scopes, aliases, parents),
   so it is kept while the scope index is frozen and no scope is moved, and
   dropped when the index's epoch, the scope or class count, or the class
   shape (comp_class_shape_changed) moves. */
static unsigned cmc_shape = 0;
void comp_class_shape_changed(void) { cmc_shape++; comp_touch_global(); }   /* (a parent link or an alias: every answer may read a chain) */
unsigned comp_class_shape_gen(void) { return cmc_shape; }
static const int cmc_empty_resp = 0;
static void cmc_pairs_clear(CompCaches *cc) { free(cc->cmc.pair); cc->cmc.pair = NULL; cc->cmc.pcap = cc->cmc.pn = 0; }
static unsigned cmc_phash(int sid, int k) { return ((unsigned)sid * 2654435761u) ^ ((unsigned)k * 2246822519u); }
/* the answer of class k at slot sid, -2 while unasked (*dc its definer) */
static int cmc_get(CompCaches *cc, int sid, int k, int *dc) {
  if (!cc->cmc.pcap) return -2;
  for (unsigned h = cmc_phash(sid, k) & (unsigned)(cc->cmc.pcap - 1); cc->cmc.pair[h].sid >= 0; h = (h + 1) & (unsigned)(cc->cmc.pcap - 1))
    if (cc->cmc.pair[h].sid == sid && cc->cmc.pair[h].k == k) { *dc = cc->cmc.pair[h].dc; return cc->cmc.pair[h].mi; }
  return -2;
}
static void cmc_put(CompCaches *cc, int sid, int k, int mi, int dc) {
  if (cc->cmc.pn * 4 >= cc->cmc.pcap) {
    CmcPair *op = cc->cmc.pair; int ocap = cc->cmc.pcap;
    cc->cmc.pcap = ocap ? ocap * 2 : 2048;
    cc->cmc.pair = sp_xmalloc(sizeof *cc->cmc.pair * (size_t)cc->cmc.pcap);
    for (int i = 0; i < cc->cmc.pcap; i++) cc->cmc.pair[i].sid = -1;
    unsigned mask = (unsigned)(cc->cmc.pcap - 1);
    for (int i = 0; i < ocap; i++) {
      if (op[i].sid < 0) continue;
      unsigned h = cmc_phash(op[i].sid, op[i].k) & mask;
      while (cc->cmc.pair[h].sid >= 0) h = (h + 1) & mask;
      cc->cmc.pair[h] = op[i];
    }
    free(op);
  }
  unsigned mask = (unsigned)(cc->cmc.pcap - 1);
  unsigned h = cmc_phash(sid, k) & mask;
  while (cc->cmc.pair[h].sid >= 0 && !(cc->cmc.pair[h].sid == sid && cc->cmc.pair[h].k == k)) h = (h + 1) & mask;
  if (cc->cmc.pair[h].sid < 0) cc->cmc.pn++;
  cc->cmc.pair[h] = (CmcPair){ sid, k, mi, dc };
}
static void cmc_bump_epoch(CompCaches *cc) {
  if (++cc->cmc.epoch == 0) {
    memset(cc->cmc.pcache, 0, sizeof cc->cmc.pcache);
    cc->cmc.epoch = 1;
  }
}
/* Per reopened builtin class k, the program classes below a builtin under it (core_above_classes of each reaches k),
   which no parent link joins to k: comp_chain_classes reads them for every name k defines. Built on first ask, gone
   with the memo (cmc_clear) or when the classes grow. */
static void cab_clear(CompCaches *cc) {
  for (int i = 0; cc->cmc.cab_below && i < cc->cmc.cab_ncl; i++) free(cc->cmc.cab_below[i]);
  free(cc->cmc.cab_below); free(cc->cmc.cab_n);
  cc->cmc.cab_below = NULL; cc->cmc.cab_n = NULL; cc->cmc.cab_ncl = -1;
}
static void cmc_clear(CompCaches *cc) {
  cab_clear(cc);
  free(cc->cmc.slots); free(cc->cmc.snext); free(cc->cmc.sbits); free(cc->cmc.acc_mask);
  cc->cmc.slots = NULL; cc->cmc.snext = NULL; cc->cmc.sbits = NULL; cc->cmc.acc_mask = NULL;
  cc->cmc.cap = cc->cmc.nnames = cc->cmc.n = 0;
  for (int i = 0; i < cc->cmc.resp_cap; i++) free(cc->cmc.resp[i].resp);
  free(cc->cmc.resp);
  cc->cmc.resp = NULL; cc->cmc.resp_cap = 0;
  cmc_pairs_clear(cc);
  cc->cmc.sym_id = 0; cc->cmc.scope_name_at = 0;
  cmc_bump_epoch(cc);
}
/* Ensure cc->cmc.slots has room for a new name and return its index. */
static int cmc_slot_add(CompCaches *cc, const char *name, unsigned char mask_bits) {
  if (cc->cmc.nnames * 4 >= cc->cmc.cap) {
    int ocap = cc->cmc.cap; CmcSlot *os = cc->cmc.slots;
    cc->cmc.cap = ocap ? ocap * 2 : 512;
    cc->cmc.slots = sp_xcalloc((size_t)cc->cmc.cap, sizeof(CmcSlot));
    unsigned mask = (unsigned)(cc->cmc.cap - 1);
    for (int i = 0; i < ocap; i++) {
      if (!os[i].name) continue;
      unsigned j = os[i].hash & mask;
      while (cc->cmc.slots[j].name) j = (j + 1) & mask;
      cc->cmc.slots[j] = os[i];
    }
    free(os);
    cmc_bump_epoch(cc);
  }
  unsigned h0 = sp_strhash(name);
  unsigned mask = (unsigned)(cc->cmc.cap - 1);
  unsigned j = h0 & mask;
  while (cc->cmc.slots[j].name) {
    if (cc->cmc.slots[j].hash == h0 && (cc->cmc.slots[j].name == name || sp_streq(cc->cmc.slots[j].name, name))) {
      cc->cmc.slots[j].def_mask |= mask_bits;
      return (int)j;
    }
    j = (j + 1) & mask;
  }
  cc->cmc.slots[j].name = name;
  cc->cmc.slots[j].hash = h0;
  cc->cmc.slots[j].def_mask = mask_bits;
  size_t nl = strlen(name);
  cc->cmc.slots[j].aliased = 0;
  cc->cmc.slots[j].is_pf = (unsigned char)(nl >= 4 && memcmp(name + nl - 3, "#pf", 3) == 0);
  cc->cmc.slots[j].shead = -1;
  for (int s = 0; s < 8; s++) cc->cmc.slots[j].sid[s] = -1;
  cc->cmc.nnames++;
  return (int)j;
}
/* Pre-populate cc->cmc.slots with every method/alias/reader/writer/vis/undef name
   defined by any class in this frozen shape epoch, recording which sides
   (def_mask bits 0..7) exist anywhere in the program. Lookups for undefined
   names then return -2 in O(1) without allocating a slot or polluting cmc.pair. */
/* (a scope's slot: the sides its class answers its name on, linked into the name's scopes) */
static int cmc_slot_find(CompCaches *cc, const char *name) {
  unsigned h0 = sp_strhash(name), mask = (unsigned)(cc->cmc.cap - 1);
  for (unsigned j = h0 & mask; cc->cmc.cap && cc->cmc.slots[j].name; j = (j + 1) & mask)
    if (cc->cmc.slots[j].hash == h0 && (cc->cmc.slots[j].name == name || sp_streq(cc->cmc.slots[j].name, name))) return (int)j;
  return -1;
}
static unsigned char cmc_scope_bits(Compiler *c, int s) {
  const Scope *sc = &c->scopes[s];
  if (!sc->name || sc->class_id < 0 || sc->attr_version) return 0;
  unsigned char bits = 0;
  if (sm_owns_side(c, s, sc->class_id, 0)) bits |= (1u << 0) | (1u << 2);
  if (sm_owns_side(c, s, sc->class_id, 1)) bits |= (1u << 1);
  if (sm_owns_side(c, s, sc->class_id, 2)) bits |= (1u << 2);
  return bits;
}
static void cmc_scope_note(Compiler *c, int s, int added) {
  CompCaches *cc = comp_caches(c);
  unsigned char bits = cmc_scope_bits(c, s);
  const char *nm = c->scopes[s].name;
  cc->cmc.sbits[s] = bits;
  cc->cmc.snext[s] = -1;
  int j = bits ? cmc_slot_add(cc, nm, bits) : added && nm ? cmc_slot_find(cc, nm) : -1;
  if (j >= 0) {
    if (bits) { cc->cmc.snext[s] = cc->cmc.slots[j].shead; cc->cmc.slots[j].shead = s; }
    if (!added) return;
    /* (and the name's older scopes asked again: the new one may stand over one, which then owns no side) */
    int *at = &cc->cmc.slots[j].shead;
    while (*at >= 0) {
      int t = *at;
      if (t != s && !(cc->cmc.sbits[t] = cmc_scope_bits(c, t))) *at = cc->cmc.snext[t];
      else at = &cc->cmc.snext[t];
    }
    /* (the answers kept of the name are dropped: its slot asks afresh under new ids, the old pairs unread) */
    for (int i = 0; i < 8; i++) {
      int sid = cc->cmc.slots[j].sid[i];
      if (sid >= 0 && sid < cc->cmc.resp_cap) { free(cc->cmc.resp[sid].resp); cc->cmc.resp[sid].resp = NULL; cc->cmc.resp[sid].n = -1; }
      cc->cmc.slots[j].sid[i] = -1;
    }
  }
}
/* Scopes made since the table was populated (a version's entry, made one at a time while the plan asks), with
   nothing else moved: only their names' slots change, so they are added, where a populate of every scope for each
   would make the plan's work grow as the square of the entries. Not where a class aliases a name: a lookup of one
   hops to another name's slot, whose answers would be kept */
static void cmc_scopes_added(Compiler *c) {
  CompCaches *cc = comp_caches(c);
  cc->cmc.snext = sp_xrealloc(cc->cmc.snext, sizeof(int) * (size_t)(c->nscopes + 1));
  cc->cmc.sbits = sp_xrealloc(cc->cmc.sbits, (size_t)c->nscopes + 1);
  for (int s = cc->cmc.nscopes; s < c->nscopes; s++) cmc_scope_note(c, s, 1);
  cc->cmc.nscopes = c->nscopes;
  cmc_bump_epoch(cc);   /* (a name the cache held as no class's may be one now) */
}
static void cmc_def_populate(Compiler *c) {
  CompCaches *cc = comp_caches(c);
  int est = c->nscopes / 4 + 64;
  int cap = 512;
  while (cap < est * 4) cap *= 2;
  cc->cmc.slots = sp_xcalloc((size_t)cap, sizeof(CmcSlot));
  cc->cmc.cap = cap;
  cc->cmc.snext = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1));
  cc->cmc.sbits = sp_xcalloc((size_t)c->nscopes + 1, 1);
  for (int s = 0; s < c->nscopes; s++) cmc_scope_note(c, s, 0);
  cc->cmc.any_alias = 0;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->naliases; i++) {
      const char *an = ci->alias_new[i];
      if (!an) continue;
      cc->cmc.any_alias = 1;
      unsigned char bits = ci->alias_sg[i] == 1 ? (1u << 1) : ((1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 5));
      int j = cmc_slot_add(cc, an, bits);
      cc->cmc.slots[j].aliased = 1;
    }
    for (int i = 0; i < ci->nreaders; i++)
      if (ci->readers[i]) cmc_slot_add(cc, ci->readers[i], 1u << 3);
    for (int i = 0; i < ci->nwriters; i++)
      if (ci->writers[i]) cmc_slot_add(cc, ci->writers[i], 1u << 4);
    for (int i = 0; i < ci->nvis; i++)
      if (ci->vis_names[i]) cmc_slot_add(cc, ci->vis_names[i], 1u << 5);
    for (int i = 0; i < ci->ncm_vis; i++)
      if (ci->cm_vis_names[i]) cmc_slot_add(cc, ci->cm_vis_names[i], 1u << 6);
    for (int i = 0; i < ci->nxcm_vis; i++)
      if (ci->xcm_vis_names[i]) cmc_slot_add(cc, ci->xcm_vis_names[i], 1u << 6);
    for (int i = 0; i < ci->nundefs; i++)
      if (ci->undefs[i]) cmc_slot_add(cc, ci->undefs[i], 1u << 7);
  }
  cc->cmc.acc_mask = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    unsigned char m = 0;
    if (ci->nreaders || ci->naliases || ci->nincluded_mods || ci->nprepended_mods) m |= 1u;
    if (ci->nwriters || ci->naliases || ci->nincluded_mods || ci->nprepended_mods) m |= 2u;
    cc->cmc.acc_mask[k] = m;
  }
  for (int k = 0; k < c->nclasses; k++) {
    unsigned char m = cc->cmc.acc_mask[k];
    for (int p = c->classes[k].parent, g = 0; p >= 0 && p < c->nclasses && g < c->nclasses && m != 3u; p = c->classes[p].parent, g++) {
      m |= cc->cmc.acc_mask[p];
      if (p < k) break;
    }
    cc->cmc.acc_mask[k] = m;
  }
  /* Bit 2 (4u) marks classes with at least one subclass (by parent link), so
     non-aliased single-owner methods on leaf classes can answer chain_lookup_at
     in O(1) without touching cmc.pair. */
  for (int k = 0; k < c->nclasses; k++) {
    int p = c->classes[k].parent;
    if (p >= 0 && p < c->nclasses && p != k) cc->cmc.acc_mask[p] |= 4u;
    /* (a reopened builtin answers too for the classes under a builtin it is above, chain_lookup_core_above) */
    if (c->classes[k].core_slot >= 0) cc->cmc.acc_mask[k] |= 4u;
  }
}
/* (is_cm is 0 the instance side, 1 the class side, 2 a capture's, 3 and 4
   the reader and writer chains of accessor_chain, 5 comp_method_vis_declared,
   6 comp_cmethod_vis_declared, and 7 comp_member_in_chain's ranked
   method-vs-reader answer; def_mask bit 7 marks names with any class undef;
   a reader, writer, visibility or undef added drops the answers too.) */
int comp_lookup_stamp(const Compiler *c, unsigned out[COMP_LOOKUP_STAMP]) {
  if (!sm_frozen || mv_n) return 0;
  unsigned v[COMP_LOOKUP_STAMP] = { sm_gen, cmc_shape, comp_table_gen, comp_vis_gen, c->mixin_gen, (unsigned)c->nscopes,
    (unsigned)c->nclasses, c->nscope_rewrites, (unsigned)c->ver_built, (unsigned)c->nver_entries,
    c->scope_name_gen };
  memcpy(out, v, sizeof v);
  return 1;
}
/* The slot of name in the pre-populated table, -1 when the memo cannot be
   trusted now, or -2 when no class defines/aliases `name` at all. */
static int cmc_slot_idx(Compiler *c, const char *name) {
  if (!sm_frozen || mv_n || !name || c->nclasses <= 0) return -1;
  CompCaches *cc = comp_caches(c);
  uint64_t sym_id = c->nt ? c->nt->sym_table_id : 0;
  int same = cc->cmc.slots && cc->cmc.sym_id == sym_id && cc->cmc.gen == sm_gen && cc->cmc.shape_at == cmc_shape &&
             cc->cmc.nclasses == c->nclasses && cc->cmc.table_at == comp_table_gen && cc->cmc.vis_at == comp_vis_gen &&
             cc->cmc.mixin_at == c->mixin_gen && cc->cmc.scope_name_at == c->scope_name_gen;
  if (same && cc->cmc.nscopes < c->nscopes && !cc->cmc.any_alias) cmc_scopes_added(c);
  else if (!same || cc->cmc.nscopes != c->nscopes) {
    cmc_clear(cc);
    cc->cmc.sym_id = sym_id; cc->cmc.gen = sm_gen; cc->cmc.shape_at = cmc_shape; cc->cmc.table_at = comp_table_gen;
    cc->cmc.vis_at = comp_vis_gen; cc->cmc.mixin_at = c->mixin_gen; cc->cmc.scope_name_at = c->scope_name_gen;
    cc->cmc.nscopes = c->nscopes; cc->cmc.nclasses = c->nclasses;
    cmc_def_populate(c);
  }
  unsigned pi = (unsigned)(((uintptr_t)name >> 3) ^ ((uintptr_t)name >> 14)) & (CMC_PCACHE_N - 1);
  if (cc->cmc.pcache[pi].name == name && cc->cmc.pcache[pi].epoch == cc->cmc.epoch)
    return cc->cmc.pcache[pi].j;
  unsigned h0 = sp_strhash(name);
  unsigned mask = (unsigned)(cc->cmc.cap - 1);
  unsigned j = h0 & mask;
  while (cc->cmc.slots[j].name) {
    if (cc->cmc.slots[j].hash == h0 && (cc->cmc.slots[j].name == name || sp_streq(cc->cmc.slots[j].name, name))) {
      if (cc->cmc.slots[j].name == name || nt_sym_is_ptr(c->nt, name, h0)) {
        cc->cmc.pcache[pi].name = name; cc->cmc.pcache[pi].j = (int)j; cc->cmc.pcache[pi].epoch = cc->cmc.epoch;
      }
      return (int)j;
    }
    j = (j + 1) & mask;
  }
  if (nt_sym_is_ptr(c->nt, name, h0)) {
    cc->cmc.pcache[pi].name = name; cc->cmc.pcache[pi].j = -2; cc->cmc.pcache[pi].epoch = cc->cmc.epoch;
  }
  return -2;
}
/* The id of (name, is_cm)'s answers (cmc_get, cmc_put) given a pre-resolved
   slot index j from cmc_slot_idx, -1 when the memo cannot be trusted now, or
   -2 when no class defines/aliases `name` on side `is_cm`. */
static int cmc_slot_at(CompCaches *cc, int j, int is_cm) {
  if (j < 0) return j;
  if (is_cm < 7 && !(cc->cmc.slots[j].def_mask & (1u << is_cm))) return -2;
  int sid = cc->cmc.slots[j].sid[is_cm];
  if (sid < 0) sid = cc->cmc.slots[j].sid[is_cm] = cc->cmc.n++;
  return sid;
}
static int cmc_slot(Compiler *c, const char *name, int is_cm) {
  int j = cmc_slot_idx(c, name);
  return j < 0 ? j : cmc_slot_at(comp_caches(c), j, is_cm);
}
/* See compiler.h. chain_lookup of a name no class aliases looks the name itself up (resolve_alias_side hops only
   at an alias of it) in the scopes of the classes of the asked class's parent chain, and a scope answers for the
   class it is a method of (sm_owns_side), on the sides cmc_def_populate noted for it: so the classes that may
   answer are the classes of those scopes and their descendants. */
static int core_above_classes(Compiler *c, int from, int root, int *out, int cap);
/* cab_below's list for reopened builtin class k into *out; its length */
static int cab_classes_below(Compiler *c, int k, const int **out) {
  CompCaches *cc = comp_caches(c);
  if (cc->cmc.cab_ncl != c->nclasses) {
    cab_clear(cc);
    cc->cmc.cab_ncl = c->nclasses;
    cc->cmc.cab_below = sp_xcalloc((size_t)cc->cmc.cab_ncl + 1, sizeof *cc->cmc.cab_below);
    cc->cmc.cab_n = sp_xcalloc((size_t)cc->cmc.cab_ncl + 1, sizeof *cc->cmc.cab_n);
    int *caps = sp_xcalloc((size_t)cc->cmc.cab_ncl + 1, sizeof *caps);
    for (int q = 0; q < cc->cmc.cab_ncl; q++) {
      if (comp_class_is_module(c, &c->classes[q])) continue;
      int root = q, g = 0;
      while (c->classes[root].parent >= 0 && g++ <= cc->cmc.cab_ncl) root = c->classes[root].parent;
      int ks[32], nk = core_above_classes(c, q, root, ks, 32);
      for (int i = 0; i < nk; i++) {
        int a = ks[i];
        if (a == q || a < 0 || a >= cc->cmc.cab_ncl) continue;
        SP_VEC_ENSURE(cc->cmc.cab_below[a], caps[a], cc->cmc.cab_n[a] + 1, 4);
        cc->cmc.cab_below[a][cc->cmc.cab_n[a]++] = q;
      }
    }
    free(caps);
  }
  *out = k >= 0 && k < cc->cmc.cab_ncl ? cc->cmc.cab_below[k] : NULL;
  return k >= 0 && k < cc->cmc.cab_ncl ? cc->cmc.cab_n[k] : 0;
}
int comp_chain_classes(Compiler *c, const char *name, int is_cm, int **out, int *n) {
  *out = NULL; *n = 0;
  if (is_cm < 0 || is_cm > 2) return 0;
  if (is_cm == 1) name = cls_side_plain(name);
  int j = cmc_slot_idx(c, name);
  if (j == -1) return 0;
  CompCaches *cc = comp_caches(c);
  if (j == -2 || !(cc->cmc.slots[j].def_mask & (1u << is_cm))) return 1;
  if (cc->cmc.slots[j].aliased) return 0;
  int *v = NULL, cnt = 0, cap = 0;
  for (int s = cc->cmc.slots[j].shead; s >= 0; s = cc->cmc.snext[s]) {
    if (!(cc->cmc.sbits[s] & (1u << is_cm))) continue;
    int k = c->scopes[s].class_id, nd = 0;
    const int *ds = comp_descendants(c, k, &nd);
    if (k < 0 || k >= c->nclasses || cnt + 1 + nd > c->nclasses + 1) { free(v); return 0; }   /* (no shorter than every class) */
    SP_VEC_ENSURE(v, cap, cnt + 1 + nd, 8);
    v[cnt++] = k;
    for (int i = 0; i < nd; i++) v[cnt++] = ds[i];
    /* (a reopened builtin class answers too for the program classes below a builtin under it, which no parent link
       joins to it: `class Exception; def m` for `class E < RuntimeError`, chain_lookup_core_above) */
    if (c->classes[k].core_slot >= 0 && !comp_class_is_module(c, &c->classes[k])) {
      const int *bs = NULL;
      int nb = cab_classes_below(c, k, &bs);
      SP_VEC_ENSURE(v, cap, cnt + nb, 8);
      for (int i = 0; i < nb; i++) v[cnt++] = bs[i];
    }
  }
  if (cnt > 1) {
    qsort(v, (size_t)cnt, sizeof *v, sp_int_cmp);
    int m = 1;
    for (int i = 1; i < cnt; i++) if (v[i] != v[m - 1]) v[m++] = v[i];
    cnt = m;
  }
  *out = v; *n = cnt;
  return 1;
}
static const char *resolve_alias_side(Compiler *c, int class_id, const char *name, int *start_cls, int *builtin, int sg);
static int chain_lookup(Compiler *c, int class_id, const char *name, int *def_class, int is_cm);
/* `al#pf`, the proc form super asks for, where `al` is an alias of a method
   under another name: that method's own proc form, or -1 */
static int chain_lookup_alias_pf(Compiler *c, int class_id, const char *name, int *def_class, int is_cm) {
  size_t n = strlen(name);
  char base[256];
  if (n < 4 || n - 3 >= sizeof base || strcmp(name + n - 3, "#pf") != 0) return -1;
  memcpy(base, name, n - 3);
  base[n - 3] = 0;
  int m = chain_lookup(c, class_id, base, def_class, is_cm);
  if (m < 0 || !c->scopes[m].pf_clone || !c->scopes[m].name || sp_streq(c->scopes[m].name, base)) return -1;
  return c->scopes[m].pf_clone - 1;
}
/* class_builtin_parent is declared in compiler.h. */
/* The program's reopenings of the builtin classes and modules that root's builtin superclass descends from, in
   CRuby's lookup order, into out (at most cap); how many. A reopening that is a class of root's own chain is asked
   there already. */
static int core_above_classes(Compiler *c, int from, int root, int *out, int cap) {
  if (root < 0 || root >= c->nclasses || comp_class_is_module(c, &c->classes[root])) return 0;
  /* (a reopened builtin at the root goes on into the builtins above it for a program class below it, `class String`
     for `class S < String`; for the reopened builtin's own instances, `5.m` with `class Numeric; def m`, the
     builtin's existing path answers) */
  if (c->classes[root].core_slot >= 0 && from == root) return 0;
  const char *bn = c->classes[root].core_slot >= 0 ? core_class_name(c->classes[root].core_slot)
                                                    : builtin_class_name_of_id(class_builtin_parent(c, root)), *a;
  int n = 0;
  /* (up to Object: Object, Kernel and BasicObject reopenings already answer for every class) */
  int obj = builtin_core_class_slot("Object");
  for (int i = 0; bn && n < cap && (a = builtin_ancestor_at(bn, i)); i++) {
    int slot = builtin_core_class_slot(a);
    if (slot < 0) continue;
    if (builtin_core_is_a(obj, slot)) break;
    int k = comp_core_class(c, slot);
    if (k >= 0 && k != root) out[n++] = k;
  }
  return n;
}
/* The method `name` that a class reopening above root (core_above_classes) holds, its class into *dc; -1 for none
   (and for a name the builtin superclass answers).
   A reopened builtin module (Enumerable, Comparable) answers only through the copies its hosts already get, where self
   keeps the receiver's own type, so it is left to them. */
static int chain_lookup_core_above(Compiler *c, int from, int root, const char *name, int *dc) {
  /* (a name the builtin superclass itself answers keeps the builtin's own path, a reopened Exception's `cause`) */
  const char *bn = root >= 0 && root < c->nclasses && c->classes[root].core_slot >= 0 ? core_class_name(c->classes[root].core_slot)
                                                                                      : builtin_class_name_of_id(class_builtin_parent(c, root));
  const char *a;
  for (int i = 0; bn && (a = builtin_ancestor_at(bn, i)); i++)
    if (builtin_owns_instance_method(a, name)) return -1;
  int ks[32], n = core_above_classes(c, from, root, ks, 32);
  for (int i = 0; i < n; i++) {
    if (comp_class_is_module(c, &c->classes[ks[i]])) continue;
    int m = sm_lookup(c, ks[i], name, 0);
    if (m >= 0) { *dc = ks[i]; IMEMO_DEP_SCOPE(m); return m; }
  }
  return -1;
}
static int chain_lookup_at(Compiler *c, int class_id, const char *name, int *def_class, int is_cm, int j) {
  CompCaches *cc = comp_caches(c);
  int sid = -1;
  if (class_id >= 0 && class_id < c->nclasses) {
    if (j == -2) return -1;
    if (j >= 0) {
      if (!(cc->cmc.slots[j].def_mask & (1u << is_cm))) return -1;
      if (!cc->cmc.slots[j].aliased && !cc->cmc.slots[j].is_pf) {
        int s = cc->cmc.slots[j].shead;
        if (s >= 0 && cc->cmc.snext[s] < 0) {
          int owner = c->scopes[s].class_id;
          if (owner == class_id) {
            if (def_class) *def_class = owner;
            return s;
          }
          if ((unsigned)owner < (unsigned)c->nclasses && !(cc->cmc.acc_mask[owner] & 4u))
            return -1;
        }
      }
    }
    sid = cmc_slot_at(cc, j, is_cm);
  }
  if (sid == -2) return -1;
  if (sid >= 0) {
    int kdc = -1, kmi = cmc_get(cc, sid, class_id, &kdc);
    if (kmi != -2) {
      if (kmi >= 0 && def_class) *def_class = kdc;
      return kmi;
    }
  }
  int start = class_id, mi = -1, dc = -1, bi = 0;
  if ((mi = chain_lookup_alias_pf(c, class_id, name, def_class, is_cm)) >= 0) return mi;
  const char *rn = resolve_alias_side(c, class_id, name, &start, &bi, is_cm == 1 ? 1 : 2);
  /* an alias that captured a builtin's method names no method of the
     program's, whatever the class defines of that name later */
  if (bi && !sp_streq(rn, name)) start = -1;
  int root = -1;
  for (int cid = start; cid >= 0; cid = c->classes[cid].parent) {
    int m = sm_lookup(c, cid, rn, is_cm);
    if (m >= 0) { IMEMO_DEP_SCOPE(m); mi = m; dc = cid; break; }
    root = cid;
    /* (the class a Struct or Data builder makes answers its builtins, members and keyword_init?, on its own
       singleton, ahead of the classes above it: a `def self.members` of Object's is not S.members; a subclass's
       chain goes on to that class) */
    const ClassInfo *rk = &c->classes[cid];
    int rp = rk->parent;
    if (is_cm == 1 && (rk->is_struct || rk->is_data) && is_record_class_cmethod(rn, rk->is_data) &&
        !(rp >= 0 && (c->classes[rp].is_struct || c->classes[rp].is_data)))
      break;
  }
  /* (past the chain's root, the builtin classes and modules its builtin superclass descends from: the program's
     reopening of one, `class Exception; def m` above `class E < RuntimeError`, holds the instance methods it adds) */
  if (mi < 0 && root >= 0 && is_cm == 0 && !bi) mi = chain_lookup_core_above(c, start, root, rn, &dc);
  /* A class-side alias of an inherited method resumes at the ancestor that
     owned it, but the receiver's own copy of that body (one made for a class
     below, which runs it with that class as self) is the same method */
  for (int cid = class_id; is_cm == 1 && mi >= 0 && start != class_id && cid >= 0 && cid != start;
       cid = c->classes[cid].parent) {
    int m = comp_cmethod_in_class(c, cid, rn);
    if (m >= 0 && c->scopes[m].def_node == c->scopes[mi].def_node) { mi = m; dc = cid; break; }
  }
  if (sid >= 0) cmc_put(cc, sid, class_id, mi, dc);
  if (mi >= 0 && def_class) *def_class = dc;
  return mi;
}
static int chain_lookup(Compiler *c, int class_id, const char *name, int *def_class, int is_cm) {
  const char *side = cls_side_name(name);
  if (side) {
    if (is_cm != 1) return -1;
    name = side;
  }
  int j = class_id >= 0 && class_id < c->nclasses ? cmc_slot_idx(c, name) : -1;
  return chain_lookup_at(c, class_id, name, def_class, is_cm, j);
}
/* (the method found is what the asker reads next: its value, its parameters) */
int comp_cmethod_in_chain(Compiler *c, int class_id, const char *name, int *def_class) {
  if (g_method_table_check) mtab_read(c, MT_CMETHOD_IN_CHAIN, class_id, MTS_CMETH, name);
  int mi = chain_lookup(c, class_id, name, def_class, 1);
  if (mi >= 0) IMEMO_DEP_SCOPE(mi);
  return mi;
}

int comp_method_in_chain(Compiler *c, int class_id, const char *name, int *def_class) {
  if (g_method_table_check) mtab_read(c, MT_METHOD_IN_CHAIN, class_id, MTS_INST, name);
  int mi = chain_lookup(c, class_id, name, def_class, 0);
  if (mi >= 0) IMEMO_DEP_SCOPE(mi);
  return mi;
}

int comp_self_method_in_chain(Compiler *c, int class_id, const char *name, int *def_class) {
  if (g_method_table_check) mtab_read(c, MT_SELF_METHOD_IN_CHAIN, class_id, MTS_SELF, name);
  int mi = chain_lookup(c, class_id, name, def_class, 2);
  if (mi >= 0) IMEMO_DEP_SCOPE(mi);
  return mi;
}

void comp_ver_asking(Compiler *c, int on) {
  struct DefOwners *x = &c->def_owners;
  c->ver_asking = on;
  /* (the lists are one asking period's: made again at the next one's first ask) */
  free(x->kd); free(x->kc); free(x->head); free(x->tail); free(x->next);
  *x = (struct DefOwners){ 0 };
}
/* Compiler.def_owners' slot of (def node d, owner o): its own, or the free
   one it takes */
static unsigned def_owners_slot(const struct DefOwners *x, int d, int o) {
  unsigned j = ((unsigned)d * 2654435761u ^ (unsigned)(o + 1) * 40503u) & (unsigned)(x->cap - 1);
  while (x->kd[j] >= 0 && (x->kd[j] != d || x->kc[j] != o)) j = (j + 1) & (unsigned)(x->cap - 1);
  return j;
}
/* ...made over the chains as they stand */
static void def_owners_make(Compiler *c) {
  struct DefOwners *x = &c->def_owners;
  int cap = 64;
  while (cap < 2 * c->nscopes) cap *= 2;
  if (cap != x->cap) {
    free(x->kd); free(x->kc); free(x->head); free(x->tail);
    x->kd = sp_xmalloc(sizeof(int) * (size_t)cap); x->kc = sp_xmalloc(sizeof(int) * (size_t)cap);
    x->head = sp_xmalloc(sizeof(int) * (size_t)cap); x->tail = sp_xmalloc(sizeof(int) * (size_t)cap);
    x->cap = cap;
  }
  free(x->next);
  x->next = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes > 0 ? c->nscopes : 1));
  if (!x->kd || !x->kc || !x->head || !x->tail || !x->next) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int i = 0; i < cap; i++) x->kd[i] = -1;
  for (int d = 0; d < c->ndef_nodes; d++)
    for (int s = c->def_newest[d]; s >= 0; s = c->def_older[s]) {
      int o = c->scopes[s].class_id < 0 ? -1 : c->scopes[s].class_id;
      unsigned j = def_owners_slot(x, d, o);
      if (x->kd[j] < 0) { x->kd[j] = d; x->kc[j] = o; x->head[j] = s; }
      else x->next[x->tail[j]] = s;
      x->tail[j] = s;
      x->next[s] = -1;
    }
  x->nscopes = c->nscopes;
}
/* The first scope of def node d's chain that may be cls's (main's for -1),
   in the chain's order, the others after it through *ix's links (*ix 1:
   Compiler.def_owners.next) or the chain's (0: comp_def_older). While the
   entries' build asks, unfrozen, no scope moved, only those cls holds, from
   def_owners: the survey asks of each call and each class it may bind on,
   and where a module's method is copied into every class that includes it
   each copy is on the one def's chain, so walking it made every ask
   O(classes). Elsewhere the whole chain. */
static int sm_def_first(Compiler *c, int d, int cls, int *ix) {
  struct DefOwners *x = &c->def_owners;
  *ix = c->ver_asking && !sm_frozen && !mv_n && d >= 0 && d < c->ndef_nodes;
  if (!*ix) return comp_def_newest(c, d);
  if (!x->next || x->nscopes != c->nscopes) def_owners_make(c);
  unsigned j = def_owners_slot(x, d, cls < 0 ? -1 : cls);
  return x->kd[j] < 0 ? -1 : x->head[j];
}

/* the scope of (class_id, is_cm; top level when class_id < 0) named name
   whose def node is def_node, or -1 */
static int sm_version(Compiler *c, int class_id, const char *name, int is_cm, int def_node) {
  if (!name || def_node < 0) return -1;
  int top = class_id < 0, ix;
  if (!sm_frozen) {
    for (int s = sm_def_first(c, def_node, class_id, &ix); s >= 0; s = ix ? c->def_owners.next[s] : comp_def_older(c, s))
      if ((top ? sm_toplevel(c, s) : sm_owns(c, s, class_id, is_cm)) &&
          c->scopes[s].name && (sp_streq(c->scopes[s].name, name) ||
            (!c->ver_built && comp_guard_named(&c->scopes[s]) && sp_streq(comp_scope_user_name(&c->scopes[s]), name)))) return s;
    return -1;
  }
  if (sm_nscopes != c->nscopes) sm_build(c);
  if (!sm_buckets) return -1;
  unsigned b = sm_hash(top ? -1 : class_id, name, top ? 0 : is_cm) & (unsigned)(sm_buckets - 1);
  for (int s = top ? tm_head[b] : sm_head[b]; s >= 0; s = top ? tm_next[s] : sm_next[s])
    if (c->scopes[s].def_node == def_node && (top ? sm_toplevel(c, s) : sm_owns(c, s, class_id, is_cm)) &&
        c->scopes[s].name && sp_streq(c->scopes[s].name, name)) return s;
  return -1;
}

/* the scope of (class_id, is_cm; top level when class_id < 0) whose def
   node is def_node, under whatever name an alias that captured the def gave
   it (alias_capture_earlier_def), or a mixin's copy kept behind a method
   that shadows it (`__inc <n> m`), which runs where the record finds the
   module's version; -1 for none, also for a def-less scope's question.
   Not a body a prepend's copy shadows (`__prep <n> m`), which a call
   reaches through the copy */
static int sm_version_renamed(Compiler *c, int class_id, int is_cm, int def_node) {
  int ix;
  for (int s = sm_def_first(c, def_node, class_id, &ix); s >= 0; s = ix ? c->def_owners.next[s] : comp_def_older(c, s))
    if (c->scopes[s].name && !c->scopes[s].is_proc_form &&
        c->scopes[s].shadow != SHADOW_PREP &&
        (class_id < 0 ? sm_toplevel(c, s) : sm_owns(c, s, class_id, is_cm))) return s;
  return -1;
}

/* See compiler.h. */
int comp_shadowed_body(Compiler *c, int class_id, int is_cm, int def_node, int *def_class) {
  for (int dc = class_id; dc >= 0; dc = c->classes[dc].parent)
    for (int s = c->nscopes - 1; s >= 0; s--)
      if (c->scopes[s].def_node == def_node && c->scopes[s].shadow == SHADOW_PREP && sm_owns(c, s, dc, is_cm)) {
        IMEMO_DEP_SCOPE(s);
        if (def_class) *def_class = dc;
        return s;
      }
  return -1;
}

/* the copy class_id holds of an inherited class method `name` whose def node
   is def_node behind the copy an extend of class_id makes of the name
   (`__inc <n> m`, cmethod_copy_behind_extend): a call the record finds
   ahead of the extend runs it, with class_id as self; -1 for none */
static int sm_version_behind_extend(Compiler *c, int class_id, const char *name, int def_node) {
  int ix;
  for (int s = sm_def_first(c, def_node, class_id, &ix); s >= 0; s = ix ? c->def_owners.next[s] : comp_def_older(c, s)) {
    const Scope *k = &c->scopes[s];
    if (k->shadow == SHADOW_INC && k->is_cmethod_copy && !k->origin_module_ci && !k->is_extend_copy && k->name &&
        sm_owns(c, s, class_id, 1) && sp_streq(comp_scope_user_name(k), name)) return s;
  }
  return -1;
}

/* The class after k on the chain comp_method_version walks: its parent, and
   for a Struct.new or Data.define class's class side, which holds none, Struct or Data,
   where the program reopens it (`def Struct.t` is a version a record's
   call meets ahead of the record's own) */
static int mv_next(Compiler *c, int k, int is_cm) {
  const ClassInfo *ci = &c->classes[k];
  if (!is_cm || ci->parent >= 0 || !(ci->is_struct || ci->is_data)) return ci->parent;
  int b = comp_core_class(c, ci->is_data ? CORE_DATA : CORE_STRUCT);
  return b >= 0 && b != k && !c->classes[b].is_struct && !c->classes[b].is_data ? b : -1;
}
int comp_method_version(Compiler *c, int class_id, const char *name, int is_cm, int def_node, int *def_class) {
  int mi = -1, dc = class_id;
  if (class_id < 0) mi = sm_version(c, -1, name, 0, def_node);
  else for (; dc >= 0; dc = mv_next(c, dc, is_cm))
    if ((mi = sm_version(c, dc, name, is_cm, def_node)) >= 0 ||
        (is_cm && name && def_node >= 0 && (mi = sm_version_behind_extend(c, dc, name, def_node)) >= 0)) break;
  if (mi < 0) {
    dc = class_id;
    if (class_id < 0) mi = sm_version_renamed(c, -1, 0, def_node);
    else for (; dc >= 0; dc = mv_next(c, dc, is_cm))
      if ((mi = sm_version_renamed(c, dc, is_cm, def_node)) >= 0) break;
  }
  /* an instance chain ends at Object: prefer Object's own copy (which takes self) over a top-level main-only scope,
     including the Object clone made for a hoisted module Kernel def (kernel_copy) */
  int oc = mi < 0 && class_id >= 0 && !is_cm ? comp_core_class(c, CORE_OBJECT) : -1;
  int kd = oc >= 0 && oc != class_id && def_node >= 0 ? (int)nt_int(c->nt, def_node, "kernel_copy", 0) - 1 : -1;
  if (oc >= 0 && oc != class_id) {
    if ((mi = sm_version(c, oc, name, 0, def_node)) >= 0 || (mi = sm_version_renamed(c, oc, 0, def_node)) >= 0) dc = oc;
    else if (kd >= 0 && ((mi = sm_version(c, oc, name, 0, kd)) >= 0 || (mi = sm_version_renamed(c, oc, 0, kd)) >= 0)) dc = oc;
  }
  /* (or a top-level def that has no Object copy) */
  if (mi < 0 && class_id >= 0 && !is_cm && (mi = sm_version(c, -1, name, 0, def_node)) < 0)
    mi = sm_version_renamed(c, -1, 0, def_node);
  if (mi >= 0) { IMEMO_DEP_SCOPE(mi); if (def_class) *def_class = dc; }
  return mi;
}

/* See compiler.h. Built on the first ask from the memo's slot, which the
   walk fills for every class, and kept with it. The walk can move the slot:
   a chain lookup inserts names (this one, an alias it resolves), and an
   insertion grows and rehashes the table, so the slot is found again before
   the list is stored, or the list would land under another name. */
const int *comp_name_responders_nodep(Compiler *c, const char *name, int is_cm, int *n) {
  if (is_cm == 1) name = cls_side_plain(name);
  int sid = cmc_slot(c, name, is_cm);
  if (sid == -2) {
    *n = 0;
    /* (no class answers it: an answer the class structure's stamps keep, as the memo does) */
    if (imemo_dep_on) imemo_dep_struct();
    return &cmc_empty_resp;
  }
  if (sid < 0) { *n = -1; return NULL; }
  CompCaches *cc = comp_caches(c);
  if (sid >= cc->cmc.resp_cap || cc->cmc.resp[sid].n < 0) {
    int cap = 8, cnt = 0;
    int *r = sp_xmalloc(sizeof(int) * 2 * (size_t)cap);
    mtab_enter(c);
    /* (the classes that may answer, comp_chain_classes, where it knows them: every class of the program asked
       per name grew as the names times the classes) */
    int nmay = 0, *may = NULL, known = comp_chain_classes(c, name, is_cm, &may, &nmay);
    for (int q = 0; known ? q < nmay : q < c->nclasses; q++) {
      int k = known ? may[q] : q;
      int mi = chain_lookup(c, k, name, NULL, is_cm);
      if (mi < 0) continue;
      if (cnt == cap) { cap *= 2; r = sp_xrealloc(r,
                                                  sizeof(int) * 2 * (size_t)cap); }
      r[2 * cnt] = k; r[2 * cnt + 1] = mi; cnt++;
    }
    free(may);
    mtab_leave(c);
    sid = cmc_slot(c, name, is_cm);
    if (sid < 0) { free(r); *n = -1; return NULL; }
    if (sid >= cc->cmc.resp_cap) {
      int nc = cc->cmc.resp_cap ? cc->cmc.resp_cap * 2 : 128;
      while (nc <= sid) nc *= 2;
      cc->cmc.resp = sp_xrealloc(cc->cmc.resp, sizeof *cc->cmc.resp * (size_t)nc);
      for (int i = cc->cmc.resp_cap; i < nc; i++) { cc->cmc.resp[i].resp = NULL; cc->cmc.resp[i].n = -1; cc->cmc.resp[i].gkey = 0; }
      cc->cmc.resp_cap = nc;
    }
    if (cc->cmc.resp[sid].n < 0) { cc->cmc.resp[sid].resp = r; cc->cmc.resp[sid].n = cnt; cc->cmc.resp[sid].gkey = 0; }
    else free(r);
  }
  *n = cc->cmc.resp[sid].n;
  return cc->cmc.resp[sid].resp;
}

const int *comp_name_responders(Compiler *c, const char *name, int is_cm, int *n) {
  if (is_cm == 1) name = cls_side_plain(name);
  const int *resp = comp_name_responders_nodep(c, name, is_cm, n);
  /* (the responders are read over every class, and each method found is
     what the asker reads next. The list is the memo's, kept while the class
     structure's stamps stand: its group, of the methods found, stands for
     both, where noting each method ran past an answer's owners for a name
     many classes answer and left the answer the program's) */
  if (resp && imemo_dep_on) {
    CompCaches *cc = comp_caches(c);
    int sid = *n > 0 ? cmc_slot(c, name, is_cm) : -1;
    if (sid >= 0 && sid < cc->cmc.resp_cap && cc->cmc.resp[sid].resp == resp) {
      if (!cc->cmc.resp[sid].gkey) cc->cmc.resp[sid].gkey = imemo_group_key_scopes(resp + 1, *n, 2);
      if (cc->cmc.resp[sid].gkey > 0) { imemo_dep_group(cc->cmc.resp[sid].gkey); return resp; }
    }
    if (*n == 0) { imemo_dep_struct(); return resp; }
    imemo_dep_global();
    for (int i = 0; i < *n; i++) imemo_dep_scope(resp[2 * i + 1]);
  }
  return resp;
}

/* See compiler.h. The readers move with the reader and alias tables
   (comp_table_gen), the aliases' resolution and the parents with the class
   shape, so the answers are kept while those and the class count stand
   still; the names hash into an open table as the chain memo's do. */
static int nbc_get(NameBoolCache *t, const Compiler *c, const char *key) {
  if (t->tgen != comp_table_gen || t->shape != cmc_shape || t->ncls != c->nclasses) {
    sp_strint_clear_owned(&t->map);
    t->tgen = comp_table_gen; t->shape = cmc_shape; t->ncls = c->nclasses;
  }
  return sp_strint_get(&t->map, key, -1);
}
static void nbc_put(NameBoolCache *t, const char *key, int ans) {
  sp_strint_put_copy(&t->map, key, ans, 256);
}
static void nbc_free(NameBoolCache *t) {
  sp_strint_free_owned(&t->map);
  memset(t, 0, sizeof *t);
  t->ncls = -1;
}
int comp_name_reader_any(Compiler *c, const char *name) {
  if (!name) return 0;
  CompCaches *cc = comp_caches(c);
  int hit = nbc_get(&cc->rda, c, name);
  if (hit >= 0) return hit;
  int ans = 0;
  mtab_enter(c);
  for (int k = 0; k < c->nclasses && !ans; k++)
    if (comp_reader_in_chain(c, k, name, NULL)) ans = 1;
  mtab_leave(c);
  nbc_put(&cc->rda, name, ans);
  return ans;
}

/* See compiler.h. */
int comp_poly_arm_reader_any(Compiler *c, const char *name, int argc) {
  /* (a candidate scan: does any class of the program, at any point, give the name an arm; no call's point is asked, and
     an accessor with versions is an `accessor` table answer. cplan_boxed_own_arm keeps its answer per name where
     the scope index is frozen; the analysis's and the emitters' other callers ask it directly) */
  int nm = -1;
  const int *resp = comp_name_responders_nodep(c, name, 0, &nm);
  if (nm >= 0) {
    for (int i = 0; i < nm; i++)
      if (comp_poly_arm_defines_n(c, resp[2 * i], name, argc)) return 1;
    if (c->n_native_methods > 0) {
      int has_nat = 0;
      for (int i = 0; i < c->n_native_methods; i++)
        if (c->native_methods[i].kind == 0 && c->native_methods[i].name && sp_streq(c->native_methods[i].name, name))
          { has_nat = 1; break; }
      if (has_nat) {
        for (int k = 0; k < c->nclasses; k++)
          if (comp_poly_arm_defines_n(c, k, name, argc)) return 1;
      }
    }
    if (comp_name_reader_any(c, name)) {
      for (int k = 0; k < c->nclasses; k++)
        if (!c->classes[k].is_native_class && call_attr_target(c, -1, k, name, CT_ATTR, NULL)) return 1;
    }
    return 0;
  }
  for (int k = 0; k < c->nclasses; k++)
    if (comp_poly_arm_defines_n(c, k, name, argc) ||
        (!c->classes[k].is_native_class && call_attr_target(c, -1, k, name, CT_ATTR, NULL))) return 1;
  return 0;
}

/* See compiler.h. Kept as comp_name_reader_any's answers are, under the same
   stamps, in a table of its own: the names, each one's list and count. */
const int *comp_name_reader_owners(Compiler *c, const char *name, int *n) {
  *n = 0;
  if (!name) return NULL;
  IMEMO_DEP_GLOBAL();   /* (the owners are read over every class) */
  CompCaches *cc = comp_caches(c);
  if (cc->rdo.tgen != comp_table_gen || cc->rdo.shape != cmc_shape || cc->rdo.ncls != c->nclasses) {
    for (int i = 0; i < cc->rdo.cap; i++) { free(cc->rdo.name[i]); cc->rdo.name[i] = NULL; free(cc->rdo.list[i]); cc->rdo.list[i] = NULL; }
    cc->rdo.cnt = 0; cc->rdo.tgen = comp_table_gen; cc->rdo.shape = cmc_shape; cc->rdo.ncls = c->nclasses;
  }
  if (cc->rdo.cnt * 2 >= cc->rdo.cap) {
    int ocap = cc->rdo.cap; char **on = cc->rdo.name; int **ol = cc->rdo.list; int *oc = cc->rdo.n;
    cc->rdo.cap = ocap ? ocap * 2 : 256;
    cc->rdo.name = sp_xcalloc((size_t)cc->rdo.cap, sizeof(char *));
    cc->rdo.list = sp_xcalloc((size_t)cc->rdo.cap, sizeof(int *));
    cc->rdo.n = sp_xcalloc((size_t)cc->rdo.cap, sizeof(int));
    for (int i = 0; i < ocap; i++) {
      if (!on[i]) continue;
      unsigned j = sp_strhash(on[i]) & (unsigned)(cc->rdo.cap - 1);
      while (cc->rdo.name[j]) j = (j + 1) & (unsigned)(cc->rdo.cap - 1);
      cc->rdo.name[j] = on[i]; cc->rdo.list[j] = ol[i]; cc->rdo.n[j] = oc[i];
    }
    free(on); free(ol); free(oc);
  }
  unsigned j = sp_strhash(name) & (unsigned)(cc->rdo.cap - 1);
  while (cc->rdo.name[j]) {
    if (sp_streq(cc->rdo.name[j], name)) { *n = cc->rdo.n[j]; return cc->rdo.list[j]; }
    j = (j + 1) & (unsigned)(cc->rdo.cap - 1);
  }
  int cnt = 0, *list = NULL;
  mtab_enter(c);
  for (int k = 0; k < c->nclasses; k++) {
    int dc = -1;
    if (!comp_reader_in_chain(c, k, name, &dc) || dc != k) continue;
    list = sp_xrealloc(list, sizeof(int) * (size_t)(cnt + 1)); list[cnt++] = k;
  }
  mtab_leave(c);
  cc->rdo.name[j] = sp_xstrdup(name);
  cc->rdo.list[j] = list; cc->rdo.n[j] = cnt; cc->rdo.cnt++;
  *n = cnt;
  return list;
}

/* See compiler.h. The list while the chain memo can be trusted, else one scan
   of every class, bracketed as the owners of the candidate sets are. */
int comp_name_answered(Compiler *c, const char *name, int is_cm) {
  int n;
  comp_name_responders(c, name, is_cm, &n);
  if (n >= 0) return n > 0;
  int ans = 0;
  mtab_enter(c);
  for (int k = 0; k < c->nclasses && !ans; k++)
    ans = (is_cm ? comp_cmethod_in_chain(c, k, name, NULL) : comp_method_in_chain(c, k, name, NULL)) >= 0;
  mtab_leave(c);
  return ans;
}

/* See compiler.h. */
int comp_name_answered_any_side(Compiler *c, const char *name) {
  const char *wbase = setter_base(name);
  int is_wr = wbase != NULL;
  if (comp_name_answered(c, name, 0) || comp_name_answered(c, name, 1) || comp_name_reader_any(c, name) ||
      (is_wr && comp_name_writer_any(c, wbase))) return 1;
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    /* (a native class's methods are its declared bindings, not scopes; a singleton accessor is a static
       of the class, not a scope: `class << self; attr_reader`, singleton_class.attr_*) */
    if (ci->is_native_class && comp_native_method_find(c, k, name, 0, 0) >= 0) return 1;
    if (comp_is_sg_reader(ci, name) || comp_is_sg_civ(ci, name) || (is_wr && (comp_is_sg_writer(ci, wbase) || comp_is_sg_civ(ci, wbase)))) return 1;
  }
  return 0;
}

/* See compiler.h. */
int comp_name_responder(Compiler *c, int cls, const char *name, unsigned side) {
  mtab_enter(c);
  int cm = (side & CT_CMETHOD) != 0;
  int mi = cls < 0 ? comp_method_index(c, name)
         : side & CT_OWN ? (cm ? comp_cmethod_in_class(c, cls, name) : comp_method_in_class(c, cls, name))
         : cm ? comp_cmethod_in_chain(c, cls, name, NULL) : comp_method_in_chain(c, cls, name, NULL);
  mtab_leave(c);
  return mi;
}

/* See compiler.h. Cached per name like comp_name_reader_any. */
int comp_name_writer_any(Compiler *c, const char *base) {
  if (!base) return 0;
  CompCaches *cc = comp_caches(c);
  int hit = nbc_get(&cc->wra, c, base);
  if (hit >= 0) return hit;
  int ans = 0;
  mtab_enter(c);
  for (int k = 0; k < c->nclasses && !ans; k++) ans = comp_writer_in_chain(c, k, base, NULL);
  mtab_leave(c);
  nbc_put(&cc->wra, base, ans);
  return ans;
}

int comp_ary_root(Compiler *c, int cid) {
  return cid >= 0 && cid < c->nclasses ? c->classes[cid].ary_root - 1 : -1;
}
int comp_ty_ary_root(Compiler *c, TyKind t) {
  return ty_is_object(t) ? comp_ary_root(c, ty_object_class(t)) : -1;
}
/* t is an instance of an Array subclass: its class embeds an Array, not a
   Hash or a String */
int comp_ty_arysub_array(Compiler *c, TyKind t) {
  return comp_ty_ary_root(c, t) >= 0 && !c->classes[ty_object_class(t)].ary_hash &&
         !c->classes[ty_object_class(t)].ary_str && !c->classes[ty_object_class(t)].ary_range &&
         !comp_ary_is_time(c, ty_object_class(t));
}
/* An Array subclass nothing is ever put into holds boxed values, as an empty
   `[]` that never settles does. While the inference is still optimistic an
   unsettled kind stays unknown, so a later push can still narrow it. */
TyKind comp_ary_kind(Compiler *c, int cid) {
  int r = comp_ary_root(c, cid);
  if (r < 0) return TY_UNKNOWN;
  IMEMO_DEP_CLASS(r);   /* (the root's kind is what the asker reads) */
  TyKind k = c->classes[r].ary_kind;
  if (k != TY_UNKNOWN || g_infer_optimistic) return k;
  return c->classes[r].ary_hash ? TY_POLY_POLY_HASH : TY_POLY_ARRAY;
}
int comp_ary_is_hash(Compiler *c, int cid) {
  return comp_ary_root(c, cid) >= 0 && c->classes[cid].ary_hash;
}
int comp_ary_is_str(Compiler *c, int cid) {
  return comp_ary_root(c, cid) >= 0 && c->classes[cid].ary_str;
}
int comp_ary_is_time(Compiler *c, int cid) {
  return comp_ary_root(c, cid) >= 0 && c->classes[cid].ary_time;
}
int comp_ary_is_range(Compiler *c, int cid) {
  return comp_ary_root(c, cid) >= 0 && c->classes[cid].ary_range;
}
/* Whether type t is an instance of a Time subclass. Such an instance is
   its Time: Time's comparisons take it as an operand (boxed, it is
   SP_BUILTIN_TIME, so the boxed operand arms read its Time). */
static int comp_time_reopen_defines(Compiler *c, const char *n);
int comp_ty_is_timesub(Compiler *c, TyKind t) {
  /* (a reopen of Time's own <=>, ==, eql? or === answers those, which the
     Time comparison arms do not ask) */
  return ty_is_object(t) && comp_ary_is_time(c, ty_object_class(t)) &&
         !comp_time_reopen_defines(c, "<=>") && !comp_time_reopen_defines(c, "==") &&
         !comp_time_reopen_defines(c, "eql?") && !comp_time_reopen_defines(c, "===");
}
/* The builtin cid's chain embeds as the flag the comp_arysub_answer family
   takes: 0 Array, 1 Hash, 2 String, 3 Time, 4 Range */
static int comp_arysub_str_boxed(const char *n) {
  return an_str_mutator_name(n) || sp_streq(n, "<<") || sp_streq(n, "concat") ||
         sp_streq(n, "replace") || sp_streq(n, "clear") || sp_streq(n, "prepend") ||
         sp_streq(n, "insert") || sp_streq(n, "[]=") || sp_streq(n, "freeze") ||
         sp_streq(n, "force_encoding") || sp_streq(n, "frozen?");
}
int comp_arysub_emb(Compiler *c, int cid) {
  return comp_ary_is_range(c, cid) ? 4 : comp_ary_is_time(c, cid) ? 3 : comp_ary_is_str(c, cid) ? 2 : comp_ary_is_hash(c, cid) ? 1 : 0;
}
/* The core id cid's chain embeds: CORE_ARRAY, CORE_HASH or CORE_STRING. */
int comp_arysub_builtin(Compiler *c, int cid) {
  return comp_ary_is_range(c, cid) ? CORE_RANGE : comp_ary_is_time(c, cid) ? CORE_TIME :
         comp_ary_is_str(c, cid) ? CORE_STRING : comp_ary_is_hash(c, cid) ? CORE_HASH : CORE_ARRAY;
}
/* An Array subclass instance is an Array already: CRuby (rb_check_array_type)
   takes it as it is and never calls its own #to_ary. */
int comp_ary_is_array_proper(Compiler *c, int cid) {
  return comp_ary_root(c, cid) >= 0 && comp_arysub_emb(c, cid) == 0;
}

/* A name an Array answers: its own methods and Enumerable's, and the
   Object methods it answers as the Array (#7449). */
int comp_array_method_name(const char *n) {
  return builtin_instance_method_known("Array", n) || is_arysub_kernel_name(n);
}
/* The same for the builtin class cid's chain embeds, Array or Hash, and a
   method the program's reopen of that builtin adds (`class Hash; def
   symbolize_keys`): the builtin's dispatch takes it with self boxed. */
int comp_arysub_builtin_name(Compiler *c, int id, int cid, const char *n) {
  /* ...and an alias that reopen adds of a name it answers (activesupport's
     `class Hash; alias_method :blank?, :empty?`), which the builtin's
     dispatch resolves as it does on the builtin itself */
  static int depth = 0;
  int ro = comp_core_class(c, comp_arysub_builtin(c, cid));
  if (ro >= 0 && depth < 8) {
    const char *rn = comp_resolve_alias_ex(c, ro, n, NULL, NULL);
    if (rn && n && !sp_streq(rn, n)) {
      depth++;
      int r = comp_arysub_builtin_name(c, id, cid, rn);
      depth--;
      if (r) return 1;
    }
  }
  int hash = comp_ary_is_hash(c, cid);
  if (comp_ary_is_str(c, cid)) {
    if (comp_builtin_kind_reopen_mi(c, id, TY_STRING, n) >= 0) return 1;
    return builtin_instance_method_known("String", n) || is_arysub_kernel_name(n);
  }
  /* a Time subclass's construction writes its Time through __sp_time_set
     (rewrite_array_subclass_new) */
  if (comp_ary_is_time(c, cid)) {
    if (comp_builtin_kind_reopen_mi(c, id, TY_TIME, n) >= 0) return 1;
    return builtin_instance_method_known("Time", n) || sp_streq(n, "__sp_time_set") || is_arysub_kernel_name(n);
  }
  /* a Range subclass's construction gives it its ends through
     __sp_range_set (rewrite_array_subclass_new) */
  if (comp_ary_is_range(c, cid)) {
    /* (a method the program's reopening of Range adds runs on the Range) */
    if (ro >= 0) {
      MethodLookup rl = { .def_class = -1 };
      if (call_target(c, id, ro, n, 0, &rl) >= 0 && rl.def_class == ro) return 1;
    }
    /* (and one Range takes from Enumerable, which the boxed Range answers) */
    const char *ow = NULL;
    if (core_method_vis("Range", n, 1, &ow) == 1 && ow && (sp_streq(ow, "Range") || sp_streq(ow, "Enumerable"))) return 1;
    return builtin_instance_method_known("Range", n) || sp_streq(n, "__sp_range_set") || sp_streq(n, "initialize") ||
           is_arysub_kernel_name(n);
  }
  if (comp_builtin_kind_reopen_mi(c, id, hash ? TY_POLY_POLY_HASH : TY_POLY_ARRAY, n) >= 0) return 1;
  if (!hash) return comp_array_method_name(n);
  return builtin_instance_method_known("Hash", n) || is_arysub_kernel_name(n);
}
/* The program's reopen of the builtin cid's chain embeds, the class right
   above the chain's root, or -1 */
int comp_arysub_reopen(Compiler *c, int cid) {
  int r = comp_ary_root(c, cid);
  int p = r >= 0 ? c->classes[r].parent : -1;
  return p >= 0 && p != r && p == comp_core_class(c, comp_arysub_builtin(c, cid)) ? p : -1;
}
/* Builtin subclasses (String-only when str_only is set) whose instances answer
   `name` with a method or reader of their own chain, not the builtin reopen's.
   Ascending; kept in *ksp until the next ask. */
static const int *comp_own_sub_classes(Compiler *c, const char *name, int str_only, int public_only,
                                       int **ksp, int *capp, int *n) {
  int cnt = 0;
  mtab_enter(c);   /* (the candidate owner of the builtin subclasses that answer name: no call's question) */
  for (int k = 0; name && k < c->nclasses; k++) {
    if (c->classes[k].ary_root <= 0 || (str_only && !c->classes[k].ary_str)) continue;
    int dc = -1, ro = comp_arysub_reopen(c, k);
    if (!((comp_method_in_chain(c, k, name, &dc) >= 0 && (ro < 0 || dc != ro)) ||
          comp_reader_in_chain(c, k, name, NULL))) continue;
    if (public_only && comp_method_vis_in_chain(c, k, name) != SP_VIS_PUBLIC) continue;
    SP_VEC_ENSURE(*ksp, *capp, cnt + 1, 8);
    (*ksp)[cnt++] = k;
  }
  mtab_leave(c);
  *n = cnt;
  return *ksp;
}
/* The String subclasses whose instances answer `name` with a public method
   or reader of their own, not the String reopen's: a boxed instance is its
   String handle, and the dispatch on `name` keeps it for the class switch
   (emit_poly_recv_deref, emit_str_kind_test). Ascending; *n their count.
   The list is kept until the next ask. */
const int *comp_strsub_own_classes(Compiler *c, const char *name, StrOwnVis vis, int *n) {
  CompCaches *cc = comp_caches(c);
  return comp_own_sub_classes(c, name, 1, vis == STROWN_PUBLIC, &cc->strsub_own.ks, &cc->strsub_own.cap, n);
}
/* The builtin subclasses (Array, Hash, String and the rest boxed as their builtin) whose instances answer `name`
   with a method or reader of their own chain, not the builtin reopen's: a boxed one passes its builtin's tag
   test, which a Method's arms by class put ahead of the class's own. Ascending; kept until the next ask. */
const int *comp_bsub_own_classes(Compiler *c, const char *name, int *n) {
  CompCaches *cc = comp_caches(c);
  return comp_own_sub_classes(c, name, 0, 0, &cc->bsub_own.ks, &cc->bsub_own.cap, n);
}
/* Is call id an `each` of a builtin Enumerable copy made for a method the builtin above class cid defines itself
   (enum_copy_marks_elements): `find` on a boxed value, which walks an Array's own elements whatever #each a subclass
   of Array has? */
static int comp_arysub_walks_elements(Compiler *c, int id, int cid) {
  const char *of = nt_str(c->nt, id, "enum_elems_of");
  return of && !comp_ary_is_range(c, cid) && an_builtin_sub_own_each(c, cid, of);
}
/* Whether a call named n on an instance of Array subclass cid is Array's:
   no method, reader or writer of the class chain takes the name (as
   call_target and call_attr_target answer call id, an accessor where an
   attr_* of the name has run at the call; -1 for no call), it asks nothing
   about the object itself, and Array (or Enumerable, which Array includes)
   has it. */
int comp_arysub_name_is_array(Compiler *c, int id, int cid, const char *n) {
  if (comp_ary_root(c, cid) < 0 || !n) return 0;
  if (id >= 0 && comp_arysub_walks_elements(c, id, cid)) return 1;
  /* (an undef of the name in the class or between it and the builtin
     leaves the class without the builtin's method, from where it runs) */
  if (cplan_undefined(c, cid, 0, n) && (id < 0 || cplan_undef_at(c, id, cid, n) != 0)) return 0;
  /* a method of the builtin's reopen is the builtin's */
  MethodLookup ml = { .def_class = -1 };
  int ro = comp_arysub_reopen(c, cid);
  if (((call_target(c, id, cid, n, 0, &ml) >= 0 && (ro < 0 || ml.def_class != ro)) ||
       call_attr_target(c, id, cid, n, CT_ATTR, NULL)) && !comp_enum_answers_first(c, id, cid, n)) return 0;
  const char *base = NULL;
  if ((base = setter_base(n)) != NULL && call_attr_target(c, id, cid, base, CT_ATTR | CT_WRITER, NULL)) return 0;
  /* != is BasicObject's, which calls == and negates it: a class with its
     own == answers != with that == (the call plan's delegate) */
  if (sp_streq(n, "!=")) {
    MethodLookup eq = { .def_class = -1 };
    if (call_target(c, id, cid, "==", 0, &eq) >= 0 && (ro < 0 || eq.def_class != ro)) return 0;
    int nd = 0;
    const int *ds = comp_descendants(c, cid, &nd);
    for (int i = 0; i < nd; i++) {
      MethodLookup dl = { .def_class = -1 };
      if (call_target(c, id, ds[i], "!=", CT_METHODS, &dl) >= 0 && (ro < 0 || dl.def_class != ro)) return 0;
      if (call_target(c, id, ds[i], "==", CT_OWN, &dl) >= 0 && (ro < 0 || dl.def_class != ro)) return 0;
    }
  }
  /* Time's comparisons come from Comparable, which asks <=>: a Time
     subclass defining its own <=> answers them with it */
  if (c->classes[cid].ary_time && (is_cmp_op(n) || sp_streq(n, "==") || sp_streq(n, "!=") ||
                                   sp_streq(n, "between?") || sp_streq(n, "clamp"))) {
    MethodLookup cmp = { .def_class = -1 };
    if (call_target(c, id, cid, "<=>", 0, &cmp) >= 0 && (ro < 0 || cmp.def_class != ro)) return 0;
  }
  /* ...and so are String's, but not its == and eql?, which compare bytes */
  if (c->classes[cid].ary_str && (is_cmp_op(n) || sp_streq(n, "between?") || sp_streq(n, "clamp"))) {
    MethodLookup cmp = { .def_class = -1 };
    if (call_target(c, id, cid, "<=>", 0, &cmp) >= 0 && (ro < 0 || cmp.def_class != ro)) return 0;
  }
  return !is_arysub_object_name(n) && comp_arysub_builtin_name(c, id, cid, n);
}
/* Whether call `id` on a receiver of type rt, an Array subclass instance, is
   Array's (comp_arysub_name_is_array), or a `super` into Array was rewritten
   into it (builtin_only). *kind is the embedded Array's kind to answer it as. */
int comp_arysub_call(Compiler *c, int id, TyKind rt, TyKind *kind) {
  int cid = ty_is_object(rt) ? ty_object_class(rt) : -1;
  if (comp_ary_root(c, cid) < 0 || nt_kind(c->nt, id) != NK_CallNode) return 0;
  const char *n = nt_str(c->nt, id, "name");
  /* (is_a?, kind_of? and instance_of? ask the instance's own class) */
  if (!n || is_kind_query(n)) return 0;
  /* (class and the instance variables ask about the instance itself, not
     its embedded value: they answer as the subclass instance it is, even
     where the call is the builtin's own -- a Method wrapper's body, or a
     super into it -- so they take no Array view, as a direct call of the
     name does not) */
  if (is_class_query(n) || sp_streq(n, "instance_variable_get") || sp_streq(n, "instance_variable_set") ||
      sp_streq(n, "instance_variable_defined?") || sp_streq(n, "instance_variables") ||
      sp_streq(n, "remove_instance_variable"))
    return 0;
  MtabMark mt_was = mtab_push_in(c, id);   /* (what the call's name asks of the subclass's chain is the call's) */
  /* (the identity a dispatch over a splat leaves, nt_set_itself_call, is no builtin method: its value is the instance) */
  /* (nor is a super into dup or clone of an Array or Hash subclass the embedded value's: the copy is of the class) */
  int copies = is_object_copy(n) && (comp_ary_is_array_proper(c, cid) || comp_ary_is_hash(c, cid));
  int builtin = (cplan_builtin_call(c, id) && !is_itself_name(n) && !copies) || comp_arysub_name_is_array(c, id, cid, n);
  mtab_pop(c, mt_was);
  if (!builtin) return 0;
  /* an undef_method of the name on the subclass's chain that has run where
     the call runs takes the builtin's method away: the call is the
     instance's, which raises NoMethodError (where the record cannot tell,
     the table's undef stands) */
  if (!cplan_builtin_call(c, id) && cplan_undefined(c, cid, 0, n)) {
    int u = cplan_undef_at(c, id, cid, n);
    if (u > 0 || (u < 0 && cplan_undef_stops(c, id, cid, n))) return 0;
  }
  *kind = comp_ary_kind(c, cid);
  /* Inherited line methods can return or yield the instance itself. */
  if (comp_ary_is_str(c, cid)) {
    int preserves_lines = 0;
    if (is_str_line_method(n)) {
      int argc;
      const int *argv = call_args(c->nt, id, &argc);
      preserves_lines = string_line_args(c, argc, argv);
    }
    *kind = comp_arysub_str_boxed(n) || preserves_lines ? TY_POLY : TY_STRING;
  }
  return 1;
}
/* The builtin-op row flags of call `id` on an Array (#7449): what it answers
   (bop_answers_self) or, with args_builtin, whether it reads an Array
   argument as an Array (bop_args_as_builtin). Every Array kind reads the
   same family rows. */
static int arysub_call_flags(Compiler *c, int id, int hash, int args_builtin, const char *n) {
  /* hash: 0 an Array, 1 a Hash, 2 a String, 3 a Time, 4 a Range (comp_arysub_emb) */
  int args = nt_ref(c->nt, id, "arguments"), argc = 0;
  if (!n) return 0;
  if (args >= 0) nt_arr(c->nt, args, "arguments", &argc);
  int blk = nt_ref(c->nt, id, "block") >= 0;
  /* and every Hash kind the Hash family's */
  TyKind fam = hash == 4 ? TY_RANGE : hash == 3 ? TY_TIME : hash == 2 ? TY_STRING : hash ? TY_POLY_POLY_HASH : TY_POLY_ARRAY;
  if (args_builtin) return bop_args_as_builtin(fam, n, argc, blk);
  int r = bop_answers_self(fam, n, argc, blk);
  /* (a splat may hold nothing: `reverse_each(*a) { }` answers as with no argument) */
  int rest = 0;
  const int *av = nt_call_args(c->nt, id, &argc);
  for (int k = 0; k < argc; k++) rest += nt_kind(c->nt, av[k]) != NK_SplatNode;
  return r || rest == argc ? r : bop_answers_self(fam, n, rest, blk);
}
int comp_arysub_answer(Compiler *c, int id, int hash) { return arysub_call_flags(c, id, hash, 0, nt_str(c->nt, id, "name")); }
/* Array's answer to call `id` is its receiver -- always (BOPF_SELF) or when
   it changed it (BOPF_SELF_OR_NIL) -- so on an Array subclass instance it
   is the instance (#7449). */
/* Whether the program's reopen of Time defines `n` (its own method answers it) */
static int comp_time_reopen_defines(Compiler *c, const char *n) {
  int ro = comp_core_class(c, CORE_TIME);
  return ro >= 0 && n && comp_method_in_class(c, ro, n) >= 0;
}
int comp_arysub_self_result(Compiler *c, int id, int hash) {
  /* Range's iterations with a block and its freeze answer the Range they
     ran on: the instance */
  if (hash == 4) {
    const char *n = nt_str(c->nt, id, "name");
    if (!n) return 0;
    /* (Range#initialize called by name answers nil, emit_rangesub_set) */
    if (sp_streq(n, "__sp_range_set") || sp_streq(n, "freeze")) return 1;
    return nt_ref(c->nt, id, "block") >= 0 &&
           (sp_streq(n, "each") || sp_streq(n, "each_entry") || sp_streq(n, "reverse_each") ||
            sp_streq(n, "each_with_index") || sp_streq(n, "each_slice") || sp_streq(n, "each_cons") ||
            sp_streq(n, "step") || sp_streq(n, "%"));
  }
  /* Time's conversions in place answer the Time they changed: the instance */
  if (hash == 3) {
    const char *n = nt_str(c->nt, id, "name");
    /* clamp between two of the receiver's own class gives one of the three */
    int ac = 0; const int *av = nt_call_args(c->nt, id, &ac);
    int recv = nt_ref(c->nt, id, "receiver");
    if (n && sp_streq(n, "clamp") && ac == 2 && recv >= 0 && comp_ntype(c, av[0]) == comp_ntype(c, recv) &&
        comp_ntype(c, av[1]) == comp_ntype(c, recv))
      return !comp_time_reopen_defines(c, n);
    /* (not a name the program's reopen of Time defines: its own method answers) */
    return n && (sp_streq(n, "utc") || sp_streq(n, "gmtime") || sp_streq(n, "localtime") || sp_streq(n, "__sp_time_set")) &&
           (sp_streq(n, "__sp_time_set") || !comp_time_reopen_defines(c, n));
  }
  return (comp_arysub_answer(c, id, hash) & (BOPF_SELF | BOPF_SELF_OR_NIL)) != 0;
}
/* Time's copies of a Time subclass instance answer an instance of its class
   (getutc, getlocal, as dup does): CRuby makes them with the receiver's
   class. Its arithmetic and rounding answer a plain Time. */
int comp_timesub_copy_name(Compiler *c, const char *n) {
  return n && (sp_streq(n, "getutc") || sp_streq(n, "getgm") || sp_streq(n, "getlocal")) &&
         !comp_time_reopen_defines(c, n);
}

/* Whether the arguments of call `id`, on a receiver of type rt (-1: none),
   are read as Arrays, so an Array subclass instance among them is its Array
   (#7449): the methods of an Array receiver that compare, combine or copy
   another Array (BOPF_ARGS_BUILTIN) -- not the stores, which keep the
   instance itself as an element -- and Kernel#puts, which prints an Array's
   elements. */
int comp_arysub_args_viewed(Compiler *c, int id, TyKind rt, const char *n) {
  const NodeTable *nt = c->nt;
  if (!n || nt_kind(nt, id) != NK_CallNode) return 0;
  if (nt_ref(nt, id, "receiver") < 0)
    return sp_streq(n, "puts") && call_target(c, id, -1, n, CT_TOP, NULL) < 0;
  int emb = ty_is_hash(rt) ? 1 : (ty_is_string(rt)) ? 2 : 0;
  return (array_new_copies(rt) || emb) && arysub_call_flags(c, id, emb, 1, n);
}

/* Whether a Range subclass instance among the arguments of call `id`, on a
   receiver of type rt (TY_UNKNOWN: none), is read as its Range, boxed under
   its kind: a builtin's method knows a Range only by that box (`a[r]`,
   `(1..3) == r`, `rand(r)`), where a method of the program's takes the
   instance. The builtins are the calls on a value of a builtin type, the
   builtin calls on an instance that is its builtin, and Kernel's rand. */
int comp_rangesub_args_viewed(Compiler *c, int id, TyKind rt) {
  const NodeTable *nt = c->nt;
  const char *n = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  if (!n || sp_streq(n, "__sp_range_set")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return sp_streq(n, "rand") && call_target(c, id, -1, n, CT_TOP, NULL) < 0;
  if (ty_is_object(rt)) {
    TyKind k = TY_UNKNOWN;
    return comp_ty_ary_root(c, rt) >= 0 && comp_arysub_call(c, id, rt, &k);
  }
  return rt != TY_UNKNOWN && rt != TY_POLY && rt != TY_CLASS && rt != TY_NIL && rt != TY_VOID;
}
int comp_ty_is_rangesub(Compiler *c, TyKind t) {
  return ty_is_object(t) && comp_ary_is_range(c, ty_object_class(t));
}

/* `Array(x)`: of an Array subclass instance x it is x itself (Kernel#Array
   takes an Array as it is, #7449). x's node, else -1; the caller asks x's
   type. */
int comp_arysub_kernel_array(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *n = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  if (!n || !sp_streq(n, "Array") || nt_ref(nt, id, "receiver") >= 0 || nt_ref(nt, id, "block") >= 0 ||
      call_target(c, id, -1, n, CT_TOP, NULL) >= 0) return -1;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (an != 1 || nt_kind(nt, av[0]) == NK_SplatNode) return -1;
  return av[0];
}

/* The method a program's reopen of a builtin kind's own class defines under
   `name` (`class Array; def first ...`), or -1: the class itself, not an
   ancestor, since an Object reopen does not displace Array#first. */
int comp_builtin_kind_reopen_mi(Compiler *c, int id, TyKind t, const char *name) {
  int cn = t == TY_INT || t == TY_FLOAT || t == TY_STRING || t == TY_SYMBOL ||
           ty_is_array(t) || ty_is_obj_array(t) || ty_is_hash(t) || t == TY_ENUMERATOR
           ? core_of_type(t)
           /* (a Range where the reopening's methods take self boxed) */
           : g_range_self_boxed && ty_range_reopened(t) ? CORE_RANGE : -1;
  if (cn < 0 || !name) return -1;
  int ci = comp_core_class(c, cn);
  if (ci < 0) return -1;
  MethodLookup ml = { .def_class = -1 };
  int mi = call_target(c, id, ci, name, 0, &ml);
  /* under the name itself: an alias resolving to the reopen's name is not it */
  return mi >= 0 && ml.def_class == ci && c->scopes[mi].name && sp_streq(c->scopes[mi].name, name) ? mi : -1;
}

/* Whether the program defines the operator `op` a number of kind t runs. A
   method of a reopened Rational or Complex is filed on Object. */
int comp_number_op_reopened(Compiler *c, int id, TyKind t, const char *op) {
  if (cplan_builtin_call(c, id)) return 0;
  if (t == TY_RATIONAL || t == TY_COMPLEX)
    return call_target(c, id, comp_core_class(c, CORE_OBJECT), op, 0, NULL) >= 0;
  return comp_builtin_kind_reopen_mi(c, id, t, op) >= 0;
}

/* Whether any builtin kind's own class is reopened with a method of `name`
   (comp_builtin_kind_reopen_mi for some kind). A yield site typed per site
   needs every site's answer once one of them is a reopen's, which the
   per-site table (ty_recv_builtin_result) does not carry for most names. */
static int comp_builtin_name_reopened(Compiler *c, int id, const char *name) {
  static const TyKind kinds[] = { TY_INT, TY_FLOAT, TY_STRING, TY_SYMBOL, TY_INT_ARRAY, TY_STR_INT_HASH };
  if (!name) return 0;
  for (size_t k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++)
    if (comp_builtin_kind_reopen_mi(c, id, kinds[k], name) >= 0) return 1;
  return 0;
}

/* Whether a call on the chain from a yield up to `call` (`yield.size + 1`)
   names a method some builtin class reopens, an alias that captured the
   builtin (builtin_only) aside: the chain's sites are then typed one by
   one. */
int comp_yield_chain_reopened(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  for (int n = call, depth = 0; n >= 0 && depth < 16; depth++) {
    if (nt_kind(nt, n) == NK_YieldNode) return 0;
    if (nt_kind(nt, n) != NK_CallNode) return 0;
    if (!cplan_builtin_call(c, n) && comp_builtin_name_reopened(c, n, nt_str(nt, n, "name"))) return 1;
    n = nt_ref(nt, n, "receiver");
  }
  return 0;
}

static void vis_table_set(char ***names, int **kinds, int *n, int *cap, const char *name, int kind) {
  if (!name) return;
  for (int i = 0; i < *n; i++)
    if (sp_streq((*names)[i], name)) { (*kinds)[i] = kind; return; }
  if (*n >= *cap) {
    *cap = *cap ? *cap * 2 : 8;
    char **nn = realloc(*names, sizeof(char *) * (size_t)*cap);
    int *nk = sp_xrealloc(*kinds, sizeof(int) * (size_t)*cap);
    if (!nn || !nk) { fprintf(stderr, "out of memory\n"); exit(1); }
    *names = nn; *kinds = nk;
  }
  (*names)[*n] = sp_xstrdup(name);
  (*kinds)[*n] = kind;
  (*n)++;
}

/* The place of `name` in a class's visibility table (its instance methods', or its extend copies'), or -1: from the
   table's index by name, which vis_table_set_ix, the table's one writer, keeps (a name has one entry, and none is
   removed). A scan of the table per ask and per entry set grew as the square of a class's methods
   (test/scale/splices.sh). */
static int vis_ix_find(char **names, const int *ix, int cap, const char *name) {
  if (!ix) return -1;
  unsigned mask = (unsigned)cap - 1, j = sp_strhash(name) & mask;
  for (; ix[j] >= 0; j = (j + 1) & mask)
    if (sp_streq(names[ix[j]], name)) return ix[j];
  return -1;
}
static void vis_ix_put(char **names, int *ix, int cap, int i) {
  unsigned mask = (unsigned)cap - 1, j = sp_strhash(names[i]) & mask;
  while (ix[j] >= 0) j = (j + 1) & mask;
  ix[j] = i;
}
static void vis_table_set_ix(char ***names, int **kinds, int *n, int *cap, int **ix, int *ixcap, const char *name, int kind) {
  if (!name) return;
  int i = vis_ix_find(*names, *ix, *ixcap, name);
  if (i >= 0) { (*kinds)[i] = kind; return; }
  if (*n >= *cap) {
    *cap = *cap ? *cap * 2 : 8;
    *names = sp_xrealloc(*names, sizeof(char *) * (size_t)*cap);
    *kinds = sp_xrealloc(*kinds, sizeof(int) * (size_t)*cap);
  }
  (*names)[*n] = sp_xstrdup(name);
  (*kinds)[*n] = kind;
  ++*n;
  if (*n * 2 > *ixcap) {   /* (the index grows with the table: made again over every entry) */
    *ixcap = *ixcap ? *ixcap * 2 : 16;
    *ix = sp_xrealloc(*ix, sizeof(int) * (size_t)*ixcap);
    for (int k = 0; k < *ixcap; k++) (*ix)[k] = -1;
    for (int k = 0; k < *n; k++) vis_ix_put(*names, *ix, *ixcap, k);
  }
  else vis_ix_put(*names, *ix, *ixcap, *n - 1);
}
static int vis_find(const ClassInfo *ci, const char *name) { return vis_ix_find(ci->vis_names, ci->vis_ix, ci->vis_ix_cap, name); }
void comp_method_vis_set(ClassInfo *ci, const char *name, int kind) {
  comp_vis_gen++;
  vis_table_set_ix(&ci->vis_names, &ci->vis_kinds, &ci->nvis, &ci->cvis, &ci->vis_ix, &ci->vis_ix_cap, name, kind);
}

void comp_cmethod_vis_set(ClassInfo *ci, const char *name, int kind) {
  comp_vis_gen++;
  vis_table_set(&ci->cm_vis_names, &ci->cm_vis_kinds, &ci->ncm_vis, &ci->ccm_vis, name, kind);
}

void comp_cmethod_extend_vis_set(ClassInfo *ci, const char *name, int kind) {
  comp_vis_gen++;
  vis_table_set_ix(&ci->xcm_vis_names, &ci->xcm_vis_kinds, &ci->nxcm_vis, &ci->cxcm_vis, &ci->xcm_vis_ix, &ci->xcm_vis_ix_cap, name, kind);
}

/* On each class, the class body's entry comes before an extend copy's. The
   walk stops at the nearest class that defines the method: a parent's entry
   does not reach past a subclass's own `def self.name`. A class whose words
   all repeat what it inherits has no entry of its own, so it is passed over
   (elab_only_inherited_words): a later change of the parent's reaches it. */
int comp_cmethod_vis_declared(Compiler *c, int class_id, const char *name, int *at) {
  if (!name) return SP_VIS_PUBLIC;
  name = cls_side_plain(name);
  int sid = class_id >= 0 && class_id < c->nclasses ? cmc_slot(c, name, 6) : -1;
  if (sid == -2) return SP_VIS_PUBLIC;
  if (sid >= 0) {
    int kdc = -1, kv = cmc_get(comp_caches(c), sid, class_id, &kdc);
    if (kv != -2) {
      if (kdc >= 0 && at) *at = kdc;
      return kv;
    }
  }
  int v = SP_VIS_PUBLIC, dc = -1;
  for (int cid = class_id; cid >= 0; cid = c->classes[cid].parent) {
    ClassInfo *ci = &c->classes[cid];
    if (!elab_only_inherited_words(c, cid, 1, name))
      for (int i = 0; i < ci->ncm_vis; i++)
        if (sp_streq(ci->cm_vis_names[i], name)) { dc = cid; v = ci->cm_vis_kinds[i]; goto done; }
    int x = vis_ix_find(ci->xcm_vis_names, ci->xcm_vis_ix, ci->xcm_vis_ix_cap, name);
    if (x >= 0) { dc = cid; v = ci->xcm_vis_kinds[x]; goto done; }
    if (comp_cmethod_in_class(c, cid, name) >= 0) break;
  }
done:
  if (sid >= 0) cmc_put(comp_caches(c), sid, class_id, v, dc);
  if (dc >= 0 && at) *at = dc;
  return v;
}

int comp_method_vis(ClassInfo *ci, const char *name) {
  if (!name) return SP_VIS_PUBLIC;
  int i = vis_find(ci, name);
  return i >= 0 ? ci->vis_kinds[i] : SP_VIS_PUBLIC;
}

/* See compiler.h. */
int comp_modfn_inst_vis(ClassInfo *mod, const char *name) {
  int i = name ? vis_find(mod, name) : -1;
  return i >= 0 ? mod->vis_kinds[i] : SP_VIS_PRIVATE;
}

int comp_method_vis_in_chain(Compiler *c, int class_id, const char *name) {
  if (g_method_table_check) mtab_read(c, MT_METHOD_VIS_IN_CHAIN, class_id, MTS_INST, name);
  return comp_method_vis_declared(c, class_id, name, NULL);
}
/* The same, reporting the class that declared the visibility in *at. A
   method copied in from an included module carries the module's declaration:
   the copy's scope names the module (origin_module_ci) and the module's own
   table holds the `private`/`protected` its body said. */
static int core_above_classes(Compiler *c, int from, int root, int *out, int cap);
static int vis_declared_in_chain(Compiler *c, int class_id, const char *name, int *at) {
  int root = -1;
  for (int cid = class_id; cid >= 0; cid = c->classes[cid].parent) {
    ClassInfo *ci = &c->classes[cid];
    int i = vis_find(ci, name);
    if (i >= 0 && !elab_only_inherited_words(c, cid, 0, name)) { if (at) *at = cid; return ci->vis_kinds[i]; }
    root = cid;
  }
  /* (and the reopenings of the builtins above the chain's builtin superclass, chain_lookup_core_above) */
  int ks[32], n = core_above_classes(c, class_id, root, ks, 32);
  for (int j = 0; j < n; j++) {
    int i = vis_find(&c->classes[ks[j]], name);
    if (i >= 0) { if (at) *at = ks[j]; return c->classes[ks[j]].vis_kinds[i]; }
  }
  return -1;
}

/* Whether class k comes before class d in class_id's lookup order where d is a reopening above the chain's builtin
   superclass (core_above_classes): k of the chain itself, or a reopening ahead of d there. */
static int core_above_precedes(Compiler *c, int class_id, int k, int d) {
  int root = -1;
  for (int cid = class_id, g = 0; cid >= 0 && g <= c->nclasses; cid = c->classes[cid].parent, g++) {
    if (cid == d) return 0;
    if (cid == k) return 1;
    root = cid;
  }
  int ks[32], n = core_above_classes(c, class_id, root, ks, 32);
  for (int j = 0; j < n; j++) {
    if (ks[j] == d) return 0;
    if (ks[j] == k) return 1;
  }
  return 0;
}

/* The module (its class index + 1) the versions a named entry e chooses among were copied from, 0 where one of them
   is the class's own or they are of several modules. */
static int entry_origin_module(const Compiler *c, int e) {
  const Scope *es = &c->scopes[e];
  const char *en = comp_scope_user_name(es);
  int om = 0;
  for (int s = 1; en && s < c->nscopes; s++) {
    const Scope *q = &c->scopes[s];
    if (s == e || q->class_id != es->class_id || !q->replaced || q->is_cmethod != es->is_cmethod || q->entry != ENTRY_NONE) continue;
    const char *qn = comp_scope_user_name(q);
    if (!qn || !sp_streq(qn, en)) continue;
    if (q->origin_module_ci <= 0 || (om && om != q->origin_module_ci)) return 0;
    om = q->origin_module_ci;
  }
  return om;
}

/* The visibility of the attribute `name` in the first of cid's ancestors by include to have it, the modules those
   modules include among them: a later include comes before an earlier one (an attribute's: a module's method the class
   holds no copy of, an include that added nothing for it, is no answer of the module's); -1 where none has it. The
   module is stored in *at. */
static int included_attr_vis(Compiler *c, int cid, const char *name, int depth, int *at) {
  const ClassInfo *ci = &c->classes[cid];
  for (int m = ci->nincluded_mods - 1; m >= 0; m--) {
    int mci = ci->included_mods[m];
    if (mci < 0 || mci >= c->nclasses) continue;
    ClassInfo *mc_ = &c->classes[mci];
    const char *base = NULL;
    int has = comp_is_reader(mc_, name) || ((base = setter_base(name)) != NULL && comp_is_writer(mc_, base));
    for (int i = 0; has && i < mc_->nvis; i++)
      if (sp_streq(mc_->vis_names[i], name)) { *at = mci; return mc_->vis_kinds[i]; }
    /* (one it declares nothing for is public, unless a module it includes gave it) */
    int v = depth < c->nclasses && !comp_is_own_reader(mc_, name) ? included_attr_vis(c, mci, name, depth + 1, at) : -1;
    if (v >= 0) return v;
    if (has) { *at = mci; return SP_VIS_PUBLIC; }
  }
  return -1;
}

/* An alias is a method of its own: `alias pz z; private :pz` makes only pz
   private, and the alias carries the visibility its target had at the alias
   (register_method_visibility records it), so the alias's own name is looked
   up before the name it resolves to. */
int comp_method_vis_declared(Compiler *c, int class_id, const char *name, int *at) {
  int sid = class_id >= 0 && class_id < c->nclasses ? cmc_slot(c, name, 5) : -1;
  if (sid == -2) return SP_VIS_PUBLIC;
  if (sid >= 0) {
    int kdc = -1, kv = cmc_get(comp_caches(c), sid, class_id, &kdc);
    if (kv != -2) {
      if (kdc >= 0 && at) *at = kdc;
      return kv;
    }
  }
  const char *alias = name;
  int dc = -1;
  int v = vis_declared_in_chain(c, class_id, alias, &dc);
  /* a module's method the class (or one above it, below the class that declared the name) includes comes before the
     declaring class in the ancestors: the visibility is the module's own (`private def m` in A; `include Pub` in B < A) */
  if (v >= 0 && dc >= 0 && dc != class_id) {
    int mdc = -1, mi0 = comp_method_in_chain(c, class_id, alias, &mdc);
    if (mi0 >= 0 && mi0 < c->nscopes && c->scopes[mi0].origin_module_ci > 0 && c->scopes[mi0].class_id != dc &&
        is_descendant(c, c->scopes[mi0].class_id, dc))
      v = -1;
    /* (the same past a builtin superclass: the method a class or reopening ahead of the declaring reopening answers
       with, its own or a module's, which declared nothing there (vis_declared_in_chain asked it first), is public:
       `include Pub` in E < RuntimeError, or in a reopened StandardError, over `private def m` in a reopened
       Exception) */
    else if (mi0 >= 0 && mdc >= 0 && mdc != dc && c->classes[dc].core_slot >= 0 && core_above_precedes(c, class_id, mdc, dc))
      v = -1;
  }
  if (v < 0) {
    name = comp_resolve_alias(c, class_id, name);
    if (name != alias) v = vis_declared_in_chain(c, class_id, name, &dc);
  }
  if (v < 0) {
    int mi = comp_method_in_chain(c, class_id, name, NULL);
    /* an attribute a module declares (`attr_reader :x; private :x` in it) is
       no method scope with an origin module: the visibility is the included
       module's own table's (#8201) */
    if (mi < 0) {
      for (int cid = class_id, g = 0; v < 0 && cid >= 0 && cid < c->nclasses && g <= c->nclasses; cid = c->classes[cid].parent, g++)
        v = included_attr_vis(c, cid, name, 0, &dc);
    }
    int om = mi >= 0 && mi < c->nscopes ? c->scopes[mi].origin_module_ci : 0;
    /* (the entry over a module's versions, a def in a begin and one in its rescue: its copies name the module) */
    if (v < 0 && !om && mi >= 0 && mi < c->nscopes && c->scopes[mi].entry == ENTRY_NAMED) om = entry_origin_module(c, mi);
    if (v < 0 && om > 0) {
      int mci = om - 1;
      if (mci >= 0 && mci < c->nclasses) {
        ClassInfo *mi_ci = &c->classes[mci];
        for (int pass = 0; v < 0 && pass < 2; pass++) {
          const char *nm = pass ? name : alias;
          for (int i = 0; i < mi_ci->nvis; i++)
            if (sp_streq(mi_ci->vis_names[i], nm)) { dc = mci; v = mi_ci->vis_kinds[i]; break; }
        }
        /* (a method that module has from one it includes: what the inner module declares, which the copy there names) */
        int imi = v < 0 && mci != class_id ? comp_method_in_chain(c, mci, name, NULL) : -1;
        if (imi >= 0 && c->scopes[imi].origin_module_ci > 0 && c->scopes[imi].origin_module_ci != om) {
          int idc = -1, iv = comp_method_vis_declared(c, mci, name, &idc);
          if (iv != SP_VIS_PUBLIC) { v = iv; dc = idc; }
        }
      }
    }
  }
  if (v < 0) v = SP_VIS_PUBLIC;
  if (sid >= 0) cmc_put(comp_caches(c), sid, class_id, v, dc);
  if (dc >= 0 && at) *at = dc;
  return v;
}

/* Is `name` a required or optional parameter of method s, whose place among the caller's arguments is its own? One
   after an optional or a rest, a rest itself and a keyword take a place the call decides. */
static int param_is_leading(const NodeTable *nt, const Scope *s, const char *name) {
  int ps = s->def_node >= 0 ? nt_ref(nt, s->def_node, "parameters") : -1;
  if (ps < 0 || !name) return 0;
  static const char *const lists[] = { "requireds", "optionals", NULL };
  for (int l = 0; lists[l]; l++) {
    int n = 0; const int *p = nt_arr(nt, ps, lists[l], &n);
    for (int i = 0; i < n; i++) {
      const char *pn = nt_str(nt, p[i], "name");
      if (pn && sp_streq(pn, name)) return 1;
    }
  }
  return 0;
}

/* Detect an instance_eval/exec trampoline method: a method whose body is a
   single `instance_eval(&block)` / `instance_exec(args, &block)` that forwards
   the method's own `&block` parameter. A call `recv.M(args) { ... }` to such a
   method is compiled exactly like `recv.instance_eval/exec(args) { ... }`.
   Of method mi, the one the call plan answered for the call (-1: none).
   Returns 1 for an instance_eval trampoline, 2 for instance_exec, 0 otherwise. */
int comp_trampoline_kind(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  if (mi < 0) return 0;
  Scope *s = &c->scopes[mi];
  if (!s->blk_param || !s->blk_param[0]) return 0;  /* needs a named &block */
  if (s->body < 0) return 0;
  int bn = 0; const int *bb = nt_arr(nt, s->body, "body", &bn);
  if (bn != 1 || !bb) return 0;
  int call = bb[0];
  NodeKind ck = nt_kind(nt, call);
  if (ck != NK_CallNode) return 0;
  if (nt_ref(nt, call, "receiver") >= 0) return 0;  /* must be receiverless */
  const char *cn = nt_str(nt, call, "name");
  if (!cn) return 0;
  int kind = sp_streq(cn, "instance_eval") ? 1 : sp_streq(cn, "instance_exec") ? 2 : 0;
  if (!kind) return 0;
  /* The block arg must forward the method's own &block parameter. */
  int barg = nt_ref(nt, call, "block");
  if (barg < 0) return 0;
  int bexpr = nt_ref(nt, barg, "expression");
  if (bexpr < 0) return 0;
  const char *bvn = nt_str(nt, bexpr, "name");
  if (!bvn || !sp_streq(bvn, s->blk_param)) return 0;
  /* (each argument a parameter's read, or one that reads none: a call compiled as the instance_exec binds a
     parameter's read to the caller's argument, which a read inside an expression (`(nil; x)`, `x + 1`) is not) */
  int tac = 0; const int *tav = nt_call_args(nt, call, &tac);
  for (int i = 0; i < tac; i++) {
    int a = nt_kind(nt, tav[i]) == NK_SplatNode ? nt_ref(nt, tav[i], "expression") : tav[i];
    if (a >= 0 && nt_kind(nt, a) != NK_LocalVariableReadNode && nt_subtree_has_kind(nt, a, NK_LocalVariableReadNode)) return 0;
    if (a == tav[i] && nt_kind(nt, a) == NK_LocalVariableReadNode && !param_is_leading(nt, s, nt_str(nt, a, "name"))) return 0;
  }
  return kind;
}

/* Use the call index for the writer. A nonconstant assignment anywhere
   invalidates the whole set, even after many constant assignments. */
int comp_sg_reader_candidates(Compiler *c, int call_id, int **out) {
  *out = NULL;
  const NodeTable *nt = c->nt;
  int recv = comp_sg_reader_call_recv(nt, call_id);
  if (recv < 0) return 0;
  const char *nm = nt_str(nt, call_id, "name");
  if (!nm || name_is_plain_setter(nm)) return 0;
  int ci = const_node_class_index(c, recv);
  if (ci < 0 || !comp_is_sg_reader(&c->classes[ci], nm)) return 0;

  char *setter = setter_name_of(nm);
  int first = an_calls_named_first(c, setter);
  free(setter);
  int *classes = NULL, n = 0, cap = 0;
  unsigned char *seen = NULL;
  for (int id = first; id >= 0; id = an_calls_named_next(id)) {
    int owner = nt_ref(nt, id, "receiver");
    if (owner < 0 || !nt_is_const_ref_kind(nt_kind(nt, owner)) || const_node_class_index(c, owner) != ci) continue;
    int argc;
    const int *argv = nt_call_args(nt, id, &argc);
    int cls = argc == 1 && nt_is_const_ref_kind(nt_kind(nt, argv[0])) ? const_node_class_index(c, argv[0]) : -1;
    if (cls < 0) { free(classes); free(seen); return 0; }
    if (!seen) seen = sp_xcalloc((size_t)c->nclasses, 1);
    if (seen[cls]) continue;
    seen[cls] = 1;
    SP_VEC_ENSURE(classes, cap, n + 1, 4);
    classes[n++] = cls;
  }
  free(seen);
  *out = classes;
  return n;
}

/* A constant name that resolves to something at compile time: a value
   constant, a registered class/module, or a well-known builtin the
   DefinedNode emit answers "constant" for (keep the list in sync with the
   ConstantReadNode arm in codegen_expr.c). */
/* Is `cn` defined at the TOP LEVEL (a `::cn` anchor's requirement)? The
   class/constant tables are flat by short name -- a module nested inside
   another module registers under its own name -- so `defined?(::Rails)`
   inside `module Underscore::Rails` must not resolve through the nested
   entry. Walks the AST: a Class/Module/ConstantWrite of that name counts
   only when not enclosed by another class/module body. Builtins count. */
/* (the name of path CP where it names a constant of Object, `::X` or `Object::X`; NULL for another's) */
static const char *const_top_level_path_name(const NodeTable *nt, int cp) {
  int par = nt_ref(nt, cp, "parent");
  if (par >= 0 && !(nt_kind(nt, par) == NK_ConstantReadNode && sp_streq(nt_str(nt, par, "name"), "Object"))) return NULL;
  return nt_str(nt, cp, "name");
}
/* The constant an assignment at NODE makes in Object: any form of a bare
   name outside every class and module (`X = 1`, `X ||= 1`, the X of `X, Y =
   1, 2`), and `Object::X` or `::X` anywhere; NULL for none. */
static const char *const_top_level_written(const NodeTable *nt, int node, NodeKind k, int nested) {
  switch (k) {
  case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
  case NK_ConstantOperatorWriteNode: case NK_ConstantTargetNode:
    return nested ? NULL : nt_str(nt, node, "name");
  case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
  case NK_ConstantPathOperatorWriteNode: {
    int t = nt_ref(nt, node, "target");
    return t >= 0 ? const_top_level_path_name(nt, t) : NULL;
  }
  case NK_ConstantPathTargetNode:
    return const_top_level_path_name(nt, node);
  default:
    return NULL;
  }
}
/* Does the program assign a constant through a path? The bodies of classes
   and modules are walked only then. */
static int const_path_written_any(const NodeTable *nt) {
  static const NodeKind pk[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode, NK_ConstantPathAndWriteNode,
                                 NK_ConstantPathOperatorWriteNode, NK_ConstantPathTargetNode };
  for (size_t i = 0; i < sizeof pk / sizeof pk[0]; i++)
    NT_FOREACH_KIND(nt, pk[i], id) return 1;
  return 0;
}
static void const_top_level_walk(const NodeTable *nt, int node, int nested, int paths, ANameHash *out) {
  if (node < 0 || nt_kind(nt, node) == NK_NONE) return;
  NodeKind ty_k = nt_kind(nt, node);
  int is_mod = nt_is_class_or_mod_kind(ty_k);
  const char *nm = NULL;
  if (is_mod) {
    int cp = nt_ref(nt, node, "constant_path");
    /* a qualified definition (`module A::B`) defines B under A, so only
       an unqualified path can define the TOP-LEVEL name */
    if (!nested && cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode) nm = nt_key_name(nt, cp);
  }
  else nm = const_top_level_written(nt, node, ty_k, nested);
  if (nm && !anh_has(out, nm)) anh_add(out, nm);
  if (is_mod) {
    if (!paths) return;   /* (what is under it is not at the top level, but for a path's) */
    nested = 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    const_top_level_walk(nt, ch, nested, paths, out);
}
/* The names the walk finds, for the tree as it is: the C generation asks
   again for the same names, and a walk of every file per question was near
   half of a Rails app's C generation */
static struct { const NodeTable *nt; unsigned ver; unsigned long edits; int count, settled; ANameHash names; } g_top_names;
static const ANameHash *const_top_level_names(const NodeTable *nt) {
  if (g_top_names.settled && g_top_names.nt == nt)
    return &g_top_names.names;
  unsigned ver = nt->version;
  unsigned long edits = nt->edits - nt->int_edits;
  /* (edits too: the walk follows the links, which a ref or array edit moves
     without a version bump) */
  if (g_top_names.nt != nt || g_top_names.ver != ver || g_top_names.edits != edits ||
      g_top_names.count != nt->count) {
    anh_free(&g_top_names.names); memset(&g_top_names.names, 0, sizeof g_top_names.names);
    int paths = const_path_written_any(nt);
    for (int r = 0; r < nt_nroots(nt); r++)   /* each file's tree */
      const_top_level_walk(nt, nt_root(nt, r), 0, paths, &g_top_names.names);
    g_top_names.nt = nt; g_top_names.ver = ver; g_top_names.edits = edits; g_top_names.count = nt->count;
  }
  return &g_top_names.names;
}
void comp_freeze_top_level_names(Compiler *c) {
  (void)const_top_level_names(c->nt);
  g_top_names.settled = 1;
}
void comp_thaw_top_level_names(void) { g_top_names.settled = 0; }
static const char *const wellknown[] = {
    "Object", "BasicObject", "Kernel", "Module", "Class", "Array", "Hash",
    "String", "Integer", "Float", "Symbol", "Regexp", "Range", "NilClass",
    "TrueClass", "FalseClass", "Numeric", "Comparable", "Enumerable",
    "IO", "File", "Dir", "Math", "GC", "Process", "ENV", "ARGV",
    "STDOUT", "STDERR", "STDIN", "RUBY_VERSION", "RUBY_ENGINE", "RUBY_ENGINE_VERSION",
    "RUBY_PLATFORM", "RUBY_RELEASE_DATE", "RUBY_REVISION", "RUBY_COPYRIGHT", "RUBY_DESCRIPTION",
    "RUBY_PATCHLEVEL", NULL };
int comp_is_wellknown_const(const char *cn) {
  for (int bi = 0; wellknown[bi]; bi++) if (sp_streq(cn, wellknown[bi])) return 1;
  return 0;
}
/* the i-th of those names, NULL past the last */
const char *comp_wellknown_const_at(int i) {
  return i >= 0 && i < (int)(sizeof wellknown / sizeof wellknown[0]) ? wellknown[i] : NULL;
}
int const_name_resolves_top_level(Compiler *c, const char *cn) {
  if (!cn) return 0;
  if (comp_is_wellknown_const(cn)) return 1;
  return anh_has(const_top_level_names(c->nt), cn);
}
/* A constant (path) segment that resolves: by its constant slot or well-known
   name, as a class node, as a builtin class/module/constant (Encoding::UTF_8),
   or as a program class the path names (A::B, renamed apart from an X::B) */
int const_seg_resolves(Compiler *c, int seg) {
  const char *cn = const_key_at(c, seg);
  /* (a constant of the name, but not in the builtin the path names, is none of its: File::X with a top-level X) */
  if (cn && ((comp_const(c, cn) && !const_path_in_closed_builtin(c, seg)) || comp_is_wellknown_const(cn))) return 1;
  return const_node_class_index(c, seg) >= 0 || const_seg_builtin(c, seg) ||
         const_path_class(c, seg) >= 0;
}

/* Statically-false `defined?(Const)` guard: the predicate is a DefinedNode
   (or a `defined?(Const) && ...` AndNode, whose left arm short-circuits the
   whole conjunction to nil) over a constant / constant path that resolves to
   nothing at compile time. A constant path (A::B::C) needs every segment to
   resolve for the path to possibly exist; one unresolved segment makes the
   whole path -- and the guard -- statically false (`RubyVM::YJIT` folds on
   RubyVM, and `MissingParent::String` folds on MissingParent despite its
   builtin tail). Such an if-branch is compile-time dead -- doom's
   `if defined?(RubyVM::YJIT) && RubyVM::YJIT.enabled?` MRI hack -- so call
   reachability must not walk it and codegen must not emit it. Deliberately
   narrow: only constants/constant paths, no dynamic defined? forms. */
int comp_defined_guard_false(Compiler *c, int pred) {
  const NodeTable *nt = c->nt;
  if (pred < 0) return 0;
  NodeKind pk = nt_kind(nt, pred);
  if (pk == NK_NONE) return 0;
  /* `defined?(X) && rest`: falseness of the left arm decides the whole
     predicate (recurses to cover chained `&&`s, which nest leftward). */
  if (pk == NK_AndNode)
    return comp_defined_guard_false(c, nt_ref(nt, pred, "left"));
  if (pk != NK_DefinedNode) return 0;
  int v = nt_ref(nt, pred, "value");
  return comp_const_undefined(c, v);
}

/* See compiler.h. */
int comp_const_undefined(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  NodeKind vk = nt_kind(nt, v);
  if (vk == NK_ConstantReadNode)
    return !const_seg_resolves(c, v);
  if (vk == NK_ConstantPathNode) {
    /* (a path off a value, `base::VERSION`: only the run time knows the class, and a leaf the program defines in
       several classes does not resolve by its name alone, which the walk below would take as missing) */
    int root = v;
    while (nt_kind(nt, root) == NK_ConstantPathNode && nt_ref(nt, root, "parent") >= 0) root = nt_ref(nt, root, "parent");
    if (!nt_is_const_ref_kind(nt_kind(nt, root))) {
      /* (a leaf no class of the program holds is missing on any value: `m::Nope` raises) */
      const char *leaf = nt_str(nt, v, "name");
      if (!leaf) return 0;
      int *cands = NULL, nc = comp_const_tail_cands(c, leaf, &cands);
      free(cands);
      if (nc > 0 || comp_const(c, leaf) || comp_is_wellknown_const(leaf) || is_builtin_class_name(leaf) ||
          is_builtin_module_name(leaf) || is_builtin_exception_name(leaf)) return 0;
      for (int k = 0; k < c->nclasses; k++) {
        const char *cn = c->classes[k].name;
        size_t ln = strlen(leaf), n = cn ? strlen(cn) : 0;
        if (cn && n >= ln && sp_streq(cn + n - ln, leaf) && (n == ln || cn[n - ln - 1] == '_')) return 0;
      }
      return 1;
    }
    /* a leaf no member of the program class its parent names is missing,
       though a constant of that name lives elsewhere (JSON::Coder) */
    if (const_path_misses_member(c, v)) return 1;
    /* Walk tail-to-root; any unresolved segment kills the whole path. */
    for (int seg = v; ; ) {
      if (!const_seg_resolves(c, seg)) return 1;
      int par = nt_ref(nt, seg, "parent");
      if (par < 0) return !const_name_resolves_top_level(c, nt_str(nt, seg, "name")) && !const_seg_builtin(c, seg);
      NodeKind pty_k = nt_kind(nt, par);
      if (pty_k == NK_ConstantPathNode) { seg = par; continue; }
      if (pty_k == NK_ConstantReadNode)
        return !const_seg_resolves(c, par);
      return 0;                                  /* dynamic parent: no fold */
    }
  }
  return 0;
}

/* The operand of defined? node pred, -1 for no defined? */
static int defined_operand(const NodeTable *nt, int pred) {
  return pred >= 0 && nt_kind(nt, pred) == NK_DefinedNode ? nt_ref(nt, pred, "value") : -1;
}

/* See compiler.h. */
int socket_table_path(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  int par = nt_kind(nt, v) == NK_ConstantPathNode ? nt_ref(nt, v, "parent") : -1;
  if (par < 0 || nt_kind(nt, par) != NK_ConstantReadNode || !nt_name_is(nt, par, SYM_SOCKET) ||
      !sp_feature_required("socket"))
    return 0;
  /* (a constant the program defines in Socket is its own, as
     process_platform_path reads one) */
  return !(comp_const(c, const_key_at(c, v)) && const_path_reaches_leaf_const(c, v));
}

/* See compiler.h. */
int io_const_mixed_bit(const char *nm) {
  return !nm ? 0 : sp_streq(nm, "SEEK_DATA") ? 1 : sp_streq(nm, "SEEK_HOLE") ? 2 : sp_streq(nm, "Separator") ? 4 : 0;
}
int io_const_mixed(const Compiler *c, const char *own, const char *nm) {
  return ((c->an.io_consts_mixed >> (sp_streq(own, "File") ? IO_MIXED_FILE : 0)) & io_const_mixed_bit(nm)) != 0;
}
int process_platform_path(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  int par = nt_ref(nt, v, "parent");
  NodeKind pk = nt_kind(nt, par);
  const char *nm = nt_str(nt, v, "name");
  if (!(pk == NK_ConstantReadNode || (pk == NK_ConstantPathNode && nt_ref(nt, par, "parent") < 0)) ||
      !nt_str(nt, par, "name") || !nm)
    return SP_PPATH_NONE;
  int io = sp_streq(nt_str(nt, par, "name"), "IO") || sp_streq(nt_str(nt, par, "name"), "File");
  if (!io && !sp_streq(nt_str(nt, par, "name"), "Process")) return SP_PPATH_NONE;
  int k = io ? (sp_streq(nm, "SEEK_DATA") || sp_streq(nm, "SEEK_HOLE") ? SP_PPATH_SEEK : SP_PPATH_NONE) :
          process_clock_const(nm) ? SP_PPATH_CLOCK : process_rlimit_const(nm) ? SP_PPATH_RLIMIT :
          sp_streq(nm, "RLIM_SAVED_MAX") ? SP_PPATH_RLIM_SAVED_MAX : sp_streq(nm, "RLIM_SAVED_CUR") ? SP_PPATH_RLIM_SAVED_CUR :
          SP_PPATH_NONE;
  if (k == SP_PPATH_NONE || (io && io_const_mixed(c, nt_str(nt, par, "name"), nm)) || (comp_const(c, const_key_at(c, v)) && const_path_reaches_leaf_const(c, v))) return SP_PPATH_NONE;
  return k;
}

/* The dual: a defined? guard that is statically TRUE -- a read of the
   constant / constant path raises nothing (an_const_read_may_raise): every
   segment resolves at compile time, and the path names no private constant
   and no top-level one through a class. Lets value-position
   `defined?(K) ? K : fallback` drop its dead fallback arm (which may not
   type-unify with the live one). Deliberately narrow like
   comp_defined_guard_false: plain constants / constant paths only, no `&&`
   chains (a truthy left arm doesn't decide the conjunction). A segment a
   read can precede the assignment of is not defined yet, so no guard on one
   is static. */
int comp_defined_guard_true(Compiler *c, int pred) {
  int v = defined_operand(c->nt, pred);
  return v >= 0 && !an_const_read_may_raise(c, v);
}

/* The constants a statically resolved defined? path holds a presence flag
   for, whose flags say whether it is defined now (the count, their keys in
   early); -1 when the path is not one that resolves at compile time. */
int comp_defined_early(Compiler *c, int pred, const char **early, int cap) {
  return an_const_path_keys(c, defined_operand(c->nt, pred), early, cap, NULL);
}
int comp_defined_reads(Compiler *c, int pred, int *reads, int cap) {
  return an_const_path_keys(c, defined_operand(c->nt, pred), NULL, cap, reads);
}

/* A literal ArrayNode that is built as an sp_IntArray: one element at least,
   each an integer literal that fits an sp_int. The folds over a nested
   literal read every row through that pointer type without a test, so a row
   built as anything else is not one: an empty `[]` (a poly array, having no
   element to take a kind from) or a row holding a literal past int64 (a
   Bignum, boxed). Each read as an sp_IntArray answered a length of 8 and
   the poly array's storage as its elements. */
static int is_int_array_literal(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  if (k != NK_ArrayNode) return 0;
  /* (one a store widened is built as the general Array) */
  if (c->arr_want && node < c->node_cap && c->arr_want[node] == TY_POLY_ARRAY) return 0;
  int en = 0; const int *els = nt_arr(nt, node, "elements", &en);
  if (en == 0) return 0;
  for (int i = 0; i < en; i++) {
    NodeKind ek = nt_kind(nt, els[i]);
    if (ek != NK_IntegerNode || nt_str(nt, els[i], "bigval")) return 0;
  }
  return 1;
}

/* A literal nested array `[[..ints..], ...]` -- every element is itself an
   int-array literal. Used to type the inner arrays of a poly-array for fold
   operations (e.g. inject(&:&) set intersection over arrays of int arrays). */
int comp_is_nested_int_array_literal(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  if (k != NK_ArrayNode) return 0;
  int en = 0; const int *els = nt_arr(nt, node, "elements", &en);
  if (en == 0) return 0;
  for (int i = 0; i < en; i++)
    if (!is_int_array_literal(c, els[i])) return 0;
  return 1;
}

int name_list_has(char **list, int n, const char *name) {
  if (!name) return 0;
  for (int i = 0; i < n; i++) if (sp_streq(list[i], name)) return 1;
  return 0;
}
static void name_append(char ***list, int *n, int *cap, const char *name);
static void name_add(char ***list, int *n, int *cap, const char *name) {
  if (name_list_has(*list, *n, name)) return;
  name_append(list, n, cap, name);
}
/* name_add over a list with an index: the index answers whether it is there */
static void name_add_ix(char ***list, int *n, int *cap, NameIdx *x, const char *name) {
  if (name_idx_find(x, *list, *n, name) >= 0) return;
  name_append(list, n, cap, name);
}
static void name_append(char ***list, int *n, int *cap, const char *name) {
  if (*n >= *cap) {
    *cap = *cap ? *cap * 2 : 4;
    *list = sp_xrealloc(*list, sizeof(char *) * (size_t)*cap);
  }
  (*list)[(*n)++] = sp_xstrdup(name);
}
void comp_def_asked_add(Compiler *c, const char *name) {
  if (name) name_add(&c->def_asked, &c->ndef_asked, &c->cdef_asked, name);
}
void comp_add_reader(ClassInfo *ci, const char *name) {
  comp_table_gen++;
  name_add_ix(&ci->readers, &ci->nreaders, &ci->creaders, &ci->readers_ix, name);
  comp_touch_global_r(6);    /* a new reader is a change of the table (accessor_chain) */
}
void comp_add_writer(ClassInfo *ci, const char *name) {
  comp_table_gen++;
  name_add_ix(&ci->writers, &ci->nwriters, &ci->cwriters, &ci->writers_ix, name);
  comp_touch_global_r(6);    /* a new writer is a change of the table (accessor_chain) */
}
int comp_is_reader(ClassInfo *ci, const char *name) { return name_idx_find(&ci->readers_ix, ci->readers, ci->nreaders, name) >= 0; }
void comp_add_own_reader(ClassInfo *ci, const char *name) {
  comp_add_reader(ci, name);
  name_add_ix(&ci->own_readers, &ci->nown_readers, &ci->cown_readers, &ci->own_readers_ix, name);
}
int comp_is_own_reader(ClassInfo *ci, const char *name) { return name_idx_find(&ci->own_readers_ix, ci->own_readers, ci->nown_readers, name) >= 0; }
int comp_is_writer(ClassInfo *ci, const char *name) { return name_idx_find(&ci->writers_ix, ci->writers, ci->nwriters, name) >= 0; }
/* Does any class declare a reader or a writer named `name`? From a list of
   every class's reader and writer names, built again when a table grows
   (comp_table_gen; they never shrink) or the class count changes: the boxed
   arity plan asked every class at every boxed dispatch (#10546). */
int comp_any_class_accessor(Compiler *c, const char *name) {
  CompCaches *cc = comp_caches(c);
  if (cc->any_acc.ncls != c->nclasses || cc->any_acc.gen != comp_table_gen) {
    cc->any_acc.n = 0;
    free(cc->any_acc.ix.slot); memset(&cc->any_acc.ix, 0, sizeof cc->any_acc.ix);
    for (int k = 0; k < c->nclasses; k++) {
      ClassInfo *ci = &c->classes[k];
      for (int pass = 0; pass < 2; pass++) {
        int cnt = pass ? ci->nwriters : ci->nreaders;
        char **v = pass ? ci->writers : ci->readers;
        for (int j = 0; j < cnt; j++) {
          if (!v[j]) continue;
          SP_VEC_ENSURE(cc->any_acc.list, cc->any_acc.cap, cc->any_acc.n + 1, 64);
          cc->any_acc.list[cc->any_acc.n++] = v[j];
        }
      }
    }
    cc->any_acc.ncls = c->nclasses; cc->any_acc.gen = comp_table_gen;
  }
  return name_idx_find(&cc->any_acc.ix, cc->any_acc.list, cc->any_acc.n, name) >= 0;
}

/* A plain setter name: `x=`, but not the operators that also end in `=`
   (`==`, `!=`, `<=`, `>=`, `===`) and not `[]=`, whose value form is its own. */
int name_is_plain_setter(const char *name) {
  size_t ln = name ? strlen(name) : 0;
  if (ln < 2 || name[ln - 1] != '=') return 0;
  char p = name[ln - 2];
  return p != '=' && p != '!' && p != '<' && p != '>' && p != ']';
}
/* A copy of name, and of "attr=" (the setter name an attribute's writer is
   called by), each made as long as the name needs; the caller frees it. */
char *name_dup(const char *name) {
  size_t n = strlen(name);
  char *s = sp_xmalloc(n + 1);
  memcpy(s, name, n + 1);
  return s;
}
char *setter_name_of(const char *attr) {
  size_t n = strlen(attr);
  char *s = sp_xmalloc(n + 2);
  memcpy(s, attr, n);
  s[n] = '=';
  s[n + 1] = '\0';
  return s;
}
/* Is CallNode `id` a setter written as an assignment (`obj.x = v`), whose
   value is the argument whatever the writer returns? Prism flags it
   (nt_attr_write), and a desugar that writes one sets the flag. A call the
   send desugar retargeted (`obj.send(:x=, v)`) is a plain method call, not
   flagged: its value is what the method returns (#4921). `[]=` has its own
   value form, so it is no plain setter. */
int call_is_setter_assign(const NodeTable *nt, int id) {
  return id >= 0 && nt_attr_write(nt, id) && name_is_plain_setter(nt_str(nt, id, "name"));
}
/* The view a `parameters(lambda: v)` call asks for when v is the literal
   true (1), false (0) or nil (-1, the receiver's own): -2 for any other
   argument list. */
int proc_parameters_lambda_mode(const NodeTable *nt, int argc, const int *argv) {
  if (argc != 1 || nt_kind(nt, argv[0]) != NK_KeywordHashNode)
    return -2;
  int en = 0; const int *elems = nt_arr(nt, argv[0], "elements", &en);
  if (en != 1) return -2;
  int key = nt_ref(nt, elems[0], "key");
  const char *kn = key >= 0 ? nt_str(nt, key, "unescaped") : NULL;
  if (!kn && key >= 0) kn = nt_str(nt, key, "value");
  int val = nt_ref(nt, elems[0], "value");
  const char *vty = val >= 0 ? nt_type(nt, val) : NULL;
  NodeKind vk = nt_kind(nt, val);
  if (!kn || !sp_streq(kn, "lambda") || !vty) return -2;
  if (vk == NK_TrueNode) return 1;
  if (vk == NK_FalseNode) return 0;
  if (vk == NK_NilNode) return -1;
  /* any other literal is truthy, and reading it runs nothing */
  if (vk == NK_IntegerNode || vk == NK_FloatNode || vk == NK_StringNode || vk == NK_SymbolNode) return 1;
  return -2;
}

/* Use the caller's scratch space for common names without limiting the
   spelling that capture, table lookup and field access can resolve. */
char *setter_base_of(const char *name, char *scratch, size_t cap) {
  if (!name_is_plain_setter(name)) return NULL;
  size_t len = strlen(name);
  char *base = len <= cap ? scratch : sp_xmalloc(len);
  memcpy(base, name, len - 1);
  base[len - 1] = '\0';
  return base;
}
/* A copy of the len bytes at s, kept for the compiler's run: one copy of each
   spelling, of any length (no name is cut to a buffer of the caller's) */
const char *name_keep(const char *s, size_t len) {
  static struct { char **v; size_t cap, n; } t;
  uint64_t h = 1469598103934665603ULL;
  for (size_t i = 0; i < len; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211ULL;
  if (2 * (t.n + 1) > t.cap) {
    size_t nc = t.cap ? 2 * t.cap : 1024;
    char **nv = sp_xcalloc(nc, sizeof *nv);
    for (size_t i = 0; i < t.cap; i++) {
      if (!t.v[i]) continue;
      uint64_t g = 1469598103934665603ULL;
      for (const char *p = t.v[i]; *p; p++) g = (g ^ (unsigned char)*p) * 1099511628211ULL;
      size_t j = (size_t)g & (nc - 1);
      while (nv[j]) j = (j + 1) & (nc - 1);
      nv[j] = t.v[i];
    }
    free(t.v);
    t.v = nv;
    t.cap = nc;
  }
  size_t j = (size_t)h & (t.cap - 1);
  for (; t.v[j]; j = (j + 1) & (t.cap - 1))
    if (!strncmp(t.v[j], s, len) && t.v[j][len] == '\0') return t.v[j];
  char *k = sp_xmalloc(len + 1);
  memcpy(k, s, len);
  k[len] = '\0';
  t.v[j] = k;
  t.n++;
  return k;
}
/* The attribute a setter name writes, "x=" -> "x", kept (name_keep); NULL
   when the name is not a plain setter */
const char *setter_base(const char *name) {
  return name && name_is_plain_setter(name) ? name_keep(name, strlen(name) - 1) : NULL;
}
/* The instance variable of attribute name, "x" -> "@x", kept (name_keep) */
const char *ivar_name_of(const char *name) {
  size_t n = strlen(name);
  char sb[256], *b = n + 2 <= sizeof sb ? sb : sp_xmalloc(n + 2);
  b[0] = '@';
  memcpy(b + 1, name, n + 1);
  const char *k = name_keep(b, n + 1);
  if (b != sb) free(b);
  return k;
}
void comp_add_undef(ClassInfo *ci, const char *name) {
  comp_vis_gen++;
  name_add(&ci->undefs, &ci->nundefs, &ci->cundefs, name);
}
void comp_add_remove(Compiler *c, ClassInfo *ci, const char *name) {
  comp_vis_gen++;
  c->has_removes = 1;
  name_add(&ci->removes, &ci->nremoves, &ci->cremoves, name);
  comp_class_shape_changed();   /* (every chain answer of the name may move past the class) */
}
void comp_add_module_undef(ClassInfo *ci, const char *name) {
  comp_add_undef(ci, name);
  name_add(&ci->mod_undefs, &ci->nmod_undefs, &ci->cmod_undefs, name);
  comp_method_vis_set(ci, name, SP_VIS_PUBLIC);   /* (no private method of the name is left to refuse a call) */
}
/* Does an included module's undef of name stand between cls and the scope mi a lookup found? The record passes a
   mixin's undef by, as the module's copy holds none */
int comp_module_undef_hides(Compiler *c, int cls, const char *name, int mi) {
  for (int k = cls, n = 0; k >= 0 && k < c->nclasses && n <= c->nclasses; k = c->classes[k].parent, n++) {
    if (name_list_has(c->classes[k].mod_undefs, c->classes[k].nmod_undefs, name)) return 1;
    if (k == c->scopes[mi].class_id) break;
  }
  return 0;
}
int comp_is_undeffed_in_chain(Compiler *c, int class_id, const char *name) {
  if (g_method_table_check) mtab_read(c, MT_IS_UNDEFFED_IN_CHAIN, class_id, MTS_INST, name);
  int j = class_id >= 0 && class_id < c->nclasses ? cmc_slot_idx(c, name) : -1;
  if (j == -2 || (j >= 0 && !(comp_caches(c)->cmc.slots[j].def_mask & (1u << 7)))) return 0;
  for (int cid = class_id; cid >= 0; cid = c->classes[cid].parent) {
    if (name_list_has(c->classes[cid].undefs, c->classes[cid].nundefs, name)) return 1;
    if (comp_method_in_class(c, cid, name) >= 0) return 0;
  }
  return 0;
}
void comp_add_sg_reader(ClassInfo *ci, const char *name) {
  comp_table_gen++;
  name_add(&ci->sg_readers, &ci->nsg_readers, &ci->csg_readers, name);
}
void comp_add_sg_writer(ClassInfo *ci, const char *name) {
  comp_table_gen++;
  name_add(&ci->sg_writers, &ci->nsg_writers, &ci->csg_writers, name);
}
void comp_add_sg_decl(ClassInfo *ci, const char *base, int writer, int node) {
  char *setter = writer ? setter_name_of(base) : NULL;
  const char *nm = writer ? setter : base;
  int n0 = ci->nsg_decl, cap0 = ci->csg_decl;
  name_add(&ci->sg_decl, &ci->nsg_decl, &ci->csg_decl, nm);
  if (ci->csg_decl != cap0 || !ci->sg_decl_node) {
    ci->sg_decl_node = sp_xrealloc(ci->sg_decl_node,
                                   sizeof(int) * (size_t)(ci->csg_decl > 0 ? ci->csg_decl : 1));
  }
  if (ci->nsg_decl > n0) ci->sg_decl_node[n0] = node;
  /* declared again: the latest declaration is the one in force */
  else for (int i = 0; i < ci->nsg_decl; i++)
    if (sp_streq(ci->sg_decl[i], nm) && node > ci->sg_decl_node[i]) ci->sg_decl_node[i] = node;
  free(setter);
}
void comp_add_sg_civ(ClassInfo *ci, const char *name) {
  if (name) name_add(&ci->sg_civ, &ci->nsg_civ, &ci->csg_civ, name);
}
int comp_is_sg_civ(ClassInfo *ci, const char *name) { return name_list_has(ci->sg_civ, ci->nsg_civ, name); }
void comp_add_sg_inh(ClassInfo *ci, const char *name) {
  if (name_list_has(ci->sg_inh, ci->nsg_inh, name)) return;
  SP_VEC_ENSURE(ci->sg_inh, ci->csg_inh, ci->nsg_inh + 1, 4);
  ci->sg_inh[ci->nsg_inh++] = sp_xstrdup(name);
}
int comp_is_sg_reader(ClassInfo *ci, const char *name) { return name_list_has(ci->sg_readers, ci->nsg_readers, name); }
/* See compiler.h. */
int comp_sg_counts_at_run(const NodeTable *nt, const char *name, int argc, const int *argv) {
  int splat = 0;
  if (!name || !argv) return 0;
  if (name_is_plain_setter(name)) return argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode && nt_ref(nt, argv[0], "expression") >= 0;
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(nt, argv[i]);
    if (k == NK_ForwardingArgumentsNode || (k == NK_SplatNode && nt_ref(nt, argv[i], "expression") < 0)) return 0;
    splat |= k == NK_SplatNode;
  }
  return splat;
}
int comp_is_sg_writer(ClassInfo *ci, const char *name) { return name_list_has(ci->sg_writers, ci->nsg_writers, name); }

void comp_add_alias_from(ClassInfo *ci, const char *new_name, const char *old_name, int alias_node) {
  comp_table_gen++;
  if (!new_name || !old_name) return;
  /* A name aliased again is the later alias, so both entries stay, in
     program order, and lookups read the last; only the same statement
     registered twice (or the same unplaced pair) is a repeat. */
  for (int i = 0; i < ci->naliases; i++)
    if (sp_streq(ci->alias_new[i], new_name) &&
        (alias_node >= 0 ? ci->alias_node[i] == alias_node
                         : (ci->alias_node[i] < 0 && sp_streq(ci->alias_old[i], old_name)))) return;
  if (ci->naliases >= ci->caliases) {
    ci->caliases = ci->caliases ? ci->caliases * 2 : 4;
    ci->alias_new = sp_xrealloc(ci->alias_new, sizeof(char *) * (size_t)ci->caliases);
    ci->alias_old = sp_xrealloc(ci->alias_old, sizeof(char *) * (size_t)ci->caliases);
    ci->alias_cls = sp_xrealloc(ci->alias_cls, sizeof(int) * (size_t)ci->caliases);
    ci->alias_node = sp_xrealloc(ci->alias_node, sizeof(int) * (size_t)ci->caliases);
    ci->alias_builtin = sp_xrealloc(ci->alias_builtin, sizeof(int) * (size_t)ci->caliases);
    ci->alias_sg = sp_xrealloc(ci->alias_sg, sizeof(int) * (size_t)ci->caliases);
  }
  ci->alias_new[ci->naliases] = sp_xstrdup(new_name);
  ci->alias_old[ci->naliases] = sp_xstrdup(old_name);
  ci->alias_cls[ci->naliases] = -1;
  ci->alias_node[ci->naliases] = alias_node;
  ci->alias_builtin[ci->naliases] = 0;
  ci->alias_sg[ci->naliases] = 0;
  ci->naliases++;
  comp_class_shape_changed();
}

void comp_add_alias(ClassInfo *ci, const char *new_name, const char *old_name) {
  comp_add_alias_from(ci, new_name, old_name, -1);
}

/* An instance method's lookup reads the instance aliases only: a singleton
   alias (`class << self; alias_method :stamp, :now`) names a class method,
   and an instance call of the same name must not take it. */
const char *comp_resolve_alias_ex(Compiler *c, int class_id, const char *name, int *start_cls, int *builtin) {
  return resolve_alias_side(c, class_id, name, start_cls, builtin, 2);
}
/* The class-method side of a class reads its singleton aliases
   (`class << self; alias a b`) and those of the modules it extends: an
   instance one names no class method (`alias name cop_name` made a class
   method's Module#name call the class method cop_name), and a module's side
   reads the instance ones too. */
const char *comp_resolve_cm_alias_at(Compiler *c, int class_id, const char *name, int *start_cls) {
  return resolve_alias_side(c, class_id, name, start_cls, NULL, 1);
}
/* Does class `k` have the `class << self` writer that setter `name` (`x=`,
   or an alias of one) reaches? Its attribute name (`x`) goes to `base`. */
int comp_sg_writer_reached(Compiler *c, int k, const char *name, const char **base) {
  const char *rn = comp_resolve_cm_alias_at(c, k, name, NULL), *b = setter_base(rn ? rn : name);
  if (base) *base = b;
  return b && comp_is_sg_writer(&c->classes[k], b);
}
/* ... and, for the builtin an alias captured (2: a builtin singleton method),
   the name of it, as comp_resolve_alias_ex answers for the instance side */
const char *comp_resolve_cm_alias_ex(Compiler *c, int class_id, const char *name, int *builtin) {
  return resolve_alias_side(c, class_id, name, NULL, builtin, 1);
}
/* Does class `d` declare the `class << self` accessor `name` (`x`, or `x=`)
   itself? A subclass's lists hold its ancestors' accessors as well, so the
   declarations are kept apart (a redeclared one is in both). */
static int sg_accessor_own(Compiler *c, int d, const char *name) {
  ClassInfo *ci = &c->classes[d];
  return name_list_has(ci->sg_decl, ci->nsg_decl, name);
}
int comp_sg_accessor_own(Compiler *c, int d, const char *name) { return sg_accessor_own(c, d, name); }
int comp_sg_accessor_decl_node(Compiler *c, int d, const char *name) {
  ClassInfo *ci = &c->classes[d];
  for (int i = 0; name && i < ci->nsg_decl; i++)
    if (sp_streq(ci->sg_decl[i], name)) return ci->sg_decl_node ? ci->sg_decl_node[i] : -1;
  return -1;
}
static const char *resolve_alias_side(Compiler *c, int class_id, const char *name, int *start_cls, int *builtin, int sg) {
  if (builtin) *builtin = 0;
  if (!name) return name;
  /* Follow alias links (chain-aware), guarding against cycles. A name means
     its LAST alias, and an alias names what its target meant where the
     alias appeared: the hop from it reads only the aliases of that class
     before it. `alias_method :plus_without, :+` then
     `alias_method :+, :plus_with` leaves plus_without on the old `+`;
     reading the later alias made plus_with call itself. */
  int lim_cls = -1, lim = 0;
  for (int hops = 0; hops < 32; hops++) {
    const char *next = NULL;
    int from = class_id;
    for (int cid = class_id; cid >= 0 && !next; cid = c->classes[cid].parent) {
      ClassInfo *ci = &c->classes[cid];
      /* The class side (1) reads the singleton aliases, and an instance
         method's lookup (2) the instance aliases only; a module the class
         extends (`extend self` too) brings its instance aliases to the class
         side below. (A module function that copies an alias is a method of
         the module of its own, made from the record's copy:
         register_module_functions.) */
      for (int i = (cid == lim_cls ? lim : ci->naliases) - 1; i >= 0; i--) {
        int asg = ci->alias_sg && ci->alias_sg[i];
        if ((sg == 1 ? asg : sg == 2 ? !asg : 1) && sp_streq(ci->alias_new[i], name)) {
          /* a class below that defines the name itself, as the kind looked
             up, answers it: the ancestor's alias of that name is behind it
             (`attr_reader :loc` in a subclass of one with `alias loc
             location`). Asked only once an alias is found, which most
             lookups never do. */
          for (int d = from; d >= 0 && d != cid; d = c->classes[d].parent)
            if (call_target(c, -1, d, name, CT_OWN | (sg == 1 ? CT_CMETHOD : 0), NULL) >= 0 ||
                (sg == 1 ? sg_accessor_own(c, d, name) : comp_is_reader(&c->classes[d], name))) return name;
          next = ci->alias_old[i];
          /* An alias of an inherited method resumes at the captured
             ancestor (#3873). An inherited singleton alias resumes at
             the defining class even when it captured its own method:
             a subclass override of the target does not rebind it. */
          int owner = ci->alias_cls ? ci->alias_cls[i] : -1;
          if (owner < 0 && asg) owner = cid;
          if (owner >= 0) {
            if (start_cls) *start_cls = owner;
            /* ... and so does the rest of the chase: this class's later
               aliases of the name are not the body the alias took */
            class_id = owner;
          }
          lim_cls = cid; lim = i;
          /* it captured a primitive's builtin: that is where it ends */
          if (ci->alias_builtin && ci->alias_builtin[i]) {
            if (builtin) *builtin = ci->alias_builtin[i];
            return next;
          }
          break;
        }
      }
      /* on the class side, a module the class extends brings its instance
         aliases as the class's own -- behind the class methods the class
         defines itself, which its singleton class answers first */
      if (sg == 1 && !next && cplan_table_method(c, cid, name, CT_OWN | CT_CMETHOD) >= 0) break;
      for (int e = 0; sg == 1 && !next && e < ci->nextended_mods; e++) {
        int m = ci->extended_mods[e];
        if (m < 0 || m >= c->nclasses) continue;
        ClassInfo *mi = &c->classes[m];
        for (int i = mi->naliases - 1; i >= 0 && !next; i--)
          if (!(mi->alias_sg && mi->alias_sg[i]) && sp_streq(mi->alias_new[i], name)) next = mi->alias_old[i];
      }
    }
    if (!next) return name;
    name = next;
  }
  return name;
}

/* Is `name` in class_id's chain only a singleton alias (`class << self;
   alias a b`), with no instance method, reader, writer (`x=`) or instance
   alias of its own? A reflection that answers for an instance from the
   alias table asks this first. */
int comp_name_is_sg_alias_only(Compiler *c, int class_id, const char *name) {
  int sg = 0;
  /* a writer is listed by the name it assigns (`x` for `x=`) */
  const char *wbase = setter_base(name);
  for (int cid = class_id; cid >= 0 && cid < c->nclasses; cid = c->classes[cid].parent) {
    ClassInfo *ci = &c->classes[cid];
    for (int i = 0; i < ci->naliases; i++) {
      if (!sp_streq(ci->alias_new[i], name)) continue;
      if (ci->alias_sg && ci->alias_sg[i]) sg = 1; else return 0;
    }
    if (comp_method_in_class(c, cid, name) >= 0 || comp_is_reader(ci, name) || (wbase && comp_is_writer(ci, wbase)))
      return 0;
  }
  return sg;
}

static const char *comp_resolve_alias_at(Compiler *c, int class_id, const char *name, int *start_cls) {
  return comp_resolve_alias_ex(c, class_id, name, start_cls, NULL);
}

const char *comp_resolve_alias(Compiler *c, int class_id, const char *name) {
  return comp_resolve_alias_at(c, class_id, name, NULL);
}

/* native-binding registry (Path B): a native_func maps a Ruby Module.method to
   a C symbol, with spinel-typed args/return. Lookup and the small type-spec
   vocabulary live here so both analyze and codegen can reach them. */
int comp_native_find(Compiler *c, const char *mod, const char *name) {
  if (!mod || !name) return -1;
  for (int i = 0; i < c->n_native_funcs; i++)
    if (sp_streq(c->native_funcs[i].mod, mod) && sp_streq(c->native_funcs[i].name, name))
      return i;
  return -1;
}

/* Is scope mi the def a native_func gets so a module value can reach it
   (desugar_native_func_defs)? A call on the module's constant that reaches
   it calls the C symbol instead. */
int comp_scope_native_twin(Compiler *c, int mi) {
  return mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
         nt_int(c->nt, c->scopes[mi].def_node, "native_twin", 0);
}

/* Is `name` the rest parameter of scope s (`*args`)? */
int comp_scope_rest_param_is(const Scope *s, const char *name) {
  return s && name && s->rest_idx >= 0 && s->rest_idx < s->nparams && s->pnames && s->pnames[s->rest_idx] &&
         sp_streq(s->pnames[s->rest_idx], name);
}

TyKind native_spec_to_ty(const char *spec) {
  if (!spec) return TY_UNKNOWN;
  if (sp_streq(spec, "any"))    return TY_POLY;
  if (sp_streq(spec, "string")) return TY_STRING;
  if (sp_streq(spec, "text"))   return TY_STRING; /* write payload: String, or anything's #to_s */
  if (sp_streq(spec, "string?")) return TY_POLY;  /* nullable string -> boxed */
  if (sp_streq(spec, "nstring")) return TY_STRING; /* NULL-able string, unboxed */
  if (sp_streq(spec, "cstring")) return TY_STRING; /* borrowed C string (static buffer): call site dups */
  if (sp_streq(spec, "cbinstr")) return TY_STRING; /* borrowed C bytes + sp_ffi_bin_len: call site dups exactly */
  if (sp_streq(spec, "regexp")) return TY_REGEX;   /* regex-literal arg -> sp_re_pat_<hash> */
  if (sp_streq(spec, "int"))    return TY_INT;
  if (sp_streq(spec, "float"))  return TY_FLOAT;
  if (sp_streq(spec, "bool"))   return TY_BOOL;
  if (sp_streq(spec, "nil") || sp_streq(spec, "void")) return TY_NIL;
  return TY_UNKNOWN;
}

/* The value class k's binding nmi answers: `:self` is k's object, which
   native_spec_to_ty alone cannot name. */
TyKind comp_native_ret_ty(Compiler *c, int nmi, int k) {
  const char *ret = c->native_methods[nmi].ret;
  return sp_streq(ret, "self") ? ty_object(k) : native_spec_to_ty(ret);
}

/* Find a native method binding on a class: kind 0 = instance method, 1 =
   constructor. Arity-keyed -- prefer an exact nargs==argc match, else the first
   same-name binding. Returns the index in c->native_methods, or -1. */
int comp_ffi_const_at(Compiler *c, int node, int *out) {
  const NodeTable *nt = c->nt;
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k != NK_ConstantPathNode) return 0;
  const char *leaf = key_name(c, node);
  int par = nt_ref(nt, node, "parent");
  NodeKind pk = nt_kind(nt, par);
  const char *mod = (nt_is_const_ref_kind(pk))
                    ? nt_str(nt, par, "name") : NULL;
  if (!leaf || !mod) return 0;
  for (int i = 0; i < c->n_ffi_consts; i++) {
    if (sp_streq(c->ffi_consts[i].mod, mod) && sp_streq(c->ffi_consts[i].name, leaf)) {
      if (out) *out = c->ffi_consts[i].val;
      return 1;
    }
  }
  return 0;
}
int comp_native_method_find(Compiler *c, int class_id, const char *name, int argc, int kind) {
  return comp_native_method_find_typed(c, class_id, name, argc, kind, NULL);
}

/* The class whose bindings serve class k's arm for `name`: k itself for a
   native class, the native class a subclass of one reaches (#9269) where
   that class binds the name and no method of the program's in k's chain
   answers it first. -1 for an arm of the program's methods. */
int comp_native_binding_class(Compiler *c, int k, const char *name) {
  if (k < 0 || k >= c->nclasses) return -1;
  mtab_enter(c);   /* (the arm's candidate: which class's bindings may serve k) */
  int ans;
  /* a Ruby-side def on a native class answers for the class's objects the
     program makes (#9903); with no construction of them in reachable code
     the class contributes its bindings alone, as before: the def is not
     emitted then, and its arm stood the builtin arms down (#9931, #4504) */
  if (c->classes[k].is_native_class)
    ans = comp_method_in_chain(c, k, name, NULL) >= 0 && c->classes[k].ctor_site ? -1 : k;
  else {
    int r = comp_native_answer_class(c, k, name);
    ans = r >= 0 && comp_native_method_find(c, r, name, 0, 0) >= 0 ? r : -1;
  }
  mtab_leave(c);
  return ans;
}
/* The native class whose binding answers `name` on an instance of class
   cid: cid itself for a native class, and for a subclass of one (#9269)
   the native class its chain reaches, where no method or reader of the
   program's in the chain answers the name first. -1 otherwise. The plan's
   no-site asks: the answer picks the binding (and the slot layout) that
   inference, the arms and repr_of all serve for every object of cid,
   several of them with no call to ask at, so a def or accessor that runs
   anywhere stands the binding down. */
int comp_native_answer_class(Compiler *c, int cid, const char *name) {
  if (cid < 0 || cid >= c->nclasses) return -1;
  if (c->classes[cid].is_native_class) return cid;
  int r = c->classes[cid].nsub_root - 1;
  if (r < 0 || !name) return -1;
  if (call_target(c, -1, cid, name, CT_METHODS, NULL) >= 0 ||
      call_attr_target(c, -1, cid, name, CT_ATTR, NULL)) return -1;
  /* (nor an attribute writer of the program's) */
  const char *base = NULL;
  if ((base = setter_base(name)) != NULL &&
      call_attr_target(c, -1, cid, base, CT_ATTR | CT_WRITER, NULL)) return -1;
  return r;
}

/* Whether class `k` contributes a poly-dispatch arm for instance calls of
   `name`. Native bindings and Ruby-side definitions use the same owner
   decision as arm emission: an explicit Ruby override must also receive
   the native class's boxed objects. Every candidate counter asks here so
   inference, builtin gates and emitted switches count the same arms. */
int comp_poly_arm_defines(Compiler *c, int k, const char *name) {
  mtab_enter(c);   /* (the arm's candidate: whether k may answer the name) */
  int nk = comp_native_binding_class(c, k, name);
  int ans = nk >= 0 ? comp_native_method_find(c, nk, name, 0, 0) >= 0 : comp_method_in_chain(c, k, name, NULL) >= 0;
  mtab_leave(c);
  return ans;
}

/* The arity-pinned form, for the builtin-arm gates that know the call's
   argc: a native binding is an arm only when it takes exactly that many
   arguments, the same filter the dispatch arm emission applies. (Ruby
   chains stay arity-loose, as everywhere: optional and rest parameters
   make a def's acceptance a runtime question.) StringIO's zero-argument
   `getbyte` binding otherwise counted for `s.getbyte(i)` on a poly String
   and stood the builtin arm down again (#4432). */
int comp_poly_arm_defines_n(Compiler *c, int k, const char *name, int argc) {
  mtab_enter(c);   /* (the arm's candidate, as comp_poly_arm_defines) */
  int nk = comp_native_binding_class(c, k, name), ans;
  if (nk >= 0) {
    int nmi = comp_native_method_find(c, nk, name, argc, 0);
    ans = nmi >= 0 && native_takes(&c->native_methods[nmi], argc);
  }
  else ans = comp_method_in_chain(c, k, name, NULL) >= 0;
  mtab_leave(c);
  return ans;
}

/* IO::Buffer's type-symbol table, index-compatible with lib/sp_iobuffer.h's
   SP_IOB_TY_* enum. Shared by the analyzer (a literal-symbol get_value's
   return type follows the symbol) and the codegen fold that lowers such a
   call to the typed accessor. */
static const char *const iob_ty_names[] = {
  "U8", "S8", "u16", "s16", "U16", "S16", "u32", "s32", "U32", "S32",
  "u64", "s64", "U64", "S64", "f32", "f64", "F32", "F64", NULL
};
int comp_iob_sym_type(const char *name) {
  if (!name) return -1;
  for (int i = 0; iob_ty_names[i]; i++)
    if (sp_streq(name, iob_ty_names[i])) return i;
  return -1;
}
int comp_iob_ty_is_float(int t) { return t >= 14 && t <= 17; }
/* a code's width and byte order (sp_iob_width, sp_iob_big_endian), and
   whether an integer one is signed (an odd code) */
int comp_iob_ty_width(int t) { return t >= 14 ? (t == 14 || t == 16 ? 4 : 8) : t <= 1 ? 1 : t <= 5 ? 2 : t <= 9 ? 4 : 8; }
int comp_iob_ty_be(int t) { return t >= 14 ? t >= 16 : t >= 2 && ((t - 2) & 2); }
int comp_iob_ty_signed(int t) { return t < 14 && (t & 1); }
/* the integer types whose reads stay BOXED through the fold: an unsigned
   64-bit value above 2^63-1 is a Bignum. A signed 64-bit value is a machine
   word, so it reads as one, as the narrower types do. */
int comp_iob_ty_reads_boxed(int t) {
  /* on a 32-bit target the 32-bit types are in the same position: a U32
     above 2**31-1 is a Bignum there (#4647), and the 64-bit ones, signed
     or not, do not fit its word */
  if (sp_target_int_bits == 32) return t >= 6 && t <= 13;   /* u32 .. S64 */
  return t == 10 || t == 12;    /* u64/U64 */
}

/* Type-keyed variant: among same-name same-arity bindings, prefer one whose
   arg specs match the call's inferred arg types (putc(65) -> the [:int]
   binding, putc("A") -> [:string]). argtys may be NULL (arity-only). */
int comp_native_method_find_typed(Compiler *c, int class_id, const char *name, int argc, int kind,
                                  const TyKind *argtys) {
  if (class_id < 0 || !name) return -1;
  /* a subclass of a native class answers with the class's bindings where
     no method of the program's in its chain answers the name (#9269) */
  if (class_id < c->nclasses && !c->classes[class_id].is_native_class && c->classes[class_id].nsub_root > 0) {
    class_id = comp_native_answer_class(c, class_id, name);
    if (class_id < 0) return -1;
  }
  int arity_match = -1, loose = -1, typed = -1, rest_match = -1;
  for (int i = 0; i < c->n_native_methods; i++) {
    NativeMethod *m = &c->native_methods[i];
    if (m->class_id != class_id || m->kind != kind || !sp_streq(m->name, name)) continue;
    /* a :rest binding answers the arities no fixed binding declares */
    if (m->nargs != argc && native_takes(m, argc) && rest_match < 0) rest_match = i;
    if (m->nargs == argc) {
      if (argtys) {
        /* a binding whose every slot takes the actual as-is wins outright;
           one that merely tolerates a boxed or unknown actual in a typed
           slot is kept as the typed fallback, so `io.puts(x)` with a boxed
           x reaches the [:any] binding declared after the [:string] one */
        int all = 1, exact = 1;
        for (int a = 0; a < argc; a++) {
          TyKind want = native_spec_to_ty(m->args[a]);
          if (want == TY_POLY || argtys[a] == want) continue;
          exact = 0;
          if (!ty_is_untyped(argtys[a])) { all = 0; break; }
        }
        if (all && exact) return i;
        if (all && typed < 0) typed = i;
      }
      if (arity_match < 0) arity_match = i;
    }
    if (loose < 0) loose = i;
  }
  if (typed >= 0) return typed;
  if (arity_match >= 0) return arity_match;
  return rest_match >= 0 ? rest_match : loose;
}

/* Can any class of class_id's chain answer an accessor ask? A reader (a
   writer's ask: a writer) is found only in a class that lists one; a name
   resolves through an alias only where a class of the chain has aliases or
   brings a module (whose aliases it resolves through). A chain with none
   of these answers no ask, so the ask touches no memo: most calls of a
   program that has few accessors. */
static int accessor_chain_possible(const Compiler *c, int class_id, int writer) {
  for (int k = class_id; k >= 0; k = c->classes[k].parent) {
    const ClassInfo *ci = &c->classes[k];
    if ((writer ? ci->nwriters : ci->nreaders) || ci->naliases || ci->nincluded_mods || ci->nprepended_mods) return 1;
  }
  return 0;
}
/* The nearest class of class_id's chain that declares an attribute reader
   (writer: `writer`) of `name`, and whether any does. A reader's name is
   followed through the aliases (`alias loc location`); a writer's is the
   attribute's base, and an alias of it is the reader's: `alias to_s name`
   defines no `to_s=`, so it is not followed there. The answer is the table's
   alone, kept as chain_lookup's is, for every class asked (a call asks it
   at every instance call, and the walk resolved the aliases and read every
   class of a deep chain each time). A reader or writer added moves the
   program's version (comp_add_reader), as a new method's slot does, so an
   inference that asked keeps no per-class dependency on the chain. */
static int accessor_chain_at(Compiler *c, int class_id, const char *name, int *def_class, int writer, int j) {
  if (class_id < 0 || class_id >= c->nclasses) return 0;
  CompCaches *cc = comp_caches(c);
  if (j >= 0 && !(cc->cmc.acc_mask[class_id] & (writer ? 2u : 1u))) return 0;
  int sid = cmc_slot_at(cc, j, writer ? 4 : 3);
  if (sid == -2) return 0;
  int found = 0, dc = -1, kmi = sid >= 0 ? cmc_get(cc, sid, class_id, &dc) : -2;
  if (kmi != -2) found = kmi;
  else {
    if (j < 0 && !accessor_chain_possible(c, class_id, writer)) return 0;
    dc = -1;
    const char *rn = writer ? name : comp_resolve_alias(c, class_id, name);
    for (int cid = class_id; cid >= 0; cid = c->classes[cid].parent)
      if (writer ? comp_is_writer(&c->classes[cid], rn) : comp_is_reader(&c->classes[cid], rn)) { found = 1; dc = cid; break; }
    if (sid >= 0) cmc_put(cc, sid, class_id, found, dc);
  }
  if (found && def_class) *def_class = dc;
  return found;
}
static int accessor_chain(Compiler *c, int class_id, const char *name, int *def_class, int writer) {
  int j = class_id >= 0 && class_id < c->nclasses ? cmc_slot_idx(c, name) : -1;
  return accessor_chain_at(c, class_id, name, def_class, writer, j);
}
int comp_reader_in_chain(Compiler *c, int class_id, const char *name, int *def_class) {
  if (g_method_table_check) mtab_read(c, MT_READER_IN_CHAIN, class_id, MTS_INST, name);
  return accessor_chain(c, class_id, name, def_class, 0);
}
int comp_member_in_chain(Compiler *c, int class_id, const char *name, const char *writer_base, int *def_class, int *is_attr) {
  if (g_method_table_check) {
    if (writer_base) mtab_read(c, MT_WRITER_IN_CHAIN, class_id, MTS_INST, writer_base);
    else mtab_read(c, MT_READER_IN_CHAIN, class_id, MTS_INST, name);
    mtab_read(c, MT_METHOD_IN_CHAIN, class_id, MTS_INST, name);
  }
  if (is_attr) *is_attr = 0;
  if (!name || class_id < 0 || class_id >= c->nclasses) return -1;
  CompCaches *cc = comp_caches(c);
  int j = cmc_slot_idx(c, name);
  if (!writer_base) {
    if (j == -2) return -1;
    if (j >= 0) {
      unsigned char dm = cc->cmc.slots[j].def_mask;
      if (!(dm & ((1u << 0) | (1u << 3)))) return -1;
      if (!(dm & (1u << 3)) || !(cc->cmc.acc_mask[class_id] & 1u)) {
        int mi = chain_lookup_at(c, class_id, name, def_class, 0, j);
        if (mi >= 0) IMEMO_DEP_SCOPE(mi);
        return mi;
      }
      if (!(dm & (1u << 0))) {
        int adc = -1;
        if (accessor_chain_at(c, class_id, name, &adc, 0, j)) {
          if (is_attr) *is_attr = 1;
          if (def_class) *def_class = adc;
        }
        return -1;
      }
    }
  }
  /* When a name has both instance methods and readers (or aliases) in the
     program and class_id's chain may answer a reader, memoize the ranked
     method-vs-reader winner in side 7 (-3 = reader wins at dc, >= 0 = method
     scope at dc, -1 = neither) so hot calls do one cmc.pair probe instead of
     two plus a superclass walk. */
  int msid = -1;
  if (!writer_base && j >= 0 && (cc->cmc.slots[j].def_mask & ((1u << 0) | (1u << 3))) == ((1u << 0) | (1u << 3))) {
    msid = cmc_slot_at(cc, j, 7);
    int kdc = -1, kmi = cmc_get(cc, msid, class_id, &kdc);
    if (kmi != -2) {
      if (kmi == -3) {
        if (is_attr) *is_attr = 1;
        if (def_class) *def_class = kdc;
        return -1;
      }
      if (kmi >= 0) {
        IMEMO_DEP_SCOPE(kmi);
        if (def_class) *def_class = kdc;
      }
      return kmi;
    }
  }
  int adc = -1, mdc = -1;
  int mi = j != -2 ? chain_lookup_at(c, class_id, name, &mdc, 0, j) : -1;
  int has_attr = writer_base ? accessor_chain(c, class_id, writer_base, &adc, 1)
                             : accessor_chain_at(c, class_id, name, &adc, 0, j);
  int attr_wins = has_attr;
  if (has_attr && mi >= 0) {
    for (int k = class_id; k >= 0; k = c->classes[k].parent) {
      if (k == mdc) { attr_wins = 0; break; }
      if (k == adc) { attr_wins = 1; break; }
    }
  }
  if (attr_wins) {
    if (msid >= 0) cmc_put(cc, msid, class_id, -3, adc);
    if (is_attr) *is_attr = 1;
    if (def_class) *def_class = adc;
    return -1;
  }
  if (msid >= 0) cmc_put(cc, msid, class_id, mi, mdc);
  if (mi >= 0) {
    IMEMO_DEP_SCOPE(mi);
    if (def_class) *def_class = mdc;
  }
  return mi;
}
/* Whether a strict subclass of class_id answers `name` with a method or a
   reader of its own chain: a slot typed class_id may hold that subclass,
   so a call there dispatches at run time (#4023). */
static int subclass_answers(Compiler *c, int class_id, const char *name, int built) {
  if (class_id < 0) return 0;
  /* the strict subclasses alone (comp_descendants), where every class and
     its parent chain was walked at every call asked */
  int nd = 0, ans = 0;
  const int *ds = comp_descendants(c, class_id, &nd);
  if (nd == 0) return 0;
  /* (a public generated writer answers its `name=` too: `c.karat = 5` read
     as a value on a Coin whose Gold has attr_accessor :karat; a protected
     or private one keeps the visibility-checked call; where the class
     answers the name itself, a writer of its chain or a Struct member's,
     the answer is the class's, not a subclass's) */
  const char *wbase = NULL;
  /* (the candidate owner of "does a subclass answer name": it reads the chains of the program's classes, no call's) */
  mtab_enter(c);
  int wr = (wbase = setter_base(name)) != NULL && !comp_writer_in_chain(c, class_id, wbase, NULL);
  if (wr) {
    MethodLookup own = { .def_class = -1, .kind = ML_NONE };
    wr = call_target(c, -1, class_id, name, 0, &own) < 0 && own.kind == ML_NONE;
  }
  int j = cmc_slot_idx(c, name);
  int wj = wr ? cmc_slot_idx(c, wbase) : -2;
  if (j == -2 && wj == -2) { mtab_leave(c); return 0; }
  for (int i = 0; i < nd && !ans; i++) {
    int k = ds[i];
    if (built && !c->classes[k].ctor_reachable) continue;
    int mi = j != -2 ? chain_lookup_at(c, k, name, NULL, 0, j) : -1;
    /* (a superclass's method the subclass finds behind Comparable is no answer of the subclass's) */
    if (mi >= 0 && !comp_module_undef_hides(c, k, name, mi) && !comp_comparable_precedes(c, -1, k, name)) {
      IMEMO_DEP_SCOPE(mi); ans = 1; continue;
    }
    if (j != -2 && accessor_chain_at(c, k, name, NULL, 0, j) && !comp_comparable_precedes(c, -1, k, name)) { ans = 1; continue; }
    if (wr && wj != -2 && accessor_chain_at(c, k, wbase, NULL, 1, wj) && comp_method_vis_in_chain(c, k, name) == SP_VIS_PUBLIC)
      ans = 1;
  }
  mtab_leave(c);
  return ans;
}
int comp_subclass_answers(Compiler *c, int class_id, const char *name) { return subclass_answers(c, class_id, name, 0); }
/* Does a builtin answer name, called with a receiver, on class cid's
   chain: the builtin class the chain stands on (a Hash, an Array or a
   String subclass's) or one above it, Kernel's public methods too (`tap`,
   `then`), or a builtin module the chain includes? A private one
   (Kernel's `select`, `format`) answers no such call: CRuby raises
   NoMethodError for it, as for a name nothing has. An unknown root
   answers, so a caller that acts on "nothing answers" does not. */
int comp_chain_builtin_answers(Compiler *c, int cid, const char *name) {
  const char *root = comp_super_builtin_root(c, cid, NULL);
  if (!root) return 1;
  if (builtin_answers_ahead_of(root, name, NULL) && core_method_vis(root, name, 1, NULL) != 4) return 1;
  return comp_chain_core_answers(c, cid, name);
}
int comp_built_subclass_answers(Compiler *c, int class_id, const char *name) { return subclass_answers(c, class_id, name, 1); }
int comp_writer_in_chain(Compiler *c, int class_id, const char *name, int *def_class) {
  if (g_method_table_check) mtab_read(c, MT_WRITER_IN_CHAIN, class_id, MTS_INST, name);
  return accessor_chain(c, class_id, name, def_class, 1);
}

/* Ruby's lookup from level k: 1 when the program answers first, 2 when
   Enumerable does, 0 when neither does at k or below the modules it
   includes (the last included first, Enumerable at its place among them).
   `own_enum` is whether the Enumerable k brings, its own include or that of
   a module it includes, counts: it does not where a superclass has it among
   its ancestors already (the include is then a no-op). */
/* The same positions and walker also answer Comparable membership and equality
   precedence; neither query reconstructs includes from the node table. */
/* What the mixin walk looks for: Enumerable, Comparable, or any core module
   (one of those, or a builtin module named by path) */
enum { MX_ENUM = 0, MX_CMP = 1, MX_CORE = 2, MX_ANSWERS = 3, MX_NAMED = 4 };   /* MX_ANSWERS: one of them has the name (mixin_here's `name`) ahead of Object; MX_NAMED: the builtin module named `name` */
static int mixin_here(const ClassInfo *ci, int what, const char *name) {
  int en = ci->enum_inc_at || ci->enum_prepended, cm = ci->cmp_inc_at || ci->cmp_prepended;
  if (what == MX_ANSWERS) {
    /* a core module of this level, Comparable, Enumerable or one named by path (Math), that has the name */
    if ((en && builtin_answers_ahead_of(core_class_name(CORE_ENUMERABLE), name, NULL)) ||
        (cm && builtin_answers_ahead_of(core_class_name(CORE_COMPARABLE), name, NULL))) return 1;
    for (int i = 0; i < ci->nincluded_mod_names; i++)
      if (builtin_answers_ahead_of(ci->included_mod_names[i], name, NULL)) return 1;
    return 0;
  }
  if (what == MX_NAMED) {
    for (int i = 0; i < ci->nincluded_mod_names; i++)
      if (sp_streq(ci->included_mod_names[i], name)) return 1;
    return 0;
  }
  return what == MX_ENUM ? en : what == MX_CMP ? cm : en || cm || ci->nincluded_mod_names > 0;
}
/* Whether what is among the ancestors class or module k brings: it
   includes (or prepends) it, or includes a module that does, at any depth.
   Each module is asked once (`seen`), so a module several includes share
   costs one visit. */
static int mixin_reaches_from(Compiler *c, int k, int what, const char *name, unsigned char *seen) {
  ClassInfo *ci = &c->classes[k];
  seen[k] = 1;
  if (mixin_here(ci, what, name)) return 1;
  /* A name can also reach a builtin through a prepended program
     module. Membership and ordered dispatch keep their own rules. */
  int front = what == MX_ANSWERS ? ci->nprepended_mods : 0;
  for (int j = 0; j < front + ci->nincluded_mods; j++) {
    int m = j < front ? ci->prepended_mods[j] : ci->included_mods[j - front];
    /* (a builtin module of the program's classes: Math) */
    if (what == MX_ANSWERS && m >= 0 && m < c->nclasses && c->classes[m].is_builtin_const && builtin_answers_ahead_of(c->classes[m].name, name, NULL)) return 1;
    if (what == MX_NAMED && m >= 0 && m < c->nclasses && c->classes[m].is_builtin_const && sp_streq(c->classes[m].name, name)) return 1;
    if (m >= 0 && m < c->nclasses && !seen[m] && mixin_reaches_from(c, m, what, name, seen)) return 1;
  }
  return 0;
}
static int mixin_reaches(Compiler *c, int k, int what, const char *name) {
  const ClassInfo *ci = &c->classes[k];
  /* a class with no includes answers by its own flags, with no set */
  if (!ci->nincluded_mods && (what != MX_ANSWERS || !ci->nprepended_mods)) return mixin_here(ci, what, name);
  /* (Comparable is asked of a whole chain at each call of an operator: kept until an include is recorded) */
  if (what == MX_CMP) {
    if (c->cmp_reach_n != c->nclasses || c->cmp_reach_gen != c->mixin_gen) {
      c->cmp_reach = sp_xrealloc(c->cmp_reach, (size_t)c->nclasses);
      memset(c->cmp_reach, -1, (size_t)c->nclasses);
      c->cmp_reach_n = c->nclasses;
      c->cmp_reach_gen = c->mixin_gen;
    }
    if (c->cmp_reach[k] >= 0) return c->cmp_reach[k];
  }
  unsigned char *seen = sp_xcalloc((size_t)c->nclasses, 1);
  int r = mixin_reaches_from(c, k, what, name, seen);
  free(seen);
  if (what == MX_CMP) c->cmp_reach[k] = (signed char)r;
  return r;
}
static int mixin_level_walk_from(Compiler *c, int id, int k, const char *name, int own_enum, int comparable, unsigned char *seen) {
  ClassInfo *ci = &c->classes[k];
  seen[k] = 1;
  /* A prepended module's method precedes its includes. Its transplanted
     scope records the module whose own lookup supplies that order. */
  if (comparable && ci->cmp_prepended == 2) {
    /* (the copy the prepend made: its module, the walk's next level) */
    int mi = comp_name_responder(c, k, name, CT_OWN);
    if (mi >= 0 && c->scopes[mi].is_prepend_copy) {
      int m = c->scopes[mi].origin_module_ci - 1;
      if (m >= 0 && m < c->nclasses && !seen[m]) {
        int r = mixin_level_walk_from(c, id, m, name, own_enum, comparable, seen);
        if (r) return r;
      }
    }
    return 2;
  }
  if (comparable ? ci->cmp_prepended == 1 : ci->enum_prepended) return 2;   /* in front of the class's own */
  if (cplan_level_answers(c, id, k, name)) return 1;
  int pos = comparable ? ci->cmp_inc_at : ci->enum_inc_at;
  int at = own_enum && pos ? pos - 1 : -1;
  for (int j = ci->nincluded_mods - 1; ; j--) {
    if (at >= 0 && j == at - 1) return 2;
    if (j < 0) return 0;
    int m = ci->included_mods[j];
    if (m < 0 || m >= c->nclasses || seen[m]) continue;
    int r = mixin_level_walk_from(c, id, m, name, own_enum, comparable, seen);
    if (r) return r;
  }
}
static int mixin_level_walk(Compiler *c, int id, int k, const char *name, int own_enum, int comparable) {
  const ClassInfo *ci = &c->classes[k];
  if (ci->nincluded_mods == 0 && !(comparable && ci->cmp_prepended == 2)) {
    if (comparable ? ci->cmp_prepended == 1 : ci->enum_prepended) return 2;
    if (cplan_level_answers(c, id, k, name)) return 1;
    int pos = comparable ? ci->cmp_inc_at : ci->enum_inc_at;
    return own_enum && pos == 1 ? 2 : 0;
  }
  unsigned char sbuf[256];
  unsigned char *seen = c->nclasses <= 256 ? (memset(sbuf, 0, (size_t)c->nclasses), sbuf) : sp_xcalloc((size_t)c->nclasses, 1);
  int r = mixin_level_walk_from(c, id, k, name, own_enum, comparable, seen);
  if (seen != sbuf) free(seen);
  return r;
}
static int mixin_answers_first(Compiler *c, int id, int cid, const char *name, int comparable) {
  /* the table's answer at the call: the program's method or reader anywhere in the chain, whatever its visibility (a
     private def comes first in a lookup too); with no call (-1) a no-site ask of the program-wide dispatchers. A call that
     binds the builtin's own method (cplan_builtin_call) asks no site: its answer none (call_target's ML_BUILTIN) is not the
     program's method the Enumerable-first rewrite is asked about, which the class's own def of the name gives */
  int at = id >= 0 && cplan_builtin_call(c, id) ? -1 : id;
  /* (no call's question: a dispatcher of the whole program's, or a call that binds the builtin's own method) */
  if (at < 0) mtab_enter(c);
  int tbl = !call_answers(c, at, cid, name, CT_NOFACE | (at < 0 ? CT_SHARED : 0), NULL);
  if (at < 0) mtab_leave(c);
  if (cid < 0 || cid >= c->nclasses || !name) return tbl;
  /* a name Enumerable does not have (each, join, index ...): the program's alone */
  if (core_method_vis(comparable ? "Comparable" : "Enumerable", name, 0, NULL) <= 0) return tbl;
  /* the topmost class that has Enumerable among its ancestors, by an include
     of its own or of a module: below it the include is a no-op. A Struct, an Array or a native class has Enumerable of its
     own, at a place the includes do not show: master's answer there. */
  int top = -1, n = 0;
  for (int k = cid; k >= 0 && k < c->nclasses && n < 256; k = c->classes[k].parent, n++) {
    ClassInfo *ci = &c->classes[k];
    if (!comparable && (ci->is_struct || ci->is_native_class || ci->nsub_root > 0 || comp_ary_root(c, k) >= 0)) {
      /* only a prepended Enumerable is placed: in front of the class it is
         prepended to, behind the ones below it */
      for (int j = cid, g = 0; g < 256; j = c->classes[j].parent, g++) {
        if (c->classes[j].enum_prepended) return 1;
        if (cplan_level_answers(c, at, j, name)) return 0;
        if (j == k || c->classes[j].parent < 0) break;
      }
      return tbl;
    }
    if (mixin_reaches(c, k, comparable, NULL)) top = k;
    if (k == ci->parent) break;
  }
  n = 0;
  for (int k = cid; k >= 0 && k < c->nclasses && n < 256; k = c->classes[k].parent, n++) {
    int r = mixin_level_walk(c, at, k, name, k == top, comparable);
    if (r) return r == 2;
    if (k == c->classes[k].parent) break;
  }
  return tbl;
}

static int mixin_method_name(const char *name) {
  return core_method_vis("Enumerable", name, 0, NULL) > 0 || core_method_vis("Comparable", name, 0, NULL) > 0;
}
/* See compiler.h: a call on another receiver, which stands in no method body, ahead of the include for sure. */
int comp_mixin_call_missing(Compiler *c, int id, int cid, const char *name) {
  return id >= 0 && nt_kind(c->nt, id) == NK_CallNode && nt_ref(c->nt, id, "receiver") >= 0 && comp_mixin_name_missing(c, id, cid, name);
}
/* See compiler.h. */
int comp_mixin_name_missing(Compiler *c, int id, int cid, const char *name) {
  /* (a module the program reopens is a class of its own here, whose tables hold the program's methods alone) */
  return id >= 0 && cid >= 0 && mixin_method_name(name) && elab_module_named(c, "Enumerable") < 0 && elab_module_named(c, "Comparable") < 0 && (comp_enum_reaches(c, cid) || comp_comparable_reaches(c, cid)) &&
         cplan_runs_at_once(c, id) && elab_instance_missing_at(c, cid, name, id);
}
/* See compiler.h: is call id one of `name` that the visibility of an instance of class cid refuses (`private :sort`, then
   `bag.sort`), by a word no call runs ahead of (elab_closed_early) or that stands where the call runs? The call is left as
   it was written, whose raise the call plan answers. */
int comp_mixin_call_refused(Compiler *c, int id, int cid, const char *name) {
  if (id < 0 || nt_kind(c->nt, id) != NK_CallNode || !sp_streq(call_node_own_name(c->nt, id), name)) return 0;
  if (comp_mixin_call_missing(c, id, cid, name)) return 1;
  if (!mixin_method_name(name)) return 0;
  int at = -1;
  mtab_enter(c);
  int vis = comp_method_vis_declared(c, cid, name, &at);
  mtab_leave(c);
  if (vis == SP_VIS_PUBLIC || at < 0) return 0;
  if (!elab_closed_early(c, at, name) &&
      (elab_runs_later(c, id) || elab_method_vis_at(c, at, name, 0, elab_point_of(c, id)) != vis)) return 0;
  CplanVisRefusal vr;
  cplan_call_vis(c, id, 0, &vr);
  return vr.kind == CVR_INSTANCE;
}
/* See compiler.h. */
int comp_enum_ver_arm(const NodeTable *nt, int id, int cls) {
  int m = id >= 0 ? (int)nt_int(nt, id, "enum_ver_arm", 0) : 0;
  return m / 3 == cls + 1 ? m % 3 : 0;
}
int comp_enum_answers_first(Compiler *c, int id, int cid, const char *name) {
  int arm = comp_enum_ver_arm(c->nt, id, cid);   /* (a test of the name's versions chose) */
  if (arm) return arm == EVA_ENUM;
  if (comp_mixin_call_refused(c, id, cid, name)) return 0;
  return mixin_answers_first(c, id, cid, name, 0);
}
int comp_comparable_answers_first(Compiler *c, int id, int cid, const char *name) {
  if (comp_mixin_call_refused(c, id, cid, name)) return 0;
  return mixin_answers_first(c, id, cid, name, 1);
}
/* Is class a a superclass of class k, k itself left out? */
static int class_above(Compiler *c, int a, int k) {
  for (int n = 0; k >= 0 && k < c->nclasses && n < c->nclasses && k != c->classes[k].parent; n++)
    if ((k = c->classes[k].parent) == a) return a >= 0;
  return 0;
}
/* See compiler.h. */
int comp_comparable_precedes(Compiler *c, int id, int cid, const char *name) {
  if (cid < 0 || cid >= c->nclasses || !is_comparable_module_method(name)) return 0;
  if (id >= 0 && nt_kind(c->nt, id) == NK_CallNode && nt_ref(c->nt, id, "receiver") < 0) return 0;
  /* the class whose method the tables find, and whose visibility word */
  int def = -1, rd = -1, word = -1;
  mtab_enter(c);
  if (comp_method_in_chain(c, cid, name, &def) < 0) def = -1;
  if (comp_reader_in_chain(c, cid, name, &rd) && (def < 0 || class_above(c, def, rd))) def = rd;
  if (def >= 0 && comp_method_vis_declared(c, cid, name, &word) == SP_VIS_PUBLIC) word = -1;
  mtab_leave(c);
  if (def < 0) return 0;
  /* the topmost class that brings Comparable: an include below it is a no-op */
  int top = -1;
  for (int k = cid, n = 0; k >= 0 && k < c->nclasses && n < c->nclasses; k = c->classes[k].parent, n++) {
    if (c->classes[k].cmp_unplaced) return 0;
    if (mixin_reaches(c, k, MX_CMP, NULL)) top = k;
    if ((k == def && top < 0) || k == c->classes[k].parent) break;
  }
  if (top < 0) return 0;
  static const int roots[] = { CORE_OBJECT, CORE_KERNEL };
  for (int u = 0; u < 2; u++) {
    int r = comp_core_class(c, roots[u]);
    if (r >= 0 && r != top && comp_comparable_reaches(c, r)) return 0;
  }
  /* a method or word below top comes first, one above it (`private :between?` in a superclass) after; at top the
     includes' order tells */
  if (word >= 0 && !class_above(c, word, top)) return 0;
  return def == top ? mixin_level_walk(c, id, top, name, 1, 1) == 2 : class_above(c, def, top);
}
/* See compiler.h. */
int comp_comparable_closed(Compiler *c, int cid, const char *name) {
  int top = -1, word = -1, vis;
  for (int k = cid, n = 0; k >= 0 && k < c->nclasses && n < c->nclasses; k = c->classes[k].parent, n++) {
    if (mixin_reaches(c, k, MX_CMP, NULL)) top = k;
    if (k == c->classes[k].parent) break;
  }
  mtab_enter(c);
  vis = comp_method_vis_declared(c, cid, name, &word);
  mtab_leave(c);
  for (int k = cid, n = 0; k >= 0 && k < c->nclasses && n < c->nclasses; k = c->classes[k].parent, n++) {
    int undef = name_list_has(c->classes[k].undefs, c->classes[k].nundefs, name);
    if (undef || (vis != SP_VIS_PUBLIC && k == word))
      return !elab_closed_early(c, k, name) ? 0 : undef ? SP_VIS_PUBLIC + 1 : vis + 1;
    if (k == top || k == c->classes[k].parent) break;
  }
  return 0;
}
/* Enumerable reaches class cid through it or a superclass: a subclass of a
   class that includes it (Journey's Cat < Binary < Node) answers its
   methods as the includer does. */
int comp_enum_reaches(Compiler *c, int cid) {
  int n = 0;
  for (int k = cid; k >= 0 && k < c->nclasses && n < c->nclasses; k = c->classes[k].parent, n++) {
    if (mixin_reaches(c, k, 0, NULL)) return 1;
    if (k == c->classes[k].parent) break;
  }
  return 0;
}
/* Does module m stand for Enumerable, or reach it through the modules it includes or prepends, at any depth? */
static int comp_mod_reaches_enum(Compiler *c, int m, unsigned char *seen) {
  if (m < 0 || m >= c->nclasses || seen[m]) return 0;
  seen[m] = 1;
  const ClassInfo *ci = &c->classes[m];
  /* (this module's own flags: the walk below follows its includes with the same seen, so each module is asked once) */
  if (ci->enum_inc_at || ci->enum_prepended) return 1;
  for (int j = 0; j < ci->nprepended_mods + ci->nincluded_mods; j++) {
    int n = j < ci->nprepended_mods ? ci->prepended_mods[j] : ci->included_mods[j - ci->nprepended_mods];
    if (comp_mod_reaches_enum(c, n, seen)) return 1;
  }
  return 0;
}
/* Does class cid or a superclass prepend Enumerable, itself or through a prepended module that reaches it (by an
   include or a prepend, at any depth)? Its methods then answer ahead of the class and of the builtin it stands on
   (Array#count). */
int comp_enum_prepended(Compiler *c, int cid) {
  int n = 0, found = 0;
  unsigned char *seen = sp_xcalloc((size_t)c->nclasses + 1, 1);
  for (int k = cid; !found && k >= 0 && k < c->nclasses && n < c->nclasses; k = c->classes[k].parent, n++) {
    const ClassInfo *ci = &c->classes[k];
    if (ci->enum_prepended) found = 1;
    for (int j = 0; !found && j < ci->nprepended_mods; j++) found = comp_mod_reaches_enum(c, ci->prepended_mods[j], seen);
    if (k == ci->parent) break;
  }
  free(seen);
  return found;
}
/* Does a builtin module that class cid or a superclass includes (Comparable, Enumerable, one named by path such as
   Math), at any depth, answer the name ahead of Object (whose place a top-level def takes in the ancestors)? Those
   modules' methods are then what a super past the program's defs reaches. */
int comp_chain_core_answers(Compiler *c, int cid, const char *name) {
  int n = 0;
  for (int k = cid; k >= 0 && k < c->nclasses && n < c->nclasses; k = c->classes[k].parent, n++) {
    if (mixin_reaches(c, k, MX_ANSWERS, name)) return 1;
    if (k == c->classes[k].parent) break;
  }
  return 0;
}
/* Is builtin module `mod` (Math) among the ancestors of class cid: included by it, a superclass, or a module either
   includes, at any depth? `Klass::PI` then reads Math's constant, as a bare PI does inside the class. */
int comp_chain_includes_core(Compiler *c, int cid, const char *mod) {
  int n = 0;
  for (int k = cid; k >= 0 && k < c->nclasses && n < c->nclasses; k = c->classes[k].parent, n++) {
    if (mixin_reaches(c, k, MX_NAMED, mod)) return 1;
    if (k == c->classes[k].parent) break;
  }
  return 0;
}
/* The parent of a constant path names Math, or a program class or module with Math among its ancestors, so the
   path reads Math's constants (PI, E). */
int comp_const_path_on_math(Compiler *c, int par_id) {
  NodeKind k = nt_kind(c->nt, par_id);
  if (!nt_is_const_ref_kind(k)) return 0;
  if (const_recv_core_class(c, par_id) == CORE_MATH) return 1;
  const char *nm = nt_str(c->nt, par_id, "name");
  if (nm && sp_streq(nm, "Math")) return 1;
  int ci = const_node_class_index(c, par_id);
  return ci >= 0 && !c->classes[ci].is_builtin_const && comp_chain_includes_core(c, ci, "Math");
}
/* Enumerable's methods are behind class `cid`: Enumerable is among its
   ancestors (itself or a superclass includes or prepends it), or an ancestor
   is an Array, a Struct (a Data is not one) or a native class, which answer
   them on their own. */
int comp_enum_behind(Compiler *c, int cid) {
  int n = 0;
  for (int k = cid; k >= 0 && k < c->nclasses && n < c->nclasses; k = c->classes[k].parent, n++) {
    ClassInfo *ci = &c->classes[k];
    if (ci->is_native_class || (ci->is_struct && !ci->is_data) || ci->nsub_root > 0 || comp_ary_root(c, k) >= 0 || comp_enum_reaches(c, k)) return 1;
    if (k == ci->parent) break;
  }
  return 0;
}
/* A plain class: Object (or BasicObject) is the only core class behind it and
   no core module is among its ancestors, so its instances answer a program's
   methods and Object's and Kernel's, and no other builtin's. */
int comp_plain_class(Compiler *c, int cid) {
  int n = 0;
  for (int k = cid; k >= 0 && k < c->nclasses && n < c->nclasses; k = c->classes[k].parent, n++) {
    ClassInfo *ci = &c->classes[k];
    if (ci->is_native_class || ci->is_struct || ci->nsub_root > 0 || comp_ary_root(c, k) >= 0 || comp_class_is_module(c, ci) ||
        ci->def_node < 0 || mixin_reaches(c, k, MX_CORE, NULL)) return 0;
    if (k == ci->parent) break;
  }
  return cid >= 0 && cid < c->nclasses && !class_is_exc_subclass(c, cid) && is_plain_builtin_superclass(class_builtin_parent(c, cid));
}
int comp_comparable_reaches(Compiler *c, int cid) {
  return cid >= 0 && cid < c->nclasses && mixin_reaches(c, cid, 1, NULL);
}

/* ---- Poly-dispatch candidates by method name ----
   A call on a poly receiver asks every class whether it answers `name`, and
   asks again for the same name at every such call site, every fixpoint round:
   (poly call sites x classes x chain depth) per round, the N^2 term of the
   front end (lobsters: 543M of 792M chain walks from two sites). The answer
   depends only on `name` while the scope index is frozen -- scope shape, the
   parent chains, the reader and alias tables are all fixed there -- so it is
   computed once per name and re-read. The memo is stamped with the scope-index
   epoch, the scope and class counts and the table generation; any change drops
   it. Unfrozen, nothing is memoized and the caller pays the scan as before.
   The list holds every class in ascending order, so a consumer iterating it
   sees the same classes in the same order as the loop it replaces; per-class
   conditions that vary per call (ctor_reachable, an_builtin_only, native arity)
   stay with the consumer. A native class is always listed: its answer depends
   on the call's arity, which the consumer checks. */
struct pc_entry { char *name; PolyCand *cands; unsigned char *overridden; int n; int fi; unsigned char sg; int gkey; int *gpf; struct pc_entry *next; };
#define PC_BUCKETS 4096
static struct pc_entry *pc_tab[PC_BUCKETS];
static struct pc_entry *cc_tab[PC_BUCKETS];   /* class methods: comp_cmethod_candidates */
static struct pc_entry *pf_tab[PC_BUCKETS];   /* per (name, receiver set, sg): comp_*_candidates_at */
static unsigned pc_gen_stamp; static int pc_nscopes_stamp, pc_nclasses_stamp; static unsigned pc_table_stamp;
/* Invalidation never frees: a consumer may be iterating a list when a nested
   inference call invalidates the memo (bind_call_params -> infer_type -> this).
   Retired entries are kept until comp_poly_candidates_reset, at the start of a
   compile. */
static struct pc_entry *pc_retired;
static void pc_clear(void) {
  for (int b = 0; b < PC_BUCKETS; b++) {
    for (struct pc_entry *e = pc_tab[b]; e; ) { struct pc_entry *nx = e->next; e->next = pc_retired; pc_retired = e; e = nx; }
    pc_tab[b] = NULL;
    for (struct pc_entry *e = pf_tab[b]; e; ) { struct pc_entry *nx = e->next; e->next = pc_retired; pc_retired = e; e = nx; }
    pf_tab[b] = NULL;
  }
}
static void pm_clear(void);
void comp_poly_candidates_reset(void) {
  pc_clear();
  pm_clear();
  for (int b = 0; b < PC_BUCKETS; b++) {
    for (struct pc_entry *e = cc_tab[b]; e; ) { struct pc_entry *nx = e->next; e->next = pc_retired; pc_retired = e; e = nx; }
    cc_tab[b] = NULL;
  }
  for (struct pc_entry *e = pc_retired; e; ) { struct pc_entry *nx = e->next; free(e->name); free(e->cands); free(e->overridden); free(e->gpf); free(e); e = nx; }
  pc_retired = NULL;
  imemo_group_reset();
}
/* The index of where a name can be answered, for the candidate build and for a class's chain names: each name by the
   classes that own a scope, a reader or an alias of it, and each class by the scopes it owns (top-level scopes under
   class nclasses). A class answers a name through its own chain only (chain_lookup follows the parent links and
   resolves aliases from the class's own table), so the classes that can answer it are the owners and their
   descendants, with the native classes and those under one, which are always listed. Made on the first ask after the
   scopes, the class count, the reader and alias tables or the class shape move, and only while the scope index is
   frozen and no scope is moved; any other ask scans every class or scope as before. */
struct NameOwners {
  unsigned gen, tgen, shape; int nscopes, nclasses;
  ANameHash names; char **key; int *head, *ent_cls, *ent_next, nent, cent;   /* per name: its owners */
  int *always, nalways;   /* the native classes and those below one */
  int *sc_head, *sc_next;   /* per class (and top level), its scopes in order */
  unsigned *mark, tick;   /* a class's candidacy by the name being asked */
};
void name_owners_free(Compiler *c) {
  struct NameOwners *m = c->name_owners;
  if (!m) return;
  for (int i = 0; i < m->names.n; i++) free(m->key[i]);
  anh_free(&m->names);
  free(m->key); free(m->head); free(m->ent_cls); free(m->ent_next); free(m->always); free(m->sc_head); free(m->sc_next); free(m->mark); free(m);
  c->name_owners = NULL;
}
static void name_owner_add(struct NameOwners *m, const char *name, int cls) {
  int ix = anh_find(&m->names, name);
  if (ix < 0) {
    ix = m->names.n;
    m->key = sp_xrealloc(m->key, sizeof *m->key * (size_t)(ix + 1));
    m->head = sp_xrealloc(m->head, sizeof(int) * (size_t)(ix + 1));
    m->key[ix] = sp_xstrdup(name);
    anh_add(&m->names, m->key[ix]);
    m->head[ix] = -1;
  }
  if (m->nent == m->cent) {
    m->cent = m->cent ? 2 * m->cent : 256;
    m->ent_cls = sp_xrealloc(m->ent_cls, sizeof(int) * (size_t)m->cent);
    m->ent_next = sp_xrealloc(m->ent_next, sizeof(int) * (size_t)m->cent);
  }
  m->ent_cls[m->nent] = cls; m->ent_next[m->nent] = m->head[ix]; m->head[ix] = m->nent++;
}
static struct NameOwners *name_owners(Compiler *c) {
  if (!sm_frozen || mv_n || c->nclasses <= 0) return NULL;
  struct NameOwners *m = c->name_owners;
  if (m && (m->gen != sm_gen || m->tgen != comp_table_gen || m->shape != cmc_shape || m->nscopes != c->nscopes || m->nclasses != c->nclasses)) {
    name_owners_free(c); m = NULL;
  }
  if (m) return m;
  m = c->name_owners = sp_xcalloc(1, sizeof *m);
  m->gen = sm_gen; m->tgen = comp_table_gen; m->shape = cmc_shape; m->nscopes = c->nscopes; m->nclasses = c->nclasses;
  m->sc_head = sp_xmalloc(sizeof(int) * (size_t)(c->nclasses + 1));
  m->sc_next = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1));
  m->mark = sp_xcalloc((size_t)c->nclasses, sizeof(unsigned));
  m->always = sp_xmalloc(sizeof(int) * (size_t)c->nclasses);
  for (int k = 0; k <= c->nclasses; k++) m->sc_head[k] = -1;
  for (int sc = c->nscopes - 1; sc >= 0; sc--) {
    const Scope *s = &c->scopes[sc];
    int k = s->class_id >= 0 && s->class_id < c->nclasses ? s->class_id : s->class_id < 0 ? c->nclasses : -1;
    if (k < 0) continue;
    m->sc_next[sc] = m->sc_head[k]; m->sc_head[k] = sc;
    if (k < c->nclasses && s->name) {
      name_owner_add(m, s->name, k);
      if (comp_guard_named(s)) name_owner_add(m, comp_scope_user_name(s), k);
    }
  }
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int r = 0; r < ci->nreaders; r++) name_owner_add(m, ci->readers[r], k);
    for (int a = 0; a < ci->naliases; a++) name_owner_add(m, ci->alias_new[a], k);
    if (ci->is_native_class || ci->nsub_root > 0) m->always[m->nalways++] = k;
  }
  return m;
}
/* See compiler.h. */
int comp_name_has_any_owner(Compiler *c, const char *name) {
  if (!name) return 0;
  struct NameOwners *m = name_owners(c);
  if (!m) return 1;
  return anh_find(&m->names, name) >= 0;
}
/* See compiler.h. */
int comp_name_owner_classes(Compiler *c, const char *name, unsigned flags, int **out, int *n) {
  *out = NULL; *n = 0;
  if (!name) return 1;
  struct NameOwners *m = name_owners(c);
  if (!m) return 0;
  int ix = anh_find(&m->names, name);
  if (ix < 0 && (!(flags & NO_ALWAYS) || m->nalways == 0)) return 1;
  int cnt = 0;
  int *res = sp_xmalloc(sizeof(int) * (size_t)c->nclasses);
  if (++m->tick == 0) {
    memset(m->mark, 0, sizeof(unsigned) * (size_t)c->nclasses);
    m->tick = 1;
  }
  if (flags & NO_ALWAYS) {
    for (int i = 0; i < m->nalways; i++)
      if (m->mark[m->always[i]] != m->tick) { m->mark[m->always[i]] = m->tick; res[cnt++] = m->always[i]; }
  }
  for (int e = ix >= 0 ? m->head[ix] : -1; e >= 0; e = m->ent_next[e]) {
    int o = m->ent_cls[e];
    if (m->mark[o] != m->tick) { m->mark[o] = m->tick; res[cnt++] = o; }
    if (flags & NO_DESC) {
      int nd = 0;
      const int *ds = comp_descendants(c, o, &nd);
      for (int i = 0; i < nd; i++)
        if (m->mark[ds[i]] != m->tick) { m->mark[ds[i]] = m->tick; res[cnt++] = ds[i]; }
    }
    if (flags & NO_ANC) {
      for (int anc = c->classes[o].parent, d = 0; anc >= 0 && anc < c->nclasses && d <= c->nclasses;
           anc = c->classes[anc].parent, d++) {
        if (m->mark[anc] != m->tick) { m->mark[anc] = m->tick; res[cnt++] = anc; }
      }
    }
  }
  if (cnt == 0) { free(res); return 1; }
  if (cnt > 1) qsort(res, (size_t)cnt, sizeof *res, sp_int_cmp);
  *out = res; *n = cnt;
  return 1;
}
/* See compiler.h. */
int *comp_class_scopes(Compiler *c, int cls, int *n) {
  struct NameOwners *m = name_owners(c);
  int cnt = 0;
  int *out = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1));
  if (!m) {
    for (int sc = 0; sc < c->nscopes; sc++)
      if (c->scopes[sc].class_id == cls || (cls < 0 && c->scopes[sc].class_id < 0)) out[cnt++] = sc;
  }
  else
    for (int sc = m->sc_head[cls < 0 ? c->nclasses : cls]; sc >= 0; sc = m->sc_next[sc]) out[cnt++] = sc;
  *n = cnt;
  return out;
}
static void pc_build(Compiler *c, const char *name, PolyCand **out, int *n_out) {
  PolyCand *v = NULL; int n = 0, cap = 0, nks = 0;
  int *ks = NULL;
  int known = comp_name_owner_classes(c, name, NO_ALWAYS | NO_DESC, &ks, &nks);
  for (int i = 0; i < (known ? nks : c->nclasses); i++) {
    int k = known ? ks[i] : i;
    PolyCand pc; pc.cls = k; pc.rdcls = -1; pc.native = c->classes[k].is_native_class;
    int mdc = -1, rdc = -1;
    pc.mi = comp_method_in_chain(c, k, name, &mdc);
    /* a subclass of a native class that answers the name with the class's
       binding (#9269) */
    if (!pc.native && c->classes[k].nsub_root > 0 && comp_native_binding_class(c, k, name) >= 0) pc.native = 1;
    /* a reader the chain declares below the method answers in its place:
       a subclass's attr_reader overrides the def it inherits, as the
       dispatch's arm does */
    if (!pc.native && comp_reader_in_chain(c, k, name, &rdc) &&
        (pc.mi < 0 || (rdc >= 0 && mdc >= 0 && rdc != mdc && is_descendant(c, rdc, mdc)))) {
      pc.mi = -1; pc.rdcls = rdc;
    }
    if (!pc.native && pc.mi < 0 && pc.rdcls < 0) continue;
    /* a builtin module the class includes below the definer (Enumerable,
       Comparable) answers the name ahead of it: `Kid < Base`, Kid includes
       Enumerable, Base defines count; the builtin dispatch answers it */
    if (!pc.native && (comp_enum_answers_first(c, -1, k, name) || comp_comparable_answers_first(c, -1, k, name))) continue;
    SP_VEC_ENSURE(v, cap, n + 1, 8);
    v[n++] = pc;
  }
  free(ks);
  *out = v; *n_out = n;
}
static struct pc_entry *pc_memo(Compiler *c, const char *name) {
  if (!sm_frozen) return NULL;
  if (pc_gen_stamp != sm_gen || pc_nscopes_stamp != c->nscopes || pc_nclasses_stamp != c->nclasses || pc_table_stamp != comp_table_gen) {
    pc_clear(); pc_gen_stamp = sm_gen; pc_nscopes_stamp = c->nscopes; pc_nclasses_stamp = c->nclasses; pc_table_stamp = comp_table_gen;
  }
  unsigned b = sp_strhash(name) % PC_BUCKETS;
  for (struct pc_entry *e = pc_tab[b]; e; e = e->next)
    if (sp_streq(e->name, name)) return e;
  /* While a scope is moved for an instance_exec block (comp_scope_move_begin)
     the lookups leave the moved method out, so a list made then would miss
     it after the move: answer it, but keep it off the memo. */
  if (mv_n) return NULL;
  struct pc_entry *e = sp_xcalloc(1, sizeof *e);
  e->name = sp_xstrdup(name);
  e->n = -1;  /* an override query need not build the candidate list */
  e->next = pc_tab[b]; pc_tab[b] = e;
  return e;
}
unsigned long comp_pc_group_ver(const void *ent) {
  const struct pc_entry *e = ent;
  unsigned long v = 0;
  for (int i = 0; i < e->n; i++) {
    const PolyCand *p = &e->cands[i];
    unsigned long w = p->cls >= 0 && p->cls < comp_class_ver_cap ? comp_class_ver[p->cls] : comp_global_ver;
    if (w > v) v = w;
    if (p->mi >= 0) { w = p->mi < comp_scope_ver_cap ? comp_scope_ver[p->mi] : comp_global_ver; if (w > v) v = w; }
    if (p->rdcls >= 0) { w = p->rdcls < comp_class_ver_cap ? comp_class_ver[p->rdcls] : comp_global_ver; if (w > v) v = w; }
    int pf = e->gpf ? e->gpf[i] : -1;
    if (pf >= 0) { w = pf < comp_scope_ver_cap ? comp_scope_ver[pf] : comp_global_ver; if (w > v) v = w; }
  }
  return v;
}
/* the proc-form clones the candidates run without a block, found once for the group's version */
static void pc_group_note_pf(Compiler *c, struct pc_entry *e) {
  int on = imemo_dep_on;
  imemo_dep_on = 0;   /* (the lookup's own reads are no answer's: the clone is noted through the group) */
  e->gpf = sp_xmalloc(sizeof(int) * (size_t)(e->n > 0 ? e->n : 1));
  for (int i = 0; i < e->n; i++) e->gpf[i] = e->cands[i].mi >= 0 ? comp_scope_pf_clone(c, &c->scopes[e->cands[i].mi]) : -1;
  imemo_dep_on = on;
}
/* The lists asked while a scope is moved (pc_memo keeps none), each built from every class of the program: a block
   run by instance_exec asked for the same few names at every boxed call in it. A lookup leaves the moved scopes out
   (sm_owns) and reads nothing else of the move, so the lists stand while the same scopes are moved, to the same
   classes, and pc_memo's own stamps do; NULL where nothing may be kept. */
static struct pc_entry *pm_tab[PC_BUCKETS];
static struct { unsigned gen, table; int nscopes, nclasses, n, cap; int (*mv)[3]; const Compiler *c; } pm_stamp;
static void pm_clear(void) {
  for (int b = 0; b < PC_BUCKETS; b++) {
    for (struct pc_entry *e = pm_tab[b]; e; ) { struct pc_entry *nx = e->next; e->next = pc_retired; pc_retired = e; e = nx; }
    pm_tab[b] = NULL;
  }
}
static struct pc_entry *pm_memo(Compiler *c, const char *name) {
  if (!sm_frozen || !mv_n) return NULL;
  int same = pm_stamp.c == c && pm_stamp.gen == sm_gen && pm_stamp.table == comp_table_gen && pm_stamp.nscopes == c->nscopes &&
             pm_stamp.nclasses == c->nclasses && pm_stamp.n == mv_n;
  for (int i = 0; i < mv_n && same; i++)
    same = pm_stamp.mv[i][0] == mv_s[i] && pm_stamp.mv[i][1] == c->scopes[mv_s[i]].class_id &&
           pm_stamp.mv[i][2] == (int)c->scopes[mv_s[i]].is_cmethod;
  if (!same) {
    pm_clear();
    SP_VEC_ENSURE(pm_stamp.mv, pm_stamp.cap, mv_n, 8);
    for (int i = 0; i < mv_n; i++) {
      pm_stamp.mv[i][0] = mv_s[i]; pm_stamp.mv[i][1] = c->scopes[mv_s[i]].class_id;
      pm_stamp.mv[i][2] = (int)c->scopes[mv_s[i]].is_cmethod;
    }
    pm_stamp.c = c; pm_stamp.gen = sm_gen; pm_stamp.table = comp_table_gen; pm_stamp.nscopes = c->nscopes;
    pm_stamp.nclasses = c->nclasses; pm_stamp.n = mv_n;
  }
  unsigned b = sp_strhash(name) % PC_BUCKETS;
  for (struct pc_entry *e = pm_tab[b]; e; e = e->next)
    if (sp_streq(e->name, name)) return e;
  struct pc_entry *e = sp_xcalloc(1, sizeof *e);
  e->name = sp_xstrdup(name);
  e->n = -1;
  e->next = pm_tab[b]; pm_tab[b] = e;
  return e;
}
const PolyCand *comp_poly_candidates(Compiler *c, const char *name, int *n) {
  if (!name) { *n = 0; return NULL; }
  mtab_enter(c);
  struct pc_entry *e = pc_memo(c, name);
  int kept = e && !mv_n;
  if (!kept && (e = pm_memo(c, name))) {
    if (e->n < 0) pc_build(c, name, &e->cands, &e->n);
  }
  else if (!kept) {
    /* scope shape may still change: answer fresh, and keep nothing */
    e = sp_xcalloc(1, sizeof *e);
    pc_build(c, name, &e->cands, &e->n);
    e->next = pc_retired; pc_retired = e;
  }
  else if (e->n < 0) pc_build(c, name, &e->cands, &e->n);
  mtab_leave(c);
  /* (not each candidate's scope: most lists run past IMEMO_DEPS_MAX) */
  if (imemo_dep_on) {
    if (kept && !e->gkey) { pc_group_note_pf(c, e); e->gkey = imemo_group_key(e); }
    if (kept && e->gkey > 0) imemo_dep_group(e->gkey);
    else imemo_dep_global();   /* (the candidates are read over every class) */
  }
  *n = e->n; return e->cands;
}

/* Is the call `id` made on an Integer, by the is_a? around it: `x.m` alone in
   the branch `x.is_a?(Integer)` picks? Nothing runs between the test and the
   call's receiver, so no other value of x reaches it. */
static int pc_recv_guarded_integer(Compiler *c, int id, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) return 0;
  const int *par = comp_parent_map(c);
  int n = par[id], pn = 0;
  if (n < 0 || nt_kind(nt, n) != NK_StatementsNode) return 0;
  nt_arr(nt, n, "body", &pn);
  int iff = par[n];
  if (pn != 1 || iff < 0 || nt_kind(nt, iff) != NK_IfNode || nt_ref(nt, iff, "statements") != n) return 0;
  int pred = nt_ref(nt, iff, "predicate");
  if (pred < 0 || nt_kind(nt, pred) != NK_CallNode || nt_ref(nt, pred, "block") >= 0) return 0;
  const char *q = nt_str(nt, pred, "name"), *v = nt_str(nt, recv, "name");
  int pr = nt_ref(nt, pred, "receiver"), an = 0;
  const int *av = nt_call_args(nt, pred, &an);
  if (!q || !v || !is_kind_query(q) || an != 1 || pr < 0 || nt_kind(nt, pr) != NK_LocalVariableReadNode ||
      !sp_streq(nt_str(nt, pr, "name"), v) || !nt_is_const_ref_kind(nt_kind(nt, av[0]))) return 0;
  const char *k = const_node_builtin_name(c, av[0]);
  return k && sp_streq(k, "Integer") && !an_user_defines_or_reads(c, "is_a?") &&
         !an_user_defines_or_reads(c, "kind_of?") && !an_user_defines_or_reads(c, "instance_of?");
}
/* May an Integer answer by class k: not by a class of the program's own, which has no Integer under it */
static int pc_class_may_answer_integer(Compiler *c, int k) {
  return !comp_class_in_namespace(c, k) &&
         (is_builtin_class_name(c->classes[k].name) || is_builtin_module_name(c->classes[k].name) || is_builtin_reopen(c->classes[k].name));
}

/* The candidates of `name` for the call `id`: comp_poly_candidates less the
   classes the call's receiver never holds (cls_fact_excludes, #8530, and the
   program's own where is_a?(Integer) guards to_i), in the same order.
   Every place that counts, types, binds or emits a boxed call's
   arms asks through here, so they agree on the arms. Memoized per (name,
   receiver set) under comp_poly_candidates' stamps; a receiver with no fact
   answers the full list itself. */
const PolyCand *comp_poly_candidates_at(Compiler *c, int id, const char *name, int *n) {
  int npc = 0;
  const PolyCand *p = comp_poly_candidates(c, name, &npc);
  int recv = id >= 0 ? nt_ref(c->nt, id, "receiver") : -1;
  int fi = cls_fact_idx(c, recv);
  /* Under promote an Integer can outgrow the word. Keep its boxed dispatch. */
  int guarded = npc && !g_promote_mode && sp_streq(name, "to_i") && pc_recv_guarded_integer(c, id, recv);
  if (fi <= 0 && !guarded) { *n = npc; return p; }
  if (fi < 0) fi = 0;
  int key = guarded ? -1 - fi : fi;   /* (a guarded call's list is its own) */
  struct pc_entry *e = NULL;
  int memo = sm_frozen && !mv_n;
  if (memo) {
    (void)pc_memo(c, name);   /* the stamps: a stale table is cleared with pc_tab's */
    unsigned b = (sp_strhash(name) * 31u + (unsigned)key) % PC_BUCKETS;
    for (e = pf_tab[b]; e; e = e->next)
      if (!e->sg && e->fi == key && sp_streq(e->name, name)) { *n = e->n; return e->cands; }
    e = sp_xcalloc(1, sizeof *e);
    e->name = sp_xstrdup(name);
    e->fi = key;
    e->next = pf_tab[b]; pf_tab[b] = e;
  }
  else {
    e = sp_xcalloc(1, sizeof *e);
    e->next = pc_retired; pc_retired = e;
  }
  e->cands = npc ? sp_xmalloc(sizeof *e->cands * (size_t)npc) : NULL;
  e->n = 0;
  for (int i = 0; i < npc; i++)
    if (!cls_fact_excludes(c, recv, p[i].cls) && (!guarded || pc_class_may_answer_integer(c, p[i].cls))) e->cands[e->n++] = p[i];
  *n = e->n; return e->cands;
}

/* ---- Which class objects can be values ----
   A class's or a module's object is a value -- something a variable, a box
   or a container can hold, so that a call on a receiver of no fixed class
   may reach its class methods -- unless every way the program names it
   keeps it from being one. It is one when:
     - its constant is read anywhere but as the receiver of a call that
       answers neither it nor a block of its own (a class method of its own,
       or one of is_class_plain_query), a namespace (`K::X`), a class or module
       header, a superclass, an `include`, `extend` or `prepend`, an
       `is_a?`-like test, a `raise`, a `rescue` list, a `when`, or `defined?`;
     - `self` is so read in its class body or class methods (blocks in them
       included), or in a module's instance methods (as a module_function
       or through `extend`, self is the module or the class that extends it);
       the class's descendants then are too (their class methods run the
       same body);
     - `self` appears in a block an instance_eval, class_eval or
       define_singleton_method family call runs on its constant or its self;
     - the program calls `class` anywhere and it is a class (a module has
       no instances);
     - the program asks a class or module for its relatives (ancestors,
       superclass, subclasses, included_modules) and it has a superclass, a
       subclass, or is included, extended or prepended anywhere;
     - it is no class or module the program defines with a header (a
       Struct.new, a singleton class, a reopened builtin, a native class);
     - the program reflects on constants or methods (const_get, nesting,
       ObjectSpace's each_object, eval, binding, Marshal.load, or a Method's
       owner where it makes Methods): every class is. */
/* every class whose name's last segment is nm (`A::B` names B) */
/* The classes by the last segment of their name, in class order, while
   cv_build runs: each constant read and each call on a constant asked every
   class, which was most of the build */
static const char *cv_leaf_of(const char *kn) {
  const char *seg = kn ? strrchr(kn, ':') : NULL;
  return seg ? seg + 1 : kn;
}
static void cv_leaf_free(CompCaches *cc) {
  anh_free(&cc->cvl.leaf);
  free(cc->cvl.first);
  free(cc->cvl.next);
  memset(&cc->cvl, 0, sizeof cc->cvl);
}
static void cv_leaf_build(Compiler *c) {
  CompCaches *cc = comp_caches(c);
  cv_leaf_free(cc);
  int nk = c->nclasses;
  cc->cvl.first = sp_xmalloc(sizeof(int) * (size_t)(nk + 1)); cc->cvl.next = sp_xmalloc(sizeof(int) * (size_t)(nk + 1));
  int *last = sp_xmalloc(sizeof(int) * (size_t)(nk + 1));
  for (int k = 0; k < nk; k++) {
    cc->cvl.next[k] = -1;
    const char *lf = c->classes[k].name ? cv_leaf_of(c->classes[k].name) : NULL;
    if (!lf) continue;
    int i = anh_find(&cc->cvl.leaf, lf);
    if (i < 0) { i = cc->cvl.leaf.n; anh_add(&cc->cvl.leaf, lf); cc->cvl.first[i] = k; }
    else cc->cvl.next[last[i]] = k;
    last[i] = k;
  }
  free(last);
  cc->cvl.nk = nk; cc->cvl.on = 1;
}
/* the first class (from k on, k -1 for the first) whose leaf is nm, -1 past the last */
static int cv_leaf_next(Compiler *c, const char *nm, int k) {
  if (!nm) return -1;
  CompCaches *cc = c->comp_caches;
  if (cc && cc->cvl.on && cc->cvl.nk == c->nclasses) {
    if (k >= 0) return cc->cvl.next[k];
    int i = anh_find(&cc->cvl.leaf, nm);
    return i >= 0 ? cc->cvl.first[i] : -1;
  }
  for (k++; k < c->nclasses; k++)
    if (c->classes[k].name && sp_streq(cv_leaf_of(c->classes[k].name), nm)) return k;
  return -1;
}
static void cv_mark_name(Compiler *c, unsigned char *v, const char *nm) {
  for (int k = cv_leaf_next(c, nm, -1); k >= 0; k = cv_leaf_next(c, nm, k)) v[k] = 1;
}
static void cv_mark_tree(Compiler *c, unsigned char *v, int k) {
  if (k < 0 || k >= c->nclasses) return;
  v[k] = 1;
  int nd = 0;
  const int *ds = comp_descendants(c, k, &nd);
  for (int i = 0; i < nd; i++) v[ds[i]] = 1;
  /* (a module's methods run with the class that extends it as self) */
  for (int j = 0; j < c->nclasses; j++)
    for (int e = 0; e < c->classes[j].nextended_mods; e++)
      if (c->classes[j].extended_mods[e] == k) v[j] = 1;
}
/* cv_mark_tree for every class whose name's last segment is nm */
static void cv_mark_name_tree(Compiler *c, unsigned char *v, const char *nm) {
  for (int k = cv_leaf_next(c, nm, -1); k >= 0; k = cv_leaf_next(c, nm, k)) cv_mark_tree(c, v, k);
}
/* Is there a `self` in subtree n not marked as no value (nonval), outside
   instance methods (`def m`, with module 1 inside them too) and nested
   class or module bodies? */
static int cv_self_value(const NodeTable *nt, const unsigned char *nonval, int n, int module) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_SelfNode) return !nonval[n];
  if (nt_is_class_or_mod_kind(k)) return 0;
  if (k == NK_DefNode && nt_ref(nt, n, "receiver") < 0 && !module) return 0;
  /* (a `class << self` body's methods are class methods) */
  if (k == NK_SingletonClassNode) module = 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (cv_self_value(nt, nonval, ch, module)) return 1;
  return 0;
}
static void cv_nonval_args(const NodeTable *nt, unsigned char *nonval, int call) {
  int an; const int *av = nt_call_args(nt, call, &an);
  for (int a = 0; a < an; a++) nonval[av[a]] = 1;
}
/* A call with no receiver in a class or module body, made on the class as
   self, that answers the class (is_class_self_answer: include,
   private_class_method ...) makes it a value where its answer is used:
   `X = private_class_method(:helper)` names the class X. Its answer is
   unused as a statement before the last of a list, and as the last of a
   class body whose class expression is unused itself; any other position
   counts as used. cls is the enclosing class's name, discarded whether n's
   own value is unused. */
static void cv_self_answers(Compiler *c, unsigned char *v, int n, const char *cls, int discarded, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || depth > 400) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_CallNode && !discarded && cls && nt_ref(nt, n, "receiver") < 0 &&
      nt_name_has(nt, n, BN_CLASS_SELF_ANSWER))
    cv_mark_name(c, v, cls);
  if (k == NK_StatementsNode) {
    int m = 0; const int *ids = nt_arr(nt, n, "body", &m);
    for (int j = 0; j < m; j++) cv_self_answers(c, v, ids[j], cls, j < m - 1 || discarded, depth + 1);
    return;
  }
  int body = class_def_opens_frame(nt, n) ? class_def_body(nt, n) : -1;
  const char *ncls = body >= 0 ? class_def_key(c, n) : cls;
  for (int i = 0; i < nt_num_refs(nt, n); i++) {
    int r = nt_ref_at(nt, n, i);
    if (r == body) cv_self_answers(c, v, r, ncls, discarded, depth + 1);
    else cv_self_answers(c, v, r, ncls, 0, depth + 1);
  }
  for (int i = 0; i < nt_num_arrs(nt, n); i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) cv_self_answers(c, v, ids[j], ncls, 0, depth + 1);
  }
}
static int cv_argc(const NodeTable *nt, int n) {
  int args = nt_ref(nt, n, "arguments"), an = 0;
  if (args >= 0) nt_arr(nt, args, "arguments", &an);
  return an;
}
/* Does the comparison nm, run on node recv with a Class value as its
   argument, keep nothing of that value? recv has to be a Class value itself
   (a constant naming a class or module, or a `.class` call), and the
   program must add no method of the name, nor `==`, which `!=` calls, to
   a class's singleton, to Class, to Module or to Object: a program
   object's own `==` may store the Class value it is handed
   (`s == obj.class`), and its `===` the subject of a `case`. */
static int cv_compare_keeps_nothing(Compiler *c, int recv, const char *nm) {
  const NodeTable *nt = c->nt;
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_NONE;
  if (nt_is_const_ref_kind(rk)) {
    const char *cn = nt_str(nt, recv, "name");
    if (!cn || (const_node_class_index(c, recv) < 0 && !is_builtin_class_name(cn) && !is_builtin_module_const_name(cn)))
      return 0;
  }
  else if (rk != NK_CallNode || !nt_name_is(nt, recv, SYM_CLASS) || cv_argc(nt, recv) != 0) return 0;
  const char *names[2] = { nm, "==" };
  int mod = comp_core_class(c, CORE_MODULE), obj = comp_core_class(c, CORE_OBJECT);
  for (int i = 0; i < 2; i++) {
    int ncm = 0;
    comp_cmethod_candidates(c, names[i], &ncm);
    if (ncm != 0 || class_reopen_cmethod(c, -1, -1, names[i]) >= 0 ||
        (mod >= 0 && call_target(c, -1, mod, names[i], 0, NULL) >= 0) ||
        (obj >= 0 && call_target(c, -1, obj, names[i], 0, NULL) >= 0))
      return 0;
  }
  return 1;
}
/* ... and does each `when` of the CaseNode n, whose subject is a Class
   value, test it with such a `===`? */
static int cv_case_keeps_nothing(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int wn = 0; const int *wv = nt_arr(nt, n, "conditions", &wn);
  for (int w = 0; w < wn; w++) {
    int en = 0; const int *ev = nt_arr(nt, wv[w], "conditions", &en);
    for (int i = 0; i < en; i++) if (!cv_compare_keeps_nothing(c, ev[i], "===")) return 0;
  }
  return 1;
}
/* Is the Class value that `.class` call n answers consumed where no poly
   dispatch can follow it: written into a string (`"#{x.class}"`, also as the
   branch of a conditional inside one), compared with a comparison that
   keeps nothing of it (`==`, `!=`, `equal?`, `eql?` on another Class
   value, cv_compare_keeps_nothing), asked its name, text or an ordering
   (the plain class queries), the subject of a `case` whose `when`s are
   such comparisons, or thrown away? Such a read does not make the classes
   values: the builtin files' error messages read `.class` that way.
   par: an_parent_map. */
static int cv_class_read_plain(Compiler *c, const int *par, int n) {
  const NodeTable *nt = c->nt;
  VpUp up;
  VpUpKind k = vp_climb(nt, par, n, VPS_ALL, &up);
  if (k == VPU_DROPPED) return 1;
  if (k != VPU_ENDED || up.parent < 0) return 0;
  int e = up.parent, child = up.node;
  NodeKind ek = nt_kind(nt, e);
  if (ek == NK_EmbeddedStatementsNode) return 1;
  if (ek == NK_CaseNode) return nt_ref(nt, e, "predicate") == child && cv_case_keeps_nothing(c, e);
  const char *nm;
  if (ek == NK_CallNode && nt_ref(nt, e, "receiver") == child)
    return nt_ref(nt, e, "block") < 0 && (nm = nt_str(nt, e, "name")) && is_class_plain_query(nm);
  if (ek == NK_ArgumentsNode && par[e] >= 0 && nt_kind(nt, par[e]) == NK_CallNode)
    return (nm = nt_str(nt, par[e], "name")) && is_class_compare(nm) &&
           cv_compare_keeps_nothing(c, nt_ref(nt, par[e], "receiver"), nm);
  return 0;
}
/* The name a send / public_send / __send__ call (n) is handed as a literal
   Symbol or String first argument, or NULL when it is computed. */
static const char *cv_send_literal_name(const NodeTable *nt, int n) {
  int an; const int *av = nt_call_args(nt, n, &an);
  if (an < 1) return NULL;
  if (nt_kind(nt, av[0]) == NK_SymbolNode) return nt_str(nt, av[0], "value");
  if (nt_kind(nt, av[0]) == NK_StringNode) return nt_str(nt, av[0], "content");
  return NULL;
}
/* The marks the nodes from n0 on add to v, and the positions among them
   that are no value (nonval): the build runs it over the whole program,
   cv_extend over the nodes appended since. The flags a call sets for
   every class at once go to c->cls_value_flags (cv_apply_flags). */
static void cv_scan(Compiler *c, unsigned char *v, unsigned char *nonval, const int *par, int n0) {
  const NodeTable *nt = c->nt;
  int nk = c->nclasses;
  /* the positions that are no value */
  NT_FOREACH_KIND_FROM(nt, NK_ConstantPathNode, n0, n) { int p = nt_ref(nt, n, "parent"); if (p >= 0) nonval[p] = 1; }
  NT_FOREACH_KIND_FROM(nt, NK_ClassNode, n0, n) {
    int p = nt_ref(nt, n, "constant_path"), s = nt_ref(nt, n, "superclass");
    if (p >= 0) nonval[p] = 1;
    if (s >= 0) nonval[s] = 1;
  }
  NT_FOREACH_KIND_FROM(nt, NK_ModuleNode, n0, n) { int p = nt_ref(nt, n, "constant_path"); if (p >= 0) nonval[p] = 1; }
  NT_FOREACH_KIND_FROM(nt, NK_RescueNode, n0, n) {
    int en = 0; const int *ev = nt_arr(nt, n, "exceptions", &en);
    for (int i = 0; i < en; i++) nonval[ev[i]] = 1;
  }
  NT_FOREACH_KIND_FROM(nt, NK_CaseNode, n0, n) {
    int wn = 0; const int *wv = nt_arr(nt, n, "conditions", &wn);
    for (int w = 0; w < wn; w++) {
      int en = 0; const int *ev = nt_arr(nt, wv[w], "conditions", &en);
      for (int i = 0; i < en; i++) nonval[ev[i]] = 1;
    }
  }
  NT_FOREACH_KIND_FROM(nt, NK_DefinedNode, n0, n) { int p = nt_ref(nt, n, "value"); if (p >= 0) nonval[p] = 1; }
  NT_FOREACH_KIND_FROM(nt, NK_DefNode, n0, n) { int r = nt_ref(nt, n, "receiver"); if (r >= 0) nonval[r] = 1; }
  NT_FOREACH_KIND_FROM(nt, NK_SingletonClassNode, n0, n) { int e = nt_ref(nt, n, "expression"); if (e >= 0) nonval[e] = 1; }
  NT_FOREACH_KIND_FROM(nt, NK_CallNode, n0, n) {
    const char *nm = nt_str(nt, n, "name");
    int recv = nt_ref(nt, n, "receiver"), blk = nt_ref(nt, n, "block");
    if (!nm) continue;
    if (nt_name_has(nt, n, BN_CONSTANT_OR_OBJECT_REFLECTION)) c->cls_value_flags.all = 1;
    /* Marshal.load can make any class's object; a program's own `load` is no
       such call */
    if (recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode && is_marshal_load(key_name(c, recv), nm))
      c->cls_value_flags.all = 1;
    if (is_method_owner_query(nm)) c->cls_value_flags.owner = 1;
    if (nt_name_has(nt, n, BN_METHOD_OBJECT_MAKER)) c->cls_value_flags.methods = 1;
    if (nt_name_has(nt, n, BN_CLASS_RELATIVES_QUERY)) c->cls_value_flags.rel = 1;
    if (is_class_query(nm) && cv_argc(nt, n) == 0 && !cv_class_read_plain(c, par, n)) c->cls_value_flags.cls_call = 1;
    /* `x.send(:class)`: the same call, and a computed name may be "class" */
    if (is_send_family(nm)) {
      const char *sn = cv_send_literal_name(nt, n);
      if ((!sn || is_class_query(sn)) && !cv_class_read_plain(c, par, n)) c->cls_value_flags.cls_call = 1;
    }
    if (nt_name_has(nt, n, BN_P_IS_MIXIN_CALL) || nt_name_has(nt, n, BN_P_IS_KIND_QUERY) || is_raise_alias(nm))
      cv_nonval_args(nt, nonval, n);
    NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_NONE;
    if (rk != NK_ConstantReadNode && rk != NK_ConstantPathNode && rk != NK_SelfNode) continue;
    /* a receiver whose call answers no class object: a class method of its
       own (of any class the name may be), or a plain query; a block of its
       own runs elsewhere */
    int plain = blk < 0 && nt_name_has(nt, n, BN_CLASS_PLAIN_QUERY);
    if (!plain && blk < 0 && rk != NK_SelfNode) {
      const char *cn = key_name(c, recv);
      for (int k = cv_leaf_next(c, cn, -1); k >= 0 && k < nk && !plain; k = cv_leaf_next(c, cn, k))
        plain = call_target(c, n, k, nm, CT_CMETHOD, NULL) >= 0;
    }
    if (!plain && blk < 0 && rk == NK_SelfNode) {
      /* (self is the class object in a class method or a class body, where
         only a class method of the name answers it; an instance method of
         the name does not) */
      Scope *sc = comp_scope_of(c, n);
      int k = sc ? sc->class_id : -1;
      int inst = sc && sc->def_node >= 0 && nt_kind(nt, sc->def_node) == NK_DefNode && !sc->is_cmethod;
      plain = k >= 0 && (call_target(c, n, k, nm, CT_CMETHOD, NULL) >= 0 || (inst && call_target(c, n, k, nm, 0, NULL) >= 0));
    }
    if (plain) nonval[recv] = 1;
  }
  NT_FOREACH_KIND_FROM(nt, NK_CallNode, n0, n) {
    const char *nm = nt_str(nt, n, "name");
    if (!nm || !(nt_name_has(nt, n, BN_CLASS_EVAL_FAMILY) || sp_streq(nm, "instance_eval") ||
                 sp_streq(nm, "instance_exec") || sp_streq(nm, "define_singleton_method"))) continue;
    int recv = nt_ref(nt, n, "receiver"), blk = nt_ref(nt, n, "block");
    if (blk < 0 || !cv_self_value(nt, nonval, blk, 1)) continue;
    if (recv >= 0 && (nt_is_const_ref_kind(nt_kind(nt, recv))))
      cv_mark_name(c, v, nt_str(nt, recv, "name"));
    else if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
      Scope *sc = comp_scope_of(c, n);
      if (sc) cv_mark_tree(c, v, sc->class_id);
    }
  }
  /* constants read as values, and self in a class's own body */
  NT_FOREACH_KIND_FROM(nt, NK_ConstantReadNode, n0, n) if (!nonval[n]) cv_mark_name(c, v, key_name(c, n));
  NT_FOREACH_KIND_FROM(nt, NK_ConstantPathNode, n0, n) if (!nonval[n]) cv_mark_name(c, v, key_name(c, n));
  /* a Class.new evaluated more than once whose family keeps the one class
     the site makes answers that class itself, where no constant names it
     (cplan_class_new) */
  NT_FOREACH_KIND_FROM(nt, NK_CallNode, n0, n) {
    int site = -1;
    if (!nonval[n] && cplan_class_new(c, n, &site) == CNEW_STATIC && site >= 0 && site < nk) v[site] = 1;
  }
  /* a named Struct.new / Data.define block is a class body: `self` read as a
     value in it, or in its `def self.x`, names the class, and a subclass
     that inherits the class method (`Q < P`, `Q.me`) */
  NT_FOREACH_KIND_FROM(nt, NK_CallNode, n0, n) {
    int blk = nt_ref(nt, n, "block"), w = par[n];
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !class_def_is_record_call(nt, n) ||
        w < 0 || nt_kind(nt, w) != NK_ConstantWriteNode) continue;
    if (cv_self_value(nt, nonval, nt_ref(nt, blk, "body"), 0)) cv_mark_name_tree(c, v, nt_str(nt, w, "name"));
  }
}
/* v for every class the program's reflection, class queries or relative
   queries make a value (cv_scan's flags) */
static void cv_apply_flags(Compiler *c, unsigned char *v) {
  int nk = c->nclasses;
  const CvFlags *f = &c->cls_value_flags;
  int all = f->all || (f->owner && f->methods), rel = f->rel, cls_call = f->cls_call;
  for (int k = 0; k < nk; k++) {
    if (all || (cls_call && !comp_class_is_module(c, &c->classes[k]))) v[k] = 1;
    if (rel && c->classes[k].parent >= 0) v[k] = v[c->classes[k].parent] = 1;
    for (int e = 0; rel && e < c->classes[k].nincluded_mods; e++) v[c->classes[k].included_mods[e]] = 1;
    for (int e = 0; rel && e < c->classes[k].nextended_mods; e++) v[c->classes[k].extended_mods[e]] = 1;
  }
}
static void cv_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  int nk = c->nclasses, nn = nt->count;
  unsigned char *v = calloc((size_t)nk + 1, 1), *nonval = sp_xcalloc((size_t)nn + 1, 1);
  const int *par = comp_parent_map(c);
  if (!v || !nonval) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  cv_leaf_build(c);
  memset(&c->cls_value_flags, 0, sizeof c->cls_value_flags);
  for (int k = 0; k < nk; k++) {
    int named_struct = (c->classes[k].is_struct || c->classes[k].is_data) && !c->classes[k].is_anon_struct &&
                       !c->classes[k].is_native_class && !c->classes[k].is_singleton_of;
    if ((!(class_def_is_class(nt, c->classes[k].def_node) || comp_class_is_module(c, &c->classes[k])) && !named_struct) || c->classes[k].is_singleton_of ||
        c->classes[k].is_native_class || class_is_prim_reopen(c, k))
      v[k] = 1;
  }
  cv_scan(c, v, nonval, par, 0);
  for (int k = 0; k < nk; k++) {
    int dn = c->classes[k].def_node;
    if (!class_def_opens_frame(nt, dn)) continue;
    if (cv_self_value(nt, nonval, class_def_body(nt, dn), class_def_is_module(nt, dn))) cv_mark_tree(c, v, k);
  }
  /* (a reopened class's other bodies, and methods defined on a constant) */
  NT_FOREACH_KIND(nt, NK_ClassNode, n) {
    int p = nt_ref(nt, n, "constant_path");
    if (p >= 0 && cv_self_value(nt, nonval, class_def_body(nt, n), 0)) cv_mark_name_tree(c, v, class_def_key(c, n));
  }
  NT_FOREACH_KIND(nt, NK_ModuleNode, n) {
    int p = nt_ref(nt, n, "constant_path");
    if (p >= 0 && cv_self_value(nt, nonval, class_def_body(nt, n), 1)) cv_mark_name_tree(c, v, class_def_key(c, n));
  }
  NT_FOREACH_KIND(nt, NK_DefNode, n) {
    int r = nt_ref(nt, n, "receiver");
    if (r >= 0 && nt_kind(nt, r) != NK_SelfNode && cv_self_value(nt, nonval, nt_ref(nt, n, "body"), 0))
      cv_mark_name(c, v, nt_str(nt, r, "name"));
  }
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, n) {
    int e = nt_ref(nt, n, "expression");
    if (e >= 0 && nt_kind(nt, e) != NK_SelfNode && cv_self_value(nt, nonval, nt_ref(nt, n, "body"), 1))
      cv_mark_name(c, v, nt_str(nt, e, "name"));
  }
  for (int r = 0; r < nt_nroots(nt); r++)   /* each file's top level */
    cv_self_answers(c, v, nt_ref(nt, nt_root(nt, r), "statements"), NULL, 1, 0);
  cv_apply_flags(c, v);
  cv_leaf_free(comp_caches(c));
  free(c->cls_nonval);
  c->cls_nonval = nonval;
  free(c->cls_value);
  c->cls_value = v;
  c->cls_value_n = nk;
  c->cls_value_nodes = nn;
  c->cls_value_retype_ver = nt->kind_retype_ver;
}
/* A `self` appended since the table was built (n, no nonval) read as a
   value where the build would have found it (cv_self_value): up the
   parents to the body it stands in. An instance method's self is no
   class, but a module's is (its methods run with the class that extends
   it as self), and so is one in a `class << self` body; a `def X.m` or
   `class << X` body names X; a class or module body, or a named
   Struct.new / Data.define block, names the class and its descendants. */
static void cv_self_appended(Compiler *c, unsigned char *v, const int *par, int n) {
  const NodeTable *nt = c->nt;
  int in_def = 0, child = n;
  for (int p = par[n]; p >= 0; child = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode) {
      int r = nt_ref(nt, p, "receiver");
      if (r < 0) { in_def = 1; continue; }
      if (nt_kind(nt, r) == NK_SelfNode) continue;
      if (!in_def) cv_mark_name(c, v, nt_str(nt, r, "name"));
      return;
    }
    if (k == NK_SingletonClassNode) {
      int e = nt_ref(nt, p, "expression");
      if (e >= 0 && nt_kind(nt, e) != NK_SelfNode) { cv_mark_name(c, v, nt_str(nt, e, "name")); return; }
      in_def = 0;
      continue;
    }
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      if (child == class_def_body(nt, p) && (!in_def || k == NK_ModuleNode)) cv_mark_name_tree(c, v, class_def_key(c, p));
      return;
    }
    if (k == NK_BlockNode && par[p] >= 0 && class_def_is_record_call(nt, par[p])) {
      int w = par[par[p]];
      if (!in_def && w >= 0 && nt_kind(nt, w) == NK_ConstantWriteNode) cv_mark_name_tree(c, v, nt_str(nt, w, "name"));
      return;
    }
  }
}
/* The marks of the nodes appended since the table was built, added to it:
   a pass that hoists a value into a local per site appended nodes and
   asked again at the next site, which rebuilt the table, a walk of every
   node of the program with a method lookup per call on a constant, once
   per site. The nodes it holds stand as read then, which is what the build
   keyed on their count did; a kind changed under one (nt->kind_retype_ver)
   rebuilds. A class-answering call appended in a class body (include,
   private_class_method: cv_self_answers) names its class whether or not
   its answer is used. */
static void cv_extend(Compiler *c) {
  const NodeTable *nt = c->nt;
  int n0 = c->cls_value_nodes, nn = nt->count;
  unsigned char *v = c->cls_value, *nonval = sp_xrealloc(c->cls_nonval, (size_t)nn + 1);
  memset(nonval + n0, 0, (size_t)(nn - n0) + 1);
  c->cls_nonval = nonval;
  const int *par = comp_parent_map(c);
  cv_leaf_build(c);
  cv_scan(c, v, nonval, par, n0);
  NT_FOREACH_KIND_FROM(nt, NK_SelfNode, n0, n) if (!nonval[n]) cv_self_appended(c, v, par, n);
  NT_FOREACH_KIND_FROM(nt, NK_CallNode, n0, n) {
    if (nt_ref(nt, n, "receiver") >= 0 || !nt_name_has(nt, n, BN_CLASS_SELF_ANSWER)) continue;
    for (int p = par[n]; p >= 0; p = par[p])
      if (nt_kind(nt, p) == NK_ClassNode || nt_kind(nt, p) == NK_ModuleNode) { cv_mark_name(c, v, class_def_key(c, p)); break; }
  }
  cv_apply_flags(c, v);
  cv_leaf_free(comp_caches(c));
  c->cls_value_nodes = nn;
}
int comp_class_may_be_value(Compiler *c, int k) {
  if (k < 0 || k >= c->nclasses || !c->nt) return 1;
  /* Synthetic local variable reads appended during codegen leave class-value
     uses unchanged; skip rebuilding over the whole table when only local reads
     were appended. */
  if (c->cls_value && c->cls_value_n == c->nclasses && c->cls_value_nodes < c->nt->count &&
      nt_appended_only_local_reads(c->nt, c->cls_value_nodes))
    c->cls_value_nodes = c->nt->count;
  if (c->cls_value && c->cls_nonval && c->cls_value_n == c->nclasses && c->cls_value_nodes < c->nt->count &&
      c->cls_value_retype_ver == c->nt->kind_retype_ver)
    cv_extend(c);
  if (!c->cls_value || c->cls_value_n != c->nclasses || c->cls_value_nodes != c->nt->count) cv_build(c);

  return c->cls_value[k];
}

/* ---- Class-method candidates by name ----
   The same question for class methods: a boxed receiver that may hold a Class
   dispatches `name` on the class tag, and three inference sites ask every
   class's chain for it at each call, every round (lobsters: 240M chain walks,
   #4965). Same memo, same stamps, same never-free invalidation; kept in its
   own table so the two lists never alias. */
static unsigned cc_gen_stamp; static int cc_nscopes_stamp, cc_nclasses_stamp; static unsigned cc_table_stamp;
static void cc_build(Compiler *c, const char *name, PolyCand **out, int *n_out) {
  PolyCand *v = NULL; int n = 0, cap = 0;
  /* (the classes that may answer, comp_chain_classes, where it knows them: every class of the program asked per
     name grew as the names times the classes) */
  int nmay = 0, *may = NULL, known = comp_chain_classes(c, name, 1, &may, &nmay);
  for (int q = 0; known ? q < nmay : q < c->nclasses; q++) {
    int k = known ? may[q] : q;
    int mi = comp_cmethod_in_chain(c, k, name, NULL);
    if (mi < 0) continue;
    SP_VEC_ENSURE(v, cap, n + 1, 8);
    v[n].cls = k; v[n].mi = mi; v[n].rdcls = -1; v[n].native = 0; n++;
  }
  free(may);
  *out = v; *n_out = n;
}
static void cc_refresh(Compiler *c) {
  if (cc_gen_stamp != sm_gen || cc_nscopes_stamp != c->nscopes || cc_nclasses_stamp != c->nclasses || cc_table_stamp != comp_table_gen) {
    for (int b = 0; b < PC_BUCKETS; b++) {
      for (struct pc_entry *o = cc_tab[b]; o; ) { struct pc_entry *nx = o->next; o->next = pc_retired; pc_retired = o; o = nx; }
      cc_tab[b] = NULL;
      for (struct pc_entry *o = pf_tab[b]; o; ) { struct pc_entry *nx = o->next; o->next = pc_retired; pc_retired = o; o = nx; }
      pf_tab[b] = NULL;
    }
    cc_gen_stamp = sm_gen; cc_nscopes_stamp = c->nscopes; cc_nclasses_stamp = c->nclasses; cc_table_stamp = comp_table_gen;
  }
}
const PolyCand *comp_cmethod_candidates(Compiler *c, const char *name, int *n) {
  if (!name) { *n = 0; return NULL; }
  /* (not the program: where the memo keeps the list, its stamps are all the list depends on, and a program-wide answer died with every write) */
  if (sm_frozen && !mv_n) IMEMO_DEP_STRUCT(); else IMEMO_DEP_GLOBAL();
  mtab_enter(c);
  struct pc_entry *e = NULL;
  if (!sm_frozen) {
    e = sp_xcalloc(1, sizeof *e);
    cc_build(c, name, &e->cands, &e->n);
    e->next = pc_retired; pc_retired = e;
  }
  else {
    cc_refresh(c);
    unsigned b = sp_strhash(name) % PC_BUCKETS;
    for (e = cc_tab[b]; e && !sp_streq(e->name, name); e = e->next) {}
    if (!e) {
      e = sp_xcalloc(1, sizeof *e);
      if (mv_n) {   /* see comp_poly_candidates */
        cc_build(c, name, &e->cands, &e->n);
        e->next = pc_retired; pc_retired = e;
      }
      else {
        e->name = sp_xstrdup(name);
        cc_build(c, name, &e->cands, &e->n);
        e->next = cc_tab[b]; cc_tab[b] = e;
      }
    }
  }
  mtab_leave(c);
  /* (each candidate's own scope too: its callers read the method's answer off it without a lookup) */
  if (imemo_dep_on && sm_frozen && !mv_n) for (int i = 0; i < e->n; i++) imemo_dep_scope(e->cands[i].mi);
  *n = e->n; return e->cands;
}

/* See compiler.h */
int comp_own_class_method_below(Compiler *c, int recv, int cid) {
  for (int k = 0; k < c->nclasses; k++)
    if ((k == cid || is_descendant(c, k, cid)) && call_answers(c, recv, k, "class", 0, NULL)) return 1;
  return 0;
}
/* See compiler.h */
int comp_self_class_root(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode || !nt_name_is(nt, recv, SYM_CLASS) ||
      nt_ref(nt, recv, "arguments") >= 0 || nt_ref(nt, recv, "block") >= 0) return -1;
  int self = nt_ref(nt, recv, "receiver");
  if (self < 0 || nt_kind(nt, self) != NK_SelfNode || nt_pass_flag(nt, self, NT_PF_IE_SELF) ||
      nt_int(nt, self, "ie_rself", 0)) return -1;
  const Scope *s = comp_scope_of(c, self);
  int k = s && !s->is_cmethod ? s->class_id : -1;
  if (k < 0 || k >= c->nclasses) return -1;
  const ClassInfo *ci = &c->classes[k];
  if (!ci->name || ci->is_singleton_of || ci->def_node < 0 || nt_kind(nt, ci->def_node) != NK_ClassNode ||
      is_builtin_class_name(ci->name) || is_builtin_exception_name(ci->name)) return -1;
  return comp_own_class_method_below(c, recv, k) ? -1 : k;
}

/* The class-method candidates of `name` among class `root` and those below
   it, in class order: what `self.class` in an instance method of root can
   hold. Kept in pf_tab under sg = 1 and a negative set number, so that K
   classes with such a call do not each walk the K classes of the name. */
static const PolyCand *cc_subtree(Compiler *c, int root, const char *name, int *n) {
  if (sm_frozen && !mv_n) IMEMO_DEP_STRUCT(); else IMEMO_DEP_GLOBAL();
  mtab_enter(c);
  struct pc_entry *e = NULL;
  int memo = sm_frozen && !mv_n, fi = -1 - root;
  unsigned b = (sp_strhash(name) * 31u + (unsigned)root) % PC_BUCKETS;
  if (memo) {
    cc_refresh(c);
    for (e = pf_tab[b]; e; e = e->next)
      if (e->sg == 1 && e->fi == fi && sp_streq(e->name, name)) break;
  }
  if (!e) {
    e = sp_xcalloc(1, sizeof *e);
    int nd = 0;
    const int *ds = comp_descendants(c, root, &nd);
    e->cands = sp_xmalloc(sizeof *e->cands * (size_t)(nd + 1));
    for (int q = 0, at = 0; q <= nd; q++) {
      int k = !at && (q == nd || ds[q] > root) ? (at = 1, root) : ds[q - at];
      int mi = comp_cmethod_in_chain(c, k, name, NULL);
      if (mi < 0) continue;
      e->cands[e->n].cls = k; e->cands[e->n].mi = mi;
      e->cands[e->n].rdcls = -1; e->cands[e->n].native = 0; e->n++;
    }
    if (memo) {
      e->name = sp_xstrdup(name); e->fi = fi; e->sg = 1;
      e->next = pf_tab[b]; pf_tab[b] = e;
    }
    else { e->next = pc_retired; pc_retired = e; }
  }
  mtab_leave(c);
  if (imemo_dep_on && memo) for (int i = 0; i < e->n; i++) imemo_dep_scope(e->cands[i].mi);
  *n = e->n; return e->cands;
}

/* The class-method candidates of `name` for the call `id`:
   comp_cmethod_candidates less the classes/modules the call's receiver never
   holds as a class value (cls_fact_excludes_class_value), in the same order.
   Memoized per (name, receiver set) in pf_tab under sg = 1; a receiver with no
   fact answers the full list itself. */
const PolyCand *comp_cmethod_candidates_at(Compiler *c, int id, const char *name, int *n) {
  int ncc = 0;
  int recv = id >= 0 ? nt_ref(c->nt, id, "receiver") : -1;
  int root = name ? comp_self_class_root(c, recv) : -1;
  if (root >= 0) return cc_subtree(c, root, name, n);
  const PolyCand *p = comp_cmethod_candidates(c, name, &ncc);
  int fi = cls_fact_idx(c, recv);
  if (fi <= 0) { *n = ncc; return p; }
  struct pc_entry *e = NULL;
  int memo = sm_frozen && !mv_n;
  if (memo) {
    unsigned b = (sp_strhash(name) * 31u + (unsigned)fi + 1u) % PC_BUCKETS;
    for (e = pf_tab[b]; e; e = e->next)
      if (e->sg == 1 && e->fi == fi && sp_streq(e->name, name)) { *n = e->n; return e->cands; }
    e = sp_xcalloc(1, sizeof *e);
    e->name = sp_xstrdup(name);
    e->fi = fi;
    e->sg = 1;
    e->next = pf_tab[b]; pf_tab[b] = e;
  }
  else {
    e = sp_xcalloc(1, sizeof *e);
    e->next = pc_retired; pc_retired = e;
  }
  e->cands = ncc ? sp_xmalloc(sizeof *e->cands * (size_t)ncc) : NULL;
  e->n = 0;
  int cr = comp_core_class(c, CORE_CLASS_REOPEN);
  for (int i = 0; i < ncc; i++) {
    int k = p[i].cls;
    if (k == cr || !cls_fact_excludes_class_value(c, recv, k))
      e->cands[e->n++] = p[i];
  }
  *n = e->n; return e->cands;
}

/* See compiler.h. Asked of nearly every call, so the answer is kept per call. shape sums the counters the candidates,
   the class facts and the class shape are stamped with: each only grows, so any change of one moves the sum. key is
   shape with the node table's edits, past which the call's name and facts are read again. */
static unsigned long fl_shape(const Compiler *c) {
  return 1 + (unsigned long)sm_gen + comp_table_gen + comp_class_shape_gen() + comp_vis_gen + (unsigned long)c->cls_pool_gen +
         ((unsigned long)c->nscopes << 32) + ((unsigned long)c->nclasses << 48);
}
int comp_facts_leave_name(Compiler *c, int id, int (*row)(const char *), int (*closed)(Compiler *, int, const char *)) {
  if (!c->cls_fact || id < 0) return 0;
  CompCaches *cc = comp_caches(c);
  int memo = sm_frozen && !mv_n;
  unsigned long shape = fl_shape(c), key = shape + c->nt->edits;
  FactsLeft *e = memo && id < cc->fl.cap ? &cc->fl.tab[id] : NULL;
  if (e && e->key == key) {
    if (e->fi > 0) IMEMO_DEP_STRUCT();   /* (which classes have the name, not what their methods answer) */
    return e->left;
  }
  const char *name = nt_kind(c->nt, id) == NK_CallNode ? nt_str(c->nt, id, "name") : NULL;
  /* (a name outside the table is never left: nothing the answer depends on) */
  if (e && e->fi < 0 && e->name == name) { e->key = key; return 0; }
  int fi = !name ? 0 : row(name) < 0 ? -1 : cls_fact_idx(c, nt_ref(c->nt, id, "receiver")), left = 0;
  if (fi > 0) { if (memo) IMEMO_DEP_STRUCT(); else IMEMO_DEP_GLOBAL(); }
  if (fi > 0 && e && e->shape == shape && e->name == name && e->fi == fi) { e->key = key; return e->left; }
  if (fi > 0) {
    int on = imemo_dep_on, n = 0;
    imemo_dep_on = 0;
    comp_poly_candidates(c, name, &n);
    if (n) {
      comp_poly_candidates_at(c, id, name, &n);
      if (!n) comp_cmethod_candidates_at(c, id, name, &n);
      left = !n && !closed(c, id, name);
    }
    imemo_dep_on = on;
  }
  if (memo) {
    if (id >= cc->fl.cap) {
      int cap = id + id / 4 + 1024;
      cc->fl.tab = sp_xrealloc(cc->fl.tab, sizeof *cc->fl.tab * (size_t)cap);
      memset(cc->fl.tab + cc->fl.cap, 0, sizeof *cc->fl.tab * (size_t)(cap - cc->fl.cap));
      cc->fl.cap = cap;
    }
    cc->fl.tab[id] = (FactsLeft){ key, shape, name, fi, left };
  }
  return left;
}

/* The same name memo also holds whether each class has a descendant with
   its own definition. Reader-slot queries need this fact across call sites,
   not another descendant walk per representation query. The candidate memo's
   stamps invalidate it too; a temporarily moved scope must answer fresh. */
int comp_method_overridden(Compiler *c, int cid, const char *name, int cmeth) {
  if (cid < 0 || cid >= c->nclasses || !name) return 0;
  struct pc_entry *memo = !cmeth && !mv_n ? pc_memo(c, name) : NULL;
  if (memo) {
    if (!memo->overridden) {
      memo->overridden = sp_xcalloc((size_t)c->nclasses,
                                    sizeof *memo->overridden);
    }
    if (memo->overridden[cid]) return memo->overridden[cid] == 2;
  }
  int nd = 0, overridden = 0;
  const int *ds = comp_descendants(c, cid, &nd);
  for (int i = 0; i < nd; i++) {
    int k = ds[i];
    if (k == cid) continue;
    if (!sp_streq(cmeth ? comp_resolve_cm_alias_at(c, k, name, NULL) : comp_resolve_alias(c, k, name), name) ||
        call_target(c, -1, k, name, CT_OWN | (cmeth ? CT_CMETHOD : 0), NULL) >= 0) {
      overridden = 1;
      break;
    }
  }
  if (memo) memo->overridden[cid] = overridden ? 2 : 1;
  return overridden;
}

/* ---- Descendants of a class ----
   Five passes ask "which classes descend from X" by walking every class's
   parent chain, for every call node they visit, every fixpoint round:
   (call nodes x classes x chain depth). Parent links are set once, by
   resolve_parents, and never after, so the answer is fixed from there on;
   it is computed once per class -- every proper descendant, in ascending
   order, the order the loops it replaces visited them in -- and rebuilt
   when the class count changes, and once when resolve_parents has linked
   the parents (comp_descendants_reset). */
static int **desc_lists; static int *desc_counts; static int desc_nclasses = -1;
/* (each class's subclasses by its parent link, made with the lists: a
   list is the walk down them, sorted, where it read every class's chain) */
static int *desc_kid_first, *desc_kid_next;
const int *comp_descendants(Compiler *c, int cid, int *n) {
  if (cid < 0 || cid >= c->nclasses) { *n = 0; return NULL; }
  if (desc_nclasses != c->nclasses) {
    for (int i = 0; i < desc_nclasses; i++) free(desc_lists[i]);
    free(desc_lists); free(desc_counts); free(desc_kid_first); free(desc_kid_next);
    desc_lists = sp_xcalloc((size_t)c->nclasses, sizeof *desc_lists);
    desc_counts = sp_xcalloc((size_t)c->nclasses, sizeof *desc_counts);
    desc_kid_first = sp_xmalloc(sizeof(int) * (size_t)c->nclasses);
    desc_kid_next = sp_xmalloc(sizeof(int) * (size_t)c->nclasses);
    for (int k = 0; k < c->nclasses; k++) desc_kid_first[k] = desc_kid_next[k] = -1;
    for (int k = c->nclasses - 1; k >= 0; k--) {
      int p = c->classes[k].parent;
      if (p >= 0 && p < c->nclasses && p != k) { desc_kid_next[k] = desc_kid_first[p]; desc_kid_first[p] = k; }
    }
    desc_nclasses = c->nclasses;
  }
  if (!desc_lists[cid]) {
    int *v = NULL, cnt = 0, cap = 0;
    for (int k = desc_kid_first[cid]; k >= 0; k = desc_kid_next[k]) {
      SP_VEC_ENSURE(v, cap, cnt + 1, 8);
      v[cnt++] = k;
    }
    for (int i = 0; i < cnt && cnt <= c->nclasses; i++)
      for (int k = desc_kid_first[v[i]]; k >= 0; k = desc_kid_next[k]) {
        SP_VEC_ENSURE(v, cap, cnt + 1, 8);
        v[cnt++] = k;
      }
    if (cnt > 1) qsort(v, (size_t)cnt, sizeof *v, sp_int_cmp);
    if (!v) v = sp_xmalloc(sizeof *v);   /* a non-NULL sentinel for "computed, empty" */
    desc_lists[cid] = v; desc_counts[cid] = cnt;
  }
  *n = desc_counts[cid]; return desc_lists[cid];
}
/* Does no class inherit from class cid? A reopened builtin class (Object,
   Exception, Array ...) never is one: its subclasses' parent links do not
   name it (a class under Object has parent -1, `E < StandardError` names a
   builtin, and builtins are not classes of the program), so a scan of the
   parents cannot show them. */
int comp_class_is_leaf(Compiler *c, int cid) {
  const char *nm = c->classes[cid].name;
  if (is_builtin_class_name(nm) || is_builtin_exception_name(nm)) return 0;
  for (int j = 0; j < c->nclasses; j++) if (c->classes[j].parent == cid) return 0;
  return 1;
}
/* The builtin class id of reopened builtin k whose class value a value
   answers (`[1].class`), 0 for a class that has none or whose values are
   named otherwise (a module, an exception, an IO). Such a class value is
   named by the reopening's own class index, as the constant `Array` is: the
   compiler writes the index (cv_builtin_class_index), and the generated
   sp_cls_reopen maps the id the runtime finds to it. */
int cv_reopen_builtin_id(Compiler *c, int k) {
  const char *nm = c->classes[k].name;
  if (!is_builtin_reopen(nm) || is_builtin_exception_name(nm) || io_family_name(nm) ||
      comp_class_is_module(c, &c->classes[k])) return 0;
  return builtin_class_id(nm);
}
/* Does the program reopen a builtin whose class value is named by the
   reopening's index: the generated sp_cls_reopen then maps the builtin's id
   to it */
int comp_reopens_cv_builtin(Compiler *c) {
  for (int k = 0; k < c->nclasses; k++) if (cv_reopen_builtin_id(c, k)) return 1;
  return 0;
}
/* ...and the other way: the class index that names builtin class `name`'s
   class value, -1 when the program does not reopen it and the value carries
   the builtin's id and name */
int cv_builtin_class_index(Compiler *c, const char *name) {
  int k = comp_builtin_class_named(c, name);
  return k >= 0 && sp_streq(c->classes[k].name, name) && cv_reopen_builtin_id(c, k) ? k : -1;
}
/* ...and the id a class value of builtin `name` carries: that index, else
   the builtin's own id */
int cv_builtin_class_id(Compiler *c, const char *name) {
  int k = cv_builtin_class_index(c, name);
  return k >= 0 ? k : builtin_class_id(name);
}
/* Does a class-value switch give class k an arm: every class but a reopened
   builtin that carries no class value id. A reopened exception class's
   value carries the reopening's index (the constant's, and the one
   sp_exc_user_cls_id gives a raised exception's class), so it has one. */
int comp_cv_arm_class(Compiler *c, int k) {
  const char *nm = c->classes[k].name;
  return !is_builtin_reopen(nm) || cv_reopen_builtin_id(c, k) != 0 ||
         (is_builtin_exception_name(nm) && !comp_class_is_module(c, &c->classes[k]));
}
/* Does `K[..]` on class k build an instance of it from the arguments: a
   Struct or Data class, an Array or Hash subclass (not a String or Time one) */
int comp_class_builds_by_aref(Compiler *c, int k) {
  ClassInfo *ci = &c->classes[k];
  return ci->is_struct || ci->is_data || (comp_ary_root(c, k) >= 0 && !ci->ary_str && !ci->ary_time && !ci->ary_range);
}
void comp_descendants_reset(void) {
  for (int i = 0; i < desc_nclasses; i++) free(desc_lists[i]);
  free(desc_lists); free(desc_counts); free(desc_kid_first); free(desc_kid_next);
  desc_lists = NULL; desc_counts = NULL; desc_kid_first = NULL; desc_kid_next = NULL;
  desc_nclasses = -1;
}

/* The scope node_id is in. A node a desugar appended is past the per-node
   arrays until comp_grow_node_arrays runs, and is in scope 0 there, as the
   grown entry would say: bounded by the table's count, the read went past
   the end of nscope (desugar_value_callable_forwards asks of the receivers
   of calls appended since). */
static int scope_index_of_node(const Compiler *c, int node_id) {
  if (node_id < 0 || node_id >= c->node_cap || !c->nscope) return 0;
  int idx = c->nscope[node_id];
  return idx >= 0 && idx < c->nscopes ? idx : 0;
}

Scope *comp_scope_of(Compiler *c, int node_id) {
  int idx = scope_index_of_node(c, node_id);
  IMEMO_DEP_SCOPE(idx);
  return &c->scopes[idx];
}

int comp_is_local_write(NodeKind k) {
  return nt_is_lvar_write_kind(k);
}
static int comp_chain_alloc(int **head, int **next, int nb, int n, int *built) {
  *head = sp_xmalloc((size_t)nb * sizeof(int));
  *next = sp_xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int));
  if (*head && *next) return 1;
  free(*head); free(*next);
  *head = *next = NULL;
  *built = 0;
  return 0;
}
static const NodeKind lvw_kinds[5] = {
  NK_LocalVariableWriteNode, NK_LocalVariableTargetNode,
  NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode,
  NK_LocalVariableOperatorWriteNode
};
static unsigned lvws_bucket_sc(const char *wn, int sc, int nb) {
  return (sp_strhash(wn) ^ (unsigned)sc * 2654435761u) & (unsigned)(nb - 1);
}
static unsigned lvw_bucket(Compiler *c, int w, const char *wn, int by_scope, int nb) {
  if (by_scope) return lvws_bucket_sc(wn, scope_index_of_node(c, w), nb);
  return sp_strhash(wn) & (unsigned)(nb - 1);
}
/* The by-scope index lists each write with the scope it was bucketed under:
   a write may be stamped with another scope after it was listed (a hoist
   appends its write, asks, then stamps the nodes it made), and a lookup by
   the new one would miss it. The stamp comes within the step that made the
   write, before many more are made: an ask compares the scopes of the
   writes listed last, this many, and a lookup stays a bucket's chain where
   a compare of every write would have grown with the program. */
#define LVWS_WATCH 2048
static void lvws_note(Compiler *c, int w) {
  if (c->lvws.nws + 1 > c->lvws.ws_cap) {
    c->lvws.ws_cap = c->lvws.ws_cap ? c->lvws.ws_cap * 2 : 1024;
    c->lvws.ws = sp_xrealloc(c->lvws.ws, sizeof(int) * (size_t)c->lvws.ws_cap);
    c->lvws.ws_sc = sp_xrealloc(c->lvws.ws_sc, sizeof(int) * (size_t)c->lvws.ws_cap);
  }
  c->lvws.ws[c->lvws.nws] = w; c->lvws.ws_sc[c->lvws.nws++] = scope_index_of_node(c, w);
}
/* The count the two indexes of the writes cover between them, once the one
   being built or extended covers `n`: a write named or retyped at or past it
   is in neither. */
static int lvw_edit_mark_for(const Compiler *c, int by_scope, int n) {
  int other = by_scope ? (c->lvw.built ? c->lvw.count : 0) : (c->lvws.built ? c->lvws.count : 0);
  return n > other ? n : other;
}
static void lvw_build_common(Compiler *c, int by_scope) {
  const NodeTable *nt = c->nt;
  const int *arr[5];
  int len[5], pos[5] = {0}, total = 0;
  for (int k = 0; k < 5; k++) { arr[k] = nt_nodes_of_kind(nt, lvw_kinds[k], &len[k]); total += len[k]; }
  int n = nt->count;
  int nb = 16;
  while (nb < total * 2 && nb < (1 << 22)) nb <<= 1;
  int **headp = by_scope ? &c->lvws.head : &c->lvw.head;
  int **nextp = by_scope ? &c->lvws.next : &c->lvw.next;
  int *builtp = by_scope ? &c->lvws.built : &c->lvw.built;
  free(*headp); free(*nextp);
  if (!comp_chain_alloc(headp, nextp, nb, n, builtp)) return;
  int *head = *headp, *next = *nextp, nw = 0;
  if (by_scope) c->lvws.nws = 0;
  memset(head, -1, sizeof(int) * (size_t)nb);
  memset(next, -1, sizeof(int) * (size_t)(n > 0 ? n : 1));
  /* Merge the 5 sorted kind lists in ascending node order to preserve exact bucket chain order. */
  for (;;) {
    int best_k = -1, w = 0;
    for (int k = 0; k < 5; k++) {
      if (pos[k] < len[k] && (best_k < 0 || arr[k][pos[k]] < w)) { best_k = k; w = arr[k][pos[k]]; }
    }
    if (best_k < 0) break;
    pos[best_k]++;
    const char *wn = nt_str(nt, w, "name");
    if (!wn) continue;
    unsigned b = lvw_bucket(c, w, wn, by_scope, nb);
    next[w] = head[b];
    head[b] = w;
    nw++;
    if (by_scope) lvws_note(c, w);
  }
  ((NodeTable *)nt)->lvw_edit_mark = lvw_edit_mark_for(c, by_scope, n);
  if (by_scope) {
    c->lvws.nbuckets = nb;
    c->lvws.count = n;
    c->lvws.nwrites = nw;
    c->lvws.edit_ver = nt->lvw_edit_ver;
    c->lvws.version = nt->lvw_ver;
    c->lvws.rewrites = c->nscope_rewrites;
    c->lvws.built = 1;
  } else {
    c->lvw.nbuckets = nb;
    c->lvw.count = n;
    c->lvw.nwrites = nw;
    c->lvw.edit_ver = nt->lvw_edit_ver;
    c->lvw.version = nt->lvw_ver;
    c->lvw.built = 1;
  }
}
/* The writes appended since the index was built, added to its chains
   where no write it holds changed (nt->lvw_edit_ver): a pass that hoists a
   value into a local per site appended one write per site and had the
   whole index rebuilt at its next question. Added in ascending order at
   their buckets' heads, the chains read as a rebuild's (descending ids).
   Answers 0, for a rebuild, where the table was cut back or the chains
   would hold more writes than there are buckets. */
static int lvw_extend_common(Compiler *c, int by_scope) {
  const NodeTable *nt = c->nt;
  int *head = by_scope ? c->lvws.head : c->lvw.head;
  int **nextp = by_scope ? &c->lvws.next : &c->lvw.next;
  int nb = by_scope ? c->lvws.nbuckets : c->lvw.nbuckets;
  int n0 = by_scope ? c->lvws.count : c->lvw.count, n1 = nt->count;
  int nw = by_scope ? c->lvws.nwrites : c->lvw.nwrites;
  if (!head || !*nextp || n1 < n0) return 0;
  const int *arr[5];
  int len[5], pos[5], added = 0;
  for (int k = 0; k < 5; k++) {
    arr[k] = nt_nodes_of_kind(nt, lvw_kinds[k], &len[k]);
    int lo = 0, hi = len[k];   /* the first id at or past n0 */
    while (lo < hi) { int mid = lo + (hi - lo) / 2; if (arr[k][mid] < n0) lo = mid + 1; else hi = mid; }
    pos[k] = lo; added += len[k] - lo;
  }
  if (nw + added > nb) return 0;   /* (the build sizes the buckets at twice the writes: as many again fit) */
  if (n1 > n0) {
    int *next = sp_xrealloc(*nextp, sizeof(int) * (size_t)n1);
    for (int i = n0; i < n1; i++) next[i] = -1;
    *nextp = next;
  }
  int *next = *nextp;
  for (;;) {
    int best_k = -1, w = 0;
    for (int k = 0; k < 5; k++) {
      if (pos[k] < len[k] && (best_k < 0 || arr[k][pos[k]] < w)) { best_k = k; w = arr[k][pos[k]]; }
    }
    if (best_k < 0) break;
    pos[best_k]++;
    const char *wn = nt_str(nt, w, "name");
    if (!wn) continue;
    unsigned b = lvw_bucket(c, w, wn, by_scope, nb);
    next[w] = head[b];
    head[b] = w;
    nw++;
    if (by_scope) lvws_note(c, w);
  }
  ((NodeTable *)nt)->lvw_edit_mark = lvw_edit_mark_for(c, by_scope, n1);
  if (by_scope) { c->lvws.count = n1; c->lvws.nwrites = nw; c->lvws.version = nt->lvw_ver; }
  else { c->lvw.count = n1; c->lvw.nwrites = nw; c->lvw.version = nt->lvw_ver; }
  return 1;
}
static void lvw_build(Compiler *c) { lvw_build_common(c, 0); }
int comp_lvw_first(Compiler *c, const char *name) {
  if (!c->lvw.built || c->lvw.version != c->nt->lvw_ver) {
    if (!c->lvw.built || c->lvw.edit_ver != c->nt->lvw_edit_ver || !lvw_extend_common(c, 0)) lvw_build(c);
  }
  if (!c->lvw.built) return -1;
  return c->lvw.head[sp_strhash(name) & (unsigned)(c->lvw.nbuckets - 1)];
}
int comp_lvw_next(const Compiler *c, int w) {
  return (w >= 0 && w < c->lvw.count) ? c->lvw.next[w] : -1;
}

/* The (scope, name)-keyed sibling of the index above. Machine-generated
   programs reuse a handful of local names across thousands of scopes, so the
   name-keyed chain degenerates to a near-full walk for the common names; the
   scope-salted bucket keeps each chain the handful of writes the caller is
   actually after. Chains still carry hash collisions: callers keep their
   name/scope filters. */
static void lvws_build(Compiler *c) { lvw_build_common(c, 1); }
/* A write listed last (LVWS_WATCH) whose scope is not the one it was
   bucketed under: moved to its scope's chain, at its place in the descending
   ids, as a rebuild lists it. One not found where it was listed: the index is
   rebuilt. */
static void lvws_resettle(Compiler *c) {
  int nb = c->lvws.nbuckets, *head = c->lvws.head, *next = c->lvws.next;
  for (int i = c->lvws.nws > LVWS_WATCH ? c->lvws.nws - LVWS_WATCH : 0; i < c->lvws.nws; i++) {
    int w = c->lvws.ws[i], sc = scope_index_of_node(c, w);
    if (sc == c->lvws.ws_sc[i]) continue;
    const char *wn = nt_str(c->nt, w, "name");
    int *p = wn ? &head[lvws_bucket_sc(wn, c->lvws.ws_sc[i], nb)] : NULL, found = 0;
    while (p && *p >= 0) { if (*p == w) { *p = next[w]; found = 1; break; } p = &next[*p]; }
    if (!found) { c->nscope_rewrites++; return; }
    p = &head[lvws_bucket_sc(wn, sc, nb)];
    while (*p >= 0 && *p > w) p = &next[*p];
    next[w] = *p; *p = w;
    c->lvws.ws_sc[i] = sc;
  }
}
int comp_lvw_first_sc(Compiler *c, int scope_idx, const char *name) {
  if (c->lvws.built && c->lvws.nws) lvws_resettle(c);
  if (!c->lvws.built || c->lvws.version != c->nt->lvw_ver || c->lvws.rewrites != c->nscope_rewrites) {
    if (!c->lvws.built || c->lvws.edit_ver != c->nt->lvw_edit_ver || c->lvws.rewrites != c->nscope_rewrites ||
        !lvw_extend_common(c, 1)) lvws_build(c);
  }
  if (!c->lvws.built) return -1;
  unsigned b = (sp_strhash(name) ^ ((unsigned)scope_idx * 2654435761u)) & (unsigned)(c->lvws.nbuckets - 1);
  return c->lvws.head[b];
}
int comp_lvw_next_sc(const Compiler *c, int w) {
  return (w >= 0 && w < c->lvws.count) ? c->lvws.next[w] : -1;
}
/* The writes of `name` in scope `scope_idx` that carry a value: the plain,
   `||=`, `&&=` and operator writes, one iterator over comp_lvw_first_sc's
   chain. A LocalVariableTargetNode is no such write: it binds a name without
   a value of its own (a multiple assignment's target, a `for` index, a
   `rescue =>`, a pattern capture), and the callers return, refuse or widen
   on the value a write holds. The chain also holds the other names of the
   bucket and the writes the scope table homes elsewhere; those are skipped
   here. */
static int lvw_valued_from(Compiler *c, int w, int scope_idx, const char *name) {
  if (scope_idx < 0 || scope_idx >= c->nscopes) return -1;
  for (; w >= 0; w = comp_lvw_next_sc(c, w)) {
    NodeKind k = nt_kind(c->nt, w);
    if (!comp_is_local_write(k) || k == NK_LocalVariableTargetNode) continue;
    const char *wn = nt_str(c->nt, w, "name");
    if (!wn || !sp_streq(wn, name)) continue;
    if (comp_scope_of(c, w) == &c->scopes[scope_idx]) return w;
  }
  return -1;
}
int comp_lvw_first_valued(Compiler *c, int scope_idx, const char *name) {
  return lvw_valued_from(c, comp_lvw_first_sc(c, scope_idx, name), scope_idx, name);
}
int comp_lvw_next_valued(Compiler *c, int w, int scope_idx, const char *name) {
  return lvw_valued_from(c, comp_lvw_next_sc(c, w), scope_idx, name);
}
/* Does scope scope_idx write the local `name`? A non-empty chain alone
   does not say: the other names in it are hash collisions. */
int comp_lvw_any_sc(Compiler *c, int scope_idx, const char *name) {
  for (int w = comp_lvw_first_sc(c, scope_idx, name); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(c->nt, w, "name");
    if (c->nscope[w] == scope_idx && wn && sp_streq(wn, name)) return 1;
  }
  return 0;
}

/* Every CallNode in a scope, chained. The strbuf shape checks walked the
   whole node table per candidate local to find the calls of one scope; this
   walks them once. */
static void scall_build(Compiler *c) {
  free(c->scall.head); free(c->scall.next);
  int n = c->nt->count;
  int ns = c->nscopes > 0 ? c->nscopes : 1;
  if (!comp_chain_alloc(&c->scall.head, &c->scall.next, ns, n, &c->scall.built)) return;
  c->scall.nscopes = ns;
  c->scall.count = n;
  memset(c->scall.head, -1, sizeof(int) * (size_t)ns);
  memset(c->scall.next, -1, sizeof(int) * (size_t)(n > 0 ? n : 1));
  int nc = 0;
  const int *calls = nt_nodes_of_kind(c->nt, NK_CallNode, &nc);
  for (int i = nc - 1; i >= 0; i--) {   /* reverse: chains run in node order */
    int u = calls[i];
    int si = c->nscope ? c->nscope[u] : 0;
    if (si < 0 || si >= ns) si = 0;
    c->scall.next[u] = c->scall.head[si];
    c->scall.head[si] = u;
  }
  c->scall.version = nt_kind_gen(c->nt, NK_CallNode);
  c->scall.rewrites = c->nscope_rewrites;
  c->scall.built = 1;
}
int comp_scall_first(Compiler *c, int scope_idx) {
  unsigned kg = nt_kind_gen(c->nt, NK_CallNode);
  if (!c->scall.built || c->scall.version != kg || c->scall.rewrites != c->nscope_rewrites ||
      c->scall.nscopes < c->nscopes) scall_build(c);
  if (!c->scall.built || scope_idx < 0 || scope_idx >= c->scall.nscopes) return -1;
  return c->scall.head[scope_idx];
}
int comp_scall_next(const Compiler *c, int u) {
  return (u >= 0 && u < c->scall.count) ? c->scall.next[u] : -1;
}

/* Every CallNode with a literal block, chained by the scope its block's
   parameters live in (comp_scope_of of the block). A block parameter's
   source walk looked at every CallNode of the program per parameter; this
   walks them once. */
static void bcall_build(Compiler *c) {
  free(c->bcall.head); free(c->bcall.next);
  const NodeTable *nt = c->nt;
  int n = nt->count;
  int ns = c->nscopes > 0 ? c->nscopes : 1;
  if (!comp_chain_alloc(&c->bcall.head, &c->bcall.next, ns, n, &c->bcall.built)) return;
  c->bcall.nscopes = ns;
  c->bcall.count = n;
  memset(c->bcall.head, -1, sizeof(int) * (size_t)ns);
  memset(c->bcall.next, -1, sizeof(int) * (size_t)(n > 0 ? n : 1));
  int nc = 0;
  const int *calls = nt_nodes_of_kind(nt, NK_CallNode, &nc);
  for (int i = nc - 1; i >= 0; i--) {   /* reverse: chains run in node order */
    int u = calls[i];
    int blk = nt_ref(nt, u, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    int si = (int)(comp_scope_of(c, blk) - c->scopes);
    if (si < 0 || si >= ns) continue;
    c->bcall.next[u] = c->bcall.head[si];
    c->bcall.head[si] = u;
  }
  c->bcall.version = nt->version;
  c->bcall.built = 1;
}
int comp_bcall_first(Compiler *c, int scope_idx) {
  if (!c->bcall.built || c->bcall.version != c->nt->version || c->bcall.count != c->nt->count ||
      c->bcall.nscopes < c->nscopes) bcall_build(c);
  if (!c->bcall.built || scope_idx < 0 || scope_idx >= c->bcall.nscopes) return -1;
  return c->bcall.head[scope_idx];
}

/* Every ReturnNode, chained by the scope it is in (comp_scope_of), in node
   order. The values a method answers through `return` were found by a
   walk over every ReturnNode of the program per method asked about. */
static void ret_build(Compiler *c) {
  free(c->ret_ix.head); free(c->ret_ix.next);
  const NodeTable *nt = c->nt;
  int n = nt->count;
  int ns = c->nscopes > 0 ? c->nscopes : 1;
  if (!comp_chain_alloc(&c->ret_ix.head, &c->ret_ix.next, ns, n, &c->ret_ix.built)) return;
  c->ret_ix.nscopes = ns;
  c->ret_ix.count = n;
  memset(c->ret_ix.head, -1, sizeof(int) * (size_t)ns);
  memset(c->ret_ix.next, -1, sizeof(int) * (size_t)(n > 0 ? n : 1));
  int nr = 0;
  const int *rets = nt_nodes_of_kind(nt, NK_ReturnNode, &nr);
  for (int i = nr - 1; i >= 0; i--) {   /* reverse: chains run in node order */
    int u = rets[i];
    int si = scope_index_of_node(c, u);
    if (si < 0 || si >= ns) continue;
    c->ret_ix.next[u] = c->ret_ix.head[si];
    c->ret_ix.head[si] = u;
  }
  c->ret_ix.version = nt_kind_gen(nt, NK_ReturnNode);
  c->ret_ix.rewrites = c->nscope_rewrites;
  c->ret_ix.built = 1;
}
int comp_ret_first(Compiler *c, int scope_idx) {
  unsigned kg = nt_kind_gen(c->nt, NK_ReturnNode);
  if (!c->ret_ix.built || c->ret_ix.version != kg || c->ret_ix.rewrites != c->nscope_rewrites ||
      c->ret_ix.nscopes < c->nscopes) ret_build(c);
  if (!c->ret_ix.built || scope_idx < 0 || scope_idx >= c->ret_ix.nscopes) return -1;
  return c->ret_ix.head[scope_idx];
}
int comp_ret_next(const Compiler *c, int u) {
  return (u >= 0 && u < c->ret_ix.count) ? c->ret_ix.next[u] : -1;
}

/* Every YieldNode, chained by the scope it is in, in node order. Whether a
   method yields a container was answered by a walk over every YieldNode of
   the program per call asked about. */
static void yield_build(Compiler *c) {
  free(c->yield_ix.head); free(c->yield_ix.next);
  const NodeTable *nt = c->nt;
  int n = nt->count;
  int ns = c->nscopes > 0 ? c->nscopes : 1;
  if (!comp_chain_alloc(&c->yield_ix.head, &c->yield_ix.next, ns, n, &c->yield_ix.built)) return;
  c->yield_ix.nscopes = ns;
  c->yield_ix.count = n;
  memset(c->yield_ix.head, -1, sizeof(int) * (size_t)ns);
  memset(c->yield_ix.next, -1, sizeof(int) * (size_t)(n > 0 ? n : 1));
  int ny = 0;
  const int *ys = nt_nodes_of_kind(nt, NK_YieldNode, &ny);
  for (int i = ny - 1; i >= 0; i--) {   /* reverse: chains run in node order */
    int u = ys[i];
    int si = scope_index_of_node(c, u);
    if (si < 0 || si >= ns) continue;
    c->yield_ix.next[u] = c->yield_ix.head[si];
    c->yield_ix.head[si] = u;
  }
  c->yield_ix.version = nt_kind_gen(nt, NK_YieldNode);
  c->yield_ix.rewrites = c->nscope_rewrites;
  c->yield_ix.built = 1;
}
int comp_yield_first(Compiler *c, int scope_idx) {
  unsigned kg = nt_kind_gen(c->nt, NK_YieldNode);
  if (!c->yield_ix.built || c->yield_ix.version != kg || c->yield_ix.rewrites != c->nscope_rewrites ||
      c->yield_ix.nscopes < c->nscopes) yield_build(c);
  if (!c->yield_ix.built || scope_idx < 0 || scope_idx >= c->yield_ix.nscopes) return -1;
  return c->yield_ix.head[scope_idx];
}
int comp_yield_next(const Compiler *c, int u) {
  return (u >= 0 && u < c->yield_ix.count) ? c->yield_ix.next[u] : -1;
}

/* The PRES_* facts of ivar name `ivn` (c->pres.names); comp_pres_note adds
   to them. */
int comp_pres_flags(const Compiler *c, const char *ivn) {
  int every = c->pres.removes_any ? PRES_REMOVED : 0;
  for (int i = 0; ivn && i < c->pres.n; i++)
    if (sp_streq(c->pres.names[i], ivn)) return c->pres.flags[i] | every;
  return every;
}
void comp_pres_note(Compiler *c, const char *ivn, int flag) {
  if (!ivn) return;
  for (int i = 0; i < c->pres.n; i++)
    if (sp_streq(c->pres.names[i], ivn)) { c->pres.flags[i] |= (unsigned char)flag; return; }
  if (c->pres.n == c->pres.cap) {
    c->pres.cap = c->pres.cap ? c->pres.cap * 2 : 8;
    c->pres.names = sp_xrealloc(c->pres.names,
                                sizeof(char *) * (size_t)c->pres.cap);
    c->pres.flags = sp_xrealloc(c->pres.flags, (size_t)c->pres.cap);
  }
  c->pres.names[c->pres.n] = sp_xstrdup(ivn);
  c->pres.flags[c->pres.n++] = (unsigned char)flag;
}

/* The owning class of an ivar READ/WRITE node under the same storage rules
   the emitters use (instance method -> class, top-level -> Toplevel; class
   methods / instance_eval contexts return -1). */
int comp_ivar_owner(Compiler *c, int node) {
  int cid;
  return holder_ivar_side(c, node, &cid) ? cid : -1;
}

/* A site's read kind, name and key. Locals use their scope and instance
   variables use their owning class. Globals resolve aliases. Globals,
   constants and class variables use key -1. Returns 0 for other nodes. */
static int vsite_key(Compiler *c, int v, NodeKind *kind, const char **name, int *key) {
  const NodeTable *nt = c->nt;
  const char *nm = v >= 0 ? key_name(c, v) : NULL;
  if (!nm) return 0;
  uint32_t t = nt_kind_traits(nt_kind(nt, v));
  if (!(t & (NTK_READ | NTK_PLAIN_W | NTK_LOGICAL_W))) return 0;
  if (t & NTK_LOCAL) {
    Scope *s = comp_scope_of(c, v);
    *kind = NK_LocalVariableReadNode; *name = nm; *key = s ? (int)(s - c->scopes) : -1;
    return s != NULL;
  }
  if (t & NTK_IVAR) {
    *kind = NK_InstanceVariableReadNode; *name = nm; *key = comp_ivar_owner(c, v);
    return *key >= 0;
  }
  if (t & NTK_GVAR) {
    *kind = NK_GlobalVariableReadNode; *name = comp_resolve_gvar(c, nm + 1); *key = -1;
    return *name != NULL;
  }
  if (t & NTK_CONST) {
    *kind = NK_ConstantReadNode; *name = const_key_at(c, v); *key = -1;
    return 1;
  }
  if (t & NTK_CVAR) {
    *kind = NK_ClassVariableReadNode; *name = nm; *key = -1;
    return 1;
  }
  return 0;
}
static unsigned vsite_hash(VsKind k, NodeKind kind, const char *name, int key) {
  return sp_strhash(name) ^ ((unsigned)kind * 0x9e3779b1u) ^ ((unsigned)(key + 1) * 2654435761u) ^
         ((unsigned)(k + 1) * 0x85ebca6bu);
}
static int vsite_is_store(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  return (t & (NTK_VAR_SLOT | NTK_CONST)) != 0 && (t & (NTK_PLAIN_W | NTK_LOGICAL_W)) != 0;
}
static int vsite_is_read(const NodeTable *nt, int n) {
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
  return k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode || k == NK_GlobalVariableReadNode;
}

/* A new entry, not yet in the chain of its bucket *b; -1 where var has no key */
static int vsite_new(Compiler *c, VsKind k, int site, int var, unsigned *b) {
  NodeKind vk; const char *vn; int key;
  if (!vsite_key(c, var, &vk, &vn, &key)) return -1;
  if (c->vs.count == c->vs.cap) {
    c->vs.cap = c->vs.cap ? c->vs.cap * 2 : 256;
    c->vs.site = sp_xrealloc(c->vs.site, sizeof(int) * (size_t)c->vs.cap);
    c->vs.var = sp_xrealloc(c->vs.var, sizeof(int) * (size_t)c->vs.cap);
    c->vs.next = sp_xrealloc(c->vs.next, sizeof(int) * (size_t)c->vs.cap);
    c->vs.kind = sp_xrealloc(c->vs.kind, (size_t)c->vs.cap);
  }
  int e = c->vs.count++;
  *b = vsite_hash(k, vk, vn, key) & (unsigned)(c->vs.nbuckets - 1);
  c->vs.kind[e] = (unsigned char)k;
  c->vs.site[e] = site;
  c->vs.var[e] = var;
  return e;
}
/* Variable-site chains: for each variable the String refusals name, the
   nodes that read it (VS_READ), write it (VS_WRITE, `x = v`; VS_STORE, any
   `=`, `||=` or `&&=`, a class variable's and a constant's too), call a String
   mutator on it (VS_MUT: the call, also through the calls that answer their
   receiver, `x.to_s << y`) or call any method on it (VS_RECV: the call whose
   receiver it is) or put elements in the container it holds (VS_FILL), one
   entry per (kind, site), chained by (kind, variable)
   in node order. The refusals asked each of those by walking a
   node kind per candidate. Beside the chains, a per-node lookup the same
   walk fills: the call whose receiver a node is (comp_recv_parent). Chains
   carry hash collisions: callers keep their kind/name/key filters
   (comp_vsite_var is the read or write naming an entry's variable).
   Revalidated against nt->version, the scope index's generation and the
   Toplevel class an ivar may key on, as the mutation tables are; while the
   scope index is not frozen each question rebuilds. */
static void vsite_add(Compiler *c, VsKind k, int site, int var) {
  unsigned b;
  int e = vsite_new(c, k, site, var, &b);
  if (e < 0) return;
  c->vs.next[e] = c->vs.head[b];
  c->vs.head[b] = e;
  if (c->vs.tail[b] < 0) c->vs.tail[b] = e;
}
static void vsite_add_tail(Compiler *c, VsKind k, int site, int var) {
  unsigned b;
  int e = vsite_new(c, k, site, var, &b);
  if (e < 0) return;
  c->vs.next[e] = -1;
  if (c->vs.tail[b] >= 0) c->vs.next[c->vs.tail[b]] = e;
  else c->vs.head[b] = e;
  c->vs.tail[b] = e;
}
/* (a constant's and a class variable's reads are no VS_READ, but are receivers) */
static int vsite_names_container(const NodeTable *nt, int n) {
  return vsite_is_read(nt, n) || nt_kind(nt, n) == NK_ConstantReadNode || nt_kind(nt, n) == NK_ClassVariableReadNode;
}
static void vsite_build(Compiler *c, int toplevel) {
  const NodeTable *nt = c->nt;
  int n = nt->count;
  int nb = 16;
  while (nb < n && nb < (1 << 22)) nb <<= 1;
  int ncap = n > 0 ? n : 1;
  size_t sz = (size_t)ncap;
  free(c->vs.head); free(c->vs.tail); free(c->vs.rparent); free(c->vs.whead); free(c->vs.wnext);
  c->vs.head = sp_xmalloc(sizeof(int) * (size_t)nb);
  c->vs.tail = sp_xmalloc(sizeof(int) * (size_t)nb);
  c->vs.rparent = sp_xmalloc(sz * sizeof(int));
  c->vs.whead = sp_xmalloc(sz * sizeof(int));
  c->vs.wnext = sp_xmalloc(sz * sizeof(int));
  if (!c->vs.head || !c->vs.tail || !c->vs.rparent || !c->vs.whead || !c->vs.wnext) {
    fprintf(stderr, "spinel: out of memory\n");
    exit(1);
  }
  c->vs.nbuckets = nb;
  c->vs.count = 0;
  c->vs.nodes = n;
  c->vs.node_cap = ncap;
  for (int b = 0; b < nb; b++) c->vs.head[b] = c->vs.tail[b] = -1;
  for (int i = 0; i < n; i++) c->vs.rparent[i] = c->vs.whead[i] = c->vs.wnext[i] = -1;
  for (int u = n - 1; u >= 0; u--) {   /* reverse: chains run in node order */
    NodeKind k = nt_kind(nt, u);
    /* every store into a variable, its `||=` and `&&=` and a class
       variable's included (VS_STORE) */
    if (vsite_is_store(k)) vsite_add(c, VS_STORE, u, u);
    /* what puts elements in the container a variable holds (VS_FILL): a call that stores, `h[k] ||= v`, and the write
       of a `Hash.new`, whose default it may answer */
    if (vsite_is_store(k)) {
      int nv = nt_paren_single(nt, nt_ref(nt, u, "value"));
      if (nv >= 0 && nt_kind(nt, nv) == NK_CallNode && nt_name_is(nt, nv, SYM_NEW)) vsite_add(c, VS_FILL, u, u);
    }
    else if (k == NK_IndexOrWriteNode || k == NK_IndexAndWriteNode) {
      int rv = nt_paren_single(nt, nt_ref(nt, u, "receiver"));
      if (rv >= 0 && vsite_names_container(nt, rv)) vsite_add(c, VS_FILL, u, rv);
    }
    if (k == NK_LocalVariableWriteNode) {
      int v = nt_ref(nt, u, "value");
      if (v >= 0 && v < n) { c->vs.wnext[u] = c->vs.whead[v]; c->vs.whead[v] = u; }
    }
    if (vsite_is_read(nt, u)) vsite_add(c, VS_READ, u, u);
    else if (k == NK_LocalVariableWriteNode || k == NK_InstanceVariableWriteNode || k == NK_GlobalVariableWriteNode)
      vsite_add(c, VS_WRITE, u, u);
    else if (k == NK_CallNode && nt_ref(nt, u, "receiver") >= 0) {
      int r = nt_ref(nt, u, "receiver"), ru = nt_paren_single(nt, r);
      const char *un = nt_str(nt, u, "name");
      if (ru >= 0 && ru < n) c->vs.rparent[ru] = u;
      /* a constant or a class variable is a receiver here too: stores into its
         container share the receiver */
      if (vsite_names_container(nt, ru)) {
        vsite_add(c, VS_RECV, u, ru);
        if (container_fill_name(un)) vsite_add(c, VS_FILL, u, ru);
      }
      if (un && sp_str_mutator(un, SP_MUT_LOCAL)) {
        while (str_self_call(nt, nt_paren_single(nt, r))) r = nt_ref(nt, nt_paren_single(nt, r), "receiver");
        int base = nt_paren_single(nt, r);
        if (vsite_is_read(nt, base)) vsite_add(c, VS_MUT, u, base);
      }
    }
  }
  c->vs.version = nt->version;
  c->vs.gen = comp_scope_index_gen();
  c->vs.toplevel = toplevel;
  c->vs.built = 1;
}
static void vsite_sync(Compiler *c) {
  int toplevel = c->toplevel_class;
  const NodeTable *nt = c->nt;
  if (c->vs.built && comp_scope_index_is_frozen() &&
      c->vs.gen == comp_scope_index_gen() && c->vs.toplevel == toplevel) {
    if (c->an.vsite_hold && c->an.vsite_hold_ready) return;
    if (c->vs.nodes == nt->count && c->vs.version == nt->version) {
      if (c->an.vsite_hold) c->an.vsite_hold_ready = 1;
      return;
    }
  }
  vsite_build(c, toplevel);
  if (c->an.vsite_hold) c->an.vsite_hold_ready = 1;
}
/* the entry e or the first after it of e's own kind */
static int vsite_same_kind(const Compiler *c, int e, int k) {
  while (e >= 0 && c->vs.kind[e] != k) e = c->vs.next[e];
  return e;
}
int comp_vsite_first(Compiler *c, VsKind k, NodeKind kind, const char *name, int key) {
  vsite_sync(c);
  if (!name) return -1;
  return vsite_same_kind(c, c->vs.head[vsite_hash(k, kind, name, key) & (unsigned)(c->vs.nbuckets - 1)], k);
}
int comp_vsite_first_of(Compiler *c, VsKind k, int var) {
  NodeKind vk; const char *vn; int key;
  return vsite_key(c, var, &vk, &vn, &key) ? comp_vsite_first(c, k, vk, vn, key) : -1;
}
int comp_same_variable(Compiler *c, int a, int b) {
  NodeKind ka, kb; const char *na, *nb; int ia, ib;
  return vsite_key(c, a, &ka, &na, &ia) && vsite_key(c, b, &kb, &nb, &ib) && ka == kb && ia == ib && sp_streq(na, nb);
}
int comp_vsite_next(const Compiler *c, int e) {
  return (e >= 0 && e < c->vs.count) ? vsite_same_kind(c, c->vs.next[e], c->vs.kind[e]) : -1;
}
int comp_vsite_node(const Compiler *c, int e) {
  return (e >= 0 && e < c->vs.count) ? c->vs.site[e] : -1;
}
int comp_vsite_var(const Compiler *c, int e) {
  return (e >= 0 && e < c->vs.count) ? c->vs.var[e] : -1;
}
int comp_recv_parent(Compiler *c, int n) {
  vsite_sync(c);
  n = nt_paren_single(c->nt, n);
  return n >= 0 && n < c->vs.nodes ? c->vs.rparent[n] : -1;
}
int comp_lwrite_of_value(Compiler *c, int n) {
  vsite_sync(c);
  return n >= 0 && n < c->vs.nodes ? c->vs.whead[n] : -1;
}
int comp_lwrite_next(const Compiler *c, int w) {
  return w >= 0 && w < c->vs.nodes ? c->vs.wnext[w] : -1;
}

/* Every node of one kind, chained in node order. The string-promotion passes
   walked the whole table per fixpoint round with a kind filter as the first
   test; these chains hand them just the matching nodes. */
static void kind_build(Compiler *c) {
  int n = c->nt->count;
  int nk = NK__COUNT;
  if (!c->kind_ix.head) {
    c->kind_ix.head = sp_xmalloc((size_t)nk * sizeof(int));
    c->kind_ix.tail = sp_xmalloc((size_t)nk * sizeof(int));
    if (!c->kind_ix.head || !c->kind_ix.tail) {
      free(c->kind_ix.head); free(c->kind_ix.tail); c->kind_ix.head = c->kind_ix.tail = NULL;
      c->kind_ix.built = 0; return;
    }
    c->kind_ix.nkinds = nk;
  }
  if (n > c->kind_ix.cap) {
    int ncap = c->kind_ix.cap ? c->kind_ix.cap : 256;
    while (ncap < n) ncap *= 2;
    int *nn = realloc(c->kind_ix.next, (size_t)ncap * sizeof(int));
    if (!nn) { c->kind_ix.built = 0; return; }
    c->kind_ix.next = nn;
    c->kind_ix.cap = ncap;
  }
  memset(c->kind_ix.head, -1, (size_t)nk * sizeof(int));
  memset(c->kind_ix.tail, -1, (size_t)nk * sizeof(int));
  for (int i = 0; i < n; i++) {
    int k = (int)nt_kind(c->nt, i);
    c->kind_ix.next[i] = -1;
    if (c->kind_ix.tail[k] >= 0) c->kind_ix.next[c->kind_ix.tail[k]] = i;
    else c->kind_ix.head[k] = i;
    c->kind_ix.tail[k] = i;
  }
  c->kind_ix.count = n;
  c->kind_ix.version = c->nt->kind_retype_ver;
  c->kind_ix.built = 1;
}
static void kind_extend(Compiler *c) {
  int n = c->nt->count;
  if (n > c->kind_ix.cap) {
    int ncap = c->kind_ix.cap ? c->kind_ix.cap : 256;
    while (ncap < n) ncap *= 2;
    int *nn = realloc(c->kind_ix.next, (size_t)ncap * sizeof(int));
    if (!nn) { c->kind_ix.built = 0; return; }
    c->kind_ix.next = nn;
    c->kind_ix.cap = ncap;
  }
  for (int i = c->kind_ix.count; i < n; i++) {
    int k = (int)nt_kind(c->nt, i);
    c->kind_ix.next[i] = -1;
    if (c->kind_ix.tail[k] >= 0) c->kind_ix.next[c->kind_ix.tail[k]] = i;
    else c->kind_ix.head[k] = i;
    c->kind_ix.tail[k] = i;
  }
  c->kind_ix.count = n;
}
int comp_kind_first(Compiler *c, int kind) {
  if (!c->kind_ix.built || c->kind_ix.version != c->nt->kind_retype_ver || c->nt->count < c->kind_ix.count)
    kind_build(c);
  else if (c->nt->count > c->kind_ix.count)
    kind_extend(c);
  if (!c->kind_ix.built || kind < 0 || kind >= c->kind_ix.nkinds) return -1;
  return c->kind_ix.head[kind];
}
int comp_kind_next(const Compiler *c, int id) {
  return (id >= 0 && id < c->kind_ix.count) ? c->kind_ix.next[id] : -1;
}

/* Whether a bare `gets` may answer ARGF's next line, as `ARGF.gets` does.
   Not when the program has a `gets` of its own anywhere: a def, an alias, a
   symbol or string spelling the name (define_method, a dynamic send,
   attr_reader; not the literal a retargeted send's name was), or a symbol
   built at run time, which may reach the call through include, extend
   or a reopened Object or Kernel. Nor when it may read `$_` through a
   `print` of splats alone or a `print` it names as a symbol or a string (a
   `print` with no arguments is given `$_`, and a `~` on a Regexp reads it
   as `$_` does). Nor
   when it names BasicObject, whose instances have no Kernel#gets, unless the
   call's self is known to have Kernel (kernel_self: a send whose target is
   Kernel's function, cplan_send_kernel_fn): a bare call may run with one as
   self, through instance_eval, from places the arm cannot see. Such a program
   keeps its NameError rather than a silent wrong answer. Syntax only, over the
   whole node table (a required package's source too), so it is asked once per
   version of the table and again when the table grows: BGS_OWN for the
   program's own gets, BGS_NATIVE for a package's native one, BGS_LAST for
   its $_, BGS_BLANK for a BasicObject named. A call that is Kernel's whatever
   self is (`Kernel.gets`, its receiver dropped: kernel_recv) is asked for $_
   alone. */
enum { BGS_OWN = 1, BGS_BLANK = 2, BGS_LAST = 4, BGS_NATIVE = 8 };
/* The name a package's native_method declares: StringIO's gets and print,
   which a bare call reaches only with a StringIO as self. */
static int bare_gets_native_name(const NodeTable *nt, const int *par, int sym) {
  int args = par[sym], call = args >= 0 ? par[args] : -1;
  const char *nm = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
  return nm && nt_ref(nt, call, "receiver") < 0 && sp_streq(nm, "native_method");
}
/* Is the node outside each class and module but Object? */
static int bare_gets_on_object(const Compiler *c, const NodeTable *nt, const int *par, int id) {
  for (int p = par[id]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ModuleNode) return 0;
    if (k != NK_ClassNode) continue;
    int cp = nt_ref(nt, p, "constant_path");
    const char *cn = cp >= 0 ? key_name(c, cp) : NULL;
    return cn && sp_streq(cn, "Object");
  }
  return 1;
}
/* May code of the program run with a StringIO as self, but for a method of
   Object's (bare_gets_self_plain)? Where the class is only sent new or open
   or asked about, and nothing changes the self of a block or a method, no.
   file: the package's, which reopens the class. */
static int bare_gets_native_self(const Compiler *c, const NodeTable *nt, const int *par, int file) {
  static const char *const moves[] = { "instance_eval", "instance_exec", "class_eval", "class_exec", "module_eval",
    "module_exec", "define_method", "define_singleton_method", "singleton_class", "send", "__send__", "bind",
    "bind_call", "public", NULL };
  static const char *const asks[] = { "is_a?", "kind_of?", "instance_of?", "new", "open", NULL };
  for (int i = 0; i < nt->count; i++) {
    NodeKind k = nt_kind(nt, i);
    const char *v = NULL;
    if (k == NK_NONE || nt_int(nt, i, "node_file", 0) == file) continue;
    if (k == NK_CallNode) {
      v = nt_str(nt, i, "name");
      if (v && (sp_streq(v, "extend") || sp_streq(v, "method")) && nt_ref(nt, i, "receiver") >= 0) return 1;
      if (v && sp_streq(v, "alias_method") && bare_gets_on_object(c, nt, par, i)) return 1;
    }
    else if (k == NK_AliasMethodNode && bare_gets_on_object(c, nt, par, i)) return 1;
    else if (k == NK_SymbolNode) v = nt_str(nt, i, "value");
    else if (k == NK_StringNode) v = nt_str(nt, i, "content");
    else if (k == NK_DefNode || k == NK_SingletonClassNode) {
      int on = nt_ref(nt, i, k == NK_DefNode ? "receiver" : "expression");
      if (on >= 0 && nt_kind(nt, on) != NK_SelfNode) return 1;
    }
    else if (nt_is_const_ref_kind(k)) {
      const char *cn = key_name(c, i);
      if (!cn || !sp_streq(cn, "StringIO")) continue;
      int up = par[i];
      if (up >= 0 && nt_kind(nt, up) == NK_WhenNode) continue;
      if (up >= 0 && nt_kind(nt, up) == NK_ArgumentsNode) up = par[up];
      const char *cl = up >= 0 && nt_kind(nt, up) == NK_CallNode ? nt_str(nt, up, "name") : NULL;
      if (!cl || !str_in(cl, asks)) return 1;
      if (nt_ref(nt, up, "receiver") != i && (sp_streq(cl, "new") || sp_streq(cl, "open"))) return 1;
    }
    if (v && str_in(v, moves)) return 1;
  }
  return 0;
}
/* Is main the self of each call of the top-level def `def`: do they stand in the main program's own statements, or in a
   top-level def of which the same is true? No where a symbol, a string or an alias names it, or the syntax may call it,
   and for defs that call each other. The answer, kept in ans, is BDM_NO or the longest chain of such defs to a call in
   the main program, plus one; BDM_FAR, not kept, where a chain from the def asked first passes BDM_DEPTH. */
enum { BDM_NO = -1, BDM_ASKED = -2, BDM_FAR = -3, BDM_DEPTH = 16 };
static int bare_def_on_main(Compiler *c, const int *par, int def, int depth) {
  const NodeTable *nt = c->nt;
  signed char *ans = comp_caches(c)->on_main.ans;
  if (depth > BDM_DEPTH) return BDM_FAR;
  if (ans[def]) return ans[def] == BDM_ASKED ? BDM_NO : depth + ans[def] - 1 > BDM_DEPTH ? BDM_FAR : ans[def];
  const char *nm = nt_str(nt, def, "name");
  int res = nm && !nt_implied_name_sides(nm) && !sp_strset_has(&comp_caches(c)->on_main.spelled, nm) ? 1 : BDM_NO;
  ans[def] = BDM_ASKED;
  for (int k = res > 0 ? an_calls_named_first(c, nm) : -1; k >= 0 && res > 0; k = an_calls_named_next(k)) {
    int recv = nt_ref(nt, k, "receiver"), in = -1;
    if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) res = BDM_NO;
    for (int p = par[k]; p >= 0 && res > 0; p = par[p]) {
      NodeKind pk = nt_kind(nt, p);
      if (pk == NK_ClassNode || pk == NK_ModuleNode || pk == NK_SingletonClassNode) res = BDM_NO;
      else if (pk == NK_DefNode && (in >= 0 || nt_ref(nt, p, "receiver") >= 0)) res = BDM_NO;
      else if (pk == NK_DefNode) in = p;
      else if (in >= 0 && (pk == NK_BlockNode || pk == NK_LambdaNode)) res = BDM_NO;
    }
    if (res < 0 || in < 0 || in == def) continue;
    int r = bare_def_on_main(c, par, in, depth + 1);
    res = r < 0 ? r : r + 1 > res ? r + 1 : res;
  }
  ans[def] = res == BDM_FAR ? 0 : (signed char)res;
  return res;
}
/* bare_def_on_main, its answers and names made once per version of the node table */
static int bare_def_asked(Compiler *c, const int *par, int def) {
  const NodeTable *nt = c->nt;
  CompCaches *cc = comp_caches(c);
  if (cc->on_main.nt != nt || cc->on_main.ver != nt->version || cc->on_main.count != nt->count) {
    free(cc->on_main.ans); free(cc->on_main.spelled.slots);
    memset(&cc->on_main, 0, sizeof cc->on_main);
    cc->on_main.nt = nt; cc->on_main.ver = nt->version; cc->on_main.count = nt->count;
    cc->on_main.ans = sp_xcalloc((size_t)nt->count + 1, 1);
    NT_FOREACH_KIND(nt, NK_SymbolNode, s) sp_strset_add_ref(&cc->on_main.spelled, nt_str(nt, s, "value"), 256);
    NT_FOREACH_KIND(nt, NK_StringNode, s) sp_strset_add_ref(&cc->on_main.spelled, nt_str(nt, s, "content"), 256);
  }
  return bare_def_on_main(c, par, def, 0) > 0;
}
/* Is the self of the call at id the main object, a class, or an instance of a
   class of the program's? A method of a module's may run on a StringIO, and so
   may a top-level one that is called with a receiver (a `send` is such a call
   once it is rewritten, and an included module's method a top-level one). */
static int bare_gets_self_plain(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = nt_parents_pin(nt);
  int def = -1, ok = 1, top = 1;
  /* (an included module's method is copied to the class, without its def) */
  const Scope *sc = comp_scope_of(c, id);
  if (sc && sc->class_id >= 0 && c->classes[sc->class_id].name &&
      (sp_streq(c->classes[sc->class_id].name, "Object") || sp_streq(c->classes[sc->class_id].name, "StringIO"))) ok = 0;
  for (int p = par[id]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode) {
      if (def >= 0) { ok = 0; break; }
      if (nt_ref(nt, p, "receiver") >= 0) break;
      def = p;
    }
    else if (def >= 0 && (k == NK_BlockNode || k == NK_LambdaNode || k == NK_ModuleNode || k == NK_SingletonClassNode)) { ok = 0; break; }
    else if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) {
      top = 0;
      int cp = def >= 0 ? nt_ref(nt, p, "constant_path") : -1;
      const char *cn = cp >= 0 ? key_name(c, cp) : NULL;
      if (def >= 0 && (!cn || sp_streq(cn, "Object") || sp_streq(cn, "BasicObject") || sp_streq(cn, "StringIO"))) ok = 0;
      break;
    }
  }
  if (ok && top && def >= 0) ok = bare_def_asked(c, par, def);
  nt_parents_unpin(nt);
  return ok;
}
static int bare_gets_scan(const Compiler *c, const NodeTable *nt, const int *par) {
  int found = 0, file = 0;
  for (int i = 0; i < nt->count; i++) {
    NodeKind ty_k = nt_kind(nt, i);
    if (ty_k == NK_NONE) continue;
    const char *v = NULL;
    if (ty_k == NK_DefNode) v = nt_str(nt, i, "name");
    else if (ty_k == NK_SymbolNode) {
      /* (not the literal a retargeted send's name was: the call names it now, desugar_public_send_recv) */
      if (nt_int(nt, i, "send_named", 0)) continue;
      v = nt_str(nt, i, "value");
      if (!v) v = nt_str(nt, i, "unescaped");
    }
    else if (ty_k == NK_StringNode) {
      if (nt_int(nt, i, "send_named", 0)) continue;
      v = nt_str(nt, i, "content");
      if (!v) v = nt_str(nt, i, "unescaped");
    }
    else if (ty_k == NK_InterpolatedSymbolNode) return BGS_OWN | BGS_LAST;   /* (may spell either) */
    else if (nt_is_const_ref_kind(ty_k)) {
      const char *cn = key_name(c, i);
      if (cn && sp_streq(cn, "BasicObject")) found |= BGS_BLANK;
    }
    else if (ty_k == NK_CallNode) {
      const char *cn = nt_str(nt, i, "name");
      int ac; const int *av = nt_call_args(nt, i, &ac);
      int splats_only = 1;
      for (int k = 0; k < ac; k++)
        if (nt_kind(nt, av[k]) != NK_SplatNode) splats_only = 0;
      /* a print of splats alone may print $_ (`print(*[])`); one with no
         arguments is given $_ (desugar_print_last_line), and a ~ on a
         Regexp reads it as `$_` does (desugar_gets_sets_lastline) */
      if (cn && sp_streq(cn, "print") && splats_only && ac > 0) found |= BGS_LAST;
      if (cn && sp_streq(cn, "~") && ac == 0 && nt_ref(nt, i, "receiver") < 0) found |= BGS_LAST;
    }
    if (!v || (!sp_streq(v, "gets") && !sp_streq(v, "print"))) continue;
    int native = ty_k == NK_SymbolNode && bare_gets_native_name(nt, par, i);
    if (native) file = nt_int(nt, i, "node_file", 0);
    if (sp_streq(v, "gets")) found |= native ? BGS_NATIVE : BGS_OWN;
    else if (!native) found |= BGS_LAST;
  }
  if ((found & BGS_NATIVE) && !(found & BGS_OWN) && (!file || bare_gets_native_self(c, nt, par, file))) found |= BGS_OWN;
  return found;
}
static int bare_gets_facts(Compiler *c) {
  CompCaches *cc = comp_caches(c);
  if (g_scopes_settled && cc->bare_gets.nt == c->nt && cc->bare_gets.settled)
    return cc->bare_gets.ans;
  unsigned ver = c->nt->version;
  if (cc->bare_gets.nt != c->nt || cc->bare_gets.ver != ver ||
      cc->bare_gets.count != c->nt->count) {
    cc->bare_gets.nt = c->nt; cc->bare_gets.ver = ver; cc->bare_gets.count = c->nt->count;
    cc->bare_gets.ans = bare_gets_scan(c, c->nt, nt_parents_pin(c->nt));
    nt_parents_unpin(c->nt);
  }
  cc->bare_gets.settled = g_scopes_settled;
  return cc->bare_gets.ans;
}
/* Does the program read $_ as bare_gets_scan asks, so that no gets of
   Kernel's is compiled in it? */
int comp_gets_reads_last(Compiler *c) { return (bare_gets_facts(c) & BGS_LAST) != 0; }
int comp_bare_gets_is_argf(Compiler *c, int id, int kernel_self) {
  int facts = bare_gets_facts(c);
  if (facts & BGS_LAST) return 0;
  if (nt_ref(c->nt, id, "receiver") < 0 && nt_int(c->nt, id, "kernel_recv", 0)) return 1;
  if ((facts & BGS_NATIVE) && !bare_gets_self_plain(c, id)) return 0;
  return !(facts & BGS_OWN) && (kernel_self || !(facts & BGS_BLANK));
}

static int comp_method_index_direct(Compiler *c, const char *name);
static int comp_method_index_1(Compiler *c, const char *name);
int comp_method_index(Compiler *c, const char *name) {
  if (g_method_table_check) mtab_read(c, MT_METHOD_INDEX, -1, MTS_INST, name);
  int mi = comp_method_index_1(c, name);
  if (mi >= 0) IMEMO_DEP_SCOPE(mi);   /* (the method found is what the asker reads next) */
  return mi;
}
static int comp_method_index_1(Compiler *c, const char *name) {
  int mi = comp_method_index_direct(c, name);
  if (mi >= 0) return mi;
  /* Only when nothing owns the name: a top-level `alias b a` registers on the
     Toplevel pseudo-class, while the methods it names are free functions, so
     the lookup has to consult it here or the alias resolves to nothing
     (#3730). */
  {
    int tl = name ? c->toplevel_class : -1;
    if (tl >= 0) {
      /* ... its instance aliases, and the main object's singleton ones
         (`class << self; alias d c; end` at the top level) */
      const char *res = comp_resolve_alias(c, tl, name);
      if (res && sp_streq(res, name)) res = comp_resolve_cm_alias_at(c, tl, name, NULL);
      if (res && !sp_streq(res, name)) return comp_method_index_direct(c, res);
    }
  }
  return -1;
}
/* The last top-level scope named name on one side: main's singleton
   methods (`def self.k` at the top level, main) or Object's (top-level
   `def k`). */
static int sm_top_last(Compiler *c, const char *name, int side) {
  if (!name) return -1;
  if (!sm_frozen) {
    /* the last of them, so a redefinition wins, matching the frozen index: from the incremental (name, -1) index (smx) */
    int r = smx_scan_top(c, name, side);
#ifdef SP_SMX_CHECK
    int r2 = sm_scan(c, -1, name, 3 + side);
    if (r != r2) { fprintf(stderr, "spinel: scope name index answered %d for top %s/%d, the scan %d\n", r, name, side, r2); abort(); }
#endif
    return r;
  }
  if (sm_nscopes != c->nscopes) sm_build(c);
  if (!sm_buckets || !tm_count[side ? 1 : 0]) return -1;
  unsigned b = sm_hash(-1, name, 0) & (unsigned)(sm_buckets - 1);
  for (int s = tm_head[b]; s >= 0; s = tm_next[s])
    if (sm_toplevel(c, s) && !c->scopes[s].is_cmethod == !side && c->scopes[s].name &&
        sp_streq(c->scopes[s].name, name)) return s;
  return -1;
}
/* Object's method of the name, else main's singleton method: a call that
   is not known to run on main reaches Object's (call_target asks main's
   first for one that does). */
static int comp_method_index_direct(Compiler *c, const char *name) {
  if (sm_frozen && name) {
    if (sm_nscopes != c->nscopes) sm_build(c);
    if (!sm_buckets || (!tm_count[0] && !tm_count[1])) return -1;
    unsigned b = sm_hash(-1, name, 0) & (unsigned)(sm_buckets - 1);
    int fb = -1;
    for (int s = tm_head[b]; s >= 0; s = tm_next[s]) {
      if (!sm_toplevel(c, s) || !c->scopes[s].name || !sp_streq(c->scopes[s].name, name)) continue;
      if (!c->scopes[s].is_cmethod) return s;
      if (fb < 0) fb = s;
    }
    return fb;
  }
  int s = sm_top_last(c, name, 0);
  return s >= 0 ? s : sm_top_last(c, name, 1);
}
int comp_main_method(Compiler *c, const char *name) {
  if (g_method_table_check) mtab_read(c, MT_MAIN_METHOD, -1, MTS_CMETH, name);
  int s = sm_top_last(c, name, 1);
  if (s >= 0) IMEMO_DEP_SCOPE(s);
  return s;
}

/* Does class ci descend from an explicit `< BasicObject` (a blank slate)?
   Such an instance answers only BasicObject's own methods and what the user
   defined; the Object/Kernel default arms must NOT serve it (#2703). */
int class_is_blank_slate(Compiler *c, int ci) {
  if (ci < 0 || ci >= c->nclasses) return 0;
  CompCaches *cc = comp_caches(c);
  int rec = elab_is_recorded(c);
  unsigned shape = (cmc_shape << 1) | (unsigned)(rec != 0);
  if (cc->bs.shape != shape || cc->bs.ver != c->nt->const_ver || cc->bs.nclasses != c->nclasses) {
    if (c->nclasses > cc->bs.cap) {
      cc->bs.cap = c->nclasses;
      cc->bs.val = sp_xrealloc(cc->bs.val, (size_t)(cc->bs.cap > 0 ? cc->bs.cap : 1));
    }
    cc->bs.shape = shape; cc->bs.ver = c->nt->const_ver; cc->bs.nclasses = c->nclasses;
    cc->bs.any = 0;
    /* Pre-check BasicObject roots once per shape/version epoch (O(N) via load record). */
    if (rec && c->nclasses > 0) elab_fill_basic_roots(c, cc->bs.val);
    else if (c->nclasses > 0) memset(cc->bs.val, -1, (size_t)c->nclasses);
    for (int k = 0; k < c->nclasses; k++) {
      if (cc->bs.val[k] == 1) { cc->bs.any = 1; continue; }
      if (cc->bs.val[k] == 0) continue;
      int sc = class_def_super(c->nt, c->classes[k].def_node);
      const char *sn = sc >= 0 ? key_name(c, sc) : NULL;
      if (sn && is_basic_object_name(sn)) { cc->bs.val[k] = 1; cc->bs.any = 1; }
    }
  }
  if (!cc->bs.any) return 0;
  if (cc->bs.val[ci] >= 0) return cc->bs.val[ci];
  int ans = 0;
  for (int k = ci; k >= 0; k = c->classes[k].parent) {
    if (cc->bs.val[k] >= 0) { ans = cc->bs.val[k]; break; }
    int sc = class_def_super(c->nt, c->classes[k].def_node);
    const char *sn = sc >= 0 ? key_name(c, sc) : NULL;
    if (sn && is_basic_object_name(sn)) { ans = 1; break; }
    if (sn && c->classes[k].parent < 0) { ans = 0; break; }
  }
  cc->bs.val[ci] = (signed char)ans;
  return ans;
}

/* Does the program reference BasicObject (so a bare BasicObject.new instance
   with SP_BUILTIN_BASIC_OBJECT can exist)? */
int program_has_basic_object(Compiler *c) {
  unsigned ver = c->nt->const_ver + 1u;
  if (c->bo_ref_ver == ver) return c->bo_ref;
  c->bo_ref_ver = ver;
  c->bo_ref = 0;
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_ConstantReadNode, i) {
    const char *nm = nt_str(nt, i, "name");
    if (nm && is_basic_object_name(nm)) { c->bo_ref = 1; return 1; }
  }
  NT_FOREACH_KIND(nt, NK_ConstantPathNode, i) {
    const char *nm = nt_str(nt, i, "name");
    if (nm && is_basic_object_name(nm)) { c->bo_ref = 1; return 1; }
  }
  return c->bo_ref;
}

/* a class of the program's is a blank slate (class X < BasicObject), or
   the program may construct a bare BasicObject.new instance */
int program_has_blank_slate(Compiler *c) {
  unsigned ver = c->nt->const_ver + 1u;
  unsigned shape = comp_class_shape_gen();
  if (c->bs_ref_ver == ver && c->bs_ref_ncls == c->nclasses && c->bs_ref_shape == shape) return c->bs_ref;
  int has = 0;
  for (int k = 0; k < c->nclasses; k++)
    if (class_is_blank_slate(c, k) && !comp_class_is_module(c, &c->classes[k])) { has = 1; break; }
  if (!has) has = program_has_basic_object(c);
  c->bs_ref_ver = ver;
  c->bs_ref_ncls = c->nclasses;
  c->bs_ref_shape = shape;
  c->bs_ref = (signed char)has;
  return has;
}

int civ_is_oint(Compiler *c, int cid, int iv) {
  if (cid < 0 || cid >= c->nclasses || iv < 0 || iv >= c->classes[cid].nivars) return 0;
  return oint_kind(c->classes[cid].ivar_types[iv]);
}

int cvar_is_oint(Compiler *c, int cid, int idx) {
  if (cid < 0 || cid >= c->nclasses || idx < 0 || idx >= c->classes[cid].ncvars) return 0;
  ClassInfo *ci = &c->classes[cid];
  return oint_kind(ci->cvar_types[idx]) && ci->cvar_nullable_int && ci->cvar_nullable_int[idx];
}

/* Does this subtree read the regexp match globals ($~, $1..$9, $&, $`, $')?
   A scan block that does needs the match registers refreshed per iteration,
   which the pre-computed rows alone do not do (#3601). */
int subtree_reads_match_globals(Compiler *c, int root) {
  if (root < 0) return 0;
  const NodeTable *nt = c->nt;
  const char *ty = nt_type(nt, root);
  NodeKind k = nt_kind(nt, root);
  if (ty) {
    if (k == NK_BackReferenceReadNode || k == NK_NumberedReferenceReadNode)
      return 1;
    if (k == NK_GlobalVariableReadNode) {
      const char *gn = nt_str(nt, root, "name");
      if (gn && (sp_streq(gn, "$~") || sp_streq(gn, "$&") || sp_streq(gn, "$`") ||
                 sp_streq(gn, "$'") || sp_streq(gn, "$+")))
        return 1;
    }
    /* `Regexp.last_match` (and `Regexp.last_match(n)`) reads $~ too */
    if (k == NK_CallNode && nt_str(nt, root, "name") && sp_streq(nt_str(nt, root, "name"), "last_match")) {
      int rv = nt_ref(nt, root, "receiver");
      const char *rn = rv >= 0 && (nt_kind(nt, rv) == NK_ConstantReadNode || nt_kind(nt, rv) == NK_ConstantPathNode)
                       ? nt_str(nt, rv, "name") : NULL;
      if (rn && sp_streq(rn, "Regexp")) return 1;
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) if (subtree_reads_match_globals(c, _ch)) return 1; }
  return 0;
}

/* Find a method named `name` in any top-level included module.
   module_function methods are class-level (is_cmethod=1), so check both
   (toplevel_mod_method).
   Iterate in reverse so the last include wins (Ruby semantics). An include
   brings in the module's INSTANCE methods, so those are asked first: a
   module that also defines `def self.name` answered the singleton for a bare
   `name`, and the program printed that method's value instead.
   An include at the top level adds the module to Object. An instance of a
   class that descends from BasicObject is not an Object, so a bare call in
   one of its instance methods, or in a block inside one (`call_id`, -1 when
   there is no call site), does not reach the module: CRuby raises
   NoMethodError there, and resolving it ran the module's method instead. A
   class method's self is a Class, which is an Object, so it still does.
   An extend at the top level adds the module to main alone: a bare call
   reaches it only where self is main, and elsewhere CRuby raises
   NoMethodError (or runs Kernel's method of the name). */
/* Where a bare call at main sits (comp_node_pbases): 0 top-level code
   (a block there too), 1 the body of a def (or a block in one), 2 the body
   of a top-level `class << self`, whose self is main's singleton class. */
static int main_call_site(Compiler *c, int call_id) {
  if (call_id < 0) return 0;
  Scope *s = comp_scope_of(c, call_id);
  if (s && s->def_node >= 0) return 1;
  int b = call_id < c->ntag.pbase_n ? c->ntag.pbase[call_id] : -1;
  return b >= 0 && nt_kind(c->nt, b) == NK_SingletonClassNode ? 2 : 0;
}
/* The method of top-level module entry k that a bare call named `name`
   reaches: an instance method, else a module method. An extend gives main
   only a module_function's private copy of one (mf_only): a plain
   `def self.x` is the module's own. (An include keeps every module method:
   a builtin module's module functions, ERB::Util's, are spelled
   `def self.x`.) */
static int toplevel_mod_method(Compiler *c, int k, const char *name, int mf_only) {
  int ci = c->toplevel_includes[k];
  /* (Kernel's own function stands ahead of a module Kernel had before Object's include of it) */
  if (!c->toplevel_extends[k] && elab_object_kernel_fn_ahead(c, ci, name)) return -1;
  int mi = call_target(c, -1, ci, name, CT_CAPTURE | CT_SHARED, NULL);
  if (mi >= 0) return mi;
  mi = call_target(c, -1, ci, name, CT_CMETHOD | CT_SHARED, NULL);
  return mi >= 0 && (!mf_only || c->scopes[mi].is_module_function) ? mi : -1;
}
static int comp_included_method_index_1(Compiler *c, const char *name, int call_id);
int comp_included_method_index(Compiler *c, const char *name, int call_id) {
  if (g_method_table_check) mtab_read(c, MT_INCLUDED_METHOD_INDEX, -1, MTS_INST, name);
  int mi = comp_included_method_index_1(c, name, call_id);
  if (mi >= 0) IMEMO_DEP_SCOPE(mi);   /* (the method found is what the asker reads next) */
  return mi;
}
static int comp_included_method_index_1(Compiler *c, const char *name, int call_id) {
  if (!name) return -1;
  /* (a self whose chain does not reach Object, a blank slate's, is the asker's: ct_lookup) */
  int main_self = call_id < 0 || self_is_main(c, call_id);
  /* (any other self reaches Object's includes, as the copy Object holds where it has one) */
  if (!main_self) return comp_object_include_method(c, name);
  int site = main_call_site(c, call_id);
  /* a `class << self` body's self is main's singleton class: an Object,
     which has the includes, and not main, which has the extends */
  if (site == 2) main_self = 0;
  /* In top-level code, main's singleton class, which holds the extends, is
     asked before Object, which holds the includes. A top-level def's self
     is its caller's, main or another object, so there the entries keep the
     one order of the program text. */
  int ext_first = main_self && site == 0;
  for (int pass = ext_first ? 0 : 1; pass < 2; pass++)
    for (int k = c->ntoplevel_includes - 1; k >= 0; k--) {
      int ext = c->toplevel_extends[k];
      if (pass == 0 ? !ext : ext && (!main_self || ext_first)) continue;
      int mi = toplevel_mod_method(c, k, name, pass == 0);
      if (mi >= 0) return mi;
    }
  return -1;
}

/* See compiler.h. */
int comp_object_include_method(Compiler *c, const char *name) {
  if (!name) return -1;
  int oc = comp_core_class(c, CORE_OBJECT), om = oc >= 0 ? call_target(c, -1, oc, name, 0, NULL) : -1, r = -1;
  mtab_enter(c);   /* (the plan's own read: the includes' tables, which every non-main self's chain meets past its class's) */
  for (int k = c->ntoplevel_includes - 1; k >= 0 && r < 0; k--) {
    if (c->toplevel_extends[k]) continue;
    int mi = toplevel_mod_method(c, k, name, 0);
    if (mi < 0) continue;
    /* (the copy of it Object holds, which runs with the caller's self, where Object has one) */
    r = om >= 0 && c->scopes[om].class_id == oc && c->scopes[om].is_include_copy && c->scopes[om].def_node == c->scopes[mi].def_node ? om : mi;
  }
  mtab_leave(c);
  return r;
}

/* Does a module main extends hold `name`, for a bare call in top-level code
   (main's singleton class, asked ahead of Object's chain)? */
int comp_main_extend_defines(Compiler *c, int call_id, const char *name) {
  if (!name || call_id < 0 || !self_is_main(c, call_id) || main_call_site(c, call_id) != 0) return 0;
  /* (not in a block: one an instance_exec runs has another self) */
  int np = 0;
  const int *par = elab_node_parents(c, &np);
  for (int v = call_id; par && v >= 0 && v < np; v = par[v]) {
    NodeKind k = nt_kind(c->nt, v);
    if (nt_is_block_kind(k)) return 0;
  }
  for (int k = 0; k < c->ntoplevel_includes; k++)
    if (c->toplevel_extends[k] && toplevel_mod_method(c, k, name, 1) >= 0) return 1;
  return 0;
}
/* Whether a module the top level includes (extend 0) or main extends
   (extend 1) has an instance method `name`. */
int comp_toplevel_mod_defines(Compiler *c, int id, const char *name, int extend) {
  for (int k = 0; k < c->ntoplevel_includes; k++)
    if (c->toplevel_extends[k] == extend && call_target(c, id, c->toplevel_includes[k], name, CT_METHODS, NULL) >= 0)
      return 1;
  return 0;
}

/* A scope's locals by name. A short table is scanned; a longer one is read
   through an index of the names' hashes (`lidx`), since the scan compared
   the asked name with every local's, and the lowered names of a large
   program share long prefixes (the arms of a computed-name send, the
   wrappers of a `method(:m)`), so each compare ran far into both: on a
   Rails program late in its fixpoint the scan was 8% of a sampled window,
   from a thousand distinct callers. The index holds each local's slot + 1
   at its hash, probing linearly, and is built by the first ask that wants
   it; an append adds to it, and the one removal (codegen's escape of a
   copied argument) drops it. */
typedef struct ScopeLidx { const char *name; unsigned hash; SpSymId sym; int idx; } ScopeLidx;
enum { SCOPE_LIDX_MIN = 4 };
static void scope_lidx_add(Scope *s, int i) {
  const char *nm = s->locals[i].name;
  unsigned h0 = sp_strhash(nm), m = (unsigned)(s->lidx_cap - 1), h = h0 & m;
  while (s->lidx[h].name) h = (h + 1) & m;
  s->lidx[h].name = nm;
  s->lidx[h].hash = h0;
  s->lidx[h].sym = s->locals[i].name_sym;
  s->lidx[h].idx = i;
}
static void scope_lidx_build(Scope *s) {
  int cap = 16;
  while (cap < s->nlocals * 4) cap *= 2;
  if (s->lidx_cap != cap) { free(s->lidx); s->lidx = malloc(sizeof(ScopeLidx) * (size_t)cap); s->lidx_cap = cap; }
  if (!s->lidx) { s->lidx_cap = 0; return; }
  memset(s->lidx, 0, sizeof(ScopeLidx) * (size_t)cap);
  for (int i = 0; i < s->nlocals; i++) scope_lidx_add(s, i);
}
/* A define_method block's scope reads and writes the locals of its definer's def as that def's own (Scope.env_host):
   the host's Scope, for a name the block closes over, else NULL. Every Scope handed to scope_local is the one
   c->scopes holds at its idx (the scratch Scope of a desugar is zeroed, with no env_host), so the host sits at the
   difference of their indexes from it. */
static Scope *scope_env_owner(Scope *s, const char *name) {
  if (!s->env_host || !name) return NULL;
  for (int i = 0; i < s->nenv_names; i++)
    if (sp_streq(s->env_names[i], name)) return s + (s->env_host - 1 - s->idx);
  return NULL;
}
LocalVar *scope_local(Scope *s, const char *name) {
  IMEMO_DEP_SCOPE(s->idx);
  if (s->env_host) {
    Scope *host = scope_env_owner(s, name);
    if (host) return scope_local(host, name);
  }
  if (s->nlocals >= SCOPE_LIDX_MIN) {
    if (!s->lidx || s->nlocals * 4 > s->lidx_cap) scope_lidx_build(s);
    if (s->lidx) {
      unsigned h0 = sp_strhash(name), m = (unsigned)(s->lidx_cap - 1), h = h0 & m;
      for (; s->lidx[h].name; h = (h + 1) & m)
        if (s->lidx[h].hash == h0 && (s->lidx[h].name == name || sp_streq(s->lidx[h].name, name)))
          return &s->locals[s->lidx[h].idx];
      return NULL;
    }
  }
  char c0 = name[0];
  for (int i = 0; i < s->nlocals; i++) {
    const char *ln = s->locals[i].name;
    if (ln == name || (ln[0] == c0 && sp_streq(ln, name))) return &s->locals[i];
  }
  return NULL;
}
static void scope_sym_bind(const NodeTable *nt, Scope *s) {
  if (s->lidx_nt) {
    for (int i = 0; i < s->nlocals; i++) s->locals[i].name_sym = SP_SYM_NONE;
    if (s->lidx)
      for (int h = 0; h < s->lidx_cap; h++) s->lidx[h].sym = SP_SYM_NONE;
  }
  s->lidx_nt = nt;
}
/* Look up a local by its interned NodeTable SpSymId: uses the table's
   precomputed FNV-1a hash and caches the matched SpSymId on the local and
   hash-table slot so repeat lookups avoid both byte hashing and sp_streq. */
LocalVar *scope_local_sym(const NodeTable *nt, Scope *s, SpSymId sym) {
  if (!nt || !s || !sym || sym > (SpSymId)nt->sym_count) return NULL;
  if (nt->has_nul_str) {
    const char *nm = nt->sym_cstr[sym];
    if (nt->sym_len[sym] != strlen(nm)) return scope_local(s, nm);
  }
  IMEMO_DEP_SCOPE(s->idx);
  if (s->env_host) {
    Scope *host = scope_env_owner(s, nt->sym_cstr[sym]);
    if (host) return scope_local_sym(nt, host, sym);
  }
  if (!s->nlocals) return NULL;
  if (s->lidx_nt != nt) scope_sym_bind(nt, s);
  if (s->nlocals >= SCOPE_LIDX_MIN) {
    if (!s->lidx || s->nlocals * 4 > s->lidx_cap) scope_lidx_build(s);
    if (s->lidx) {
      unsigned h0 = nt->sym_hash[sym], m = (unsigned)(s->lidx_cap - 1), h = h0 & m;
      for (; s->lidx[h].name; h = (h + 1) & m) {
        if (s->lidx[h].sym == sym) return &s->locals[s->lidx[h].idx];
        if (!s->lidx[h].sym && s->lidx[h].hash == h0 && sp_streq(s->lidx[h].name, nt->sym_cstr[sym])) {
          s->lidx[h].sym = sym;
          s->locals[s->lidx[h].idx].name_sym = sym;
          return &s->locals[s->lidx[h].idx];
        }
      }
      return NULL;
    }
  }
  const char *name = NULL;
  char c0 = 0;
  for (int i = 0; i < s->nlocals; i++) {
    SpSymId ls = s->locals[i].name_sym;
    if (ls == sym) return &s->locals[i];
    if (!ls) {
      if (!name) { name = nt->sym_cstr[sym]; c0 = name[0]; }
      const char *ln = s->locals[i].name;
      if (ln[0] == c0 && sp_streq(ln, name)) {
        s->locals[i].name_sym = sym;
        return &s->locals[i];
      }
    }
  }
  return NULL;
}
/* Update the name->index hash after a local is appended to `locals`. */
void scope_locals_appended(Scope *s) {
  if (!s->lidx) return;
  if (s->nlocals * 4 > s->lidx_cap) { free(s->lidx); s->lidx = NULL; s->lidx_cap = 0; }
  else scope_lidx_add(s, s->nlocals - 1);
}
static unsigned g_locals_gen = 0;
unsigned comp_locals_gen(void) { return g_locals_gen; }

typedef struct { const char *slot, *wr; int frame, decl, node; } LnEntry;
static int ln_by_slot(const void *x, const void *y) {
  const LnEntry *a = x, *b = y;
  if (a->frame != b->frame) return a->frame < b->frame ? -1 : 1;
  int r = strcmp(a->slot, b->slot);
  return r ? r : a->decl != b->decl ? (a->decl < b->decl ? -1 : 1) : a->node - b->node;
}
static int ln_by_decl(const void *x, const void *y) {
  const LnEntry *a = x, *b = y;
  if (a->decl != b->decl) return a->decl < b->decl ? -1 : 1;
  int r = strcmp(a->wr, b->wr);
  return r ? r : a->node - b->node;
}
/* The slot invariant of the local names (comp_name_locals): every local a scope that is no frame root
   declares carries a slot name, recorded with the name the program wrote (its `wname`); within a frame (the def
   or the program a scope is in) a slot names one declaration (the declaring scope and the name written) and a
   declaration has one slot. A copy of a scope (nt_clone_subtree, `clone_of`) is its source's declaration, run
   at another place; a pass that makes a new declaration of a written name gives it a slot of its own.
   It does not cover: a local with no `decl` (a temporary a pass invents: `__pv`, `__py`, `__ewi_v`, `__sm_*`,
   `__bs*`, and the nodes subtree_rename_local gives a model of -1), whose name is the pass's own and is not
   proved unique here; the slots a pass names itself (P_, D<n>_), checked only to be recorded; and the copies of
   a scope, which share their source's slots by design (two copies in one frame are not reported). */
void local_names_check(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = nt_parents(nt);
  LnEntry *e = NULL; int n = 0, cap = 0;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (nt_kind(nt, id) == NK_NONE) continue;
    if (!comp_is_local_node(k)) continue;
    const char *nm = nt_str(nt, id, "name");
    int d = (int)nt_int(nt, id, "decl", -1);
    if (!nm || d < 0 || d >= nt->count) continue;
    const char *w = nt_wname(nt, id);
    if (!decl_is_frame_root(nt, d) && (!nt_slot_written(nt, nm) || strcmp(nt_slot_written(nt, nm), w))) {
      fprintf(stderr, "plan-check: local-name: node %d %s %s of scope %d (%s) carries no slot of its written name\n",
              id, nt_type(nt, id), nm, d, nt_type(nt, d));
      continue;
    }
    int fr = d;
    while (fr >= 0 && !decl_is_frame_root(nt, fr)) fr = par[fr];
    SP_VEC_ENSURE(e, cap, n + 1, 256);
    e[n++] = (LnEntry){ nm, w, fr, (int)nt_int(nt, d, "clone_of", d), id };
  }
  qsort(e, (size_t)n, sizeof *e, ln_by_slot);
  for (int i = 1; i < n; i++)
    if (e[i].frame == e[i - 1].frame && !strcmp(e[i].slot, e[i - 1].slot) && e[i].decl != e[i - 1].decl)
      fprintf(stderr, "plan-check: local-name: slot %s names the declarations of scopes %d and %d (nodes %d, %d)\n",
              e[i].slot, e[i - 1].decl, e[i].decl, e[i - 1].node, e[i].node);
  qsort(e, (size_t)n, sizeof *e, ln_by_decl);
  for (int i = 1; i < n; i++)
    if (e[i].decl == e[i - 1].decl && !strcmp(e[i].wr, e[i - 1].wr) && strcmp(e[i].slot, e[i - 1].slot) &&
        nt_slot_minted(nt, e[i].slot) && nt_slot_minted(nt, e[i - 1].slot))
      fprintf(stderr, "plan-check: local-name: `%s` of scope %d has slots %s and %s (nodes %d, %d)\n",
              e[i].wr, e[i].decl, e[i - 1].slot, e[i].slot, e[i - 1].node, e[i].node);
  free(e);
}

/* Record the name the program wrote for slot lv: none when it is the slot's own */
void lv_set_wname(LocalVar *lv, const char *wname) {
  if (wname == lv->wname) return;
  free(lv->wname);
  lv->wname = wname && !sp_streq(wname, lv->name) ? sp_xstrdup(wname) : NULL;
}

LocalVar *scope_local_intern(Scope *s, const char *name) {
  Scope *host = scope_env_owner(s, name);
  if (host) return scope_local_intern(host, name);
  LocalVar *lv = scope_local(s, name);
  if (lv) return lv;
  SP_VEC_ENSURE(s->locals, s->clocals, s->nlocals + 1, 8);
  g_locals_gen++;
  lv = &s->locals[s->nlocals++];
  memset(lv, 0, sizeof *lv);
  lv->name = sp_xstrdup(name);
  *(TyKind *)&lv->type = TY_UNKNOWN;
  lv->owner = s->idx;
  comp_touch_scope(s->idx);    /* a new local is a change of the scope's table */
  why_reset(&lv->why);
  lv->last_src = -1;
  lv->gc_root = 0;
  lv->is_param = 0;
  lv->is_block_param = 0;
  lv_set_proc_ret(lv, TY_UNKNOWN);
  { lv->is_cell = 0; comp_touch_scope(lv->owner); }
  lv->cell_shadow = 0;
  lv->cell_outlives = 0;
  lv->init_guarded = 0;
  lv->rbs_seeded = 0;
  lv->rbs_type = TY_UNKNOWN;
  lv->push_widened = 0;
  lv->poly_dispatch_widened = 0;
  lv->or_written = 0;
  lv->maybe_unset = 0;
  lv->poly_hash_pin = 0;
  lv->poly_array_pin = 0;
  lv->nullable_int = 0;
  lv->nil_passed = 0;
  lv->bounded_counter = 0;
  lv->nullable_int_elem = 0;
  lv->arr_or_nil = 0;
  lv->poly_ctr = 0;
  lv->oa_pin = TY_UNKNOWN;
  lv->boxed_push_elem = TY_UNKNOWN;
  lv->push_fill_elem = TY_UNKNOWN;
  lv->boxed_known_elem = TY_UNKNOWN;
  lv->boxed_store_key = TY_UNKNOWN;
  lv->boxed_store_val = TY_UNKNOWN;
  lv->boxed_dproc_store = 0;
  lv->store_key_src = 0;
  lv->store_val_src = 0;
  lv->store_push_src = 0;
  lv->store_elems_src = 0;
  lv->store_splat_src = 0;
  lv->store_merge_src = 0;
  lv->store_merge_nblocks = 0;
  lv->store_rest_src = 0;
  scope_locals_appended(s);
  return lv;
}

/* Does method (or block) scope `m` say `**nil`? It refuses any keyword --
   CRuby's "no keywords accepted", ahead of its count -- where a method
   declaring no keyword parameter would take them as a positional Hash. */
int scope_refuses_keywords(Compiler *c, const Scope *m) {
  /* A `def w(...)` the __fwd_N model binds (a yielding parent reached by
     `super(...)` or `new(...)`) hands every keyword on to its target, which
     refuses them when it says `**nil`: the forwarder refuses them for it,
     as its synthesized keyword params would carry them nowhere. */
  for (int hops = 0; m && m->fwd_target1 > 0 && hops < 32; hops++) m = &c->scopes[m->fwd_target1 - 1];
  if (!m || m->def_node < 0) return 0;
  int pn = nt_ref(c->nt, m->def_node, "parameters");
  if (pn >= 0 && nt_kind(c->nt, pn) == NK_BlockParametersNode) pn = nt_ref(c->nt, pn, "parameters");
  int kr = pn >= 0 ? nt_ref(c->nt, pn, "keyword_rest") : -1;
  return kr >= 0 && nt_kind(c->nt, kr) == NK_NoKeywordsParameterNode;
}

/* Collection is how every compile runs: a refusal stopped the run at the
   first one, and a program brought over from CRuby learned its gaps one
   compile at a time. Now each unit's refusals are reported and the next
   unit is emitted; the run still fails at the end (codegen_program), and
   nothing is written. SP_COLLECT_ERRORS keeps its old meaning on top: the
   gaps are dropped and the rest is emitted anyway, which is what the
   collect-errors gate and a reduction want. */
int collect_mode(void) { return 1; }

void comp_prep_chain_add(ClassInfo *ci, const char *from, const char *to) {
  if (ci->nprep_chain >= ci->cprep_chain) {
    ci->cprep_chain = ci->cprep_chain ? ci->cprep_chain * 2 : 4;
    ci->prep_from = sp_xrealloc(ci->prep_from, sizeof(char *) * (size_t)ci->cprep_chain);
    ci->prep_to   = sp_xrealloc(ci->prep_to,   sizeof(char *) * (size_t)ci->cprep_chain);
  }
  ci->prep_from[ci->nprep_chain] = sp_xstrdup(from);
  ci->prep_to[ci->nprep_chain]   = sp_xstrdup(to);
  ci->nprep_chain++;
}

const char *comp_super_shadow(Compiler *c, const Scope *s) {
  if (!s || !s->name) return NULL;
  /* A proc-form clone has no chain entry of its own: its super reaches the
     shadow the method's does -- the shadow's own clone when it has one, as
     the clone of a class's initialize does that calls super into an included
     module's on a cycle of constructors, or the shadow itself. A yielding
     shadow without a clone is kept so make_yield_proc_forms can give it one.
     Sent up the parent chain instead, it skipped that method or raised "no
     superclass method". */
  const Scope *m = s->is_proc_form && s->pf_source ? &c->scopes[s->pf_source - 1] : s;
  char key[320];
  snprintf(key, sizeof key, "%s%s", m->is_cmethod ? "self." : "", m->name);
  const char *t = comp_prep_chain_target(c, m->class_id, key);
  /* (the class's own def of a name it defines again is behind the prepends too, whose links lead to the later def) */
  while (t && m->shadow == SHADOW_NONE && !m->origin_module_ci && m->def_node >= 0 && m->entry == ENTRY_NONE && comp_name_is_shadow_copy(c, t, SHADOW_PREP)) {
    snprintf(key, sizeof key, "%s%s", m->is_cmethod ? "self." : "", t);
    t = comp_prep_chain_target(c, m->class_id, key);
  }
  if (m == s || !t) return t;
  int k = call_target(c, -1, m->class_id, t, CT_OWN | (m->is_cmethod ? CT_CMETHOD : 0), NULL);
  if (k < 0) return NULL;
  return c->scopes[k].pf_clone ? c->scopes[c->scopes[k].pf_clone - 1].name : t;
}

void comp_cprep_chain_add(ClassInfo *ci, const char *from, const char *to) {
  char key[320];
  snprintf(key, sizeof key, "self.%s", from);
  comp_prep_chain_add(ci, key, to);
}

const char *comp_prep_chain_target(Compiler *c, int class_id, const char *name) {
  if (class_id < 0 || class_id >= c->nclasses || !name) return NULL;
  ClassInfo *ci = &c->classes[class_id];
  for (int k = 0; k < ci->nprep_chain; k++)
    if (sp_streq(ci->prep_from[k], name)) return ci->prep_to[k];
  return NULL;
}

/* Is this `super` (with or without arguments) Class#new? Inside a class
   method `new` whose ancestors define no class method of that name, the
   parent is Class itself: `def self.new(x) = super(x * 10)` allocates the
   receiving class and runs its initialize. The class-method chain answered
   "no superclass method", and so did every call that reached one. */
/* The class a `super` in class_id's methods starts its lookup in: the
   parent, and past the top of an explicit chain, Object -- where a method the
   program defines on Object is every class's superclass method. A module's
   super is its includer's, and a class method's chain has no such end. */
int comp_super_parent(Compiler *c, int class_id, int is_cmethod) {
  if (class_id < 0) return -1;
  int p = c->classes[class_id].parent;
  if (p >= 0 || is_cmethod) return p;
  int obj = comp_core_class(c, CORE_OBJECT);
  if (obj < 0 || obj == class_id) return -1;
  if (comp_class_is_module(c, &c->classes[class_id])) return -1;
  /* under BasicObject with no Kernel among its ancestors, neither Object
     nor Kernel is in the chain: a super finds no method there (one that
     includes Kernel reaches Kernel's methods through Object's chain, as
     before). The record answers it (elab_class_kernel), and the call plan's cells where an include that may not
     run decides (cplan_class_kernel: the super is then guarded, ver_kernel_guards). */
  if (cplan_class_kernel(c, class_id) == KERN_LACKS) return -1;
  return obj;
}

/* The builtin class at the top of class cid's chain, by name: a reopening's
   own class, Struct or Data, the builtin its superclass constant names (Array,
   Hash, String, an Exception), BasicObject for a blank slate, else Object.
   NULL for a native class and for a superclass the method tables do not know
   (an expression): nothing says what its methods are. *self: cid is that
   reopening itself. */
const char *comp_super_builtin_root(Compiler *c, int cid, int *self) {
  int k = cid, n = 0;
  if (self) *self = 0;
  for (; k >= 0 && n < 256; n++, k = c->classes[k].parent) {
    if (c->classes[k].is_native_class || c->classes[k].nsub_root > 0) return NULL;   /* (a native class has its own methods) */
    if (c->classes[k].parent < 0) break;
  }
  if (k < 0) return NULL;
  const char *kn = c->classes[k].name;
  if (kn && is_builtin_reopen(kn)) {
    if (self) *self = k == cid;
    return kn;
  }
  if (c->classes[k].is_data) return "Data";
  if (c->classes[k].is_struct) return "Struct";
  int sc = c->classes[k].def_node >= 0 ? class_def_super(c->nt, c->classes[k].def_node) : -1;
  /* (a builtin exception named by its path, Math::DomainError, is read whole) */
  const char *sn = sc >= 0 ? superclass_builtin_exc_name(c, c->nt, sc) : NULL;
  if (!sn && sc >= 0 && (nt_is_const_ref_kind(nt_kind(c->nt, sc))))
    sn = nt_str(c->nt, sc, "name");
  if (class_is_blank_slate(c, k)) return cplan_class_kernel(c, cid) == KERN_LACKS ? "BasicObject" : "Object";
  if (sn && builtin_table_known(sn)) return sn;
  /* (the superclass named by an alias of the builtin, `Obj = Array`: an embedding one is
     read off the class, another off the constant written once) */
  if (comp_ary_root(c, k) >= 0) return core_class_name(comp_arysub_builtin(c, k));
  for (int hop = 0; sn && hop < 8 && !builtin_table_known(sn) && comp_class_c_name_lookup(c, sn) < 0; hop++) {
    int w = const_single_write(c, sn), v = w >= 0 ? nt_ref(c->nt, w, "value") : -1;
    if (v < 0 || !nt_is_const_ref_kind(nt_kind(c->nt, v))) break;
    sn = nt_str(c->nt, v, "name");
    if (sn && builtin_table_known(sn)) return sn;
  }
  return sc >= 0 ? NULL : "Object";
}
/* See compiler.h. */
const char *comp_builtin_owner(Compiler *c, int cid, const char *name) {
  const char *root = comp_super_builtin_root(c, cid, NULL);
  return root ? builtin_super_owner(root, name, 0) : NULL;
}
/* The builtin whose method a `super` named uname in instance method scope s
   reaches once no program method answers it (the call plan's, for the plan
   to copy; see MethodLookup.bowner): the first ancestor of the chain's
   builtin root that has the name, as builtin_super_owner gives it, NULL for
   none. The site's own place is the root's when the method is the root
   reopening's own or a module included into it (its methods come first), not
   when a module is prepended to it. */
const char *comp_super_bowner(Compiler *c, const Scope *s, const char *uname) {
  if (!uname || s->is_cmethod || s->class_id < 0) return NULL;
  int self = 0;
  const char *root = comp_super_builtin_root(c, s->class_id, &self);
  return root ? builtin_super_owner(root, uname, self && !s->is_prepend_copy) : NULL;
}

/* The proc-form clone scope `s` runs, or -1. A def that was cloned holds its
   clone (Scope.pf_clone), a version a call binds by the load record its own.
   A yielding def that lost its name to a later one in its class and that no
   call binds so, a reopen or a copy an include makes (pf_by_name), runs the
   clone of the def that won: the method table's "a name runs its last def",
   asked here, at the reader's site, as the table's answer for s's own name.
   A version entry of a class that inherits the name defines none of its own
   (its versions are an ancestor's): it runs the clone of the nearest
   ancestor's def, as that ancestor's own entry does. */
int comp_scope_pf_clone(Compiler *c, const Scope *s) {
  if (s->pf_clone) return s->pf_clone - 1;
  if (!s->pf_by_name || !s->name) return -1;
  int fl = s->class_id < 0 ? CT_TOP : CT_OWN | (s->is_cmethod ? CT_CMETHOD : 0);
  int last = call_target(c, -1, s->class_id, s->name, fl, NULL);
  if (last >= 0 && last != s->idx && c->scopes[last].pf_clone) return c->scopes[last].pf_clone - 1;
  if (!s->entry || s->class_id < 0) return -1;
  for (int k = c->classes[s->class_id].parent, steps = 0; k >= 0 && steps < c->nclasses; k = c->classes[k].parent, steps++) {
    int a = call_target(c, -1, k, s->name, fl, NULL);
    if (a < 0 || a == s->idx) continue;
    if (c->scopes[a].pf_clone) return c->scopes[a].pf_clone - 1;
    if (c->scopes[a].pf_by_name) return comp_scope_pf_clone(c, &c->scopes[a]);
    return -1;
  }
  return -1;
}

/* Which actual argument fills parameter `idx`, or -1 for its default.

   Ruby funds the required parameters first and spends what is left on the
   optional ones, so with a leading optional (`def f(x = 1, y)`) the single
   argument of `f(8)` goes to `y` and `x` takes its default. Reading argv[idx]
   positionally put it in the wrong slot and left the required parameter at its
   zero value, and the arity check -- walking the list and raising at the first
   undefaulted parameter past the argument count -- rejected the call outright.

   Everything here is gated on opt_before_required, which is false for every
   conventional shape: the rest of the file's reading of a parameter list,
   including Scope's documented "requireds then optionals" order and
   nrequired's index-past-the-last-required meaning, is left exactly as it
   was. Prism files a required parameter after an optional under "posts",
   so an optional with posts beside it is one Ruby funds late. nrequired --
   the index past the LAST required parameter -- could not say it: a required
   KEYWORD counts there too, and `def f(a, b = 0, k:)` read as a leading
   optional. It is still the answer for a scope with no def's parameter list
   to read (a synthesized one, a block's). */
void scope_param_shape(Compiler *c, Scope *m) {
  const NodeTable *nt = c->nt;
  if (m->ps_nt == (const void *)nt && m->ps_edits == nt->edits && m->ps_def == m->def_node) return;
  m->ps_nt = nt; m->ps_edits = nt->edits; m->ps_def = m->def_node;
  int pn = m->def_node >= 0 ? nt_ref(nt, m->def_node, "parameters") : -1;
  m->ps_pn = pn; m->ps_nkw = 0; m->ps_kws = NULL; m->ps_fwd = 0; m->ps_obr = -1;
  if (pn >= 0) {
    m->ps_kws = nt_arr(nt, pn, "keywords", &m->ps_nkw);
    int kwr = nt_ref(nt, pn, "keyword_rest");
    NodeKind kwr_type_k = nt_kind(nt, kwr);
    m->ps_fwd = kwr_type_k == NK_ForwardingParameterNode;
  }
  if (pn >= 0 && nt_kind(nt, pn) == NK_ParametersNode) {
    int on = 0, postn = 0;
    nt_arr(nt, pn, "optionals", &on);
    nt_arr(nt, pn, "posts", &postn);
    m->ps_obr = on > 0 && postn > 0;
  }
  else if (pn < 0 && m->def_node >= 0 && nt_kind(nt, m->def_node) == NK_DefNode) m->ps_obr = 0;
}

int opt_before_required(Compiler *c, Scope *m) {
  scope_param_shape(c, m);
  if (m->ps_obr >= 0) return m->ps_obr;
  for (int i = 0; i < m->nrequired && i < m->nparams; i++)
    if (m->pdefault && m->pdefault[i] >= 0) return 1;
  return 0;
}

int arg_slot_for_param(Compiler *c, Scope *m, int idx, int argc) {
  if (idx < 0 || idx >= m->nparams) return -1;
  if (!opt_before_required(c, m)) return idx < argc ? idx : -1;
  /* keywords and a **rest sit in pnames too but take no positional
     argument; map over the positional prefix only. A **kw was mapped by
     position once, so `def m(a = 1, b, **kw)` given one argument bound it
     to a and left b nil. */
  int n = m->nparams;
  while (n > 0 && (n - 1 == m->kwrest_idx || callee_param_is_declared_kwarg(c, m, m->pnames[n - 1]))) n--;
  if (idx >= n || idx == m->rest_idx) return -1;
  int pre = 0;
  while (pre < n && (!m->pdefault || m->pdefault[pre] < 0)) pre++;
  int opt_end = pre;
  while (opt_end < n && m->pdefault && m->pdefault[opt_end] >= 0) opt_end++;
  /* a *rest sits between the optionals and the trailing requireds and takes
     only what is left once both are funded: `def r(a = {}, *rest, c)` called
     `r(5)` binds c and leaves a at its default, where mapping it positionally gave a the 5 too */
  int post_from = (m->rest_idx >= 0 && m->rest_idx == opt_end) ? opt_end + 1 : opt_end;
  if (post_from >= n) return idx < argc ? idx : -1;   /* optionals trail after all */
  int post = n - post_from;
  if (idx < pre) return idx < argc ? idx : -1;
  if (idx < opt_end) {
    int avail = argc - pre - post;      /* optionals this call can fund */
    int k = idx - pre;
    return k < avail ? pre + k : -1;
  }
  int at = argc - (n - idx);            /* trailing required: count from the end */
  return at >= pre ? at : -1;
}

/* True if `name` is one of the callee's explicit keyword parameters (`k:` /
   `k: default`). Only keyword params consume a key from a forwarded `**hash`;
   positional params with the same name do not. Read from the callee's AST
   `keywords` array rather than pnames[], which mixes positional and keyword. */
int callee_has_kwarg(Compiler *c, Scope *m, const char *name) {
  if (!m || !name || m->def_node < 0) return 0;
  scope_param_shape(c, m);
  if (m->ps_pn < 0) return 0;
  /* A `def m(...)` forwarding method synthesizes a key-NAMED param for every
     keyword its call sites pass (analyze_scope), so those params are
     keyword-matchable even though the AST declares no keywords. Positional
     synthesized params (__fwd_N) can never collide with a real key name. */
  if (m->ps_fwd) return 1;
  for (int i = 0; i < m->ps_nkw; i++) {
    const char *kpn = nt_str(c->nt, m->ps_kws[i], "name");
    if (kpn && sp_streq(kpn, name)) return 1;
  }
  return 0;
}

/* Like callee_has_kwarg, but for a param that is a REAL declared keyword param
   (present in the def's keywords list). Unlike callee_has_kwarg it does NOT
   treat every param of a `...` forwarding method as keyword-matchable, so it
   answers "can this param be bound by position?" (#3114). */
int callee_param_is_declared_kwarg(Compiler *c, Scope *m, const char *name) {
  if (!m || !name || m->def_node < 0) return 0;
  scope_param_shape(c, m);
  for (int i = 0; i < m->ps_nkw; i++) {
    const char *kpn = nt_str(c->nt, m->ps_kws[i], "name");
    if (kpn && sp_streq(kpn, name)) return 1;
  }
  return 0;
}

/* A *rest method a class-value or boxed dispatch can call by packing the
   arguments no positional parameter takes into its rest: the rest is the
   boxed array a splat parameter starts as, and no keyword rides beside it
   (FFI::Struct.layout, a getter and a DSL in one, read as `klass.layout`). */
int rest_packable_arm(Compiler *c, Scope *s) {
  if (!cls_switch_rest_arm(c, s) || s->kwrest_idx >= 0) return 0;
  for (int a = 0; a < s->nparams; a++)
    if (callee_param_is_declared_kwarg(c, s, s->pnames[a])) return 0;
  return 1;
}

/* ...and one the switch of a class-valued call can call (cplan_cls_value_arms): each arm binds the
   call's held operands by the binder a direct call uses (emit_args_filled), which takes keywords
   beside a rest, so only the rest's own boxed array is asked of it */
int cls_switch_rest_arm(Compiler *c, Scope *s) {
  (void)c;
  if (!s || s->rest_idx < 0) return 0;
  LocalVar *rl = scope_local(s, s->pnames[s->rest_idx]);
  return !rl || rl->type == TY_POLY_ARRAY || rl->type == TY_UNKNOWN;
}

/* True when the callee declares a keyword parameter (`k:` / `k: 1`). Ruby
   then takes a braceless `f(a, j: 2)` as keywords whatever its keys, so the
   hash is never one more positional argument and a key no parameter names is
   an unknown keyword -- not the options hash it is for a callee without
   keywords. */
int callee_declares_kwargs(Compiler *c, Scope *m) {
  if (!m || m->def_node < 0) return 0;
  scope_param_shape(c, m);
  return m->ps_nkw > 0;
}

/* The proc-form clone of scope `s`, or -1. Made in analyze (make_yield_proc_forms):
   a second scope on the same class holding an independently typed copy of the
   body whose yields answer poly, linked from `s` (Scope.pf_clone). */
int scope_proc_form_of(Compiler *c, int s) {
  if (s < 0 || s >= c->nscopes) return -1;
  Scope *sc = &c->scopes[s];
  return sc->yields ? comp_scope_pf_clone(c, sc) : -1;
}

/* Whether method `mi`'s own body reads or writes an instance variable, in any
   form: a multiple-assignment target and `&&=` included. The top-level
   include path asks it twice, to inline and to refuse, and the two lists it
   replaced drifted apart once already. */
int scope_uses_ivars(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  for (int nid = 0; nid < nt->count; nid++) {
    if (c->nscope[nid] != mi) continue;
    switch (nt_kind(nt, nid)) {
      case NK_InstanceVariableReadNode: case NK_InstanceVariableWriteNode:
      case NK_InstanceVariableOperatorWriteNode: case NK_InstanceVariableOrWriteNode:
      case NK_InstanceVariableAndWriteNode: case NK_InstanceVariableTargetNode:
        return 1;
      default: break;
    }
  }
  return 0;
}

const Scope *comp_super_site(Compiler *c, const Scope *s) {
  int pf = s->is_proc_form;
  /* (a link never reaches its own chain again: a cycle is a bug at the link) */
  for (int steps = 0; s->super_of; steps++) {
    assert(steps <= c->nscopes);
    s = &c->scopes[s->super_of - 1];
  }
  /* a proc-form clone of a copy supers as the owner's proc-form clone does */
  if (pf && !s->is_proc_form) {
    int k = comp_scope_pf_clone(c, s);
    if (k >= 0) s = &c->scopes[k];
  }
  return s;
}

/* What a `super` that no program ancestor answers reaches when the
   method is one of BasicObject's or Kernel's that Spinel answers for any
   object of a program class: SUPER_OBJ_SAME (==, equal?, eql?: the same
   object), SUPER_OBJ_FALSE (!, nil?), SUPER_OBJ_FROZEN (frozen?),
   SUPER_OBJ_SELF (itself) or SUPER_OBJ_ROW (the name of a Kernel builtin row,
   respond_to_missing?: the row's answer); 0 for any
   other, and for a super `id` that
   passes a splat, a keyword, a forwarded list or a count the method does
   not take. Only a plain class qualifies
   (comp_plain_class): a builtin ancestor (Struct, Exception, an Array
   subclass, a native class) or a core module it includes (Comparable) has
   its own ==. Kernel's names need Kernel in the
   chain, so a class under BasicObject without it still raises. A method of
   the name in a program's Object, Kernel or BasicObject is not this one. */
/* See compiler.h. */
int comp_zsuper_plain_params(Compiler *c, const Scope *s, int *out, int cap) {
  const NodeTable *nt = c->nt;
  int pn = s->def_node >= 0 ? nt_ref(nt, s->def_node, "parameters") : -1, n = 0, k = 0;
  if (pn < 0) return 0;
  const char *arrs[] = { "posts", "keywords" };
  for (int i = 0; i < 2; i++) { (void)nt_arr(nt, pn, arrs[i], &k); if (k) return -1; }
  if (nt_ref(nt, pn, "rest") >= 0 || nt_ref(nt, pn, "keyword_rest") >= 0) return -1;
  /* (an optional's value as it stands is passed too) */
  const int *rq = nt_arr(nt, pn, "requireds", &n), *op = nt_arr(nt, pn, "optionals", &k);
  if (n + k != s->nparams) return -1;
  for (int i = 0; out && i < n + k && i < cap; i++) out[i] = i < n ? rq[i] : op[i - n];
  return n + k;
}
/* The plain argument count a super passes, or -1 for a splat, a keyword
   or a forwarded list: a bare super's comes from the method's requireds
   and optionals (comp_zsuper_plain_params). */
int comp_super_plain_argc(Compiler *c, int id, const Scope *s) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) == NK_ForwardingSuperNode) return comp_zsuper_plain_params(c, s, NULL, 0);
  int n; const int *av = nt_call_args(nt, id, &n);
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k == NK_SplatNode || k == NK_ForwardingArgumentsNode || k == NK_KeywordHashNode || k == NK_BlockArgumentNode)
      return -1;
  }
  return n;
}
/* See compiler.h. */
int comp_super_blockarg_effect(const NodeTable *nt, int id) {
  int bk = nt_ref(nt, id, "block");
  int e = bk >= 0 && nt_kind(nt, bk) == NK_BlockArgumentNode ? nt_ref(nt, bk, "expression") : -1;
  /* a variable's read has no effect, and a block parameter of the
     method is not in scope where the fold is emitted */
  NodeKind ek = e >= 0 ? nt_kind(nt, e) : NK_NilNode;
  /* (the operand desugar_block_arg_order ran ahead of the super is still to be converted) */
  const char *held = ek == NK_LocalVariableReadNode ? nt_str(nt, e, "name") : NULL;
  if (held && strncmp(held, "__bo_", 5) == 0) return e;
  if (e < 0 || nt_is_lvar_or_ivar_read_kind(ek) ||
      ek == NK_GlobalVariableReadNode || ek == NK_NilNode || ek == NK_SymbolNode)
    return -1;
  return e;
}
const BuiltinOp *comp_super_kernel_row(Compiler *c, const Scope *s, const char *uname, int id) {
  const BuiltinOp *op = uname ? bop_find(BOP_KERNEL, uname, comp_super_plain_argc(c, id, s), 0) : NULL;
  return op && !(op->flags & BOPF_INTERNAL) ? op : NULL;
}
/* May a super in a def of respond_to_missing? pass the two arguments respond_to? gives it? Not where a call of the
   program passes another count, or where the program takes a Method of the name. Read once over the program's calls,
   and again when nodes are added. */
static int rtm_callers_pass_two(Compiler *c) {
  static const NodeTable *at; static int count, answer;
  const NodeTable *nt = c->nt;
  if (at == nt && count == nt->count) return answer;
  at = nt; count = nt->count;
  int lo, hi;
  answer = fwd_call_counts(nt, RESPOND_TO_MISSING_NAME, 0, &lo, &hi) && (lo > hi || (lo == 2 && hi == 2));
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (!answer) break;
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    int an, maker = 0; const int *av = nt_call_args(nt, id, &an);
    for (int i = 0; i < an; i++) {
      NodeKind k = nt_kind(nt, av[i]);
      const char *lit = k == NK_SymbolNode ? nt_str(nt, av[i], "value") : k == NK_StringNode ? nt_str(nt, av[i], "content") : NULL;
      if (maker && lit && is_respond_to_missing_method(lit)) answer = 0;
      if (i == 0) maker = str_in(nm, method_object_maker_names) || (is_send_family(nm) && lit && str_in(lit, method_object_maker_names));
      if (i == 0 && str_in(nm, method_object_maker_names) && lit && is_respond_to_missing_method(lit)) answer = 0;
    }
  }
  return answer;
}
/* May the subtree at n change the rest parameter named rest? Reading an element or a count does not. */
static int rtm_may_change_rest(const NodeTable *nt, int n, const char *rest) {
  NodeKind k = nt_kind(nt, n);
  int skip = -1;
  if (k == NK_CallNode) {
    int r = nt_ref(nt, n, "receiver");
    static const char *const reads[] = { "[]", "first", "last", "length", "size", "count", "empty?", "include?", "==", NULL };
    const char *m = nt_str(nt, n, "name");
    if (r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode && m && str_in(m, reads) && nt_ref(nt, n, "block") < 0) skip = r;
  }
  else if (k != NK_RestParameterNode) {
    const char *name = nt_str(nt, n, "name");
    if (name && sp_streq(name, rest)) return 1;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (ch >= 0 && ch != skip && rtm_may_change_rest(nt, ch, rest)) return 1;
  return 0;
}
/* A bare super in a respond_to_missing? with a rest: its arguments are the name and include_all, which Kernel's
   answers false. */
int comp_super_rest_respond_to_missing(Compiler *c, const Scope *s, const char *uname, int id) {
  const NodeTable *nt = c->nt;
  if (!uname || !is_respond_to_missing_method(uname) || nt_kind(nt, id) != NK_ForwardingSuperNode) return 0;
  int pn = s->def_node >= 0 ? nt_ref(nt, s->def_node, "parameters") : -1;
  int rest = pn >= 0 ? nt_ref(nt, pn, "rest") : -1;
  if (rest < 0 || nt_kind(nt, rest) != NK_RestParameterNode || nt_ref(nt, pn, "keyword_rest") >= 0) return 0;
  int req = 0, posts = 0, kws = 0;
  (void)nt_arr(nt, pn, "requireds", &req);
  (void)nt_arr(nt, pn, "posts", &posts);
  (void)nt_arr(nt, pn, "keywords", &kws);
  if (req > 2 || posts || kws) return 0;
  const char *rn = nt_str(nt, rest, "name");
  int body = nt_ref(nt, s->def_node, "body");
  if (rn && body >= 0 && rtm_may_change_rest(nt, body, rn)) return 0;
  return rtm_callers_pass_two(c);
}
int comp_super_object_builtin(Compiler *c, const Scope *s, const char *uname, int id) {
  if (!s || s->is_cmethod || !uname || s->class_id < 0 || s->class_id >= c->nclasses) return 0;
  int kind = 0, nargs = 0, kernel = 0;
  /* Kernel's own row of the name (BOP_KERNEL) answers the super from any
     program class: the core classes that define the name themselves
     (Exception's private one) answer as the row does */
  const BuiltinOp *krow = comp_super_kernel_row(c, s, uname, id);
  int any_core = krow != NULL;
  switch (object_super_arm(uname)) {
  case OSA_SAME: kind = SUPER_OBJ_SAME; nargs = 1; break;
  case OSA_KERNEL_SAME: kind = SUPER_OBJ_SAME; nargs = 1; kernel = 1; break;
  case OSA_FALSE: kind = SUPER_OBJ_FALSE; break;
  case OSA_KERNEL_FALSE: kind = SUPER_OBJ_FALSE; kernel = 1; break;
  case OSA_FROZEN: kind = SUPER_OBJ_FROZEN; kernel = 1; break;
  case OSA_SELF: kind = SUPER_OBJ_SELF; kernel = 1; break;
  case OSA_HASH: kind = SUPER_OBJ_HASH; kernel = 1; break;
  case OSA_DUP: kind = SUPER_OBJ_DUP; kernel = 1; break;
  default:
    if (any_core) { kind = SUPER_OBJ_ROW; nargs = comp_super_plain_argc(c, id, s); kernel = 1; }
    break;
  }
  int pargc = comp_super_plain_argc(c, id, s);
  if (comp_super_rest_respond_to_missing(c, s, uname, id)) { kind = SUPER_OBJ_FALSE; kernel = any_core = 1; nargs = pargc; }
  /* (`def hash(...) = super` hands on the call's arguments, none for the ones a call of the program makes) */
  if ((kind == SUPER_OBJ_HASH || kind == SUPER_OBJ_DUP) && pargc < 0 && nt_kind(c->nt, id) == NK_ForwardingSuperNode &&
      s->def_node >= 0) {
    int pn = nt_ref(c->nt, s->def_node, "parameters"), kr = pn >= 0 ? nt_ref(c->nt, pn, "keyword_rest") : -1;
    if (kr >= 0 && nt_kind(c->nt, kr) == NK_ForwardingParameterNode && s->nparams == 0) pargc = 0;
  }
  if (!kind || pargc != nargs) return 0;
  /* (Kernel#hash and #dup of the reopened Object: a reopened plain class's reach them as a call on self, BSP_OBJECT) */
  if (kind == SUPER_OBJ_HASH || kind == SUPER_OBJ_DUP) {
    /* (a block argument that is not nil is converted to a Proc, a TypeError for a value with no to_proc: left to
       the lookup, which finds no method) */
    int bk = nt_ref(c->nt, id, "block"), be = bk >= 0 && nt_kind(c->nt, bk) == NK_BlockArgumentNode ? nt_ref(c->nt, bk, "expression") : -1;
    if (be >= 0 && nt_kind(c->nt, be) != NK_NilNode) return 0;
    int self = 0;
    const char *root = comp_super_builtin_root(c, s->class_id, &self);
    if (!self || !root || builtin_core_class_slot(root) != CORE_OBJECT) return 0;
  }
  /* (Comparable reached through Object's own include answers == too) */
  if (!any_core && kind != SUPER_OBJ_HASH && kind != SUPER_OBJ_DUP && (!comp_plain_class(c, s->class_id) || class_is_comparable(c, s->class_id))) return 0;
  /* the method runs for a subclass's instance too, and a subclass that
     includes Comparable answers == by <=> */
  for (int k = 0; k < c->nclasses && !any_core && kind != SUPER_OBJ_HASH && kind != SUPER_OBJ_DUP; k++)
    if (k != s->class_id && is_descendant(c, k, s->class_id) &&
        (!comp_plain_class(c, k) || class_is_comparable(c, k))) return 0;
  int root = s->class_id;
  for (int d = 0; c->classes[root].parent >= 0 && d < 64; d++) root = c->classes[root].parent;
  if (kernel && class_is_blank_slate(c, root) && comp_super_parent(c, root, 0) < 0) return 0;
  /* (a method of the program's Object, Kernel or BasicObject is the plan's;
     a program's Kernel def is reached with its receiver as self, which the
     super cannot give it yet: it raises as it did) */
  return cplan_super_target(c, id, s, NULL) < 0 && !cplan_kernel_def(c, uname) ? kind : 0;
}

int comp_super_is_class_new(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  if (!nt_is_super_kind(k)) return 0;
  Scope *s = comp_scope_of(c, id);
  if (!s || !s->is_cmethod || s->class_id < 0 || !s->name) return 0;
  const char *u = comp_scope_user_name(s);
  if (!sp_streq(u, "new") && !(s->is_proc_form && sp_streq(u, "new#pf"))) return 0;
  if (comp_super_shadow(c, s)) return 0;
  return cplan_super_target(c, id, s, NULL) < 0;
}

/* Can a `self.new` called on class k build k, k a descendant of the class
   whose method it is? Only where some reached code names k: a class none
   does has no instance and none of its methods is compiled
   (compute_reachable, #10592), so no arm builds it. */
int comp_new_receiver(Compiler *c, int k) {
  return k >= 0 && !c->classes[k].unreferenced;
}
/* How many classes below own the `self.new` of own can receive (comp_new_receiver) */
int comp_new_receivers(Compiler *c, int own) {
  int nd = 0, n = 0;
  const int *ds = comp_descendants(c, own, &nd);
  for (int i = 0; i < nd; i++) n += comp_new_receiver(c, ds[i]);
  return n;
}

/* Does the program redefine Proc#call? The paths that run a proc's body
   without sending `call` (a spliced block parameter, a boxed proc's native
   arm, `&:call`) must then send it. A `def` in a reopened Proc is Object's
   guarded method by now (desugar_builtin_reopen_methods, mo_guard); a
   prepended module's stands in class Proc itself. */
/* Does super id, Class#new (comp_super_is_class_new), answer a boxed value?
   Where a class below it can receive the call (comp_new_receivers), it
   answers an instance of that class, which an object of the method's class
   holds as it holds any subclass instance, when the method answers nothing
   else (method_answers_receiver). A method with another value (`a.empty? ?
   :none : super`) answers a box, which holds any receiving class, and so
   does an Array, Hash, String or Time subclass's, whose instances box as
   their builtin, one arm per receiving class. */
int comp_super_class_new_boxed(Compiler *c, int id) {
  Scope *s = comp_scope_of(c, id);
  return comp_new_receivers(c, s->class_id) > 0 && !method_answers_receiver(c, s->idx);
}

/* Does the program have a method or alias spelled `name`? Its scope is not a
   hidden copy (Scope.shadow), or an alias table names it. */
static int program_names_method(Compiler *c, const char *name) {
  for (int s = 1; s < c->nscopes; s++)
    if (!c->scopes[s].shadow && c->scopes[s].name && sp_streq(c->scopes[s].name, name)) return 1;
  for (int k = 0; k < c->nclasses; k++)
    for (int i = 0; i < c->classes[k].naliases; i++)
      if (sp_streq(c->classes[k].alias_new[i], name)) return 1;
  return 0;
}

/* The name a new prepend copy of class ci's method `name` gets: `__prep <n>
   <name>` with the next index n of ci that no method or alias the program
   names has, so a lookup by that name reaches the copy and nothing else. The
   `__inc` copies are named where they are made and are not checked this way:
   a program method spelled like one can still coincide with it. */
void comp_shadow_name(Compiler *c, int ci, const char *name, char *out, size_t size) {
  do snprintf(out, size, "__prep %d %s", c->classes[ci].prep_shadow_count++, name);
  while (program_names_method(c, out));
}

/* Mark scope si a hidden copy of kind (SHADOW_PREP or SHADOW_INC) of the
   method the program wrote as `user`. */
/* See compiler.h. */
int comp_has_send_behind(const Compiler *c) {
  for (int i = 0; i < c->nscopes; i++)
    if (c->scopes[i].super_behind && c->scopes[i].shadow_user && is_send_family(c->scopes[i].shadow_user)) return 1;
  return 0;
}
void comp_scope_set_shadow(Compiler *c, int si, int kind, const char *user) {
  Scope *s = &c->scopes[si];
  char *nu = sp_xstrdup(user);   /* (user may be the old name itself) */
  free(s->shadow_user);
  s->shadow_user = nu;
  s->shadow = (unsigned char)kind;
  comp_touch_scope_shape(c, si);   /* (re-enters the scope under its shadow_user: the new one) */
  comp_scope_note_name(c, si);
  for (int i = 0; i < c->nshadow_copies; i++)
    if (c->shadow_copies[i] == si) return;
  SP_VEC_ENSURE(c->shadow_copies, c->cshadow_copies, c->nshadow_copies + 1, 4);
  c->shadow_copies[c->nshadow_copies++] = si;
}

/* A clone of scope src under src's own name (dst) is the same hidden copy,
   its user name with `suffix` (a proc-form clone's "#pf"). */
void comp_scope_copy_shadow(Compiler *c, int dst, int src, const char *suffix) {
  const Scope *s = &c->scopes[src];
  if (!s->shadow) return;
  char u[320];
  snprintf(u, sizeof u, "%s%s", s->shadow_user, suffix ? suffix : "");
  comp_scope_set_shadow(c, dst, s->shadow, u);
}

/* The name the program wrote for s's method: a hidden copy's user name,
   else s's own name, whatever its spelling */
const char *comp_scope_user_name(const Scope *s) {
  return s->shadow_user ? s->shadow_user : s->name;
}

/* Is scope s an instance method of a class or module the top level includes
   or extends? */
static int scope_toplevel_included(Compiler *c, int s) {
  if (s < 0 || s >= c->nscopes) return 0;
  const Scope *sc = &c->scopes[s];
  if (sc->is_cmethod || sc->class_id < 0) return 0;
  for (int i = 0; i < c->ntoplevel_includes; i++)
    if (c->toplevel_includes[i] == sc->class_id) return 1;
  return 0;
}

/* Is scope s a method copied into its users, whose copies run in its place
   (each binds its own calls, against its class)? is_transplanted_source marks
   them: a module's methods an include, prepend, extend or hook copies, a
   class method specialized per subclass and never called directly, a Struct
   base's methods. The original still runs as itself where its module is also
   included at the top level, which codegen emits as itself. */
int comp_scope_copied_away(Compiler *c, int s) {
  return c->scopes[s].is_transplanted_source && !scope_toplevel_included(c, s);
}

/* May scope s's body run as itself: reachable, and not copied away */
int comp_scope_may_run(Compiler *c, int s) {
  return c->scopes[s].reachable && !comp_scope_copied_away(c, s);
}

/* Is scope s reached only by calls that pass it a count of arguments it
   cannot take? Each raises ArgumentError before the body runs (the call's
   arm or its emission checks the count first, poly_arm_count), so the body
   never runs, though the method is emitted for those calls to name. A
   0-argument `rule.attribute` on a receiver of no known class lists a
   class's 2-parameter `attribute` macro among its targets: the macro's
   define_method of a parameter's name was refused. */
int comp_scope_only_miscalled(const Compiler *c, int s) {
  const Scope *sc = &c->scopes[s];
  return sc->reachable && sc->reach_miscalled && !sc->reach_called && !sc->reach_sent;
}

/* Is scope s reached only by guesses: the arms of a send, or of a Method,
   whose name is known only at run time, and for a class method the calls on
   a receiver nothing is known of (cr_recv_unknown)? Each names every method
   it could be, so it is no sign that the program calls this one: a String's
   `v.send(n)` in a program that spells :method has an arm for each method of
   the program, a class's `def self.column(name)` macro among them, and
   `t.column :data` in a stored block lists that macro beside a table's. */
int comp_scope_only_sent(const Compiler *c, int s) {
  const Scope *sc = &c->scopes[s];
  return sc->reachable && sc->reach_sent && !sc->reach_called;
}

/* Is `name` the name of a hidden copy of the given kind? A SHADOW_PREP name is
   generated apart from every method the program names (comp_shadow_name), so
   a scope of that name is a copy or none is. A SHADOW_INC name is not checked,
   so the answer is not exact: a program method spelled like an include copy
   (in a class whose copies do not include that name) counts as one too. */
/* The copies by the hash of their names, open-addressed (a name may be two
   copies': `__inc` copies of one method in two classes), each slot a scope
   index. The answer is read off the scope, so a copy's kind is the one it
   has now; the set is read while the scope index is frozen (the passes that
   rename scopes run while it is not, as comp_method_index's note says) and
   rebuilt when a copy or a scope was added or the index's epoch moved.
   Before it, every call target resolved compared the name with every copy's:
   an application with thousands of prepend copies spent half of its
   inference in the comparisons. */
static void shadow_names_build(Compiler *c) {
  CompCaches *cc = comp_caches(c);
  cc->shn.n = c->nshadow_copies; cc->shn.scopes = c->nscopes; cc->shn.gen = comp_scope_index_gen();
  int cap = 64;
  while (cap < c->nshadow_copies * 2) cap *= 2;
  if (cap != cc->shn.cap) {
    free(cc->shn.tab);
    cc->shn.tab = sp_xmalloc(sizeof *cc->shn.tab * (size_t)cap);
    cc->shn.cap = cap;
  }
  for (int i = 0; i < cap; i++) cc->shn.tab[i] = -1;
  for (int i = 0; i < c->nshadow_copies; i++) {
    int si = c->shadow_copies[i];
    const char *nm = c->scopes[si].name;
    if (!nm) continue;
    unsigned h = name_idx_hash(nm) & (unsigned)(cap - 1);
    while (cc->shn.tab[h] >= 0) h = (h + 1) & (unsigned)(cap - 1);
    cc->shn.tab[h] = si;
  }
}
int comp_name_is_shadow_copy(Compiler *c, const char *name, int kind) {
  if (!name || c->nshadow_copies == 0) return 0;
  if (!comp_scope_index_is_frozen()) {
    for (int i = 0; i < c->nshadow_copies; i++) {
      const Scope *s = &c->scopes[c->shadow_copies[i]];
      if (s->shadow == kind && s->name && sp_streq(s->name, name)) return 1;
    }
    return 0;
  }
  CompCaches *cc = comp_caches(c);
  if (!cc->shn.tab || cc->shn.n != c->nshadow_copies || cc->shn.scopes != c->nscopes || cc->shn.gen != comp_scope_index_gen())
    shadow_names_build(c);
  for (unsigned h = name_idx_hash(name) & (unsigned)(cc->shn.cap - 1); cc->shn.tab[h] >= 0; h = (h + 1) & (unsigned)(cc->shn.cap - 1)) {
    const Scope *s = &c->scopes[cc->shn.tab[h]];
    if (s->shadow == kind && s->name && sp_streq(s->name, name)) return 1;
  }
  return 0;
}

/* A conditional arm has a distinct internal name. Reflection and super
   both use the Ruby name of the definition, before any proc-form suffix. */
const char *comp_def_ruby_name(const Compiler *c, int def_node) {
  const char *base = nt_str(c->nt, def_node, "cond_base");
  return base ? base : nt_str(c->nt, def_node, "name");
}

/* The name `super` resolves under from the scope named `name` whose class's
   parent is `parent`. A yielding method's proc-form clone (make_yield_proc_forms)
   is named "<m>#pf", and its super wants the ancestor's own clone when that
   ancestor yields too -- but an ancestor that does not yield has no clone, so
   the clone of `def on(&) = super(&)` behind a poly receiver raised
   "no superclass method 'on#pf'". It falls back to the ancestor's plain method,
   which is callable, since only a yielding method is inlined away. */
/* The name super looks up from scope s: the name its def has. An alias that
   captured an earlier def renamed that scope to the alias
   (alias_capture_earlier_def), and settle_mixin_aliases keeps a copy under
   a shadow name, but the body's super still asks for the name its def has,
   as CRuby's does. A proc-form clone keeps its "#pf" mark. A hidden copy
   answers the name the program wrote (Scope.shadow_user), and a scope that
   still carries its def's name answers its own name, however it is spelled. */
static const char *scope_super_target(Compiler *c, const Scope *s) {
  return s->def_node >= 0 && nt_kind(c->nt, s->def_node) == NK_DefNode ? nt_str(c->nt, s->def_node, "super_target") : NULL;
}
/* ...and the one its super is lowered under: the user name, but for an
   alias's forwarder (exc_alias_forwarder), whose super is into the name the
   alias took */
const char *comp_scope_super_user_name(Compiler *c, const Scope *s) {
  const char *t = scope_super_target(c, s);
  return t ? t : comp_scope_user_name(s);
}
const char *comp_scope_def_name(Compiler *c, const Scope *s) {
  const char *u = comp_scope_user_name(s);
  /* (a define_method's copy an alias made keeps the name of the method it copies) */
  if (s->name && s->def_node >= 0 && nt_kind(c->nt, s->def_node) != NK_DefNode && s->alias_of) return s->alias_of;
  /* (the method a define_singleton_method makes in place of the module method it stands in answers that name,
     dsm_memo_name) */
  if (s->name && s->def_node >= 0 && nt_kind(c->nt, s->def_node) == NK_CallNode && strncmp(s->name, "__memo ", 7) == 0)
    return s->name + 7;
  if (!s->name || s->def_node < 0 || nt_kind(c->nt, s->def_node) != NK_DefNode) return u;
  const char *dn = scope_super_target(c, s);
  if (!dn) dn = comp_def_ruby_name(c, s->def_node);
  if (!dn) return u;
  size_t dl = strlen(dn);
  size_t n = strlen(u);
  int pf = s->is_proc_form;
  size_t base = pf ? n - 3 : n;
  if (dl == base && strncmp(u, dn, base) == 0) return u;
  static char buf[4][320];
  static int r;
  char *b = buf[r++ & 3];
  snprintf(b, sizeof buf[0], "%.*s%s", (int)dl, dn, pf ? "#pf" : "");
  return b;
}
const char *comp_super_name(Compiler *c, int parent, const Scope *s) {
  const char *name = comp_scope_def_name(c, s);
  if (!name || !s->is_proc_form) return name;
  const Scope *src = s->pf_source ? &c->scopes[s->pf_source - 1] : NULL;
  const char *base = src ? comp_scope_def_name(c, src) : name;
  /* a class whose parent is builtin (Object, StandardError) supers into the
     plain method, which the super emitter answers for itself */
  if (parent < 0 || !src) return base;
  /* The nearest ancestor that defines the method decides: its own clone when
     it yields, else its plain method. Asking the chain for the clone found a
     grandparent's and skipped a parent that overrides without yielding
     (CodeRabbit on #4996). One lowered since to take its block as a proc is
     a function of its own, which the super calls as any other call does. */
  int bm = call_target(c, -1, parent, base, CT_REACH | (s->is_cmethod ? CT_CMETHOD : 0), NULL);
  return bm >= 0 && c->scopes[bm].pf_clone && c->scopes[bm].yields ? name : base;
}

/* The sp_poly_enum_proc op for a block-carrying Enumerable name, or NULL.
   These are the names a poly dispatch can serve from a builtin Array/Hash
   receiver by driving the materialized block proc over the elements; only the
   one-value-per-element family, since the runtime helper passes one. */
/* A call that hands out ONE element of a container: the same object `[]`
   yields, so a mutation through the result has to reach the container (the
   shared-mutable-string machinery keys off this). `first`/`last` qualify only
   in their zero-argument form -- with a count they answer a new Array, not an
   element (#4013). One predicate, because the analysis probes and the emitter
   have to agree on the set: they did not, and `b.first[1] = "*"` raised
   NoMethodError while `b[0][1] = "*"` worked. */
int container_elem_read_p(const NodeTable *nt, int id) {
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  if (sp_streq(nm, "[]") || sp_streq(nm, "fetch") || sp_streq(nm, "dig")) return 1;
  /* sample and min / max answer one of the elements too, in their
     zero-argument form (with a count they answer a new Array) */
  if (sp_streq(nm, "first") || sp_streq(nm, "last") || sp_streq(nm, "sample") ||
      sp_streq(nm, "min") || sp_streq(nm, "max")) {
    int a = nt_ref(nt, id, "arguments");
    int n = 0;
    if (a >= 0) nt_arr(nt, a, "arguments", &n);
    return n == 0;
  }
  return 0;
}

/* The walks of poly_enum_op_for that answer an Enumerator when called
   without a block (sum, count, any?, uniq, to_h, min and max answer a value) */
int enum_proc_blockless_enum(const char *name) {
  static const char *const N[] = { "each", "each_with_index", "map", "collect", "select", "filter", "find_all",
                                   "reject", "find", "detect", "find_index", "sort_by", "each_entry", "each_pair",
                                   "each_key", "each_value", "reverse_each", "transform_keys", "transform_values",
                                   "transform_keys!", "transform_values!", "select!", "filter!", "reject!",
                                   "keep_if", "delete_if", "min_by", "max_by", NULL };
  for (int i = 0; N[i]; i++) if (sp_streq(N[i], name)) return 1;
  return 0;
}
const char *poly_enum_op_for(const char *name) {
  static const struct { const char *nm, *op; } PEN[] = {
    {"each","SP_PENUM_EACH"}, {"each_with_index","SP_PENUM_EACH_WITH_INDEX"},
    {"map","SP_PENUM_MAP"}, {"collect","SP_PENUM_MAP"},
    {"select","SP_PENUM_SELECT"}, {"filter","SP_PENUM_SELECT"},
    {"find_all","SP_PENUM_FIND_ALL"}, {"reject","SP_PENUM_REJECT"},
    {"find","SP_PENUM_FIND"}, {"detect","SP_PENUM_FIND"},
    {"find_index","SP_PENUM_FIND_INDEX"},
    {"sort_by","SP_PENUM_SORT_BY"},
    {"count","SP_PENUM_COUNT"},
    {"sum","SP_PENUM_SUM"}, {"any?","SP_PENUM_ANY"}, {"all?","SP_PENUM_ALL"},
    {"none?","SP_PENUM_NONE"}, {"one?","SP_PENUM_ONE"},
    /* each_entry walks what each walks on every builtin receiver; the rest
       are the Hash-only walks, the reversed one and uniq. Without them a poly
       receiver reaching a user class's yielding method of the name was folded
       to the builtin walk, which reads the object as an empty container and
       never runs the method. */
    {"each_entry","SP_PENUM_EACH_ENTRY"}, {"each_pair","SP_PENUM_EACH_PAIR"},
    {"each_key","SP_PENUM_EACH_KEY"}, {"each_value","SP_PENUM_EACH_VALUE"},
    {"reverse_each","SP_PENUM_REVERSE_EACH"}, {"uniq","SP_PENUM_UNIQ"},
    {"to_h","SP_PENUM_TO_H"},
    {"transform_keys","SP_PENUM_TRANSFORM_KEYS"}, {"transform_values","SP_PENUM_TRANSFORM_VALUES"},
    {"transform_keys!","SP_PENUM_TRANSFORM_KEYS_BANG"}, {"transform_values!","SP_PENUM_TRANSFORM_VALUES_BANG"},
    {"select!","SP_PENUM_SELECT_BANG"}, {"filter!","SP_PENUM_FILTER_BANG"},
    {"reject!","SP_PENUM_REJECT_BANG"}, {"keep_if","SP_PENUM_KEEP_IF"}, {"delete_if","SP_PENUM_DELETE_IF"},
    {"min","SP_PENUM_MIN"}, {"max","SP_PENUM_MAX"},
    {"min_by","SP_PENUM_MIN_BY"}, {"max_by","SP_PENUM_MAX_BY"},
    {NULL,NULL}
  };
  if (!name) return NULL;
  for (int i = 0; PEN[i].nm; i++) if (sp_streq(name, PEN[i].nm)) return PEN[i].op;
  return NULL;
}
/* Does a poly dispatch's builtin pre-arm (emit_poly_prearms0_blk) drive a
   zero-argument call's block of this name as a proc: an Enumerable walk,
   each_index, times, a String's each_line, each_char, each_byte or
   each_codepoint, a Mutex's synchronize? */
int poly_blk_prearm_name(const char *name) {
  return poly_enum_op_for(name) ||
         (name && (sp_streq(name, "each_index") || sp_streq(name, "times") || sp_streq(name, "each_line") ||
                 sp_streq(name, "each_char") || sp_streq(name, "each_byte") || sp_streq(name, "each_codepoint") ||
                 sp_streq(name, "synchronize")));
}

/* The Array iterators (iter_row) that the poly surface (poly_enum_op_for)
   does not drive as a proc: a dispatch that exists because a class of the
   program defines one serves a builtin Array from its default arm, which
   re-enters the builtin call with the block (map! and sort! change the
   receiver and answer it, sort and zip answer another value, rindex an
   index). The call answers what that arm or a class's method answers, so
   its type is the union of the two: a boxed value. argc is the call's
   argument count; a negative one asks for any form of the name. */
int poly_ary_blk_default_name(const char *name, int argc) {
  return name && !poly_enum_op_for(name) && iter_row(BOP_ANY_ARRAY, name, argc, 0);
}


/* Reads whose answer a builtin Array or Hash gives differently from any user
   method of the same name, and which the poly builtin surface can actually
   serve. On a poly receiver that provably carries a container, a call to one of
   these is a union of the user return and the builtin answer, so its type has
   to be poly -- pinning it to the user return left the dispatch with no room
   for the builtin arm, which then raised NoMethodError on a genuine Array or
   Hash (#3459). Names the surface cannot serve are left out: widening them
   would change the type without changing the answer. */
/* The same idea for the NUMERIC surface, minus the container precondition: a
   boxed receiver can always be a number, so a class defining `abs` (or `round`,
   `succ`, ...) owns the name's dispatch and an Integer arriving there answers
   for itself through the runtime helper. The call's type is that union, not
   the user method's return -- typing it as the user's made the builtin arm's
   boxed answer read as that object, and the program segfaulted (#4012). */
int poly_numeric_read_p(const char *name) {
  return bop_name_has_reader(name, BOP_READ_NUMERIC);
}

int poly_container_read_p(const char *name) {
  return bop_name_has_reader(name, BOP_READ_CONTAINER);
}

/* The read-only String surface a poly receiver can be served from. Same idea
   as poly_container_read_p, for the other builtin a boxed value can be: when a
   user class happens to own one of these names, the dispatch's switch has arms
   for the user classes and none for a String, so a genuine String reaching it
   answered NoMethodError for a method String has (#4816 arrived with `getbyte`
   and `bytesize`, which openssl's buffering.rb defines, and the same shape
   breaks three dozen more).

   Reads only. The poly arm hands the value over as a `const char *`, so a
   method that MUTATES its receiver would write through a copy and the
   assignment would be lost -- `prepend`, `concat`, `insert`, `replace` and
   `setbyte` are left to the switch, where they still raise.

   Names the Array / Hash / Integer surface also owns are left out (`index`,
   `count`, `sum`, `first`, `length`, ...): the re-entered emission picks its
   arm by NAME, so for those it would emit the container's helper inside a
   String-tagged arm. They keep whatever the container arms already give them. */
int poly_string_read_p(const char *name) {
  return bop_name_has_reader(name, BOP_READ_STRING);
}

/* The class `self.class` at `recv` names when only one class can answer it:
   an instance method of a class no other class inherits from. In a
   superclass or a module it is whichever class the receiver has at run time.
   -1 when recv is not `self.class` or names no single class. */
int self_class_static_ci(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode) return -1;
  const char *cn = nt_str(nt, recv, "name");
  int cr = nt_ref(nt, recv, "receiver");
  if (!cn || !sp_streq(cn, "class") || cr < 0 || nt_kind(nt, cr) != NK_SelfNode) return -1;
  /* (not a self an instance_exec rebinds: a stored block's, whose class is
     the receiver's at run time, not the method's it is written in) */
  if (nt_int(nt, cr, "ie_rself", 0)) return -1;
  /* (nor a literal block's an instance_eval or instance_exec runs on
     another object: its self is that object, whose class the block gives) */
  int ie = ie_class_of(c, cr);
  if (ie < -1) return -1;
  Scope *s = comp_scope_of(c, recv);
  /* (in a class method self is a class, whose class is Class) */
  if (ie < 0 && s && s->is_cmethod) return -1;
  int cid = ie >= 0 ? ie : s ? s->class_id : -1;
  if (cid < 0 || comp_class_is_module(c, &c->classes[cid])) return -1;
  return comp_class_is_leaf(c, cid) && !comp_own_class_method_below(c, recv, cid) ? cid : -1;
}

/* ...for a name looked up among that class's instance methods. In a class
   method self is the class and `self.class` is Class, but in a block an
   object runs (`new.instance_eval { self.class }`). */
int self_class_of_instance_ci(Compiler *c, int recv) {
  int k = self_class_static_ci(c, recv);
  const Scope *s = k >= 0 ? comp_scope_of(c, recv) : NULL;
  return s && s->is_cmethod && ie_class_of(c, nt_ref(c->nt, recv, "receiver")) < 0 ? -1 : k;
}

/* A `super` in a class's own `def self.allocate` that no class method
   `allocate` of the program above it answers reaches Class#allocate: an
   empty object of the receiving class, with no initialize. Codegen builds
   it as `allocate` on the method's own class (emit_own_class_alloc), and a
   class method is copied for each subclass it runs for, so the copy builds
   that subclass. Not a super with arguments, a block or a splat
   (Class#allocate takes none), nor a bare super whose def takes
   parameters, nor one in a module, an Exception class or a builtin's
   subclass: those keep the old path. */
int allocate_super_reaches_class(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = id >= 0 ? nt_kind(nt, id) : NK_NONE;
  if ((!nt_is_super_kind(k)) || nt_ref(nt, id, "block") >= 0) return 0;
  Scope *s = comp_scope_of(c, id);
  if (!s || !s->is_cmethod || s->class_id < 0 || !s->name || s->def_node < 0) return 0;
  if (!sp_streq(comp_scope_user_name(s), "allocate") || comp_super_shadow(c, s)) return 0;
  /* the class that defines the method: a copy made for a subclass
     (is_cmethod_copy) shares its def with the original */
  const Scope *orig = s;
  for (int i = 1; s->is_cmethod_copy && i < c->nscopes; i++)
    if (c->scopes[i].def_node == s->def_node && c->scopes[i].is_cmethod && !c->scopes[i].is_cmethod_copy) {
      orig = &c->scopes[i];
      break;
    }
  int cid = orig->class_id;
  if (cid < 0) return 0;
  if (comp_class_is_module(c, &c->classes[cid]) || class_is_exc_subclass(c, cid) ||
      c->classes[cid].is_native_class || class_builtin_parent(c, cid) != -116) return 0;   /* (Object) */
  if (cplan_super_target(c, id, orig, NULL) >= 0) return 0;
  /* nor one a module the class extends defines (the super reaches it) */
  for (int i = 1; i < c->nscopes; i++)
    if (c->scopes[i].is_cmethod && c->scopes[i].class_id == cid && c->scopes[i].origin_module_ci > 0 &&
        c->scopes[i].name && sp_streq(comp_scope_user_name(&c->scopes[i]), "allocate")) return 0;
  if (k == NK_SuperNode) {
    int args = nt_ref(nt, id, "arguments"), an = 0;
    if (args >= 0) nt_arr(nt, args, "arguments", &an);
    return an == 0;
  }
  return nt_ref(nt, s->def_node, "parameters") < 0;
}

/* `allocate` on the class the method runs for: bare or `self.allocate` in a
   class method, `self.class.allocate` in an instance method. Returns that
   class -- the base of what it builds, since a subclass receiving the class
   method, or a subclass instance, builds its own class -- or -1. */
int allocate_on_own_class(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return -1;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !is_allocate_name(nm) || nt_ref(nt, id, "block") >= 0) return -1;
  int an = 0; nt_call_args(nt, id, &an);
  if (an) return -1;
  Scope *s = comp_scope_of(c, id);
  int cid = s ? s->class_id : -1;
  if (cid < 0 || cid >= c->nclasses || comp_class_is_module(c, &c->classes[cid])) return -1;
  int recv = nt_ref(nt, id, "receiver");
  /* (a class method `allocate` of the program's own answers the call) */
  if (cplan_own_allocate(c, id, cid)) return -1;
  /* (self in a reopened builtin's instance method is the builtin's boxed
     value, or a subclass's, with no struct of the reopening's: its
     `self.class` is a class value, and so is self in its class method:
     cplan_class_value_allocate) */
  if (is_builtin_reopen(c->classes[cid].name)) return -1;
  if (s->is_cmethod) return (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) ? cid : -1;
  int oc = self_class_base_ci(c, recv);
  /* (a subclass the method can run for has an `allocate` of its own: the
     class value's, which picks by the class) */
  for (int k = 0; oc >= 0 && k < c->nclasses; k++)
    if (k != oc && is_descendant(c, k, oc) && cplan_own_allocate(c, id, k)) return -1;
  return oc;
}

/* The class `self.class` at `recv` is based on: the instance method's own
   class, of which the receiver is an instance or a descendant's. -1 when
   recv is not `self.class`, or sits in a class method or a module's method. */
int self_class_base_ci(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode) return -1;
  Scope *s = comp_scope_of(c, recv);
  int cid = s ? s->class_id : -1;
  if (cid < 0 || cid >= c->nclasses || s->is_cmethod || comp_class_is_module(c, &c->classes[cid])) return -1;
  const char *rn = nt_str(nt, recv, "name");
  int rr = nt_ref(nt, recv, "receiver");
  return rn && sp_streq(rn, "class") && rr >= 0 && nt_kind(nt, rr) == NK_SelfNode && !comp_own_class_method_below(c, recv, cid) ? cid : -1;
}

/* A Class-valued receiver that carries its class only at run time: a variable,
   a call whose result is a class (`Job.set(1).run(2)` -- ActiveJob's chained
   `set`), or a constant assigned a class value (`K = make`,
   const_class_value_only). Excludes a constant naming a class and an accessor
   call, which resolve statically through their own dispatch. A method
   returning a class value was left with nowhere to dispatch, so the chained
   call was rejected outright even though the value at run time was right
   (#3415). This is the receiver's shape alone, a constant judged by its
   writes (const_writes_may_hold_class): it reads no type, for the census
   ahead of the type fixpoint (cplan_cv_ctor_shape). */
int class_recv_may_be_dynamic(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  const char *rty = recv >= 0 ? nt_type(nt, recv) : NULL;
  NodeKind rk = nt_kind(nt, recv);
  if (!rty) return 0;
  if (nt_is_lvar_or_ivar_read_kind(rk))
    return 1;
  /* A global or class variable, or a conditional picking the class
     (`(bare ? A : B).new(x)`), carries it only at run time as well; with
     arguments they had no emitter and the call was refused. */
  if (rk == NK_GlobalVariableReadNode || rk == NK_ClassVariableReadNode ||
      rk == NK_IfNode || rk == NK_UnlessNode || rk == NK_CaseNode ||
      nt_is_logical_op_kind(rk))
    return 1;
  /* ...as does a parenthesized sequence (`(Object.new; klass)`), whose
     value is its last statement's; one wrapped expression is that
     expression's */
  if (rk == NK_ParenthesesNode) {
    int in = nt_paren_single(nt, recv);
    return in != recv ? class_recv_may_be_dynamic(c, in) : nt_ref(nt, recv, "body") >= 0;
  }
  /* `self` inside a dynamic TY_CLASS instance_eval/instance_exec block
     (`k.instance_eval { ... }` or `self.instance_exec { ... }` in a class
     method) holds a runtime Class value. */
  if (rk == NK_SelfNode && ie_class_eval_target(c, recv) == -1) return 1;
  /* A constant assigned a class value (`K = make`) names no class it knows */
  if (nt_is_const_ref_kind(rk)) return const_writes_may_hold_class(c, recv);
  if (rk != NK_CallNode) return 0;
  /* `self.class` in a class with no subclass resolves to that class
     statically and has its own arms on both sides; treating it as dynamic
     would steal them. */
  if (self_class_static_ci(c, recv) >= 0) return 0;
  int *classes;
  int n = comp_sg_reader_candidates(c, recv, &classes);
  free(classes);
  return n == 0;
}
/* ...and once the types are known: a constant whose slot is typed Class or
   poly (const_class_value_only). */
int class_recv_is_dynamic(Compiler *c, int recv) {
  NodeKind rk = nt_kind(c->nt, recv);
  if (nt_is_const_ref_kind(rk))
    return nt_type(c->nt, recv) && const_class_value_only(c, recv);
  return class_recv_may_be_dynamic(c, recv);
}


/* Is module k module m, or does m (a class or a module) mix it in: include it, or with prepends prepend it too,
   through m's own mixins? */
int comp_mixes_in(Compiler *c, int m, int k, int prepends) {
  if (m == k) return 1;
  if (m < 0 || m >= c->nclasses || k < 0 || k >= c->nclasses) return 0;
  const ClassInfo *m0 = &c->classes[m];
  if (m0->nincluded_mods == 0 && (!prepends || m0->nprepended_mods == 0)) return 0;
  unsigned char sbuf[256];
  int wbuf[256];
  unsigned char *seen = c->nclasses <= 256 ? (memset(sbuf, 0, (size_t)c->nclasses), sbuf) : sp_xcalloc((size_t)c->nclasses, 1);
  int *work = c->nclasses <= 256 ? wbuf : sp_xmalloc(sizeof(int) * (size_t)c->nclasses);
  int top = 0, found = 0;
  seen[m] = 1;
  work[top++] = m;
  while (top > 0 && !found) {
    int cur = work[--top];
    const ClassInfo *mi = &c->classes[cur];
    for (int i = 0; i < mi->nincluded_mods; i++) {
      int nxt = mi->included_mods[i];
      if (nxt == k) { found = 1; break; }
      if (nxt >= 0 && nxt < c->nclasses && !seen[nxt]) { seen[nxt] = 1; work[top++] = nxt; }
    }
    for (int i = 0; !found && prepends && i < mi->nprepended_mods; i++) {
      int nxt = mi->prepended_mods[i];
      if (nxt == k) { found = 1; break; }
      if (nxt >= 0 && nxt < c->nclasses && !seen[nxt]) { seen[nxt] = 1; work[top++] = nxt; }
    }
  }
  if (seen != sbuf) free(seen);
  if (work != wbuf) free(work);
  return found;
}
/* Is Comparable among class `ci`'s singleton ancestors: it, or a module the
   class or a superclass extends that brings it, is on the chain? Then
   `ci.is_a?(Comparable)` is true. */
int comp_class_singleton_has_comparable(Compiler *c, int ci) {
  for (int k = ci, d = 0; k >= 0 && k < c->nclasses && d < 64; k = c->classes[k].parent, d++) {
    if (c->classes[k].cmp_extended) return 1;
    for (int e = 0; e < c->classes[k].nextended_mods; e++)
      if (comp_comparable_reaches(c, c->classes[k].extended_mods[e])) return 1;
  }
  return 0;
}
/* ...and Enumerable */
int comp_class_singleton_has_enumerable(Compiler *c, int ci) {
  for (int k = ci, d = 0; k >= 0 && k < c->nclasses && d < 64; k = c->classes[k].parent, d++) {
    if (c->classes[k].enum_extended) return 1;
    for (int e = 0; e < c->classes[k].nextended_mods; e++) {
      int m = c->classes[k].extended_mods[e];
      if (m >= 0 && m < c->nclasses && mixin_reaches(c, m, MX_ENUM, NULL)) return 1;
    }
  }
  return 0;
}
/* Does module `mod` -- or a module including it -- take part in class `ci`'s
   singleton ancestors, through an `extend` of `ci` or of a superclass? Then
   `ci.is_a?(mod)` is true. */
int comp_class_singleton_has_module(Compiler *c, int ci, int mod) {
  for (int k = ci, d = 0; k >= 0 && k < c->nclasses && d < 64; k = c->classes[k].parent, d++)
    for (int e = 0; e < c->classes[k].nextended_mods; e++)
      if (comp_mixes_in(c, c->classes[k].extended_mods[e], mod, 0)) return 1;
  return 0;
}
/* comp_class_val_module_known and its helpers: may a `when M` on a Class
   value be answered by the class-match test (`M === k`, whose table puts an
   extend on the chain from the program's start, whenever it runs)? */
/* The outermost def around node, or -1 */
static int cvm_outer_def(Compiler *c, int node) {
  int np = 0, def = -1;
  const int *par = elab_node_parents(c, &np);
  for (int k = node, d = 0; par && k >= 0 && k < np && d < 4096; k = par[k], d++)
    if (nt_kind(c->nt, k) == NK_DefNode) def = k;
  return def;
}
/* Is node a statement of the main file's top level: its parent the file's
   statement list? An early exit (a raise, an uncaught throw) ahead of such
   a statement ends the program, so whatever runs after it has run. */
static int cvm_top_stmt(Compiler *c, int node) {
  int np = 0, file = -1, rank = -1;
  const int *par = elab_node_parents(c, &np);
  if (!par || node < 0 || node >= np) return 0;
  int l = par[node], root = l >= 0 && l < np ? par[l] : -1;
  if (l < 0 || nt_kind(c->nt, l) != NK_StatementsNode || root < 0 || nt_kind(c->nt, root) != NK_ProgramNode) return 0;
  elab_top_place(c, node, &file, &rank);
  return file == 0 && rank >= 0;
}
/* Is node a statement of the named class or module body `open`, which is
   itself a statement of the main file's top level? (The body a
   `Class.new { }` block becomes, an anonymous class's, stands where the
   record put it, not where the block runs.) */
static int cvm_body_stmt(Compiler *c, int node, int open) {
  int np = 0;
  const int *par = elab_node_parents(c, &np);
  if (!par || node < 0 || node >= np || open < 0) return 0;
  NodeKind ok = nt_kind(c->nt, open);
  if (ok != NK_ClassNode && ok != NK_ModuleNode) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (c->classes[k].def_node == open) { if (comp_class_anonymous(c, k)) return 0; break; }
  int l = par[node];
  return l >= 0 && l < np && nt_kind(c->nt, l) == NK_StatementsNode && par[l] == open && cvm_top_stmt(c, open);
}
/* Does mixin m run, once and for certain, before the node `at`? Only a
   plain statement of the main file's top level, or of a class or module
   body that is one, counts: no block, begin, catch or rescue modifier
   around it can let the program go on after an early exit skipped it.
   Not under a condition, in a loop or a def, nor on a singleton class
   (`class << self`, `K.singleton_class.extend(M)`). */
static int cvm_mixin_before(Compiler *c, const LrMixin *m, int at) {
  if (m->node < 0 || !(cvm_top_stmt(c, m->node) || cvm_body_stmt(c, m->node, m->open))) return 0;
  if (m->body || m->unplaced || m->cond || !m->applied || elab_mixin_may(c, m)) return 0;
  if (cvm_outer_def(c, m->node) >= 0 || (m->open >= 0 && cvm_outer_def(c, m->open) >= 0)) return 0;
  if (elab_point_partial(c, m->node)) return 0;
  if (m->open >= 0 && nt_kind(c->nt, m->open) == NK_SingletonClassNode) return 0;
  if (nt_kind(c->nt, m->node) == NK_CallNode) {
    int r = nt_ref(c->nt, m->node, "receiver");
    if (r >= 0 && nt_kind(c->nt, r) != NK_SelfNode && !nt_kind_is_constant(nt_kind(c->nt, r))) return 0;
  }
  /* (both placed in the load phase, in that order: elab_order alone falls
     back to the node order where one has no point) */
  LoadPoint mp = elab_point_of(c, m->node), ap = elab_point_of(c, at);
  if (mp.region < 0 || ap.region < 0 || (m->open >= 0 && elab_point_of(c, m->open).region < 0)) return 0;
  return elab_cmp(mp, ap) == PROG_BEFORE && !elab_runs_before(c, at, m->node);
}
/* Does mixin m's argument name the builtin Comparable (want -1) or Enumerable
   (want -2): a plain `Comparable`, in a program that writes no constant of that name? */
static int cvm_names_builtin(Compiler *c, const LrMixin *m, int want) {
  const char *bn = want == -2 ? "Enumerable" : "Comparable";
  if (m->mod >= 0 || m->ref < 0 || nt_kind(c->nt, m->ref) != NK_ConstantReadNode ||
      !nt_str_is(c->nt, m->ref, "name", bn)) return 0;
  /* (the program's writes are scanned once per program) */
  static const Compiler *memos_c[2] = { NULL, NULL };
  static int memos[2] = { 0, 0 };
  int mi = want == -2;
  if (memos_c[mi] == c) return memos[mi];
  int nk = 0, ok = 1;
  const NodeKind *wk = elab_const_write_kinds(&nk);
  for (int i = 0; ok && i < c->nt->count; i++) {
    NodeKind k = nt_kind(c->nt, i);
    for (int j = 0; j < nk; j++)
      if (k == wk[j] && nt_str_is(c->nt, i, "name", bn)) ok = 0;
    if (k == NK_CallNode && nt_name_is(c->nt, i, SYM_CONST_SET)) ok = 0;
  }
  memos_c[mi] = c; memos[mi] = ok;
  return ok;
}
/* Does module mod reach module want (want < 0: Comparable): it, or a
   module it includes before `at`, as cvm_mixin_before counts them, that
   reaches it? Each module is visited once (*seen, made on the first
   step down, marks them). */
static int cvm_mod_reaches(Compiler *c, int mod, int want, int at, char **seen) {
  if (mod == want && want >= 0) return 1;
  if (mod < 0 || mod >= c->nclasses) return 0;
  int n = 0;
  const LrMixin *mx = elab_class_mixins(c, mod, &n);
  for (int j = 0; j < n; j++) {
    if (mx[j].kind != LR_INCLUDE || !cvm_mixin_before(c, &mx[j], at)) continue;
    if (want < 0 && cvm_names_builtin(c, &mx[j], want)) return 1;
    int sub = mx[j].mod;
    if (sub < 0 || sub >= c->nclasses) continue;
    if (!*seen) *seen = sp_xcalloc((size_t)c->nclasses, 1);
    if ((*seen)[sub]) continue;
    (*seen)[sub] = 1;
    if (cvm_mod_reaches(c, sub, want, at, seen)) return 1;
  }
  return 0;
}
/* Is want on class k's singleton chain through an extend of k or of a
   superclass that runs before `at`? */
static int cvm_extended_before(Compiler *c, int k, int want, int at) {
  char *seen = NULL;
  int hit = 0;
  for (int a = k, d = 0; !hit && a >= 0 && a < c->nclasses && d < 64; a = c->classes[a].parent, d++) {
    int n = 0;
    const LrMixin *mx = elab_class_mixins(c, a, &n);
    for (int j = 0; !hit && j < n; j++) {
      if (mx[j].kind != LR_EXTEND || !cvm_mixin_before(c, &mx[j], at)) continue;
      if (want < 0 && cvm_names_builtin(c, &mx[j], want)) hit = 1;
      else if (cvm_mod_reaches(c, mx[j].mod, want, at, &seen)) hit = 1;
    }
  }
  free(seen);
  return hit;
}
static int cvm_str_cmp(const void *x, const void *y) { return strcmp(*(const char *const *)x, *(const char *const *)y); }
/* Does the program leave the class-match test of a module label alone:
   no method of its own by a name that may keep a module off the chain or
   answer the label's test (`def extend(*) = nil` in Object, `alias ===
   equal?` in M's singleton, a method_missing that takes an undefined
   extend's call, an own send or class_eval that carries it), and no
   prepend at all (`M.singleton_class.prepend(W)`, W with `include
   Kernel`, puts Kernel#=== in front), and no constant written twice
   (a `class K` header counts as a write)?
   Asked once per program. */
static int cvm_program_plain(Compiler *c) {
  static const Compiler *memo_c = NULL;
  static int memo = 0;
  if (memo_c == c) return memo;
  static const char *const words[] = { "extend", "extend_object", "include", "append_features", "===",
                                       "method_missing", "send", "__send__", "public_send", "class_eval",
                                       "module_eval", "class_exec", "module_exec", "instance_eval", "instance_exec", NULL };
  int ok = 1;
  for (int i = 0; ok && words[i]; i++) if (elab_names_method(c, words[i])) ok = 0;
  /* (any prepend, also by name: the record misses one in a method, and
     a module it brings may carry Kernel#=== ahead of Module#===; and any
     :=== symbol or "===" string, as `undef_method "==="` in M's
     singleton class takes the test away) */
  static const NodeKind pk[] = { NK_CallNode, NK_SymbolNode, NK_StringNode };
  static const char *const pkey[] = { "name", "value", "content" };
  for (int j = 0; ok && j < 3; j++)
    NT_FOREACH_KIND(c->nt, pk[j], i) {
      if (!ok) break;
      if (nt_int(c->nt, i, "node_bi", 0)) continue;
      const char *nm = nt_str(c->nt, i, pkey[j]);
      if (nm && (sp_streq(nm, "prepend") || sp_streq(nm, "prepend_features") || (j && sp_streq(nm, "===")))) ok = 0;
    }
  /* (a constant written twice, or written and opened by a header, may
     move its name to another class) */
  int nk = 0, nn = 0, cap = 0;
  const NodeKind *wk = elab_const_write_kinds(&nk);
  const char **names = NULL;
  for (int j = 0; ok && j < nk; j++)
    NT_FOREACH_KIND(c->nt, wk[j], i) {
      if (nt_int(c->nt, i, "node_bi", 0)) continue;
      const char *nm = nt_str(c->nt, i, "name");
      if (!nm) continue;
      if (nn == cap) { cap = cap ? cap * 2 : 16; names = sp_xrealloc(names, (size_t)cap * sizeof *names); }
      names[nn++] = nm;
    }
  if (nn > 1) qsort(names, (size_t)nn, sizeof *names, cvm_str_cmp);
  for (int i = 1; ok && i < nn; i++) if (sp_streq(names[i - 1], names[i])) ok = 0;
  /* (a write of a name a `class K` or `module M` header also opens) */
  static const NodeKind hk[] = { NK_ClassNode, NK_ModuleNode };
  for (int j = 0; ok && nn > 0 && j < 2; j++)
    NT_FOREACH_KIND(c->nt, hk[j], i) {
      if (!ok) break;
      if (nt_int(c->nt, i, "node_bi", 0)) continue;
      const char *leaf = nt_str(c->nt, nt_ref(c->nt, i, "constant_path"), "name");
      if (leaf && bsearch(&leaf, names, (size_t)nn, sizeof *names, cvm_str_cmp)) ok = 0;
    }
  free(names);
  memo_c = c; memo = ok;
  return ok;
}
/* See compiler.h. */
int comp_class_val_module_known(Compiler *c, int want, int label) {
  if (!cvm_program_plain(c)) return 0;
  /* (a label in a def is ordered by the def: the method runs only once the def has run) */
  int def = cvm_outer_def(c, label), at = def >= 0 ? def : label, any = 0;
  if (elab_point_of(c, at).region < 0) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    int stat = want >= 0 ? comp_class_singleton_has_module(c, k, want)
             : want == -2 ? comp_class_singleton_has_enumerable(c, k) : comp_class_singleton_has_comparable(c, k);
    /* (a class that nothing builds, which the class machinery leaves out, is never the subject) */
    if (!stat || c->classes[k].no_instance) continue;
    if (!cvm_extended_before(c, k, want, at)) return 0;
    any = 1;
  }
  return any;
}
/* Does class `ci` or a superclass extend any module? */
int comp_class_extends_any(Compiler *c, int ci) {
  for (int k = ci, d = 0; k >= 0 && k < c->nclasses && d < 64; k = c->classes[k].parent, d++)
    if (c->classes[k].nextended_mods > 0) return 1;
  return 0;
}

/* Class.new identities acquire their public name only at an executed constant write. */
/* Can the program hold a singleton class as a value (`k.singleton_class`,
   self in a `class << X` body)? Asked once; the answer does not change
   after the analysis. */
int comp_has_sclass_values(Compiler *c) {
  static const Compiler *memo_c = NULL;
  static int memo = 0;
  if (memo_c == c) return memo;
  const NodeTable *nt = c->nt;
  int any = 0;
  for (int id = 0; id < nt->count && !any; id++)
    any = (nt_kind(nt, id) == NK_SelfNode && nt_pass_flag(nt, id, NT_PF_SCLASS_VALUE)) ||
          (nt_kind(nt, id) == NK_CallNode && nt_name_is(nt, id, SYM_SINGLETON_CLASS));
  memo_c = c; memo = any;
  return any;
}

int comp_class_anonymous(Compiler *c, int ci) {
  return ci >= 0 && ci < c->nclasses &&
         (nt_int(c->nt, c->classes[ci].def_node, "class_new_anonymous", 0) ||
          class_def_builder(c->nt, c->classes[ci].def_node) >= 0);
}

/* The table that prints a class value for to_s and inspect: a Class.new class
   has a display form of its own, and every other program reads the one name table. */
const char *comp_class_base_display_fn(Compiler *c) {
  return c->has_anonymous_classes ? "sp_class_display" : "sp_class_to_s";
}
/* A class method to_s / inspect (nm) for display, or -1 when the class has
   none. The call plan answers it at node
   site, the class constant a puts prints; -1 for the table behind the run-time
   dispatcher, which no call stands behind. */
static int cls_display_mi_ok(Compiler *c, int mi, const char *nm) {
  if (sp_streq(nm, "to_hash")) mi = cplan_arm_fn(c, mi);
  if (mi < 0) return -1;
  const Scope *s = &c->scopes[mi];
  if (!s->reachable || s->yields) return -1;
  if (is_inspect_name(nm) && (s->nparams > 0 || (s->blk_param && s->blk_param[0]) || (TyKind)s->ret != TY_STRING))
    return -1;
  return mi;
}
int cls_user_display_mi(Compiler *c, int site, int k, const char *nm) {
  if (k < 0 || k >= c->nclasses || is_builtin_reopen(c->classes[k].name)) return -1;
  /* (an error's text asks a class's name from no site: not a method an undef has taken away by the end of the
     program. to_s and inspect have sites of their own, which may come before the undef) */
  if (site < 0 && sp_streq(nm, "name") && cplan_sg_cm_absent_at(c, -1, k, nm, 0) == 2) return -1;
  return cls_display_mi_ok(c, cplan_implied_target(c, ic_operand_host(c, site), site, k, nm, CT_CMETHOD, NULL), nm);
}
/* ...the method a builtin class or module value displays by (sp_class_user_to_s and the like): the reopened Class's
   own instance method (cls 1), or the reopened Module's (cls 0), as their copies run on it (reopen_copy_cmethod) */
int cls_reopen_display_mi(Compiler *c, int cls, const char *nm) {
  int k = cls ? comp_core_class(c, CORE_CLASS_REOPEN) : module_reopen_class(c);
  int mi = cls_display_mi_ok(c, reopen_copy_cmethod(c, -1, k, nm, 1), nm);
  return mi >= 0 && cmethod_takes_self_cls(c, &c->scopes[mi]) ? mi : -1;
}
/* Whether class k answers a class method `name` of its own that a NoMethodError's text asks (the runtime's
   sp_class_user_name_fn, from wherever the error is raised): no call names it, so the ask has no site. */
int cls_names_itself(Compiler *c, int k) {
  return cls_user_display_mi(c, -1, k, "name") >= 0;
}
int prog_has_cls_user_display(Compiler *c, const char *nm) {
  for (int k = 0; k < c->nclasses; k++) if (cls_user_display_mi(c, -1, k, nm) >= 0) return 1;
  return cls_reopen_display_mi(c, 1, nm) >= 0 || cls_reopen_display_mi(c, 0, nm) >= 0;
}
/* ... and for to_s, the table behind the program's own class method to_s */
const char *comp_class_display_fn(Compiler *c) {
  return prog_has_cls_user_display(c, "to_s") ? "sp_class_to_s_disp" : comp_class_base_display_fn(c);
}
/* ...and the renderer of a class value's name reader (name, to_s, inspect):
   name is nil for an anonymous class, inspect carries a keyword-init Struct
   class's suffix, to_s the display table (#3947, #4031). The tables a class
   method of the program's own to_s or inspect is run through
   (sp_class_to_s_disp, sp_class_inspect_name), or, with builtin, the
   builtin's own (an else arm that runs the builtin before that method) */
const char *comp_class_reader_fn(Compiler *c, const char *name, int builtin) {
  if (is_inspect_name(name)) return builtin && prog_has_cls_user_display(c, "inspect") ? "sp_class_inspect_text" : "sp_class_inspect_name";
  return is_class_name_name(name) ? "sp_class_name_or_nil" : builtin ? comp_class_base_display_fn(c) : comp_class_display_fn(c);
}
/* Does class ci inspect with the keyword_init suffix: a Struct class made
   with keyword_init: true, or a subclass of one (which inherits the
   class-side inspect; its own kw_init stays unset, the constructor's fact)? */
int comp_class_kw_init(Compiler *c, int ci) {
  for (int d = 0; ci >= 0 && ci < c->nclasses && d < 64; ci = c->classes[ci].parent, d++)
    if (c->classes[ci].kw_init) return c->classes[ci].is_struct && c->classes[ci].kw_init == 1;
  return 0;
}
/* ...and what a static reader of class ci's name prints after it: a
   keyword-init Struct class's inspect `K(keyword_init: true)`, nothing for
   its name and to_s, a positional Struct or a Data class (#3947) */
const char *comp_class_inspect_suffix(Compiler *c, int ci, const char *name) {
  return is_inspect_name(name) && comp_class_kw_init(c, ci) ? "(keyword_init: true)" : "";
}

void comp_stamp_new_scope(Compiler *c, int base, int sc) {
  comp_grow_node_arrays(c);
  for (int k = base; k < c->nt->count; k++) c->nscope[k] = sc;
}

void comp_stamp_scope_from(Compiler *c, int base, int ref_id) {
  comp_grow_node_arrays(c);
  int sc = c->nscope[ref_id], cbody = c->node_cbody ? c->node_cbody[ref_id] : -1;
  for (int k = base; k < c->nt->count; k++) {
    c->nscope[k] = sc;
    /* (a statement of a class body: the self of a call copied or made there is the class) */
    if (cbody >= 0 && c->node_cbody[k] < 0) c->node_cbody[k] = cbody;
  }
}

void comp_stamp_new_nodes(Compiler *c, int base, int sc, int cbody) {
  comp_grow_node_arrays(c);
  for (int k = base; k < c->nt->count; k++) {
    c->nscope[k] = sc;
    if (c->node_cbody) c->node_cbody[k] = cbody;
  }
}

void comp_stamp_nodes_from(Compiler *c, int base, int ref_id) {
  comp_grow_node_arrays(c);
  comp_stamp_new_nodes(c, base, c->nscope[ref_id],
                       c->node_cbody ? c->node_cbody[ref_id] : -1);
}

/* Free per-Compiler and file-static lookup caches owned by `c` (or `c->nt`)
   so multiple compiles in one process neither leak heap memory nor suffer
   pointer-reuse ABA collisions with a freed Compiler / NodeTable / ClassInfo array. */
static void comp_static_caches_free(Compiler *c) {
  if (cpk_tab.base == c->classes) {
    free(cpk_tab.slot);
    cpk_tab.slot = NULL; cpk_tab.base = NULL; cpk_tab.n = -1; cpk_tab.cap = 0;
  }
  if (mv_c == c) {
    free(mv_s); free(mv_cls); free(mv_cm);
    mv_s = mv_cls = mv_cm = NULL; mv_n = mv_cap = 0; mv_c = NULL;
  }
  free(sm_next); free(sm_head); free(tm_next); free(tm_head);
  sm_next = sm_head = tm_next = tm_head = NULL;
  sm_nscopes = -1; sm_buckets = sm_cap = 0; tm_count[0] = tm_count[1] = 0;
  comp_descendants_reset();
  if (g_top_names.nt == c->nt) {
    anh_free(&g_top_names.names);
    memset(&g_top_names, 0, sizeof g_top_names);
  }
  comp_poly_candidates_reset();
  if (g_breopen_c == c) {
    free(g_breopen); g_breopen = NULL;
    g_breopen_n = -1; g_breopen_gen = 0; g_breopen_pgen = 0; g_breopen_c = NULL;
  }
  if (g_excsub_c == c) {
    free(g_excsub); g_excsub = NULL;
    g_excsub_n = -1; g_excsub_gen = 0; g_excsub_c = NULL;
  }
  CompCaches *cc = c->comp_caches;
  if (!cc) return;
  free(cc->cst.idx);
  free(cc->on_main.ans); free(cc->on_main.spelled.slots);
  free(cc->ivw.e);
  free(cc->iv_def_own.own);
  free(cc->ivo.e);
  for (int i = 0; i < cc->iv_rsrcs.names.n; i++) {
    free(cc->iv_rsrcs.of[i].node);
    free((char *)cc->iv_rsrcs.names.key[i]);
  }
  anh_free(&cc->iv_rsrcs.names);
  free(cc->iv_rsrcs.of);
  free(cc->iv_rwrites.v);
  free(cc->ime.seen);
  smx_reset(cc);
  free(cc->smk.kid); free(cc->smk.head); free(cc->smk.next);
  cmc_clear(cc);
  nbc_free(&cc->rda);
  nbc_free(&cc->wra);
  free_str_vec(cc->rdo.name, cc->rdo.cap);
  if (cc->rdo.list) for (int i = 0; i < cc->rdo.cap; i++) free(cc->rdo.list[i]);
  free(cc->rdo.list); free(cc->rdo.n);
  free(cc->strsub_own.ks);
  free(cc->bsub_own.ks);
  free(cc->any_acc.list);
  free(cc->any_acc.ix.slot);
  cv_leaf_free(cc);
  free(cc->fl.tab);
  free(cc->bs.val);
  free(cc->shn.tab);
  free(cc);
  c->comp_caches = NULL;
}

/* ---- Core Compiler / Scope / Class queries (shared by analyzer and codegen) ---- */

int is_descendant(Compiler *c, int k, int anc) {
  /* a subclass no reached code names has no instance, and none of its
     methods is compiled (compute_reachable, #10592) */
  if (k != anc && k >= 0 && c->classes[k].unreferenced) return 0;
  for (int x = k; x >= 0; x = c->classes[x].parent) if (x == anc) return 1;
  return 0;
}

/* 1 iff class k is a class under `base` whose instances an inherited
   method of `base` can hold: a computed instance_variable_set / _get /
   _defined? there reaches the fields k declares beyond the base layout.
   An exception class keys by its own id and a by-value or Data class has
   no reference to write through, so neither takes part. */
int ivar_name_sub_reach(Compiler *c, int k, int base) {
  if (k == base || base < 0 || k < 0 || !c->classes[k].instantiated || !is_descendant(c, k, base)) return 0;
  if (class_is_exc_subclass(c, base) || c->classes[base].is_value_type || c->classes[k].is_value_type) return 0;
  return !c->classes[k].is_data;
}

/* 1 iff some class inherits from `ocid`. A class with subclasses is only the
   STATIC type at a boxing site: an inherited method boxing `self`, or a base
   -typed slot holding a subclass instance, would stamp the base's id and the
   value then dispatched as the base (#3773, #4023). The object carries its own
   id in its first field, so the _dyn box reads that instead. */
int class_has_subclass(Compiler *c, int ocid) {
  for (int k = 0; k < c->nclasses; k++)
    if (k != ocid && c->classes[k].parent == ocid) return 1;
  return 0;
}

/* Exception names and builtin reopenings in declaration order. The latter
   are usually few, even where a boxed call considers every program class. */
enum { EXC_NAME = 1, EXC_REOPEN = 2 };
static void exc_classes_fill(Compiler *c) {
  if (c->exc_classes.nclasses == c->nclasses && c->exc_classes.shape == comp_class_shape_gen()) return;
  free(c->exc_classes.flags);
  free(c->exc_classes.reopen);
  c->exc_classes.nclasses = c->nclasses;
  c->exc_classes.shape = comp_class_shape_gen();
  c->exc_classes.flags = sp_xcalloc((size_t)c->nclasses + 1, 1);
  c->exc_classes.reopen = NULL;
  c->exc_classes.nreopen = 0;
  int cap = 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].name || !is_exc_name(c->classes[k].name)) continue;
    c->exc_classes.flags[k] = EXC_NAME;
    if (class_def_super(c->nt, c->classes[k].def_node) >= 0) continue;
    c->exc_classes.flags[k] |= EXC_REOPEN;
    SP_VEC_ENSURE(c->exc_classes.reopen, cap, c->exc_classes.nreopen + 1, 4);
    c->exc_classes.reopen[c->exc_classes.nreopen++] = k;
  }
}
int class_has_exc_name(Compiler *c, int ci) {
  exc_classes_fill(c);
  return ci >= 0 && ci < c->nclasses && (c->exc_classes.flags[ci] & EXC_NAME);
}
int class_is_exc_reopen(Compiler *c, int ci) {
  exc_classes_fill(c);
  return ci >= 0 && ci < c->nclasses && (c->exc_classes.flags[ci] & EXC_REOPEN);
}
int any_exc_reopen(Compiler *c) {
  exc_classes_fill(c);
  return c->exc_classes.nreopen != 0;
}
const int *comp_exc_reopenings(Compiler *c, int *n) {
  exc_classes_fill(c);
  *n = c->exc_classes.nreopen;
  return c->exc_classes.reopen;
}

int is_exc_name(const char *n) {
  return is_builtin_exception_name(n);
}

/* Was this "class" written as `module`? Module-ness lives in the AST node
   kind, not in ClassInfo, and two emitters need the same answer. */
int comp_class_is_module(Compiler *c, const ClassInfo *ci) {
  if (!ci) return 0;
  if (ci->def_node < 0) return is_builtin_module_const_name(ci->name);
  NodeKind k = nt_kind(c->nt, ci->def_node);
  if (k == NK_ClassNode) return 0;
  if (k == NK_ModuleNode) return 1;
  return class_def_is_module(c->nt, ci->def_node);
}

int scope_is_initialize(const Scope *s) {
  if (s->class_id < 0 || s->is_cmethod || !s->name) return 0;
  const char *u = comp_scope_user_name(s);
  size_t n = strlen(u);
  if (n > 3 && strcmp(u + n - 3, "#pf") == 0) n -= 3;
  return n == 10 && strncmp(u, "initialize", 10) == 0;
}

/* Returns 1 if the class name shadows a built-in runtime type (no struct/new to emit). */
int is_builtin_reopen(const char *name) {
  return is_builtin_reopen_name(name) || io_family_name(name) ||
         is_builtin_exception_name(name);
}
/* ...asked of class ci, once per class table (comp_class_shape_gen, as
   class_is_exc_subclass keeps its answers). */
int class_is_builtin_reopen(Compiler *c, int ci) {
  if (ci < 0 || ci >= c->nclasses) return 0;
  if (g_breopen_c != c || g_breopen_n != c->nclasses || g_breopen_gen != comp_class_shape_gen() ||
      g_breopen_pgen != comp_class_path_gen()) {
    free(g_breopen);
    g_breopen = calloc((size_t)c->nclasses + 1, 1);
    g_breopen_n = c->nclasses; g_breopen_gen = comp_class_shape_gen(); g_breopen_pgen = comp_class_path_gen(); g_breopen_c = c;
  }
  if (g_breopen && g_breopen[ci]) return g_breopen[ci] == 2;
  int yes = !comp_class_in_namespace(c, ci) && is_builtin_reopen(c->classes[ci].name);
  if (g_breopen) g_breopen[ci] = (unsigned char)(yes ? 2 : 1);
  return yes;
}

/* Returns 1 if user class ci (or any ancestor) directly inherits a builtin exception. */
int class_is_exc_subclass(Compiler *c, int ci) {
  if (g_excsub_c != c || g_excsub_n != c->nclasses || g_excsub_gen != comp_class_shape_gen()) {
    free(g_excsub);
    g_excsub = sp_xcalloc((size_t)c->nclasses + 1, 1);
    g_excsub_n = c->nclasses; g_excsub_gen = comp_class_shape_gen(); g_excsub_c = c;
  }
  int memo = g_excsub && ci >= 0 && ci < g_excsub_n;
  if (memo && g_excsub[ci]) return g_excsub[ci] == 2;
  int ans = 0;
  for (int k = ci, guard = 0; k >= 0 && guard < 256; guard++) {
    int sc = class_def_super(c->nt, c->classes[k].def_node);
    const char *sn = sc >= 0 ? key_name(c, sc) : NULL;
    if (superclass_builtin_exc_name(c, c->nt, sc)) { ans = 1; break; }
    int next = c->classes[k].parent;
    /* The parent links are not resolved yet when the rescue-arm specialization
       asks, so a two-level chain (`class B < A; class A < StandardError`) ended
       the walk at B. Follow the superclass by name instead (#3707). */
    if (next < 0 && sn) next = const_node_class_index(c, sc);
    if (next == k) break;
    k = next;
  }
  if (memo) g_excsub[ci] = (unsigned char)(ans ? 2 : 1);
  return ans;
}

/* Build the full Ruby-style qualified name ("ActiveRecord::RecordNotFound") for
   class index ci by walking enclosing_class up to the top level. */
const char *class_ruby_name(Compiler *c, int ci) {
  if (ci < 0 || ci >= c->nclasses) return NULL;
  /* a synthesized singleton subclass answers with its parent's name (CRuby's
     singleton class is invisible to #class / inspect / #name). */
  ci = singleton_visible_ci(c, ci);
  if (comp_basic_standin(c, ci)) return "BasicObject";
  /* a native_struct declared under a qualified name ("IO::Buffer") carries
     it here directly -- the class is leaf-keyed and has no enclosing-class
     chain to rebuild the path from (see register_ffi_decls) */
  if (c->classes[ci].ruby_name_cache) return c->classes[ci].ruby_name_cache;
  /* Show the builtin name of the wrapper from queue.rb or ostruct.rb. */
  const char *qb = comp_queue_wrapper(c, ci);
  if (qb) return sp_streq(qb, "OpenStruct") ? qb : sp_streq(qb, "Queue") ? "Thread::Queue" : "Thread::SizedQueue";
  /* collect ancestry. An encloser that carries its name (a class under a
     builtin, `module Comparable::Ext`, or one whose leaf collided) gives the
     whole path above it. */
  int chain_buf[16], *chain = chain_buf, depth = 0, cap = 16;
  for (int k = ci; k >= 0 && depth < 1024; ) {
    if (depth >= cap) {
      int ncap = cap * 2;
      int *nc = sp_xmalloc(sizeof(int) * (size_t)ncap);
      memcpy(nc, chain, sizeof(int) * (size_t)depth);
      if (chain != chain_buf) free(chain);
      chain = nc;
      cap = ncap;
    }
    chain[depth++] = k;
    if (k != ci && c->classes[k].ruby_name_cache) break;
    k = c->classes[k].enclosing_class;
    /* a reopened Object's constants are top-level ones: CRuby names
       `class Object; B = Class.new; end` B, not Object::B */
    if (k >= 0 && k == comp_core_class(c, CORE_OBJECT)) break;
  }
  if (depth == 1) { if (chain != chain_buf) free(chain); return c->classes[ci].name; } /* top-level: no qualification needed */
  if (c->classes[ci].ruby_name_cache) { if (chain != chain_buf) free(chain); return c->classes[ci].ruby_name_cache; }
  size_t total = 0;
  int parts = 0;
  for (int i = depth - 1; i >= 0; i--) {
    const char *seg = elab_class_walk_name(c, chain[i]);
    if (i == depth - 1 && i > 0 && c->classes[chain[i]].ruby_name_cache) seg = c->classes[chain[i]].ruby_name_cache;
    else if (!seg) continue;
    if (parts++) total += 2;
    total += strlen(seg);
  }
  char *buf = sp_xmalloc(total + 1);
  char *wp = buf;
  parts = 0;
  for (int i = depth - 1; i >= 0; i--) {
    const char *seg = elab_class_walk_name(c, chain[i]);
    if (i == depth - 1 && i > 0 && c->classes[chain[i]].ruby_name_cache) seg = c->classes[chain[i]].ruby_name_cache;
    else if (!seg) continue;
    if (parts++) { memcpy(wp, "::", 2); wp += 2; }
    size_t sl = strlen(seg);
    memcpy(wp, seg, sl);
    wp += sl;
  }
  *wp = '\0';
  c->classes[ci].ruby_name_cache = buf;
  c->classes[ci].ruby_name_derived = 1;
  if (depth > 1 && (c->classes[chain[depth - 1]].ruby_name_cache || strstr(buf, "__")))
    comp_class_path_moved_at(ci);
  if (chain != chain_buf) free(chain);
  return c->classes[ci].ruby_name_cache;
}

/* The class at the root of the program's superclass chain. */
int class_chain_root(Compiler *c, int cid) {
  while (cid >= 0 && c->classes[cid].parent >= 0) cid = c->classes[cid].parent;
  return cid;
}

/* The builtin class directly above a user class that has no user superclass:
   Struct (-145) or Data (-146) for a Struct.new / Data.define class, the named
   builtin for `class E < StandardError`, Object (-116) otherwise. */
int class_builtin_superclass(Compiler *c, int i) {
  if (i >= 0 && i < c->nclasses) {
    unsigned cver = c->nt->const_ver, tgen = comp_table_gen, shape = comp_class_shape_gen();
    int ckey = (elab_const_keys_gen(c) << 1) | (elab_is_recorded(c) != 0);
    if (!c->cbs_memo.ans || c->cbs_memo.ncls != c->nclasses || c->cbs_memo.nconsts != c->nconsts ||
        c->cbs_memo.const_ver != cver || c->cbs_memo.tgen != tgen || c->cbs_memo.shape != shape ||
        c->cbs_memo.ckey_gen != ckey) {
      free(c->cbs_memo.ans);
      c->cbs_memo.ans = sp_xcalloc((size_t)c->nclasses, sizeof(int));
      c->cbs_memo.ncls = c->nclasses;
      c->cbs_memo.nconsts = c->nconsts;
      c->cbs_memo.const_ver = cver;
      c->cbs_memo.tgen = tgen;
      c->cbs_memo.shape = shape;
      c->cbs_memo.ckey_gen = ckey;
    }
    if (c->cbs_memo.ans[i]) return c->cbs_memo.ans[i];
  }
  int builtin_par = c->classes[i].is_struct ? (c->classes[i].is_data ? -146 : -145)
                                            : -116;  /* Object */
  int sc_node = class_def_super(c->nt, c->classes[i].def_node);
  if (sc_node >= 0) {
    NodeKind sc_k = nt_kind(c->nt, sc_node);
    const char *sc_nm = (nt_is_const_ref_kind(sc_k)) ? key_name(c, sc_node) : NULL;
    /* an exception path is read whole: the leaf of Math::DomainError,
       "DomainError", has no id, and the class sat under Object */
    const char *exc_nm = superclass_builtin_exc_name(c, c->nt, sc_node);
    if (exc_nm) sc_nm = exc_nm;
    /* a constant that holds a builtin (`Impl = ::Hash`), written once (const_single_write) */
    int sc_top = sc_k == NK_ConstantReadNode || (sc_k == NK_ConstantPathNode && nt_ref(c->nt, sc_node, "parent") < 0);   /* (`Impl` or `::Impl`) */
    int sc_cur = sc_node;
    for (int d = 0; sc_nm && sc_top && builtin_class_id(sc_nm) == 0 && d < 8; d++) {
      int sci = const_node_class_index(c, sc_cur);
      if (sci >= 0 && !class_is_builtin_reopen(c, sci)) break;
      int w = const_single_write(c, sc_nm), v = w >= 0 ? nt_ref(c->nt, w, "value") : -1;
      sc_cur = v;
      sc_k = v >= 0 ? nt_kind(c->nt, v) : NK_NONE;
      sc_nm = nt_is_const_ref_kind(sc_k) ? key_name(c, v) : NULL;
      sc_top = sc_k == NK_ConstantReadNode || (sc_k == NK_ConstantPathNode && nt_ref(c->nt, v, "parent") < 0);
      /* (a qualified target names a builtin only as Thread's, as builtin_value_superclass reads one:
         `Other::Hash` is another module's constant) */
      if (sc_nm && !sc_top) {
        int pp = nt_ref(c->nt, v, "parent");
        const char *pn = pp >= 0 && nt_kind(c->nt, pp) == NK_ConstantReadNode ? nt_str(c->nt, pp, "name") : NULL;
        if (!pn || !sp_streq(pn, "Thread")) sc_nm = NULL;
      }
    }
    /* For a qualified constant path (e.g., M::Hash = ::BasicObject), resolve through
       the load record first so the leaf name does not shadow a core alias. */
    int resolved_core = 0;
    if (!sc_top && !exc_nm && elab_is_recorded(c)) {
      int core = -1;
      (void)elab_class_ref_at(c, sc_node, &core);
      if (core >= 0) {
        int bid = builtin_class_id(core_class_name(core));
        if (bid != 0) { builtin_par = bid; resolved_core = 1; }
      }
    }
    if (!resolved_core && sc_nm) { int bid = builtin_class_id(sc_nm); if (bid != 0) builtin_par = bid; }
    if (!resolved_core && builtin_par == -116 && elab_is_recorded(c)) {
      int core = -1;
      (void)elab_class_ref_at(c, sc_node, &core);
      if (core >= 0) {
        int bid = builtin_class_id(core_class_name(core));
        if (bid != 0) builtin_par = bid;
      }
    }
  }
  if (i >= 0 && i < c->nclasses) c->cbs_memo.ans[i] = builtin_par;
  return builtin_par;
}

/* The name of the builtin exception directly above user class `i` when that
   exception has no builtin cls_id (LoadError, SystemCallError, Errno::*, ...),
   else NULL. */
const char *class_builtin_superclass_name(Compiler *c, int i) {
  const char *wrapper = comp_queue_wrapper(c, c->classes[i].parent);
  if (wrapper && sp_streq(wrapper, "OpenStruct")) return wrapper;
  if (c->classes[i].is_struct) return NULL;
  int sc_node = class_def_super(c->nt, c->classes[i].def_node);
  if (sc_node < 0) return NULL;
  const char *sc_nm = superclass_builtin_exc_name(c, c->nt, sc_node);
  if (!sc_nm || builtin_class_id(sc_nm) != 0) return NULL;
  return errno_canonical_name(sc_nm);
}

/* The builtin class above the whole user chain of `cid`: walk the user
   superclasses to the root and answer that root's builtin superclass. */
int class_builtin_parent(Compiler *c, int cid) {
  int k = class_chain_root(c, cid);
  return k >= 0 ? class_builtin_superclass(c, k) : -116;
}

int class_is_comparable(Compiler *c, int cid) {
  if (cid < 0 || cid >= c->nclasses) return 0;
  for (int cur = cid; cur >= 0; cur = c->classes[cur].parent) {
    if (comp_comparable_reaches(c, cur)) return 1;
    if (c->classes[cur].parent == cur) break;
  }
  /* Object's includes reach every class but a BasicObject descendant */
  int oc = comp_core_class(c, CORE_OBJECT);
  return oc >= 0 && !class_is_blank_slate(c, cid) && comp_comparable_reaches(c, oc);
}

/* 1 for a class whose chain reaches a Struct.new class, 2 for a Data.define
   one, 0 otherwise. */
int class_struct_kind(Compiler *c, int cid) {
  for (int g = 0; cid >= 0 && cid < c->nclasses && g <= c->nclasses; g++) {
    if (c->classes[cid].is_data) return 2;
    if (c->classes[cid].is_struct) return 1;
    cid = c->classes[cid].parent;
  }
  return 0;
}

/* Whether the subtree at `id` assigns the variable `nm` of `kind`: a
   write, an or-write, an and-write, an op-write or a multiple-assignment
   target of that name. */
int subtree_writes_var(Compiler *c, int id, const char *nm, int kind) {
  const NodeTable *nt = c->nt;
  if (id < 0) return 0;
  uint32_t want = kind == VW_LOCAL ? NTK_LOCAL : NTK_CONST_SLOT;
  uint32_t t = nt_kind_traits(nt_kind(nt, id));
  if ((t & want) && (t & NTK_ANY_WRITE)) {
    int src = ((t & NTK_CPATH) && !(t & NTK_TARGET)) ? nt_ref(nt, id, "target") : id;
    const char *wn = src >= 0 ? nt_str(nt, src, "name") : NULL;
    if (wn && sp_streq(wn, nm)) return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, id); nt_child_next(nt, &ci, &ch); )
    if (subtree_writes_var(c, ch, nm, kind)) return 1;
  return 0;
}

int comp_class_root(Compiler *c, int cid) {
  int hop = 0;
  while (cid >= 0 && cid < c->nclasses && c->classes[cid].parent >= 0 && hop++ < 64)
    cid = c->classes[cid].parent;
  return cid;
}
