/* analyze_program.c -- the program's files and their load order.

   As CRuby loads a program (#9898), each file the program
   loads is a root of the node table (nt_root; the entry's is the table's
   root) and each require a LoadNode naming the file it loads
   (`target_file`). A file's top level is a body of its own, run when the
   file is first required, and its locals are its own; `self` there is main,
   one object for the whole program. This module owns the files:

     - one top-level scope per file, shaped as main's (no name, no def, no
       class: the Toplevel), whose walk registers the file's classes, methods
       and locals (prog_file_scopes; the load record walks them, elab_program);
     - which scopes are a file's top level (prog_is_top_scope) and which
       nodes a file's root or its statements (prog_is_root*);
     - which files the program runs (prog_settle_files: one no live
       require reaches is taken out), whether a `rescue LoadError` clause
       runs, from the requires its begin's body runs (prog_rescue_runs), and
       which files have a function of their own when loaded (prog_file_tops);
     - the program's top-level statements in load order (prog_top_stmts /
       prog_top_seq): a load at the top level runs its file's top level there,
       once;
     - what the program refuses for now: a require that resolves to no file
       at compile time, or an autoload combination (prog_refuse_loads). */

#include "analyze_internal.h"
#include "builtin_names.h"
#include "call_plan.h"
#include <ctype.h>
#include <limits.h>


int prog_root_stmts(const Compiler *c, int i) {
  int r = nt_root(c->nt, i);
  return r >= 0 ? nt_ref(c->nt, r, "statements") : -1;
}

static int prog_file_of(const NodeTable *nt, int node);

/* Cached hash set of file roots for O(1) prog_is_root on multi-file programs. */
static struct {
  const NodeTable *nt;
  const int *file_roots;
  const char *source_file;
  int nfile_roots, root_id, first_root, last_root, count, cap;
  unsigned version;
  int *slots;   /* root_id + 1, 0 empty */
} g_root_set;

static void prog_root_set_ensure(const NodeTable *nt) {
  int nr = nt_nroots(nt), r0 = nt_root(nt, 0), rlast = nt_root(nt, nr - 1);
  if (g_root_set.nt == nt && g_root_set.file_roots == nt->file_roots &&
      g_root_set.nfile_roots == nt->nfile_roots && g_root_set.root_id == nt->root_id &&
      g_root_set.source_file == nt->source_file && g_root_set.first_root == r0 &&
      g_root_set.last_root == rlast && g_root_set.count == nt->count &&
      g_root_set.version == nt->version && g_root_set.slots)
    return;
  int cap = 16;
  while (cap < nr * 2) cap *= 2;
  if (cap > g_root_set.cap) {
    free(g_root_set.slots);
    g_root_set.slots = sp_xmalloc(sizeof(int) * (size_t)cap);
    g_root_set.cap = cap;
  }
  memset(g_root_set.slots, 0, sizeof(int) * (size_t)g_root_set.cap);
  unsigned mask = (unsigned)(g_root_set.cap - 1);
  for (int i = 0; i < nr; i++) {
    int r = nt_root(nt, i);
    if (r < 0) continue;
    unsigned h = ((unsigned)r * 2654435761u) & mask;
    while (g_root_set.slots[h] && g_root_set.slots[h] != r + 1) h = (h + 1) & mask;
    g_root_set.slots[h] = r + 1;
  }
  g_root_set.nt = nt; g_root_set.file_roots = nt->file_roots;
  g_root_set.source_file = nt->source_file; g_root_set.nfile_roots = nt->nfile_roots;
  g_root_set.root_id = nt->root_id; g_root_set.first_root = r0;
  g_root_set.last_root = rlast; g_root_set.count = nt->count;
  g_root_set.version = nt->version;
}

/* Is node id a file's root (its ProgramNode)? */
int prog_is_root(const Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_ProgramNode) return 0;
  int nr = nt_nroots(nt);
  if (nr <= 4) {
    for (int i = 0; i < nr; i++) if (nt_root(nt, i) == id) return 1;
    return 0;
  }
  int f = prog_file_of(nt, id);
  if (f >= 0 && nt_root(nt, f) == id) return 1;
  prog_root_set_ensure(nt);
  unsigned mask = (unsigned)(g_root_set.cap - 1);
  unsigned h = ((unsigned)id * 2654435761u) & mask;
  while (g_root_set.slots[h]) {
    if (g_root_set.slots[h] == id + 1) return 1;
    h = (h + 1) & mask;
  }
  return 0;
}

/* Is node st a file's top-level statement list? */
int prog_is_root_stmts(const Compiler *c, int st) {
  const NodeTable *nt = c->nt;
  if (st < 0 || nt_kind(nt, st) != NK_StatementsNode) return 0;
  int nr = nt_nroots(nt);
  if (nr <= 4) {
    for (int i = 0; i < nr; i++) if (prog_root_stmts(c, i) == st) return 1;
    return 0;
  }
  if (nt->par && st < nt->par_cap && !nt->par_ahead && nt->par_nref[st] == 1) {
    int p = nt->par[st];
    return p >= 0 && prog_is_root(c, p) && nt_ref(nt, p, "statements") == st;
  }
  for (int i = 0; i < nr; i++) if (prog_root_stmts(c, i) == st) return 1;
  return 0;
}

/* Is `s` a file's top level: main's (scope 0) or a required file's? The
   required files' scopes are made one after another (prog_file_scopes). */
int prog_is_top_scope(const Compiler *c, const Scope *s) {
  int i = (int)(s - c->scopes), n = nt_nroots(c->nt);
  return i == 0 || (n > 1 && i >= c->file_scope[1] && i <= c->file_scope[n - 1]);
}

/* A required file's top-level scope, after main's (scope 0). */
void prog_file_scopes(Compiler *c) {
  int n = nt_nroots(c->nt);
  c->file_scope = sp_xcalloc((size_t)n, sizeof(int));
  for (int i = 1; i < n; i++) {
    Scope *s = comp_scope_new(c, NULL, -1);
    { s->body = prog_root_stmts(c, i); comp_touch_scope(s->idx); }
    c->file_scope[i] = c->nscopes - 1;
  }
}

/* The LoadNode that first runs file f's top level, in the load order the
   parse's load graph decides (#10305): the `load_by` its root carries. -1
   for the entry and for a file the parse does not place (one another
   require may run first: under a condition, in a method, block or class
   body, in a value, or any file once a require's path is computed at run
   time). */
static int prog_load_by(const Compiler *c, int f) {
  const NodeTable *nt = c->nt;
  int r = f > 0 && f < nt->nfile_roots ? nt_root(nt, f) : -1;
  return r >= 0 ? (int)nt_int(nt, r, "load_by", -1) : -1;
}

/* Was file f loaded from a require that may not run where it stands (the
   parser's sp_req_always_runs says no: the LoadNode's req_deferred), at any
   level of the requires that run it, or is it a file no require places? The
   one stamp prog_stamp_deferred writes on each file's root once the files
   have their places (prog_settle_files). 0 for the entry. */
int prog_load_deferred(const Compiler *c, int f) {
  const NodeTable *nt = c->nt;
  int r = f > 0 && f < nt->nfile_roots ? nt_root(nt, f) : -1;
  return r >= 0 && nt_int(nt, r, "load_deferred", 0);
}
/* Is file f a boot library's, which the compiler loads ahead of the entry's
   first statement (its LoadNode carries `boot`)? */
int prog_file_boots(const Compiler *c, int f) {
  int ld = prog_load_by(c, f);
  return ld >= 0 && nt_int(c->nt, ld, "boot", 0);
}
/* File f's stamp, from the LoadNode that runs it and the file that holds
   that LoadNode (state: 0 unknown, 1 being decided, 2 not deferred, 3
   deferred). A file in a cycle of requires, or run by no require, has no
   proof that it runs: deferred. */
/* The graph file whose tree holds node, or -1. sp_file_table[0..nfile_roots-1]
   is pre-seeded in lockstep with the load graph, so a node's physical source
   file id (node_src_file if `#<SPINEL_SOURCE>` moved node_file, else node_file)
   is directly its graph file index. */
static long long prog_node_src_file(const NodeTable *nt, int node) {
  long long s = nt_int(nt, node, "node_src_file", -1);
  return s >= 0 ? s : nt_int(nt, node, "node_file", -1);
}
static int prog_file_of(const NodeTable *nt, int node) {
  long long fid = prog_node_src_file(nt, node);
  return fid >= 0 && fid < nt_nroots(nt) ? (int)fid : -1;
}
static int prog_stamp_deferred(Compiler *c, int f, unsigned char *state) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (f < 0) return 1;   /* a LoadNode no graph file holds: no proof it runs */
  if (f == 0) return 0;
  if (state[f] == 1) return 1;
  if (state[f]) return state[f] == 3;
  state[f] = 1;
  /* deferred only where each require that loads f may not run (a file one of them runs for sure is run for sure;
     one in a cycle of requires adds nothing) */
  int d = 1, loads = 0;
  NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
    if ((int)nt_int(nt, ld, "target_file", -1) != f) continue;
    loads++;
    if (!nt_int(nt, ld, "req_deferred", 0) && !prog_stamp_deferred(c, prog_file_of(nt, ld), state)) { d = 0; break; }
  }
  (void)loads;
  state[f] = d ? 3 : 2;
  if (d) nt_node_set_int(nt, nt_root(nt, f), "load_deferred", 1);
  return d;
}

/* The file a load at the top level runs: the target of the LoadNode that
   first runs it (prog_load_by), else -1. Its file's statements come next in
   load order. */
int prog_ordered_load(const Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_LoadNode) return -1;
  int f = (int)nt_int(nt, id, "target_file", -1);
  return f > 0 && prog_load_by(c, f) == id ? f : -1;
}

/* The file a require that is not a statement of a file's top level runs:
   the target of the LoadNode prog_settle_files placed at its site, else -1.
   The record enters it where it reaches the require, so that the file's
   statements run in place; the top-level statement holding the require is
   the root's `load_stmt`. */
int prog_site_places(const Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_LoadNode) return -1;
  int f = (int)nt_int(nt, id, "target_file", -1);
  int r = f > 0 && f < nt->nfile_roots ? nt_root(nt, f) : -1;
  return r >= 0 && prog_load_by(c, f) == id && nt_int(nt, r, "load_stmt", -1) >= 0 ? f : -1;
}

/* The files a require whose path is computed when it runs may name (`how`
   set): candidate k's file when the parse knows them, or any file of the
   program (open). */
int prog_load_ncand(const NodeTable *nt, int load) {
  if (!is_load_how_set(nt_str(nt, load, "how"))) return 0;
  int n = 0;
  nt_load_cands(nt, load, &n);
  return n;
}
int prog_load_cand(const NodeTable *nt, int load, int k) {
  int n = 0;
  const int *f = nt_load_cands(nt, load, &n);
  return (k >= 0 && k < n) ? f[k] : -1;
}
int prog_load_open(const NodeTable *nt, int load) {
  return is_load_how_set(nt_str(nt, load, "how")) && nt_int(nt, load, "open", 0);
}
/* Is the set of files load may name one file for each word of the `each`
   or `each_with_index` block over a literal Array of Strings it stands in
   directly (`%w(a b).each { |f| ... }`), every
   word naming one (the parse's per_word)? Not a set a path pattern names,
   whose words are not known. */
int prog_load_per_word(const NodeTable *nt, int load) {
  return is_load_how_set(nt_str(nt, load, "how")) && nt_int(nt, load, "per_word", 0);
}
/* Does rescue clause `rescue` run, as prog_note_rescues found from the
   requires its begin's body runs: 1 whenever the begin completes, 0 never,
   -1 not known. Read as a constant condition is (nt_pred_const): the load
   record holds a clause that runs as sure (elab_child), and the program's
   reach and the scope walk skip one that never runs. */
int prog_rescue_runs(const NodeTable *nt, int rescue) {
  return rescue >= 0 && nt_kind(nt, rescue) == NK_RescueNode ? (int)nt_int(nt, rescue, "rescue_runs", -1) : -1;
}
/* Is constant write w in a branch that never runs: a rescue clause whose begin raises nothing it catches
   (prog_rescue_runs), the body of one whose first statement always raises, past that statement, or the arm a constant
   condition does not take? */
int prog_const_write_dead(Compiler *c, int w) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (nt_is_class_or_mod_kind(nt_kind(nt, w))) return 0;
  for (int ch = w, a = par[w]; a >= 0; ch = a, a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k == NK_RescueNode && ch == nt_ref(nt, a, "statements") && prog_rescue_runs(nt, a) == 0) return 1;
    if (k == NK_BeginNode && ch == nt_ref(nt, a, "statements") && prog_rescue_runs(nt, nt_ref(nt, a, "rescue_clause")) == 1) return 1;
    if (!nt_is_cond_kind(k)) continue;
    int pc = nt_pred_const(nt, nt_ref(nt, a, "predicate"));
    if (pc < 0) continue;
    int then = ch == nt_ref(nt, a, "statements"), other = ch == nt_ref(nt, a, k == NK_UnlessNode ? "else_clause" : "subsequent");
    if ((then && pc == (k == NK_UnlessNode)) || (other && pc == (k != NK_UnlessNode))) return 1;
  }
  return 0;
}
/* How statement st of a rescued begin's body runs where the begin does
   (`rescue_sure`, prog_note_rescues): PROG_RS_SURE whole, and is left by
   its end; PROG_RS_STARTS for sure, but a raise in it may cut it short
   (the first that may raise: its own statement lists answer again);
   PROG_RS_MAY not for sure, as a statement of a list nothing marked. */
int prog_rescue_sure(const NodeTable *nt, int st) {
  int r = st >= 0 ? (int)nt_int(nt, st, "rescue_sure", 0) : 0;
  return r ? r - 1 : PROG_RS_MAY;
}
/* Is `id` a Kernel#require / #require_relative CallNode (receiverless or on
   Kernel, 1 non-splat argument) that survived past the parser's LoadNode
   lowering (for example from `send(:require, ...)` or
   `Kernel.send(:require, ...)`)? Codegen searches sp_load_candidates through
   sp_require_search for these. */
int require_is_computed(const NodeTable *nt, int id) {
  const char *cn = nt_str(nt, id, "name");
  if (nt_kind(nt, id) != NK_CallNode || !cn || !is_require_name(cn)) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv >= 0 &&
      !(nt_kind(nt, recv) == NK_ConstantReadNode && nt_name_is(nt, recv, SYM_KERNEL)))
    return 0;
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  return ac == 1 && nt_kind(nt, av[0]) != NK_SplatNode;
}
/* Does the program need the run-time $LOAD_PATH to start as CRuby's does
   (sp_load_path_seed)? It does (the entry's root carries the
   directories) where it has a require of a set of files, which searches the
   array, or reads it. A program writes none of $LOAD_PATH's names (refused). */
int prog_load_path_seeded(const NodeTable *nt) {
  if (!nt_str(nt, nt_root(nt, 0), "load_root")) return 0;
  NT_FOREACH_KIND(nt, NK_LoadNode, id)
    if (is_load_how_set(nt_str(nt, id, "how"))) return 1;
  NT_FOREACH_KIND(nt, NK_CallNode, id)
    if (require_is_computed(nt, id)) return 1;
  NT_FOREACH_KIND(nt, NK_GlobalVariableReadNode, id)
    if (nt_name_has(nt, id, BN_P_IS_LOAD_PATH_GLOBAL)) return 1;
  return 0;
}

/* The program's top-level statements in load order: the entry's, and after
   the statement that first loads a file at the top level (prog_ordered_load)
   that file's. A file loaded only elsewhere -- in a method, or a block kept to
   run later -- has no place in this order. Each statement
   comes with the file whose top level holds it. */
typedef void (*ProgStmtFn)(void *ud, int stmt, int file);
/* ...and after a statement holding a require that places a file
   (prog_site_places), that file's too; pl lists those files in the order
   their requires stand */
typedef struct { int f, by, stmt; } ProgPlacedEnt;
typedef struct {
  ProgPlacedEnt *e;
  int *head, *next, n, mask;
} ProgPlaced;
static int prog_placed_cmp(const void *a, const void *b) {
  const ProgPlacedEnt *x = a, *y = b;
  return x->by != y->by ? (x->by < y->by ? -1 : 1) : (x->f < y->f ? -1 : x->f > y->f);
}
static void prog_top_walk(const Compiler *c, int f, ProgStmtFn fn, void *ud, const ProgPlaced *pl) {
  int st = prog_root_stmts(c, f), n = 0;
  const int *v = st >= 0 ? nt_arr(c->nt, st, "body", &n) : NULL;
  for (int k = 0; k < n; k++) {
    fn(ud, v[k], f);
    int t = prog_ordered_load(c, v[k]);
    /* (a file placed at this very statement, its `load_stmt`, is walked below, once) */
    if (t >= 0 && nt_int(c->nt, nt_root(c->nt, t), "load_stmt", -1) != v[k]) prog_top_walk(c, t, fn, ud, pl);
    if (pl->n) {
      unsigned b = ((unsigned)v[k] * 2654435761u) & (unsigned)pl->mask;
      for (int i = pl->head[b]; i >= 0; i = pl->next[i])
        if (pl->e[i].stmt == v[k]) prog_top_walk(c, pl->e[i].f, fn, ud, pl);
    }
  }
}
static void prog_top_from(const Compiler *c, ProgStmtFn fn, void *ud) {
  ProgPlaced pl = { NULL, NULL, NULL, 0, 0 };
  int nr = nt_nroots(c->nt);
  for (int f = 1; f < nr; f++)
    if (nt_root(c->nt, f) >= 0 && nt_int(c->nt, nt_root(c->nt, f), "load_stmt", -1) >= 0) pl.n++;
  if (pl.n) {
    pl.e = sp_xmalloc(sizeof *pl.e * (size_t)pl.n);
    int m = 0;
    for (int f = 1; f < nr; f++) {
      int r = nt_root(c->nt, f);
      int ls = r >= 0 ? (int)nt_int(c->nt, r, "load_stmt", -1) : -1;
      if (ls >= 0) pl.e[m++] = (ProgPlacedEnt){ f, prog_load_by(c, f), ls };
    }
    if (pl.n > 1) qsort(pl.e, (size_t)pl.n, sizeof *pl.e, prog_placed_cmp);
    int cap = 16;
    while (cap < pl.n * 2) cap *= 2;
    pl.mask = cap - 1;
    pl.head = sp_xmalloc(sizeof(int) * (size_t)cap);
    pl.next = sp_xmalloc(sizeof(int) * (size_t)pl.n);
    for (int i = 0; i < cap; i++) pl.head[i] = -1;
    /* Link in reverse so each bucket chain walks in ascending prog_load_by order. */
    for (int i = pl.n - 1; i >= 0; i--) {
      unsigned b = ((unsigned)pl.e[i].stmt * 2654435761u) & (unsigned)pl.mask;
      pl.next[i] = pl.head[b];
      pl.head[b] = i;
    }
  }
  prog_top_walk(c, 0, fn, ud, &pl);
  free(pl.e); free(pl.head); free(pl.next);
}
typedef struct { void (*fn)(void *, int); void *ud; } ProgStmtOnly;
static void prog_stmt_only(void *ud, int stmt, int file) {
  (void)file;
  ProgStmtOnly *o = ud;
  o->fn(o->ud, stmt);
}
void prog_top_stmts(const Compiler *c, void (*fn)(void *ud, int stmt), void *ud) {
  ProgStmtOnly o = { fn, ud };
  prog_top_from(c, prog_stmt_only, &o);
}
/* ...as an array: the statements in load order, and in *file (when asked)
   the file each is a statement of; *n their number. The caller frees both. */
typedef struct { int *stmt, *file, n, cap; } ProgSeq;
static void prog_seq_add(void *ud, int stmt, int file) {
  ProgSeq *q = ud;
  if (q->n == q->cap) {
    q->cap = q->cap ? q->cap * 2 : 16;
    q->stmt = sp_xrealloc(q->stmt, sizeof(int) * (size_t)q->cap);
    q->file = sp_xrealloc(q->file, sizeof(int) * (size_t)q->cap);
  }
  q->stmt[q->n] = stmt; q->file[q->n++] = file;
}
int *prog_top_seq(const Compiler *c, int *n, int **file) {
  ProgSeq q = { NULL, NULL, 0, 0 };
  prog_top_from(c, prog_seq_add, &q);
  *n = q.n;
  if (file) *file = q.file;
  else free(q.file);
  return q.stmt;
}

/* v[0..n) sorted by key[], stably (a merge sort): key[i] is v[i]'s */
static void prog_sort_keyed(int *v, long long *key, int n) {
  long long *tkey = sp_xmalloc(sizeof(long long) * (size_t)n);
  int *tmp = sp_xmalloc(sizeof(int) * (size_t)n);
  for (int w = 1; w < n; w *= 2) {
    for (int lo = 0; lo < n; lo += 2 * w) {
      int mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n, i = lo, j = mid, k = lo;
      while (i < mid && j < hi) {
        if (key[j] < key[i]) { tkey[k] = key[j]; tmp[k++] = v[j++]; }
        else { tkey[k] = key[i]; tmp[k++] = v[i++]; }
      }
      while (i < mid) { tkey[k] = key[i]; tmp[k++] = v[i++]; }
      while (j < hi) { tkey[k] = key[j]; tmp[k++] = v[j++]; }
    }
    memcpy(v, tmp, sizeof(int) * (size_t)n);
    memcpy(key, tkey, sizeof(long long) * (size_t)n);
  }
  free(tkey); free(tmp);
}

/* Sort v[0..n) into the load record's statement order of the nodes they stand
   for (node_of[v[i]] when node_of is given, else v[i]), with node id as the
   tiebreaker inside one statement and unattached nodes last. */
void prog_sort(Compiler *c, int *v, int n, const int *node_of) {
  if (n < 2) return;
  long long *key = sp_xmalloc(sizeof(long long) * (size_t)n);
  for (int i = 0; i < n; i++) key[i] = elab_sort_key(c, node_of ? node_of[v[i]] : v[i]);
  prog_sort_keyed(v, key, n);
  free(key);
}

/* Statement order in the order the load phase runs statements, read from the
   record's points (elab_order) rather than from top-level ranks and node
   ids: a file's BEGIN blocks run ahead of its other statements, and the
   statements inside one top-level statement in the order they run. An
   alias captures the definition in effect when it runs (#3737), so the
   alias readers ask this one: a def in a BEGIN block is in effect ahead of
   an alias the file's text holds earlier. An UNKNOWN is refused at `at`,
   naming the reader. */
int prog_cmp_run(Compiler *c, int a, int b, int at, const char *reader) {
  int o = elab_order(c, a, b);
  if (o == PROG_UNKNOWN) {
    char msg[256];
    snprintf(msg, sizeof msg, "load model: %s reads the order of two files, one of them loaded at no fixed point, for now", reader);
    unsupported_feature(c, at, msg);
  }
  return o;
}

/* Does root i only define things -- methods, aliases, and classes or modules
   whose bodies do no more -- so that loading it runs nothing? Asked of the
   program as it stands: codegen asks it of the desugared tree. */
static int prog_defines_only_stmts(const Compiler *c, int st) {
  const NodeTable *nt = c->nt;
  if (st < 0) return 1;
  if (nt_kind(nt, st) != NK_StatementsNode) return 0;
  int n = 0; const int *v = nt_arr(nt, st, "body", &n);
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, v[i]);
    /* (a NilNode is what a desugaring leaves of a statement it took out:
       builtins/ files' modules, desugar_builtins) */
    if (k == NK_DefNode || k == NK_AliasMethodNode || k == NK_NilNode) continue;
    if ((nt_is_class_or_mod_kind(k)) && nt_ref(nt, v[i], "superclass") < 0 &&
        !an_class_presence_is_read(c, elab_header_class(c, v[i], NULL, NULL)) &&
        prog_defines_only_stmts(c, nt_ref(nt, v[i], "body"))) continue;
    return 0;
  }
  return 1;
}
int prog_defines_only(const Compiler *c, int i) {
  return prog_defines_only_stmts(c, prog_root_stmts(c, i));
}

/* Does a node of file f's own tree (not the files it loads) define: a def,
   a class, module or singleton class body, an alias or undef, or a
   definition call on self (receiverless or `self.`: attr_*, define_method,
   alias_method, include, extend, prepend, visibility words, refine, using,
   const_set, ...), or a define_method, define_singleton_method or extend on
   another receiver (`Todo.define_singleton_method(:d) { }`)? Such
   definitions are placed at the file's literal load. Other calls on another
   receiver (`Todo.include(M)`, `Todo.attr_reader(:z)`), a call of stored code
   and an eval run where they stand. A load of an open set may name any
   file, so it defines. seen holds the last file each node was taken for: a
   lowering may share a node between two parents (a computed send's
   arguments, among its arms), and each is taken once. */
static int prog_file_defines_own(const NodeTable *nt, int f, int *stack, int *seen) {
  int top = 0;
  stack[top++] = nt_root(nt, f);
  while (top > 0) {
    int n = stack[--top];
    NodeKind k = nt_kind(nt, n);
    if (k == NK_DefNode || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode ||
        k == NK_AliasMethodNode || k == NK_UndefNode)
      return 1;
    if (k == NK_CallNode) {
      const char *nm = nt_str(nt, n, "name");
      int rv = nt_ref(nt, n, "receiver");
      int own = rv < 0 || nt_kind(nt, rv) == NK_SelfNode;
      if (nm && own &&
          (visibility_of_name(nm) || class_method_vis_of_name(nm) || is_method_naming_call(nm) || is_mixin_call(nm) ||
           is_refine_name(nm) || is_using_name(nm) || is_const_set_name(nm) || is_remove_const_name(nm) ||
           is_const_visibility_name(nm) || is_cvar_write_name(nm) || is_ivar_remove_name(nm)))
        return 1;
      if (nm && !own && ((is_method_naming_call(nm) && !is_attr_name(nm)) || sp_streq(nm, "extend")))
        return 1;
    }
    if (k == NK_LoadNode && prog_load_open(nt, n)) return 1;
    int ch;
    for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
      if (ch >= 0 && seen[ch] != f) seen[ch] = f, stack[top++] = ch;
  }
  return 0;
}
/* Which files define (prog_file_defines_own), in themselves or in a file
   they load, one byte per file (sp_require_search's `defines`: a require
   the load model does not place, sp_require_search's unplaced, cannot run
   such a file ahead of its literal load). The caller frees it. */
unsigned char *prog_files_defining(const Compiler *c) {
  const NodeTable *nt = c->nt;
  int n = nt_nroots(nt);
  unsigned char *d = sp_xcalloc((size_t)n + 1, 1);
  int *stack = sp_xmalloc(((size_t)nt->count + 1) * sizeof *stack);
  int *seen = sp_xcalloc((size_t)nt->count + 1, sizeof *seen);   /* (files are numbered from 1) */
  for (int f = 1; f < n; f++) d[f] = (unsigned char)prog_file_defines_own(nt, f, stack, seen);
  free(stack); free(seen);
  for (int changed = 1; changed; ) {
    changed = 0;
    NT_FOREACH_KIND(nt, NK_LoadNode, id) {
      int g = prog_file_of(nt, id);
      if (g <= 0 || g >= n || d[g]) continue;
      for (int j = -1, nc = prog_load_ncand(nt, id); j < nc && !d[g]; j++) {
        int t = j < 0 ? (int)nt_int(nt, id, "target_file", -1) : prog_load_cand(nt, id, j);
        if (t > 0 && t < n && d[t]) d[g] = 1, changed = 1;
      }
    }
  }
  return d;
}

/* The root whose tree holds node id (a file's ProgramNode), or -1. */
static int prog_root_of(const Compiler *c, const int *parent, int id) {
  while (id >= 0 && parent[id] >= 0) id = parent[id];
  return prog_is_root(c, id) ? id : -1;
}

/* Node ch, reached by prog_reach: in a rescue clause that never runs
   (dead) or not. One reached both ways is reached as running. */
static void prog_reach_push(const NodeTable *nt, unsigned char *seen, int *stack, int *top, int ch, int dead) {
  if (ch < 0 || ch >= nt->count || seen[ch] == 1 || (seen[ch] == 2 && dead)) return;
  seen[ch] = dead ? 2 : 1;
  stack[(*top)++] = ch;
}

/* The nodes the program runs: those under the entry's root, and under the
   root of each file a LoadNode among them loads, as the tree has them. A
   node a fold left in a dead branch, or a file only such nodes load, is
   under none. seen[] (one byte per node) is set for them: 1, or 2 in a
   rescue clause that never runs (prog_rescue_runs), where a load loads
   nothing, unless the program has an open require (prog_load_open), which
   may load that file all the same; live[] (one per file) for the files. A
   node's parent is not the way up: a statement a fold spliced out of a
   dead branch has that branch for its parent too. */
static void prog_reach(const Compiler *c, unsigned char *seen, unsigned char *live) {
  const NodeTable *nt = c->nt;
  int n = nt_nroots(nt), top = 0;
  int *stack = sp_xmalloc(sizeof(int) * (2 * (size_t)nt->count + 1));
  int open = 0;   /* an open require may load any file another require names */
  NT_FOREACH_KIND(nt, NK_LoadNode, id) open |= prog_load_open(nt, id);
  live[0] = 1;
  prog_reach_push(nt, seen, stack, &top, nt_root(nt, 0), 0);
  while (top > 0) {
    int id = stack[--top], dead = seen[id] == 2;
    if ((!dead || open) && nt_kind(nt, id) == NK_LoadNode) {
      int nc = prog_load_ncand(nt, id);
      for (int k = -1; k < nc; k++) {   /* its file, and a closed set's */
        int t = k < 0 ? (int)nt_int(nt, id, "target_file", -1) : prog_load_cand(nt, id, k);
        if (t > 0 && t < n && !live[t]) {
          live[t] = 1;
          prog_reach_push(nt, seen, stack, &top, nt_root(nt, t), 0);
        }
      }
    }
    int never = prog_rescue_runs(nt, id) == 0 ? nt_ref(nt, id, "statements") : -1;
    for (int j = 0; j < nt_num_refs(nt, id); j++) {
      int ch = nt_ref_at(nt, id, j);
      prog_reach_push(nt, seen, stack, &top, ch, dead || (ch >= 0 && ch == never));
    }
    for (int j = 0; j < nt_num_arrs(nt, id); j++) {
      int an = 0; const int *ids = nt_arr_at(nt, id, j, &an);
      for (int k = 0; k < an; k++) prog_reach_push(nt, seen, stack, &top, ids[k], dead);
    }
  }
  free(stack);
}

/* has[] (see prog_file_tops) over the nodes the program runs (seen, live:
   prog_reach). */
static void prog_tops_scan(Compiler *c, unsigned char *has, const unsigned char *seen, const unsigned char *live) {
  const NodeTable *nt = c->nt;
  int n = nt_nroots(nt);
  for (int i = 0; i < n; i++) has[i] = i > 0 && !prog_defines_only(c, i);
  const int *parent = comp_parent_map(c);
  NT_FOREACH_KIND(nt, NK_LoadNode, id) {
    int f = (int)nt_int(nt, id, "target_file", -1);
    /* a closed set's files run through the dispatch, each a function of its own */
    for (int k = 0; seen[id] && k < prog_load_ncand(nt, id); k++) {
      int t = prog_load_cand(nt, id, k);
      if (t > 0 && t < n) has[t] = 1;
    }
    if (seen[id] && prog_load_open(nt, id))   /* an open one: every file the program runs */
      for (int t = 1; t < n; t++) has[t] |= live[t];
    if (!seen[id] || f <= 0 || f >= n || has[f]) continue;
    int stmt = parent[id] >= 0 && nt_kind(nt, parent[id]) == NK_StatementsNode;
    if (stmt && an_node_dropped(c, id)) continue;
    has[f] = 1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id)
    if (seen[id] && require_is_computed(nt, id))
      for (int t = 1; t < n; t++) has[t] |= live[t];
}

/* Do features a and b name one library (an `.rb` either may carry aside)? */
static int prog_same_feature(const char *a, const char *b) {
  size_t al = a ? strlen(a) : 0, bl = b ? strlen(b) : 0;
  if (al > 3 && !strcmp(a + al - 3, ".rb")) al -= 3;
  if (bl > 3 && !strcmp(b + bl - 3, ".rb")) bl -= 3;
  return a && b && al == bl && !memcmp(a, b, al);
}

/* Compute and memoize both c->file_tops_has[] (which required files need a
   top-level function / loaded flag) and c->load_sets_flag[] (which LoadNodes
   must set their loaded flag even in statement position) in a single
   prog_reach + prog_tops_scan pass, settled once at codegen time. */
static void prog_ensure_file_tops(Compiler *c) {
  if (c->load_sets_flag) return;
  const NodeTable *nt = c->nt;
  int n = nt_nroots(nt), open = 0, nfeat = 0, capfeat = 0;
  unsigned char *flags = sp_xcalloc((size_t)nt->count + 1, 1), *has = sp_xcalloc((size_t)n + 1, 1),
                *seen = sp_xcalloc((size_t)nt->count + 1, 1), *live = sp_xcalloc((size_t)n + 1, 1);
  prog_reach(c, seen, live);
  prog_tops_scan(c, has, seen, live);
  /* the native features a load that is a value reads the flag of, each
     once (there are as many as the native libraries at most) */
  const char **feat = NULL;
  const int *parent = comp_parent_map(c);
  NT_FOREACH_KIND(nt, NK_LoadNode, v) {
    if (!seen[v]) continue;
    open |= prog_load_open(nt, v);
    int st = parent[v] >= 0 && nt_kind(nt, parent[v]) == NK_StatementsNode;
    const char *path = nt_str(nt, v, "path");
    if (!is_load_how_native(nt_str(nt, v, "how")) || (st && an_node_dropped(c, v))) continue;
    int k = 0;
    while (k < nfeat && !prog_same_feature(feat[k], path)) k++;
    if (k < nfeat) continue;
    SP_VEC_ENSURE(feat, capfeat, nfeat + 1, 8);
    feat[nfeat++] = path;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, v)
    if (seen[v] && require_is_computed(nt, v)) open = 1;
  NT_FOREACH_KIND(nt, NK_LoadNode, v) {
    int f = (int)nt_int(nt, v, "target_file", -1);
    const char *path = nt_str(nt, v, "path");
    if (!seen[v]) continue;
    if (f > 0 && f < n) flags[v] = has[f];
    else if (is_load_how_native(nt_str(nt, v, "how")) && !is_native_lib_at_boot(path)) {
      int read = open;
      for (int k = 0; k < nfeat && !read; k++) read = prog_same_feature(feat[k], path);
      flags[v] = (unsigned char)read;
    }
  }
  free(feat); free(seen); free(live);
  c->file_tops_has = has;
  c->load_sets_flag = flags;
  c->load_sets_flag_n = nt->count;
}

/* Which required files run a function of their own when loaded
   (sp_file_N_top, emit_file_tops): has[i] for each file i below nt_nroots.
   A file that does more than define things has one. One that only defines
   things has nothing to run, and a load whose value nothing reads is
   nothing; but a load that is emitted as an expression (anywhere but as a
   statement whose value nothing reads) answers whether it ran the file, once,
   so the file has its loaded flag and an empty function for that load to
   call. A load of a native library that stands that way as well (or sets its
   flag for another load) has no file: native(ud, load) for each. */
void prog_file_tops(Compiler *c, unsigned char *has, void (*native)(void *ud, int load), void *ud) {
  const NodeTable *nt = c->nt;
  int n = nt_nroots(nt);
  prog_ensure_file_tops(c);
  if (n > 0) memcpy(has, c->file_tops_has, (size_t)n);
  if (native)
    NT_FOREACH_KIND(nt, NK_LoadNode, id)
      if (nt_int(nt, id, "target_file", -1) <= 0 && is_load_how_native(nt_str(nt, id, "how")) &&
          id < c->load_sets_flag_n && c->load_sets_flag[id])
        native(ud, id);
}

/* Does load `id` set the loaded flag of what it loads where its value is
   read by nothing, since another load reads that flag? */
int prog_load_sets_flag(Compiler *c, int id) {
  prog_ensure_file_tops(c);
  return id >= 0 && id < c->load_sets_flag_n && c->load_sets_flag[id];
}

/* Does def `def`'s body call the eval family (class_eval, module_eval,
   instance_eval) on a String rather than a block? */
static int prog_evals_text_in(const NodeTable *nt, int id, int depth) {
  if (id < 0 || depth > 64) return 0;
  NodeKind k = nt_kind(nt, id);
  if (nt_is_class_mod_def_kind(k)) return 0;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && (sp_streq(nm, "class_eval") || sp_streq(nm, "module_eval") || sp_streq(nm, "instance_eval")) &&
        nt_ref(nt, id, "block") < 0 && nt_ref(nt, id, "arguments") >= 0) return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, id); nt_child_next(nt, &ci, &ch); )
    if (prog_evals_text_in(nt, ch, depth + 1)) return 1;
  return 0;
}
static int prog_body_evals_text(const NodeTable *nt, int def) {
  return def >= 0 && nt_kind(nt, def) == NK_DefNode && prog_evals_text_in(nt, nt_ref(nt, def, "body"), 0);
}
/* Does def `def` hold a define_method whose name it cannot read, which the
   scope walk made the documented refusal (it keeps what the call was in
   dm_name, analyze_scope.c)? The macro form expands such a call for no
   name, so a body's call of the def is no declaration it stands for: it
   runs, and the refusal is raised where CRuby would define the method. */
static int prog_unread_definer_in(const NodeTable *nt, int n, int depth) {
  if (n < 0 || depth > 64) return 0;
  if (nt_kind(nt, n) == NK_DefNode || nt_kind(nt, n) == NK_ClassNode || nt_kind(nt, n) == NK_ModuleNode) return 0;
  if (nt_kind(nt, n) == NK_CallNode && nt_str(nt, n, "dm_name")) return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (prog_unread_definer_in(nt, ch, depth + 1)) return 1;
  return 0;
}
static int prog_body_unread_definer(const NodeTable *nt, int def) {
  return def >= 0 && nt_kind(nt, def) == NK_DefNode && prog_unread_definer_in(nt, nt_ref(nt, def, "body"), 0);
}

/* Does the program define a method `name` that class or module ci itself answers, at call id? */
int prog_class_answers(Compiler *c, int id, int ci, const char *name) {
  return call_target(c, id, ci, name, CT_CMETHOD, NULL) >= 0;
}
/* Does the program define the method that a bare declaration (`private :x`) of class ci's body reaches: the class's
   own, a top-level def, or one of a reopened Class or Module? */
int prog_declaration_overridden(Compiler *c, int id, int ci) {
  const char *n = nt_str(c->nt, id, "name");
  if (nt_int(c->nt, id, "attr_module_own", 0)) return 0;
  if (call_target(c, id, -1, n, CT_TOP, NULL) >= 0 || prog_class_answers(c, id, ci, n)) return 1;
  for (int u = comp_class_is_module(c, &c->classes[ci]); u < 2; u++) {
    int k = comp_builtin_class_named(c, u ? "Module" : "Class");
    if (k >= 0 && call_target(c, id, k, n, 0, NULL) >= 0) return 1;
  }
  return 0;
}
/* Does a bare call that is a statement of class ci's body run where it
   stands, not as a declaration? */
int prog_stmt_call_executable(Compiler *c, int id, int ci) {
  /* (a word a super of the class's own method of its name reached, which the macro left: Module's, a declaration) */
  if (nt_int(c->nt, id, "attr_module_own", 0) && !is_define_method_name(nt_str(c->nt, id, "name"))) return 0;
  /* Calls pinned to a builtin by lowering are executable even when no
     Ruby method by that name exists in the program. */
  if (cplan_builtin_call(c, id)) return 1;
  const NodeTable *nt = c->nt;
  const char *cn = nt_str(nt, id, "name");
  /* A class or module can freeze itself while its body runs. */
  if (cn && sp_streq(cn, "freeze")) return 1;
  int is_user = cn && call_target(c, id, -1, cn, CT_TOP, NULL) >= 0;
  /* a class_eval family call given a `&blk` runs it: not the reopen a
     literal block of defs is */
  int blk_arg = cn && is_eval_exec_family(cn) &&
                nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockArgumentNode;
  /* self in a class body is the class, so a receiver-less call naming one
     of its class methods (its own or an ancestor's) is a real call, not a
     declaration macro -- the shape every declarative DSL uses (`key :a`,
     `validates :name`). Skipping it left the state it establishes unset
     and nothing said so (#4051). */
  if (!is_user && cn && ci >= 0)
    is_user = call_target(c, id, ci, cn, CT_CMETHOD, NULL) >= 0;
  /* ...or, past the class's own chain, an instance method a `class Class`
     (for a class's body) or `class Module` reopening gives, as CRuby's
     lookup on self goes on through the class of a class, whose body
     evaluates a String (`module_eval("def #{name} = ...")`): skipped, the
     methods it writes were missing where nothing expanded it (a module's
     body, ct_macro_form), and the call now runs
     there, refused as its eval is */
  for (int u = 0; !is_user && cn && ci >= 0 && u < 2; u++) {
    if (u == 0 && comp_class_is_module(c, &c->classes[ci])) continue;
    int k = comp_builtin_class_named(c, u == 0 ? "Class" : "Module");
    int mi = k >= 0 && k != ci ? call_target(c, id, k, cn, 0, NULL) : -1;
    is_user = mi >= 0 && (prog_body_evals_text(nt, c->scopes[mi].def_node) ||
                          prog_body_unread_definer(nt, c->scopes[mi].def_node));
  }
  /* ...and so is one that finds none of the program's methods of its name
     where it runs (`zz` before `def self.zz`): CRuby's NameError there
     (cplan_missing) */
  /* (a visibility word is Module's where none of the program's is in force yet, `private_class_method :m` ahead of
     an `extend` of a module that defines one: the word the record reads, a declaration) */
  int builtin_word = cn && (visibility_of_name(cn) || class_method_vis_of_name(cn)) &&
                     core_method_vis(ci >= 0 && comp_class_is_module(c, &c->classes[ci]) ? "Module" : "Class", cn, 1, NULL) > 0;
  if (!is_user && cn && ci >= 0 && !is_class_body_acting_name(cn) && !blk_arg && !builtin_word) {
    char st[160];
    int an = -1;
    is_user = cplan_missing(c, id, st, sizeof st, &an) != CM_NONE;
  }
  return is_class_body_acting_name(cn) || is_user || blk_arg;
}

/* A singleton-class body runs its output calls and the compiler's
   raise for a failed declaration. */
int prog_sclass_call_executable(Compiler *c, int id) {
  return nt_name_has(c->nt, id, BN_P_IS_STMT_OUTPUT_NAME) || cplan_builtin_call(c, id);
}

/* Is the load of an autoload in a singleton class body that no emitter
   runs: one with an implicit rescue/ensure, or of a value that is neither
   self nor a class of the program? */
static int prog_autoload_load_dropped(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int n; const int *up = elab_node_parents(c, &n);
  for (int ch = id, p = id >= 0 && id < n ? up[id] : -1; p >= 0; ch = p, p = up[p]) {
    if (nt_kind(nt, p) != NK_SingletonClassNode) continue;
    if (ch == nt_ref(nt, p, "body") && nt_kind(nt, ch) != NK_StatementsNode) return 1;
    int x = nt_ref(nt, p, "expression"); NodeKind xk = nt_kind(nt, x);
    if (xk != NK_SelfNode && !(nt_is_const_ref_kind(xk) && const_node_class_index(c, x) >= 0)) return 1;
  }
  return 0;
}


/* A literal block of the zero-argument builtin lambda constructor. */
static int prog_lambda_block(Compiler *c, const int *parent, int b) {
  const NodeTable *nt = c->nt;
  int call = parent[b];
  return nt_kind(nt, b) == NK_BlockNode && call >= 0 && nt_kind(nt, call) == NK_CallNode &&
         nt_ref(nt, call, "block") == b && nt_ref(nt, call, "arguments") < 0 &&
         nt_name_is(nt, call, SYM_LAMBDA) && elab_builtin_lambda(c, call, parent);
}

/* The literal block of a define_method or define_singleton_method call: the
   method's body, which a `return` in it leaves, as a def's. */
static int prog_define_method_block(Compiler *c, const int *parent, int b) {
  const NodeTable *nt = c->nt;
  int call = nt_kind(nt, b) == NK_BlockNode ? parent[b] : -1;
  const char *name = call >= 0 && nt_kind(nt, call) == NK_CallNode && nt_ref(nt, call, "block") == b
                     ? nt_str(nt, call, "name") : NULL;
  return name && (is_define_method_name(name) || is_define_singleton_method_name(name));
}

static void prog_refuse_block_return(Compiler *c, int id) {
  unsupported_feature(c, id, "load model: a `return` in a block at a required file's top level, for now");
}
/* What the load model does not load yet, refused by name (#9898), asked
   once the load sites are known, ahead of the desugaring:
     - a require of the program's own entry file, which CRuby runs again as
       a new file since `$0` is not a loaded feature;
     - an autoload call the parse did not make a load;
     - in a required file, an END block, registered when its statement
       runs; and a non-lambda `return` in a block at its top level, which
       ends the file's load from wherever the block runs. */
void prog_refuse_loads(Compiler *c) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *name = nt_str(nt, id, "name");
    /* an autoload call the parse could not tell from a method of the program's (sp_autoload_settle) */
    int au_refuse = (int)nt_int(nt, id, "autoload_refuse", 0);
    if (au_refuse == 1)
      unsupported_feature(c, id, "load model: an autoload call that may run a method of the program named autoload or the builtin one");
    if (au_refuse == 2)
      unsupported_feature(c, id, "load model: an autoload call through the program's own autoload, which calls super, names no path the compiler reads");
    if (!is_autoload_name(name)) continue;
    if (nt_int(nt, id, "autoload_own", 0)) continue;   /* (the parse found the program's own method, which runs as any call) */
    int rv = nt_ref(nt, id, "receiver");
    int shadow = elab_autoload_shadow(c, id);
    if (shadow == ELAB_YES || (shadow == ELAB_UNKNOWN && rv < 0)) {
      if (rv < 0)
        unsupported_feature(c, id, "the load model loads an autoload's file at its constant's first reference only later, for now");
      continue;
    }
    /* on a value no module can be (`Object.new.autoload`, a constant
       holding one), there is no registration (lr_autoload_filter): the call
       stays the run-time call, which raises. Any other value may be a
       module, whose registration the parse did not take. */
    NodeKind rk = rv >= 0 ? nt_kind(nt, rv) : NK_SelfNode;
    if (rk != NK_SelfNode && elab_value_not_module(c, rv)) continue;
    if (shadow == ELAB_UNKNOWN || (rk != NK_SelfNode && rk != NK_ConstantReadNode && rk != NK_ConstantPathNode))
      unsupported_feature(c, id, "load model: unresolved autoload owner");
    /* (no registration is left to take: the parse made each one it could read a load) */
    unsupported_feature(c, id, "load model: unresolved autoload registration");
  }
  /* An autoload's load stands where the call stood: in a singleton class
     body whose emitter runs no statement of its own, it would not run. */
  /* (the load, or where its file loads later the note that the call ran) */
  NodeKind auk[] = { NK_LoadNode, NK_GlobalVariableWriteNode };
  for (int ki = 0; ki < 2; ki++) NT_FOREACH_KIND(nt, auk[ki], id)
    if (nt_int(nt, id, "autoload", 0) && prog_autoload_load_dropped(c, id))
      unsupported_feature(c, id, "load model: an autoload in a singleton class body the compiler does not run (one with a rescue or ensure clause, or of a value that is no class of the program)");
  const int *parent = comp_parent_map(c);
  NodeKind kinds[] = { NK_LoadNode, NK_ReturnNode };
  for (int ki = 0; ki < 2; ki++) NT_FOREACH_KIND(nt, kinds[ki], id) {
    NodeKind k = kinds[ki];
    if (k == NK_LoadNode) {
      if (nt_int(nt, id, "target_file", -1) == 0)
        unsupported_feature(c, id, "the load model does not load the program's own entry file again, for now");
      for (int j = 0; j < prog_load_ncand(nt, id); j++)
        if (prog_load_cand(nt, id, j) == 0)
          unsupported_feature(c, id, "load model: a computed require may load the program's own entry file again, for now");
    }
    else if (k == NK_ReturnNode) {
      /* A block return at the file's top level needs a lambda boundary. */
      int a = parent[id];
      while (a >= 0 && nt_kind(nt, a) != NK_DefNode && nt_kind(nt, a) != NK_LambdaNode && nt_kind(nt, a) != NK_BlockNode)
        a = parent[a];
      int r = a >= 0 && nt_kind(nt, a) == NK_BlockNode ? prog_root_of(c, parent, id) : -1;
      int lambda = -1;
      for (int b = a; r >= 0 && r != nt->root_id && b >= 0; b = parent[b]) {
        NodeKind k = nt_kind(nt, b);
        if (k == NK_DefNode || k == NK_LambdaNode || prog_define_method_block(c, parent, b)) r = -1;
        else if (lambda < 0 && prog_lambda_block(c, parent, b)) lambda = b;
      }
      if (r < 0 || r == nt->root_id) continue;
      if (lambda < 0) prog_refuse_block_return(c, id);
      for (int b = a; b != lambda; b = parent[b])
        if (nt_kind(nt, b) == NK_BlockNode) {
          nt_node_set_int((NodeTable *)nt, b, "graph_lambda_return", id + 1);
          c->graph_lambda_nested_returns = 1;
        }
    }
  }
}

/* A nested block may be emitted as its own callable, with no return path
   to the lambda's activation. The inline iterator arms below keep the
   return in the lambda when the settled call target does not lift it. */
static int prog_lambda_block_inline(Compiler *c, int call, int block) {
  const NodeTable *nt = c->nt;
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") != block ||
      nt_ref(nt, call, "arguments") >= 0 || nt_int(nt, call, "blk_kept", 0)) return 0;
  int recv = nt_ref(nt, call, "receiver");
  if (recv < 0) return 0;
  const char *name = nt_str(nt, call, "name");
  TyKind rt = infer_type(c, recv);
  int array = ty_is_array(rt) || ty_is_obj_array(rt);
  int inlined = is_each_name(name) ? array || ty_is_hash(rt) || rt == TY_RANGE
                                  : array && (is_map_alias(name) || is_tap_name(name));
  return inlined && !a_block_is_lifted(c, call);
}

void prog_refuse_nested_lambda_returns(Compiler *c) {
  if (!c->graph_lambda_nested_returns) return;
  const NodeTable *nt = c->nt;
  const int *parent = comp_parent_map(c);
  NT_FOREACH_KIND(nt, NK_BlockNode, b) {
    int ret = nt_int(nt, b, "graph_lambda_return", 0) - 1;
    if (ret >= 0 && prog_root_of(c, parent, b) >= 0 && !prog_lambda_block_inline(c, parent[b], b))
      prog_refuse_block_return(c, ret);
  }
}

/* What each file the entry reaches is loaded by, once the folds have run
   (#9898).
   - A file that no load able to run reaches is not part of the program. A
     fold of a constant condition (RUBY_VERSION, the engine checks) leaves a
     `require` in the branch it decided dead under no root's tree, and a file
     only such requires name, or only the requires of a file so dropped, is
     never loaded: the file's statements are taken out of the tree, and
     nothing registers its classes, methods and constants
     (ruby_version_fold's `const_defined?`). A file named by an autoload has
     no LoadNode: it is refused (prog_refuse_loads) until its own step. One a
     computed require's closed set names is reached by that LoadNode
     (prog_load_cand), and is placed at a site only where that require runs
     after it (prog_cands_run_after): it may run the file first otherwise. A require in a rescue clause that never runs (its begin's
     body raises no LoadError: prog_note_rescues) loads nothing, as one in
     a dead branch, unless an open require may load its file; one that
     names no file warns, unless the clause its begin runs for it catches
     the LoadError (prog_warn_missing).
   - A file the parse does not place (it has no require that is a statement
     of a top level) and that has one require in all, where the load phase's
     walk reaches it (elab_load_sites: under a condition, a loop, a rescue,
     a class body, an iterator's block, an assignment's value), is placed at
     that require: `load_by` the LoadNode, `load_stmt` the top-level
     statement holding it. The record enters it there, with the require's
     may. So is one whose other requires
     are each a top-level `require` statement of the order that runs after
     the statement holding that one, which surely runs (ELAB_SITE_SURE):
     the file is loaded by then, and those requires load nothing (a file
     a class body requires that a later top-level statement requires
     again). Any other file keeps a region of its own.
   Asked after the folds, ahead of the readers of the program's order. */
typedef struct {
  Compiler *c; int stmt, n, open; int *nsite, *site, *at; unsigned char *ok;
  /* the requires that are no top-level `require` statement (nest), and the ones that are (top: file, LoadNode) */
  int *nnest, *nest_site, *nest_at; unsigned char *nest_sure, *spoil;
  int *top_file, *top_load, ntop, captop;
  /* every nested require, with the top-level statement holding it (file, statement) and whether the walk reaches
     it where it stands (ok: in_place) */
  int *nf_file, *nf_at, nnf, capnf; unsigned char *nf_ok;
  /* per file: the first require of it in the tree (its node, and the top-level statement holding it) */
  int *first_site, *first_at;
} ProgSites;
static void prog_site_note(void *ud, int load, int in_place) {
  ProgSites *q = ud;
  const NodeTable *nt = q->c->nt;
  for (int k = 0; k < prog_load_ncand(nt, load); k++) {   /* a set's files: no one site places them */
    int t = prog_load_cand(nt, load, k);
    if (t > 0 && t < q->n) q->spoil[t] = 1;
  }
  q->open |= prog_load_open(nt, load);
  int t = (int)nt_int(nt, load, "target_file", -1);
  if (t <= 0 || t >= q->n) return;
  q->nsite[t]++; q->site[t] = load; q->at[t] = q->stmt; q->ok[t] = (unsigned char)(in_place & 1);
  if (q->first_site && (q->first_site[t] < 0 || load < q->first_site[t])) { q->first_site[t] = load; q->first_at[t] = q->stmt; }
  /* (not a `load`, which runs its file again) */
  const char *m = nt_str(nt, load, "method");
  if (load == q->stmt && m && (sp_streq(m, "require") || sp_streq(m, "require_relative"))) {
    if (q->ntop == q->captop) {
      q->captop = q->captop ? q->captop * 2 : 8;
      q->top_file = sp_xrealloc(q->top_file, sizeof(int) * (size_t)q->captop);
      q->top_load = sp_xrealloc(q->top_load, sizeof(int) * (size_t)q->captop);
    }
    q->top_file[q->ntop] = t; q->top_load[q->ntop++] = load;
    return;
  }
  q->nnest[t]++; q->nest_site[t] = load; q->nest_at[t] = q->stmt;
  q->nest_sure[t] = (unsigned char)((in_place & 1) && (in_place & ELAB_SITE_SURE));
  if (q->nnf == q->capnf) {
    q->capnf = q->capnf ? q->capnf * 2 : 8;
    q->nf_file = sp_xrealloc(q->nf_file, sizeof(int) * (size_t)q->capnf);
    q->nf_at = sp_xrealloc(q->nf_at, sizeof(int) * (size_t)q->capnf);
    q->nf_ok = sp_xrealloc(q->nf_ok, (size_t)q->capnf);
  }
  q->nf_file[q->nnf] = t; q->nf_at[q->nnf] = q->stmt; q->nf_ok[q->nnf++] = (unsigned char)(in_place & 1);
}
/* The top-level statement of a file that holds node id, or -1. */
static int prog_top_stmt_of(const Compiler *c, const int *parent, int id) {
  while (id >= 0 && parent[id] >= 0 && !prog_is_root_stmts(c, parent[id])) id = parent[id];
  return id >= 0 && parent[id] >= 0 ? id : -1;
}

/* May a constant write of the program give name nm another class where
   rescue clause rc looks it up? From the top level (a file's, or a method's
   or a block's there), one in Object (elab_source_writes_const); from a
   class or module body, which also looks in its own ancestors, any. */
static int prog_rescue_name_written(Compiler *c, const int *parent, int rc, const char *nm) {
  return elab_source_writes_const(c, nm, elab_lexical_header(c->nt, parent, rc) < 0);
}

/* What rescue clause rc names (prog_note_rescues): PROG_RC_LOAD when one
   of its classes catches a LoadError, PROG_RC_SCRIPT when all of them are
   of the ScriptError family; 0 when it names another class, or one by an
   expression or a splat (`rescue => e` names StandardError), or one the
   program may give another class where the clause looks it up
   (prog_rescue_name_written). */
enum { PROG_RC_LOAD = 1, PROG_RC_SCRIPT = 2 };
static int prog_rescue_names(Compiler *c, const int *parent, int rc) {
  const NodeTable *nt = c->nt;
  int n = 0, load = 0, script = 1;
  const int *v = nt_arr(nt, rc, "exceptions", &n);
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, v[i]);
    const char *nm = k == NK_ConstantReadNode || (k == NK_ConstantPathNode && nt_ref(nt, v[i], "parent") < 0)
                     ? nt_str(nt, v[i], "name") : NULL;
    if ((!is_load_error_catch_name(nm) && !is_script_error_name(nm)) || prog_rescue_name_written(c, parent, rc, nm)) return 0;
    load |= is_load_error_catch_name(nm);
    script &= is_script_error_name(nm);
  }
  return (load ? PROG_RC_LOAD : 0) | (n && script ? PROG_RC_SCRIPT : 0);
}

/* May the program give a class a definition hook (is_definition_hook_name)?
   One exists only by being defined: under a name the program writes as a
   def's, a Symbol's or a String's (writes_hook_name), under one it computes
   (names_by_value: a define_method, an alias, a send or text evaluated, of
   a name its text does not spell), or in a file an open require may load
   (prog_load_open). A module mixed in by its constant defines what its
   text does, and a require of no file loads nothing. */
static int prog_may_give_hook(const Compiler *c) {
  if (c->writes_hook_name || c->names_by_value) return 1;
  NT_FOREACH_KIND(c->nt, NK_LoadNode, id)
    if (prog_load_open(c->nt, id)) return 1;
  return 0;
}

/* Is statement st taken to raise nothing (prog_note_rescues): a def, a
   literal, or a variable's or a constant's write of one? Not quite
   CRuby's: a def on a receiver that takes no singleton method (`def
   x.foo` with x an Integer) raises a TypeError, which is not told apart.
   A write of a global CRuby checks or refuses (is_checked_gvar_name) may
   raise, so it is not quiet. */
int prog_stmt_quiet(const NodeTable *nt, int st) {
  switch (nt_kind(nt, st)) {
    case NK_DefNode: case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_SelfNode: return 1;
    case NK_GlobalVariableWriteNode:
      if (is_checked_gvar_name(nt_str(nt, st, "name"))) return 0;
      return prog_stmt_quiet(nt, nt_ref(nt, st, "value"));
    case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode:
    case NK_ConstantWriteNode: return prog_stmt_quiet(nt, nt_ref(nt, st, "value"));
    default: return 0;
  }
}

/* May node n, where it runs, raise a LoadError (prog_note_rescues)? A
   require of no file or of a path computed when it runs
   (is_load_how_missing, is_load_how_set), or a require by a call (a send
   of one, or of a name it computes); a require of a file whose own
   statements may; a raise whose class is not named by a constant (a bare
   `raise`, `raise e`, `raise if c`: it may re-raise a LoadError the
   program rescued, whether or not it names LoadError elsewhere; a
   String's raises RuntimeError); where the program names LoadError other
   than in a rescue clause's list (le: it may make one, or a class below
   it), a raise of anything but a builtin exception class other than
   LoadError, named by a constant the program does not write; and a jump that leaves the body otherwise: a throw, and
   with jumps a break, next, redo or return outside a block or a loop of
   its own, which a block or a loop around the begin may take, past the
   rest of the body, to a later point. A def's body does not run where the
   def stands. file: per root, 0 not asked, 1 being asked (or finished,
   its cycle of requires not), 2 no, 3 yes; seen: the nodes already asked,
   which hold none (prog_bodies_load_src). scc: the walk's state per root
   (prog_file_load_src): its number, the lowest number it reaches, and a
   stack of the roots whose cycle is open, nstk deep; cur, the root being
   walked, 0 for none. bodies: the walk is of a body a call may run.
   marked: per root, 1 << load once its list is marked (prog_rescue_mark_in).
   edits: the program may take a method away or run a definition hook (prog_alias_quiet); may: the walk is inside a
   statement that does not run for sure, where no declaration counts as quiet; definer: the program may give a
   define_method of its own, whose call may raise; mixer: ...or an include, or a hook of one; safe: the classes a raise names that are no LoadError
   (prog_raise_ref_safe). */
typedef struct { Compiler *c; unsigned char *file, *marked; int jumps, le; unsigned char *seen; int *idx, *low, *stk, nstk, next, cur, bodies, edits, may, unsure, definer, mixer; ANameHash safe; } LoadSrc;
static int prog_load_src(LoadSrc *s, int n);
static int prog_load_src_kids(LoadSrc *s, int n) {
  const NodeTable *nt = s->c->nt;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (prog_load_src(s, ch)) return 1;
  return 0;
}
/* ...the statements of root r, the file a require loads (its own jumps
   end the file). Files that require each other answer as one: the walk
   numbers the roots as it enters them, and a require of a root still being
   asked reaches its number (low). A root that reaches no lower one than
   its own ends its cycle (a strongly connected component, as Tarjan's
   walk finds it): every root pushed since is in it, and the cycle's
   answer is the root's, which has read every statement of every file in
   it. A file with a cycle still open caches nothing, so no answer is
   taken from a file whose own requires have not all been asked. A yes
   settles the files pushed since it too: each requires the one that
   raises. Linear in the files and their requires. */
static int prog_file_scc_pop(LoadSrc *s, int r, int ans) {
  int m;
  do { m = s->stk[--s->nstk]; s->file[m] = ans; } while (m != r);
  return ans == 3;
}
static int prog_file_load_src(LoadSrc *s, int r) {
  if (r <= 0 || r >= nt_nroots(s->c->nt)) return 0;
  if (s->file[r] >= 2) return s->file[r] == 3;
  if (s->file[r] == 1) {
    if (s->idx[r] < s->low[s->cur]) s->low[s->cur] = s->idx[r];
    return 0;
  }
  int j = s->jumps, prev = s->cur, hit;
  s->file[r] = 1;
  s->idx[r] = s->low[r] = ++s->next;
  s->stk[s->nstk++] = r;
  s->cur = r;
  s->jumps = 0;
  hit = prog_load_src(s, prog_root_stmts(s->c, r));
  s->jumps = j;
  s->cur = prev;
  if (prev && s->low[r] < s->low[prev]) s->low[prev] = s->low[r];
  if (hit) return prog_file_scc_pop(s, r, 3);
  return s->low[r] == s->idx[r] ? prog_file_scc_pop(s, r, 2) : 0;
}
/* ...the constant reference a raise's first argument names (`raise K`, `raise K, msg`, `raise K.new(msg)`, `raise
   M::K`), -1 for any other */
static int prog_raise_ref(const NodeTable *nt, int a) {
  if (nt_kind(nt, a) == NK_CallNode && nt_name_is(nt, a, SYM_NEW)) a = nt_ref(nt, a, "receiver");
  NodeKind k = a >= 0 ? nt_kind(nt, a) : NK_NilNode;
  return nt_is_const_ref_kind(k) ? a : -1;
}
/* ...the class a raise's first argument names by a bare constant, NULL for any other (a constant path with a
   parent included). A constant the source gives a value (`ERR = e`, `K = e.class`) that no
   constant spells may hold a LoadError whether or not the program names it elsewhere
   (elab_source_const_opaque). */
static const char *prog_raise_class(const NodeTable *nt, int a) {
  int r = prog_raise_ref(nt, a);
  return r >= 0 && (nt_kind(nt, r) == NK_ConstantReadNode || nt_ref(nt, r, "parent") < 0) ? nt_str(nt, r, "name") : NULL;
}
/* May rescue clause rc catch a LoadError: it lists a class by an expression or a splat, or by a name that is
   LoadError or a class above it (is_load_error_catch_name; a path's leaf too), or that the source gives a value
   (`E = Exception`, elab_source_values_const)? `rescue => e` names StandardError, and a class the source defines
   by a header, as `class Interrupted < Exception`, is below Exception. */
static int prog_rescue_may_catch_load(Compiler *c, int rc) {
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *v = nt_arr(nt, rc, "exceptions", &n);
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, v[i]);
    const char *nm = nt_is_const_ref_kind(k) ? nt_str(nt, v[i], "name") : NULL;
    if (!nm || is_load_error_catch_name(nm) || elab_source_values_const(c, nm)) return 1;
  }
  return 0;
}
/* The scope the local variables of node n live in: the def, class, module or singleton class body around it (a
   block shares the locals of the scope around it), else the node that tops its tree (a file's statements). */
static int prog_def_scope(const NodeTable *nt, const int *par, int n) {
  int q = n;
  for (;; q = par[q]) {
    NodeKind k = nt_kind(nt, q);
    if (nt_is_scope_owner_kind(k) || par[q] < 0) return q;
  }
}
/* Is `name`, read at node n, a parameter of a block or lambda around it, or of its def (blkp_binds_param)? */
static int prog_param_in_scope(Compiler *c, const int *par, int n, const char *name) {
  const NodeTable *nt = c->nt;
  for (int q = n; q >= 0; q = par[q]) {
    NodeKind k = nt_kind(nt, q);
    if ((nt_is_callable_kind(k)) && blkp_binds_param(c, q, name)) return 1;
    if (nt_is_scope_owner_kind(k)) break;
  }
  return 0;
}
/* The next write of local `name` after node w (-1: the first) whose scope is def scope `scope` (prog_def_scope),
   or -1 for none */
static int prog_scope_write_next(LoadSrc *s, int scope, const char *name, int w) {
  const NodeTable *nt = s->c->nt;
  const int *par = comp_parent_map(s->c);
  for (w = w < 0 ? comp_lvw_first(s->c, name) : comp_lvw_next(s->c, w); w >= 0; w = comp_lvw_next(s->c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (wn && sp_streq(wn, name) && prog_def_scope(nt, par, w) == scope) return w;
  }
  return -1;
}
static int prog_local_may_hold(LoadSrc *s, int site, const char *name, int depth);
/* May the value of expression v hold a LoadError (an instance, or its class): one of its value positions
   (for_each_value_position) does. A position is no for nil and a literal; for a clause's variable that may catch
   one and for another local, what prog_local_may_hold says (the chain of locals bounded by depth); for a
   constant, or `K.new` of one, where it names LoadError or ScriptError, is given a value no constant spells, or
   stands where the program names LoadError (a class below it, `MyErr.new`); and yes for the rest: an expression
   whose class the source does not give, a jump, and a walk that gave up. */
typedef struct { LoadSrc *s; int depth; } ProgHold;
static int prog_hold_leaf(const VpLeaf *l, void *ud) {
  ProgHold *h = ud;
  const NodeTable *nt = h->s->c->nt;
  if (l->kind == VPK_NIL) return 0;
  if (l->kind != VPK_EXPR) return 1;
  int v = l->node;
  NodeKind k = nt_kind(nt, v);
  switch (k) {
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_IntegerNode: case NK_FloatNode: case NK_StringNode:
    case NK_InterpolatedStringNode: case NK_SymbolNode: return 0;
    case NK_LocalVariableReadNode: return prog_local_may_hold(h->s, v, nt_str(nt, v, "name"), h->depth - 1);
    case NK_CallNode:
      v = nt_ref(nt, v, "receiver");
      if (v < 0 || !nt_name_is(nt, l->node, SYM_NEW)) return 1;
      k = nt_kind(nt, v);
      if (!nt_is_const_ref_kind(k)) return 1;
      /* fall through: the class a `K.new` makes is K's */
    case NK_ConstantReadNode: case NK_ConstantPathNode: {
      const char *nm = nt_str(nt, v, "name");
      return !nm || h->s->le || is_script_error_name(nm) || elab_source_const_opaque(h->s->c, nm);
    }
    default: return 1;
  }
}
static int prog_value_may_hold(LoadSrc *s, int v, int depth) {
  ProgHold h = { s, depth };
  return v >= 0 && (depth <= 0 || for_each_value_position(s->c->nt, v, VP_AND_LEFT | VP_WRITES | VPS_ALL, prog_hold_leaf, &h));
}
/* May local `name`, read at node site, hold a LoadError: some write to it in its scope may (prog_value_may_hold; a
   clause's variable counts where the clause may catch one, prog_rescue_may_catch_load; any other target, a multiple
   assignment's or a loop's, counts). With no write in the scope, or none that may and the name a parameter there,
   it is read as any operand the analysis cannot read is (le). */
static int prog_local_may_hold(LoadSrc *s, int site, const char *name, int depth) {
  const NodeTable *nt = s->c->nt;
  const int *par = comp_parent_map(s->c);
  int scope = prog_def_scope(nt, par, site), written = 0;
  if (!name) return s->le;
  for (int w = prog_scope_write_next(s, scope, name, -1); w >= 0; w = prog_scope_write_next(s, scope, name, w)) {
    NodeKind k = nt_kind(nt, w);
    written = 1;
    if (k == NK_LocalVariableTargetNode) {
      int p = par[w];
      if (p < 0 || nt_kind(nt, p) != NK_RescueNode || nt_ref(nt, p, "reference") != w || prog_rescue_may_catch_load(s->c, p)) return 1;
    }
    else if (k == NK_LocalVariableWriteNode) {
      if (prog_value_may_hold(s, nt_ref(nt, w, "value"), depth)) return 1;
    }
    else return 1;   /* (`x ||= y`, `x += y`: not read) */
  }
  return !written || prog_param_in_scope(s->c, par, site, name) ? s->le : 0;
}
/* Is local `name`, read at node site, written in its scope by anything but the target node `except` (a handler's
   binding: `rescue => e; e = LoadError.new(...); raise e` re-raises what the write made, not what it caught) */
static int prog_local_rebound(LoadSrc *s, int site, const char *name, int except) {
  int scope = prog_def_scope(s->c->nt, comp_parent_map(s->c), site);
  for (int w = prog_scope_write_next(s, scope, name, -1); w >= 0; w = prog_scope_write_next(s, scope, name, w))
    if (w != except) return 1;
  return 0;
}
/* May raise node n, with argument node a (-1: none) that no constant names, re-raise a LoadError that a handler it
   stands in caught: a bare `raise`, or the variable that handler binds (`rescue ... => e; raise e`), in a clause
   that may catch one; a bare `raise` with no handler around it (an ensure's, a method's: `$!`) is taken to. In a
   body a call may run (s->bodies) a re-raise in a handler adds nothing: what it re-raises was raised by the
   statements that handler guards, which count as they stand. A local operand counts where it may hold a LoadError
   (prog_local_may_hold: a fact about its writes in its scope); any other operand counts where the program names
   LoadError (le). */
static int prog_raise_reraises(LoadSrc *s, int n, int a) {
  const NodeTable *nt = s->c->nt;
  const int *par = comp_parent_map(s->c);
  int rc = -1, stop = 0;
  for (int q = par[n]; q >= 0 && rc < 0 && !stop; q = par[q]) {
    NodeKind k = nt_kind(nt, q);
    if (k == NK_RescueNode) rc = q;
    stop = k == NK_DefNode || k == NK_EnsureNode || k == NK_RescueModifierNode;
  }
  if (a < 0) return rc < 0 || (!s->bodies && prog_rescue_may_catch_load(s->c, rc));
  if (nt_kind(nt, a) == NK_GlobalVariableReadNode && nt_name_is(nt, a, SYM_GVAR_BANG))   /* (the exception being handled) */
    return rc < 0 || (!s->bodies && prog_rescue_may_catch_load(s->c, rc));
  if (nt_kind(nt, a) != NK_LocalVariableReadNode) return s->le;
  int ref = rc >= 0 ? nt_ref(nt, rc, "reference") : -1;
  const char *an = nt_str(nt, a, "name"), *bn = ref >= 0 ? nt_str(nt, ref, "name") : NULL;
  if (an && bn && sp_streq(an, bn) && !prog_local_rebound(s, a, an, ref)) return !s->bodies && prog_rescue_may_catch_load(s->c, rc);
  return prog_local_may_hold(s, a, an, 8);
}
/* May the class constant reference ref names be LoadError or a class below it: is each header of the name a class
   whose superclass, followed by name to a builtin exception, is another? A name with no such header is a builtin's
   (`JSON::ParserError` by its path); one given a value, or below an expression, may be any. */
static int prog_ref_may_be_load_error(Compiler *c, int ref, int depth) {
  const NodeTable *nt = c->nt;
  const char *name = nt_is_const_ref_kind(nt_kind(nt, ref)) ? nt_str(nt, ref, "name") : NULL;
  if (!name || depth <= 0 || is_load_error_name(name) || elab_source_values_const(c, name)) return 1;
  int seen = 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    int cp = nt_ref(nt, k, "constant_path"), sc = nt_ref(nt, k, "superclass");
    if (cp < 0 || sc < 0 || !sp_streq(nt_str(nt, cp, "name"), name)) continue;
    if (prog_ref_may_be_load_error(c, sc, depth - 1)) return 1;
    seen = 1;
  }
  if (seen || is_builtin_exception_name(name)) return 0;
  int pa = nt_kind(nt, ref) == NK_ConstantPathNode ? nt_ref(nt, ref, "parent") : -1;
  const char *pn = pa >= 0 && nt_is_const_ref_kind(nt_kind(nt, pa)) ? nt_str(nt, pa, "name") : NULL;
  char qn[128];
  return !pn || snprintf(qn, sizeof qn, "%s::%s", pn, name) >= (int)sizeof qn || !is_builtin_exception_name(qn);
}
/* ...asked of a raise's class once for each name */
static int prog_raise_ref_safe(LoadSrc *s, int ref) {
  const char *nm = nt_str(s->c->nt, ref, "name");
  if (nm && anh_has(&s->safe, nm)) return 1;
  if (prog_ref_may_be_load_error(s->c, ref, 16)) return 0;
  anh_add(&s->safe, nm);
  return 1;
}
/* Is call n (a `load` or a `require` by name) one Kernel's private method does not answer: on a constant that is not
   Kernel, or on self in a class or module body that defines the name itself, beside the method the call is in? */
static int prog_load_call_own(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int rv = nt_ref(nt, n, "receiver");
  if (rv < 0) return 0;
  const char *nm = nt_str(nt, n, "name");
  if (nt_is_const_ref_kind(nt_kind(nt, rv))) {
    const char *rn = nt_str(nt, rv, "name");
    return rn && !sp_streq(rn, "Kernel") && !sp_streq(rn, "Object") && !elab_source_values_const(c, rn);
  }
  if (nt_kind(nt, rv) != NK_SelfNode) return 0;
  const int *par = comp_parent_map(c);
  int d = par[n], m = 0;
  while (d >= 0 && nt_kind(nt, d) != NK_DefNode) d = par[d];
  if (d < 0 || par[d] < 0 || nt_kind(nt, par[d]) != NK_StatementsNode || !nt_is_class_or_mod_kind(nt_kind(nt, par[par[d]]))) return 0;
  const int *v = nt_arr(nt, par[d], "body", &m);
  for (int i = 0; i < m; i++)
    if (nt_kind(nt, v[i]) == NK_DefNode && sp_streq(nt_str(nt, v[i], "name"), nm) &&
        (nt_ref(nt, v[i], "receiver") < 0) == (nt_ref(nt, d, "receiver") < 0)) return 1;
  return 0;
}
static int prog_load_src(LoadSrc *s, int n) {
  const NodeTable *nt = s->c->nt;
  if (n < 0 || (s->seen && s->seen[n])) return 0;
  if (s->seen) s->seen[n] = 1;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode) return 0;
  if (s->jumps && (k == NK_BreakNode || k == NK_NextNode || k == NK_RedoNode || k == NK_ReturnNode)) return 1;
  if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode) {
    int j = s->jumps, r;
    s->jumps = 0;
    r = prog_load_src_kids(s, n);
    s->jumps = j;
    return r;
  }
  if (k == NK_LoadNode) {
    const char *how = nt_str(nt, n, "how");
    if (is_load_how_missing(how) || is_load_how_set(how) || prog_file_load_src(s, (int)nt_int(nt, n, "target_file", -1))) return 1;
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    int ac = 0;
    const int *av = call_args(nt, n, &ac);
    NodeKind ak = ac ? nt_kind(nt, av[0]) : NK_NilNode;
    const char *sv = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
    if (((is_require_name(nm) || is_load_name(nm)) && !prog_load_call_own(s->c, n)) || is_throw_name(nm) ||
        (is_send_family(nm) && (!sv || is_require_name(sv) || is_load_name(sv)))) return 1;
    if (is_raise_alias(nm)) {
      const char *cn = ac ? prog_raise_class(nt, av[0]) : NULL;
      int ref = ac ? prog_raise_ref(nt, av[0]) : -1;
      /* (a constant path with a parent names no class by its leaf alone: it counts where the program names
         LoadError, as a named class does, qualified spellings included, prog_names_load_error, or where the
         source gives its leaf a value no constant spells, as a bare constant's: `Errors::Saved = e`) */
      const char *qn = ref >= 0 && !cn ? nt_str(nt, ref, "name") : NULL;
      if (ak != NK_StringNode && ak != NK_InterpolatedStringNode &&
          ((ref < 0 && prog_raise_reraises(s, n, ac ? av[0] : -1)) || (ref >= 0 && !cn && (s->le || (qn && elab_source_const_opaque(s->c, qn)))) ||
           (cn && (elab_source_const_opaque(s->c, cn) ||
                   (s->le && !(is_builtin_exception_name(cn) && !is_load_error_name(cn) && !elab_source_writes_const(s->c, cn, 0)))))) &&
          /* (a class whose headers give it another builtin exception above it is no LoadError, whatever else may make one) */
          !(ref >= 0 && prog_raise_ref_safe(s, ref))) return 1;
    }
  }
  return prog_load_src_kids(s, n);
}
/* ...of the body of some node of kind k: a method or a block a call may
   run, from a statement of any form (its jumps end the call) */
static int prog_bodies_load_src(LoadSrc *s, NodeKind k) {
  int n = 0, hit = 0;
  const int *v = nt_nodes_of_kind(s->c->nt, k, &n);
  s->bodies = 1;
  for (int i = 0; i < n && !hit; i++) hit = prog_load_src(s, nt_ref(s->c->nt, v[i], "body"));
  s->bodies = 0;
  return hit;
}

/* Does the program name LoadError, qualified (`O::LoadError`) or not, other than in a rescue clause's list (a
   `LoadError.new`, a raise of it, a class below it), or reach a constant
   by a name it computes (a const_get, an eval:
   is_constant_or_object_reflection)? Only then may a raise make a
   LoadError: a require is what makes one otherwise (prog_load_src). */
static int prog_names_load_error(Compiler *c, const int *parent) {
  const NodeTable *nt = c->nt;
  for (int pass = 0; pass < 2; pass++) {
    int n = 0;
    const int *v = nt_nodes_of_kind(nt, pass ? NK_ConstantPathNode : NK_ConstantReadNode, &n);
    for (int i = 0; i < n; i++) {
      int id = v[i], p = parent[id], m = 0;
      if (!is_load_error_name(nt_str(nt, id, "name"))) continue;
      const int *ex = p >= 0 && nt_kind(nt, p) == NK_RescueNode ? nt_arr(nt, p, "exceptions", &m) : NULL;
      int listed = 0;
      for (int j = 0; j < m && !listed; j++) listed = ex[j] == id;
      if (!listed) return 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id)
    if (nt_name_has(nt, id, BN_CONSTANT_OR_OBJECT_REFLECTION)) return 1;
  return 0;
}

/* Does rescue clause rc catch LoadError alone: every class it names is
   LoadError, by a name the program does not write where the clause looks
   it up (prog_rescue_name_written)? Unlike rescue_runs, a program that
   writes a constant by a name it computes (elab_consts_by_value) is not
   taken to write LoadError's: such a write of a builtin class's name
   where a clause looks it up is not told apart. */
static int prog_rescue_load_only(Compiler *c, const int *parent, int rc) {
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *v = nt_arr(nt, rc, "exceptions", &n);
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, v[i]);
    const char *nm = k == NK_ConstantReadNode || (k == NK_ConstantPathNode && nt_ref(nt, v[i], "parent") < 0)
                     ? nt_str(nt, v[i], "name") : NULL;
    if (!is_load_error_name(nm) || prog_rescue_name_written(c, parent, rc, nm)) return 0;
  }
  return n > 0;
}

/* Mark statement list v (m of them) of a rescued begin's body, or of a
   statement of it that starts for sure (prog_rescue_sure): sure up to the
   first that may raise (load: a LoadError, prog_load_src; else any,
   prog_stmt_quiet), which starts, its own lists marked in turn, and may
   after it, its own lists marked as well: a statement there that runs runs
   them, and a raise in one skips the rest of its list. A statement of a
   begin nested in another's body is marked by both, and holds the lesser
   mark. */
static void prog_rescue_mark_in(LoadSrc *s, int load, int n);
static void prog_rescue_put(NodeTable *nt, int st, int rs) {
  int was = (int)nt_int(nt, st, "rescue_sure", 0);
  if (!was || rs + 1 < was) nt_node_set_int(nt, st, "rescue_sure", rs + 1);
}
/* The new and original names of an alias, or of an alias_method on no receiver with literal names; 0 for any other */
static int prog_alias_names(const NodeTable *nt, int st, const char **nw, const char **od) {
  NodeKind k = nt_kind(nt, st);
  int n = nt_ref(nt, st, "new_name"), o = nt_ref(nt, st, "old_name");
  if (k == NK_CallNode) {
    int ac = 0;
    const int *av = nt_call_args(nt, st, &ac);
    if (ac != 2 || nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "block") >= 0 || !is_alias_method_name(nt_str(nt, st, "name"))) return 0;
    n = av[0]; o = av[1];
  }
  else if (k != NK_AliasMethodNode) return 0;
  *nw = n >= 0 ? vis_arg_name(nt, n) : NULL;
  *od = o >= 0 ? vis_arg_name(nt, o) : NULL;
  return *nw && *od;
}
/* The names the statements of a rescued begin's list have made so far, and not taken away since: a def's, an alias's
   and an attr_reader's in `plain`, an attr_writer's (without its `=`) in `writers` */
typedef struct { ANameHash at; char *on; int cap; } DeclNames;
typedef struct { DeclNames plain, writers; int definer, mixer; } DeclIndex;   /* definer: PROG_OWN_* */
enum { PROG_OWN_DM = 1, PROG_OWN_MF = 2 };   /* (the words that may be the program's own: define_method, module_function) */
static void prog_names_set(DeclNames *d, const char *nm) {
  int i = anh_find(&d->at, nm);
  if (i < 0) {
    anh_add(&d->at, nm);
    i = anh_find(&d->at, nm);
    SP_VEC_ENSURE(d->on, d->cap, i + 1, 16);
  }
  d->on[i] = 1;
}
static int prog_names_on(const DeclNames *d, const char *nm) {
  int i = anh_find(&d->at, nm);
  return i >= 0 && d->on[i];
}
static void prog_index_free(DeclIndex *x) {
  anh_free(&x->plain.at); anh_free(&x->writers.at);
  free(x->plain.on); free(x->writers.on);
}
/* Has the list defined name `want`? */
static int prog_index_has(const DeclIndex *x, const char *want) {
  if (prog_names_on(&x->plain, want)) return 1;
  size_t n = strlen(want);
  if (n < 2 || want[n - 1] != '=') return 0;
  char *base = sp_xstrdup(want);
  base[n - 1] = 0;
  int on = prog_names_on(&x->writers, base);
  free(base);
  return on;
}
/* The name a `define_method(:name) { }` with a literal name and block of its own defines, or NULL */
static const char *prog_define_method_literal(const NodeTable *nt, int st) {
  int ac = 0, b = nt_ref(nt, st, "block");
  const int *av = nt_call_args(nt, st, &ac);
  return ac == 1 && b >= 0 && nt_kind(nt, b) == NK_BlockNode ? vis_arg_name(nt, av[0]) : NULL;
}
/* The index after statement st */
static void prog_index_add(DeclIndex *x, const NodeTable *nt, int st) {
  const char *nw, *od;
  if (nt_kind(nt, st) == NK_DefNode) {
    if (nt_ref(nt, st, "receiver") < 0) prog_names_set(&x->plain, nt_str(nt, st, "name"));
  }
  else if (prog_alias_names(nt, st, &nw, &od)) prog_names_set(&x->plain, nw);
  else if (nt_kind(nt, st) == NK_UndefNode) {
    int n = 0;
    const int *u = nt_arr(nt, st, "names", &n);
    for (int q = 0; q < n; q++) {
      const char *un = nt_kind(nt, u[q]) == NK_SymbolNode ? nt_str(nt, u[q], "value") : NULL;
      if (!un) {
        if (x->plain.cap) memset(x->plain.on, 0, (size_t)x->plain.cap);
        if (x->writers.cap) memset(x->writers.on, 0, (size_t)x->writers.cap);
        continue;
      }
      int i = anh_find(&x->plain.at, un);
      if (i >= 0) x->plain.on[i] = 0;
      size_t len = strlen(un);
      if (len < 2 || un[len - 1] != '=') continue;
      for (int w = 0; w < x->writers.at.n; w++)
        if (!strncmp(x->writers.at.key[w], un, len - 1) && !x->writers.at.key[w][len - 1]) x->writers.on[w] = 0;
    }
  }
  else if (nt_kind(nt, st) == NK_CallNode && nt_ref(nt, st, "receiver") < 0) {
    const char *nm = nt_str(nt, st, "name");
    int reads = nm && (sp_streq(nm, "attr_reader") || sp_streq(nm, "attr_accessor"));
    int writes = nm && (sp_streq(nm, "attr_writer") || sp_streq(nm, "attr_accessor"));
    if (nm && sp_streq(nm, "define_method")) {
      const char *a = prog_define_method_literal(nt, st);
      if (a) prog_names_set(&x->plain, a);
    }
    if (!reads && !writes) return;
    int ac = 0;
    const int *av = nt_call_args(nt, st, &ac);
    for (int q = 0; q < ac; q++) {
      const char *a = vis_arg_name(nt, av[q]);
      if (a && reads) prog_names_set(&x->plain, a);
      if (a && writes) prog_names_set(&x->writers, a);
    }
  }
}
/* Does a statement of the first i of list v make the instance method name (a def, or with al an alias)? */
static int prog_stmts_make(const NodeTable *nt, const int *v, int i, const char *name, int al) {
  for (int j = 0; j < i; j++) {
    const char *nw, *od;
    if (nt_kind(nt, v[j]) == NK_DefNode ? nt_ref(nt, v[j], "receiver") < 0 && sp_streq(nt_str(nt, v[j], "name"), name)
                                        : al && prog_alias_names(nt, v[j], &nw, &od) && sp_streq(nw, name)) return 1;
  }
  return 0;
}
/* Does alias v[i] of a rescued begin's list v raise nothing: its original is made by a statement of the list ahead of it
   (each of which is quiet), or by a def of the list the begin stands in ahead of the begin, in a program that takes no
   method away and runs no definition hook (LoadSrc.edits)? */
static int prog_alias_quiet(const LoadSrc *s, const int *v, int i, const DeclIndex *x) {
  const NodeTable *nt = s->c->nt;
  const char *nw, *od;
  if (s->edits || !prog_alias_names(nt, v[i], &nw, &od)) return 0;
  if (prog_index_has(x, od)) return 1;
  const int *par = comp_parent_map(s->c);
  int list = par[v[i]], b = list >= 0 ? par[list] : -1, up = b >= 0 && nt_kind(nt, b) == NK_BeginNode ? par[b] : -1, m = 0, at = 0;
  if (up < 0 || nt_kind(nt, up) != NK_StatementsNode || nt_ref(nt, b, "statements") != list) return 0;
  const int *u = nt_arr(nt, up, "body", &m);
  while (at < m && u[at] != b) at++;
  return prog_stmts_make(nt, u, at, od, 0);
}
/* May an alias make no method though its original is there: a program's own alias_method (a def of the name anywhere, a
   module's that a class extends too) is no alias, and one in a frozen class raises FrozenError (a freeze on self, or on
   a constant but one written with a value that is no call, which is no class) */
static int prog_alias_unsure(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (is_alias_method_name(nt_str(nt, d, "name"))) return 1;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int rv = nt_ref(nt, id, "receiver"), value = 0;
    if (!nm || !sp_streq(nm, "freeze")) continue;
    if (rv < 0 || nt_kind(nt, rv) == NK_SelfNode) return 1;
    if (!nt_is_const_ref_kind(nt_kind(nt, rv))) continue;
    const char *cn = nt_str(nt, rv, "name");
    NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w)
      value |= cn && sp_streq(nt_str(nt, w, "name"), cn) && nt_kind(nt, nt_ref(nt, w, "value")) != NK_CallNode;
    if (!value) return 1;
  }
  return 0;
}
static int prog_edits_methods(const Compiler *c, int hooks) {
  const NodeTable *nt = c->nt;
  if (hooks || c->alias_unsure) return 1;
  NT_FOREACH_KIND(nt, NK_UndefNode, u) { (void)u; return 1; }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (is_undef_method_name(nm) || is_remove_method_name(nm)) return 1;
  }
  return 0;
}
/* Where statement st stands: in a class, module or singleton class body, at the top level, or (0) in a block, whose
   self may be any object */
enum { PROG_AT_TOP = 1, PROG_IN_BODY = 2 };
static int prog_decl_place(Compiler *c, int st) {
  const int *par = comp_parent_map(c);
  for (int p = par[st]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(c->nt, p);
    if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) return PROG_IN_BODY;
    if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_DefNode) return 0;
  }
  return PROG_AT_TOP;
}
/* ...in a module's, which alone has module_function? */
static int prog_in_module(const NodeTable *nt, int st) {
  const int *par = nt_parents((NodeTable *)nt);
  int p = par[st];
  while (p >= 0 && !nt_is_class_mod_def_kind(nt_kind(nt, p)) && nt_kind(nt, p) != NK_SingletonClassNode) p = par[p];
  return p >= 0 && nt_kind(nt, p) == NK_ModuleNode;
}
/* Is statement v[i] of a rescued begin's list a declaration that cannot raise there: a visibility word with no
   argument, an attr_* of literal names, an include of Comparable or Enumerable, or an `undef` or visibility word of names a `def` or an attr_* earlier in
   the list defines? (An alias is prog_alias_quiet's.) Any other may raise (a NameError of a name not there yet). */
static int prog_decl_quiet(const NodeTable *nt, int st, const DeclIndex *x, int place) {
  int ac = 0;
  if (!place) return 0;
  const int *av = NULL;
  if (nt_kind(nt, st) == NK_UndefNode) av = nt_arr(nt, st, "names", &ac);
  else {
    if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0) return 0;
    const char *nm = nt_str(nt, st, "name");
    /* (main has no define_method) */
    if (nm && sp_streq(nm, "define_method"))
      return !(x->definer & PROG_OWN_DM) && place == PROG_IN_BODY && prog_define_method_literal(nt, st) != NULL;
    if (nt_ref(nt, st, "block") >= 0) return 0;
    av = nt_call_args(nt, st, &ac);
    /* (an include of Comparable or Enumerable, in a program with no include, no hook and no constant of the name of its own: x->mixer) */
    if (nm && sp_streq(nm, "include"))
      return !x->mixer && place == PROG_IN_BODY && ac == 1 && nt_kind(nt, av[0]) == NK_ConstantReadNode &&
             (sp_streq(nt_str(nt, av[0], "name"), "Comparable") || sp_streq(nt_str(nt, av[0], "name"), "Enumerable"));
    /* (main has `public` and `private` alone of these: it has no protected and no attr_*) */
    if (place == PROG_AT_TOP && !(nm && (sp_streq(nm, "private") || sp_streq(nm, "public")))) return 0;
    if (nm && (sp_streq(nm, "attr_reader") || sp_streq(nm, "attr_writer") || sp_streq(nm, "attr_accessor"))) {
      /* (a name that is no identifier raises NameError) */
      for (int q = 0; q < ac; q++) {
        const char *a = vis_arg_name(nt, av[q]);
        if (!is_identifier_method_name(a) || strchr("?!", a[strlen(a) - 1])) return 0;
      }
      return 1;
    }
    if (!nm || !(sp_streq(nm, "private") || sp_streq(nm, "public") || sp_streq(nm, "protected") ||
                 (sp_streq(nm, "module_function") && !(x->definer & PROG_OWN_MF) && prog_in_module(nt, st)))) return 0;
  }
  for (int q = 0; q < ac; q++) {
    const char *want = av[q] >= 0 ? vis_arg_name(nt, av[q]) : NULL;
    if (!want || !prog_index_has(x, want)) return 0;
    /* (a name `undef` is handed twice is gone at the second) */
    for (int p = 0; nt_kind(nt, st) == NK_UndefNode && p < q; p++)
      if (sp_streq(vis_arg_name(nt, av[p]), want)) return 0;
  }
  return 1;
}
static int prog_decl_word(const char *n) {
  static const char *const words[] = { "private", "public", "protected", "attr_reader", "attr_writer", "attr_accessor" };
  for (size_t i = 0; n && i < sizeof words / sizeof words[0]; i++)
    if (sp_streq(n, words[i])) return 1;
  return 0;
}
/* May a call of w, define_method or module_function, be one of a method of the program's: a def of the name, or a
   literal of it, which an alias or a define_method may take? */
static int prog_own_word(const NodeTable *nt, const char *w) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) { const char *n = nt_str(nt, d, "name"); if (n && sp_streq(n, w)) return 1; }
  NT_FOREACH_KIND(nt, NK_SymbolNode, y) { const char *n = nt_str(nt, y, "value"); if (n && sp_streq(n, w)) return 1; }
  NT_FOREACH_KIND(nt, NK_StringNode, t) { const char *n = vis_arg_name(nt, t); if (n && sp_streq(n, w)) return 1; }
  return 0;
}
/* ...may an include be, or run a method of the program's, or name something of the program's: a constant Comparable or
   Enumerable of its own, which may be no module, in any class or module? (A reopened `module Comparable` too.) */
static int prog_mixer_name(const char *n) {
  return n && (sp_streq(n, "include") || sp_streq(n, "included") || sp_streq(n, "append_features"));
}
static int prog_core_mixin_name(const char *n) { return n && (sp_streq(n, "Comparable") || sp_streq(n, "Enumerable")); }
static int prog_own_mixer(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (prog_mixer_name(nt_str(nt, d, "name"))) return 1;
  NT_FOREACH_KIND(nt, NK_SymbolNode, y) if (prog_mixer_name(nt_str(nt, y, "value")) || prog_core_mixin_name(nt_str(nt, y, "value"))) return 1;
  NT_FOREACH_KIND(nt, NK_StringNode, t) if (prog_mixer_name(vis_arg_name(nt, t)) || prog_core_mixin_name(vis_arg_name(nt, t))) return 1;
  static const NodeKind wk[] = { NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode, NK_ConstantOperatorWriteNode,
                                 NK_ConstantTargetNode, NK_ConstantPathTargetNode };
  for (size_t q = 0; q < sizeof wk / sizeof wk[0]; q++)
    NT_FOREACH_KIND(nt, wk[q], w) if (prog_core_mixin_name(nt_str(nt, w, "name"))) return 1;
  static const NodeKind pk[] = { NK_ClassNode, NK_ModuleNode, NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                 NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  for (size_t q = 0; q < sizeof pk / sizeof pk[0]; q++)
    NT_FOREACH_KIND(nt, pk[q], d) {
      int t = nt_ref(nt, d, q < 2 ? "constant_path" : "target");
      if (t >= 0 && !ext_def_in_builtins(nt, d) && prog_core_mixin_name(nt_str(nt, t, "name"))) return 1;
    }
  return 0;
}
/* May code of the program's run at a declaration, or may one raise for a frozen class (alias_unsure)? A definition
   hook (hooks), or a declaration word that is a method of the program's own: a def of the name anywhere, a module's
   too, or a literal of it, which a define_method or an alias may take. */
static int prog_decl_unsure(const Compiler *c, int hooks) {
  const NodeTable *nt = c->nt;
  if (hooks || c->alias_unsure) return 1;
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (prog_decl_word(nt_str(nt, d, "name"))) return 1;
  NT_FOREACH_KIND(nt, NK_SymbolNode, y) if (prog_decl_word(nt_str(nt, y, "value"))) return 1;
  NT_FOREACH_KIND(nt, NK_StringNode, t) if (prog_decl_word(vis_arg_name(nt, t))) return 1;
  return 0;
}
/* Does the list take a method away (`undef`, undef_method, remove_method) where one of its statements may raise?
   No declaration counts as quiet in it then: what an undef that only starts for sure took away is still there, and
   a clause run for a later raise answers for the list as far as it ran. */
static int prog_list_undefines(const NodeTable *nt, const int *v, int m, int place, int definer, int mixer) {
  int takes = 0, raises = 0;
  DeclIndex x = { .definer = definer, .mixer = mixer };
  for (int i = 0; i < m; i++) {
    const char *nm = nt_kind(nt, v[i]) == NK_CallNode ? nt_str(nt, v[i], "name") : NULL;
    if (nt_kind(nt, v[i]) == NK_UndefNode || (nm && (sp_streq(nm, "undef_method") || sp_streq(nm, "remove_method")))) takes = 1;
    if (!prog_stmt_quiet(nt, v[i]) && !prog_decl_quiet(nt, v[i], &x, place)) raises = 1;
    prog_index_add(&x, nt, v[i]);
  }
  prog_index_free(&x);
  return takes && raises;
}
static void prog_rescue_mark(LoadSrc *s, int load, const int *v, int m) {
  NodeTable *nt = (NodeTable *)s->c->nt;
  int place = m > 0 ? prog_decl_place(s->c, v[0]) : 0;
  int i = 0, decl = !load && !s->may && !s->unsure && !prog_list_undefines(nt, v, m, place, s->definer, s->mixer);
  DeclIndex x = { .definer = s->definer, .mixer = s->mixer };
  for (; i < m && (load ? !prog_load_src(s, v[i])
                       : prog_stmt_quiet(nt, v[i]) || prog_alias_quiet(s, v, i, &x) || (decl && prog_decl_quiet(nt, v[i], &x, place))); i++) {
    prog_rescue_put(nt, v[i], PROG_RS_SURE);
    if (!load) prog_index_add(&x, nt, v[i]);
  }
  prog_index_free(&x);
  if (i < m) {
    prog_rescue_put(nt, v[i], PROG_RS_STARTS);
    prog_rescue_mark_in(s, load, v[i++]);
  }
  for (; i < m; i++) {
    prog_rescue_put(nt, v[i], PROG_RS_MAY);
    int was = s->may;
    s->may = 1;
    prog_rescue_mark_in(s, load, v[i]);
    s->may = was;
  }
}
/* ...the statement lists node n runs where it stands (not a def's or a
   lambda's body), a file's that a require there loads among them */
static void prog_rescue_mark_in(LoadSrc *s, int load, int n) {
  const NodeTable *nt = s->c->nt;
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NilNode;
  if (n < 0 || k == NK_DefNode || k == NK_LambdaNode) return;
  if (k == NK_StatementsNode) {
    int m = 0;
    const int *v = nt_arr(nt, n, "body", &m);
    prog_rescue_mark(s, load, v, m);
    return;
  }
  if (k == NK_LoadNode) {
    int t = (int)nt_int(nt, n, "target_file", -1), st = t > 0 && t < nt_nroots(nt) ? prog_root_stmts(s->c, t) : -1;
    if (st < 0 || (s->marked[t] & (1 << load))) return;
    s->marked[t] |= (unsigned char)(1 << load);
    prog_rescue_mark_in(s, load, st);
    return;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    prog_rescue_mark_in(s, load, ch);
}

/* Whether each rescue clause runs (`rescue_runs`, prog_rescue_runs), from
   the requires its begin's body runs, as the compiled program runs them:
     - 1: the begin's first clause, which catches a LoadError and has no
       `retry`, where the body's first statement is a require of no file
       (is_load_how_missing): it raises LoadError whenever the begin runs.
       Nothing before it can raise or leave the begin; a require of no file
       anywhere later in the body may never be reached;
     - 0: each clause of a begin whose clauses name LoadError alone, where no
       statement of the body may raise one (prog_load_src), nor a method or
       a block of the program;
     - 0: a clause that catches the ScriptError family only, where every
       statement of the body is a require of a file that only defines
       things (prog_defines_only: its load runs nothing), so that nothing
       there raises one. Not where the program may give any class a
       definition hook (prog_may_give_hook): a `method_added` or
       `inherited` runs as the file defines, and may raise;
     - not known otherwise (unset), and where the program may write a
       constant the clause names where the clause looks it up, which may
       then be its own (prog_rescue_names): anywhere, where it may write
       one by a name it computes (elab_consts_by_value; an autoload or a
       const_missing makes only a name nothing holds, and these names are
       always Object's).
   And which statements of a rescued begin's body run whenever the begin
   does and is left by its end (`rescue_sure`, prog_rescue_sure): those
   ahead of the first that may raise what the clauses catch. Where every
   class they name is LoadError (prog_rescue_load_only), that is the first
   that may raise a LoadError (prog_load_src), or the first at all where a
   method or a block of the program may raise one, which a call may run
   from a statement of any form. That takes any other raise to leave the
   begin, and with it every later point on its path, which holds only
   where nothing around the begin takes the raise: a rescue modifier on
   the begin, or a begin with a clause around the require of its file,
   that takes it reaches the later points with the statements after the
   raise counted as run (not told apart). Otherwise it is the first that
   is not quiet (prog_stmt_quiet). That first one starts for sure (a
   call's own effect, an undef's, taken as run), and the statement lists
   it runs are marked so in turn (prog_rescue_mark).
   Asked ahead of the reach (prog_reach), which reads it. */
static void prog_note_rescues(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  c->alias_unsure = prog_alias_unsure(nt);
  int nrc = 0;
  (void)nt_nodes_of_kind(nt, NK_RescueNode, &nrc);
  int nrm = 0;
  (void)nt_nodes_of_kind(nt, NK_RescueModifierNode, &nrm);
  if (!nrc && !nrm) return;
  int byval = elab_consts_by_value(c, 0);
  const int *parent = comp_parent_map(c);
  int hooks = prog_may_give_hook(c);
  unsigned char *retry = sp_xcalloc((size_t)nt->count + 1, 1);
  LoadSrc src = { c, sp_xcalloc((size_t)nt_nroots(nt) + 1, 1), sp_xcalloc((size_t)nt_nroots(nt) + 1, 1), 0, prog_names_load_error(c, parent) };
  int *scc = sp_xcalloc(3 * ((size_t)nt_nroots(nt) + 1), sizeof(int));   /* (idx, low and stk) */
  if (!retry || !src.file || !src.marked || !scc) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  NT_FOREACH_KIND(nt, NK_RetryNode, id) {   /* the clause each `retry` is in */
    int a = parent[id];
    while (a >= 0 && nt_kind(nt, a) != NK_RescueNode) a = parent[a];
    if (a >= 0) retry[a] = 1;
  }
  src.edits = prog_edits_methods(c, hooks);
  src.unsure = prog_decl_unsure(c, hooks);
  src.definer = (prog_own_word(nt, "define_method") ? PROG_OWN_DM : 0) | (prog_own_word(nt, "module_function") ? PROG_OWN_MF : 0);
  src.mixer = prog_own_mixer(nt);
  src.idx = scc;
  src.low = scc + nt_nroots(nt) + 1;
  src.stk = scc + 2 * (nt_nroots(nt) + 1);
  /* (one walk: a body nested in another is asked once) */
  src.seen = sp_xcalloc((size_t)nt->count + 1, 1);
  int calls = prog_bodies_load_src(&src, NK_DefNode) || prog_bodies_load_src(&src, NK_BlockNode) ||
              prog_bodies_load_src(&src, NK_LambdaNode);
  free(src.seen);
  src.seen = NULL;
  NT_FOREACH_KIND(nt, NK_BeginNode, b) {
    int body = nt_ref(nt, b, "statements"), m = 0, quiet = !hooks, load = !calls;
    const int *v = body >= 0 ? nt_arr(nt, body, "body", &m) : NULL;
    int raises = m > 0 && nt_kind(nt, v[0]) == NK_LoadNode && is_load_how_missing(nt_str(nt, v[0], "how"));
    for (int i = 0; i < m; i++) {
      int t = nt_kind(nt, v[i]) == NK_LoadNode ? (int)nt_int(nt, v[i], "target_file", -1) : -1;
      quiet &= t > 0 && t < nt_nroots(nt) && prog_defines_only(c, t);
    }
    int rc0 = nt_ref(nt, b, "rescue_clause");
    for (int rc = rc0, first = 1; rc >= 0; rc = nt_ref(nt, rc, "subsequent"), first = 0) {
      load &= prog_rescue_load_only(c, parent, rc);
      if (byval) continue;
      int names = prog_rescue_names(c, parent, rc);
      int runs = first && raises && (names & PROG_RC_LOAD) && !retry[rc] ? 1 : quiet && (names & PROG_RC_SCRIPT) ? 0 : -1;
      if (runs >= 0) nt_node_set_int(nt, rc, "rescue_runs", runs);
    }
    /* (LoadError alone, which no statement of the body raises: no clause runs) */
    int never = load && !byval && rc0 >= 0;
    for (int i = 0; i < m && never; i++) never = !prog_load_src(&src, v[i]);
    for (int rc = never ? rc0 : -1; rc >= 0; rc = nt_ref(nt, rc, "subsequent")) nt_node_set_int(nt, rc, "rescue_runs", 0);
    src.jumps = 1;
    if (rc0 >= 0) prog_rescue_mark(&src, load, v, m);
    src.jumps = 0;
  }
  /* (a rescue modifier's expression: the files a require there loads) */
  NT_FOREACH_KIND(nt, NK_RescueModifierNode, rm) prog_rescue_mark_in(&src, 0, nt_ref(nt, rm, "expression"));
  free(retry);
  free(src.marked);
  anh_free(&src.safe);
  free(src.file);
  free(scc);
}

/* Is missing require node `id` lexically guarded by an enclosing rescue
   clause that catches LoadError (LoadError, ScriptError, Exception, bare or
   root-scoped, without the program writing that constant where the clause
   looks it up)? Unlike prog_rescue_runs (which drives dead-branch and
   sure-execution analysis), this does not bail out on unrelated computed
   send/const_set calls elsewhere in the program, and also recognises a
   require after earlier statements in the begin, a subsequent rescue
   clause, or a clause with retry. */
static const char *prog_const_leaf(const NodeTable *nt, int n);
/* The module a const_set call writes into, by its header's leaf name: its
   constant receiver's, or for one on self, the class or module whose body
   (or `def self.` method there) runs it. NULL where that may be another
   module: another receiver, self in an instance method, a block (which an
   instance_eval may run on another self), a singleton class or the top
   level (Object). */
static const char *prog_const_set_owner(const NodeTable *nt, const int *parent, int call) {
  int rv = nt_ref(nt, call, "receiver");
  if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) return prog_const_leaf(nt, rv);
  for (int a = parent[call], from = call; a >= 0; from = a, a = parent[a]) {
    NodeKind ak = nt_kind(nt, a);
    if (ak == NK_DefNode) {
      int dr = nt_ref(nt, a, "receiver");
      if (dr < 0 || nt_kind(nt, dr) != NK_SelfNode) return NULL;
      continue;
    }
    if (nt_is_callable_kind(ak) || ak == NK_SingletonClassNode) return NULL;
    if (nt_is_class_or_mod_kind(ak))
      return nt_ref(nt, a, "body") == from ? prog_const_leaf(nt, nt_ref(nt, a, "constant_path")) : NULL;
  }
  return NULL;
}

/* Small open-addressed string set for precomputed constant-leaf membership. */
typedef struct { const char **slots; int n, cap; } ProgStrSet;

static void prog_strset_put(ProgStrSet *s, const char *k) {
  if (!k) return;
  if (s->n * 2 >= s->cap) {
    int ncap = s->cap ? s->cap * 2 : 16;
    const char **ns = sp_xcalloc((size_t)ncap, sizeof(const char *));
    unsigned mask = (unsigned)(ncap - 1);
    for (int i = 0; i < s->cap; i++) {
      if (!s->slots[i]) continue;
      unsigned h = sp_strhash(s->slots[i]) & mask;
      while (ns[h]) h = (h + 1) & mask;
      ns[h] = s->slots[i];
    }
    free(s->slots);
    s->slots = ns; s->cap = ncap;
  }
  unsigned mask = (unsigned)(s->cap - 1), h = sp_strhash(k) & mask;
  while (s->slots[h]) {
    if (sp_streq(s->slots[h], k)) return;
    h = (h + 1) & mask;
  }
  s->slots[h] = k;
  s->n++;
}

static int prog_strset_has(const ProgStrSet *s, const char *k) {
  if (!k || !s->cap) return 0;
  unsigned mask = (unsigned)(s->cap - 1), h = sp_strhash(k) & mask;
  while (s->slots[h]) {
    if (sp_streq(s->slots[h], k)) return 1;
    h = (h + 1) & mask;
  }
  return 0;
}

/* Precomputed index for prog_computed_const_set_reaches: built lazily once per
   prog_warn_missing so rescue clauses check shared leaves and computed
   const_set owners in O(enclosing headers) instead of rescanning the table. */
typedef struct {
  int ready, all_shared, always_reaches;
  ProgStrSet shared, owners;
} ProgConstSetIdx;

/* May the program give a leaf another module's constants or name another
   module by it: written by a constant write that is no header (`R = Llm`),
   or named as a superclass or by a mixin (include, prepend, extend), whose
   lookup then reaches what is set in it? A mixin by any other expression
   may be anything (all_shared). */
static void prog_const_set_idx_init(ProgConstSetIdx *idx, const NodeTable *nt, const int *parent) {
  idx->ready = 1;
  int n = 0, nc = 0, cap = 0;
  const int *v = nt_nodes_of_kind(nt, NK_CallNode, &n);
  int *cs_calls = NULL;
  for (int i = 0; i < n; i++) {
    int u = 0, an = 0;
    const char *m = call_sent_name(nt, v[i], &u);
    if (!m || !is_const_set_name(m)) continue;
    const int *av = call_args(nt, v[i], &an);
    if (an > u) {
      NodeKind ak = nt_kind(nt, av[u]);
      const char *lit = ak == NK_SymbolNode ? nt_str(nt, av[u], "value")
                      : ak == NK_StringNode ? nt_str(nt, av[u], "content") : NULL;
      if (lit && lit[0]) continue;
    }
    /* (a send's own receiver is the one it sends to) */
    if (u != 0) { idx->always_reaches = 1; free(cs_calls); return; }
    SP_VEC_ENSURE(cs_calls, cap, nc + 1, 8);
    cs_calls[nc++] = v[i];
  }
  if (!nc) return;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w)
    prog_strset_put(&idx->shared, nt_str(nt, w, "name"));
  NT_FOREACH_KIND(nt, NK_ClassNode, k)
    prog_strset_put(&idx->shared, prog_const_leaf(nt, nt_ref(nt, k, "superclass")));
  for (int i = 0; i < n && !idx->all_shared; i++) {
    const char *m = nt_str(nt, v[i], "name");
    if (!m || !is_mixin_call(m)) continue;
    int an = 0;
    const int *av = call_args(nt, v[i], &an);
    for (int j = 0; j < an; j++) {
      const char *l = prog_const_leaf(nt, av[j]);
      if (!l) { idx->all_shared = 1; break; }
      prog_strset_put(&idx->shared, l);
    }
  }
  for (int i = 0; i < nc; i++) {
    const char *own = prog_const_set_owner(nt, parent, cs_calls[i]);
    if (!own || is_object_class_name(own) || sp_streq(own, "Kernel") || sp_streq(own, "BasicObject") ||
        idx->all_shared || prog_strset_has(&idx->shared, own)) {
      idx->always_reaches = 1;
      break;
    }
    prog_strset_put(&idx->owners, own);
  }
  free(cs_calls);
}

/* May a const_set whose name the program computes rebind a constant
   rescue clause rc looks up: one whose module may be Object, a module the
   clause's lexical scope opens, or one shared with another module? A
   computed const_set on a module of its own (a registry) cannot. */
static int prog_computed_const_set_reaches(ProgConstSetIdx *idx, const NodeTable *nt, const int *parent, int rc) {
  if (!idx->ready) prog_const_set_idx_init(idx, nt, parent);
  if (idx->always_reaches) return 1;
  if (!idx->owners.n) return 0;
  for (int a = parent[rc]; a >= 0; a = parent[a]) {
    if (!nt_is_class_or_mod_kind(nt_kind(nt, a))) continue;
    const char *hl = prog_const_leaf(nt, nt_ref(nt, a, "constant_path"));
    if (!hl || idx->all_shared || prog_strset_has(&idx->owners, hl) || prog_strset_has(&idx->shared, hl)) return 1;
  }
  return 0;
}

static int prog_missing_require_rescued(Compiler *c, const int *parent, ProgConstSetIdx *cs_idx, int id) {
  const NodeTable *nt = c->nt;
  for (int cur = id, p = parent[id]; p >= 0; cur = p, p = parent[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_BeginNode && nt_ref(nt, p, "statements") == cur) {
      for (int rc = nt_ref(nt, p, "rescue_clause"); rc >= 0; rc = nt_ref(nt, rc, "subsequent")) {
        int n = 0, cs_reach = -1;
        const int *v = nt_arr(nt, rc, "exceptions", &n);
        for (int i = 0; i < n; i++) {
          NodeKind k = nt_kind(nt, v[i]);
          const char *nm = k == NK_ConstantReadNode || (k == NK_ConstantPathNode && nt_ref(nt, v[i], "parent") < 0)
                           ? nt_str(nt, v[i], "name") : NULL;
          if (!nm || prog_rescue_name_written(c, parent, rc, nm)) return 0;
          if (cs_reach < 0) cs_reach = prog_computed_const_set_reaches(cs_idx, nt, parent, rc);
          if (cs_reach) return 0;
          if (is_load_error_catch_name(nm)) return 1;
          /* Ruby evaluates rescue class expressions in order before matching;
             only known defined builtin exception/class/module constants are
             guaranteed not to raise ahead of a later LoadError clause. */
          if (!is_builtin_exception_name(nm) && !is_builtin_class_name(nm) && !is_builtin_module_name(nm))
            return 0;
        }
      }
    }
    if (nt_is_callable_kind(pk) || nt_is_class_or_mod_kind(pk) || pk == NK_SingletonClassNode)
      break;
  }
  return 0;
}

int prog_file_of_node(const NodeTable *nt, int node) { return prog_file_of(nt, node); }
/* The files a load of file t runs, t included: the target of every load in each of them, followed (mark[f] = 1). */
void prog_load_closure(Compiler *c, int t, unsigned char *mark) {
  const NodeTable *nt = c->nt;
  int n = nt_nroots(nt);
  if (t < 0 || t >= n) return;
  mark[t] = 1;
  for (int grew = 1; grew; ) {
    grew = 0;
    NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
      int f = prog_file_of(nt, ld), to = (int)nt_int(nt, ld, "target_file", -1);
      if (f >= 0 && mark[f] && to >= 0 && to < n && !mark[to] && !is_load_how_missing(nt_str(nt, ld, "how"))) {
        mark[to] = 1; grew = 1;
      }
    }
  }
}
/* The gem names Kernel#gem finds (builtins/kernel_gem.rb's __sp_gem_names), or NULL where the helper is not
   spliced; *n their count */
static const int *prog_gem_names(const NodeTable *nt, int *n) {
  *n = 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    if (!sp_streq(nt_str(nt, d, "name"), "__sp_gem_names")) continue;
    int body = nt_ref(nt, d, "body"), bn = 0;
    const int *bv = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    if (bn == 1 && nt_kind(nt, bv[0]) == NK_ArrayNode) return nt_arr(nt, bv[0], "elements", n);
  }
  return NULL;
}
/* The name of gem call `id` (`gem "x"`, which desugar_kernel_gem renames __sp_kernel_gem) when it is one no gem
   answers, a String literal not among Kernel#gem's names; NULL for any other call */
static const char *prog_missing_gem(const NodeTable *nt, int id) {
  const char *cn = nt_str(nt, id, "name");
  if (!cn || !(sp_streq(cn, "gem") || sp_streq(cn, "__sp_kernel_gem"))) return NULL;
  int r = nt_ref(nt, id, "receiver");
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode && !(nt_is_const_ref_kind(nt_kind(nt, r)) && sp_streq(nt_str(nt, r, "name"), "Kernel")))
    return NULL;
  int argc = 0;
  const int *argv = nt_call_args(nt, id, &argc);
  const char *g = argc >= 1 && nt_kind(nt, argv[0]) == NK_StringNode ? nt_str(nt, argv[0], "content") : NULL;
  int gn = 0;
  const int *gv = g ? prog_gem_names(nt, &gn) : NULL;
  if (!gv) return NULL;
  for (int i = 0; i < gn; i++)
    if (nt_kind(nt, gv[i]) == NK_StringNode && sp_streq(nt_str(nt, gv[i], "content"), g)) return NULL;
  return g;
}
/* Can running the files marked raise a LoadError (a Gem::MissingSpecError included)? A require of no file, a gem
   no gem answers or one whose name is computed, a require, load or gem left a call (a computed path), or a
   LoadError the code names. A file of none of these cannot: its requires are compiled in. */
int prog_files_may_raise_load_error(Compiler *c, const unsigned char *mark) {
  const NodeTable *nt = c->nt;
  static const NodeTable *at; static int at_count = -1; static unsigned char *raises;
  int n = nt_nroots(nt);
  if (at != nt || at_count != nt->count) {
    free(raises);
    raises = sp_xcalloc((size_t)n + 1, 1);
    at = nt; at_count = nt->count;
    NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
      int f = prog_file_of(nt, ld);
      if (f >= 0 && is_load_how_missing(nt_str(nt, ld, "how"))) raises[f] = 1;
    }
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      int f = prog_file_of(nt, id);
      const char *cn = nt_str(nt, id, "name");
      if (f < 0 || raises[f] || !cn) continue;
      int gem = sp_streq(cn, "gem") || sp_streq(cn, "__sp_kernel_gem");
      int argc = 0;
      const int *argv = nt_call_args(nt, id, &argc);
      if ((gem && (prog_missing_gem(nt, id) || argc < 1 || nt_kind(nt, argv[0]) != NK_StringNode)) ||
          (nt_ref(nt, id, "receiver") < 0 && (sp_streq(cn, "require") || sp_streq(cn, "require_relative") || sp_streq(cn, "load"))))
        raises[f] = 1;
    }
    const NodeKind ck[2] = { NK_ConstantReadNode, NK_ConstantPathNode };
    for (int q = 0; q < 2; q++)
      NT_FOREACH_KIND(nt, ck[q], id) {
        int f = prog_file_of(nt, id);
        const char *cn = nt_str(nt, id, "name");
        if (f >= 0 && cn && (sp_streq(cn, "LoadError") || sp_streq(cn, "MissingSpecError") || sp_streq(cn, "MissingSpecVersionError")))
          raises[f] = 1;
      }
  }
  for (int f = 0; f < n; f++) if (mark[f] && raises[f]) return 1;
  return 0;
}
/* Is LoadNode ld an autoload of a name written out whose load may raise a LoadError? */
int prog_autoload_may_raise_load_error(Compiler *c, int ld) {
  const NodeTable *nt = c->nt;
  if (!nt_int(nt, ld, "autoload", 0) || !nt_str(nt, ld, "au_name")) return 0;
  if (is_load_how_missing(nt_str(nt, ld, "how"))) return 1;
  unsigned char *mark = sp_xcalloc((size_t)nt_nroots(nt) + 1, 1);
  prog_load_closure(c, (int)nt_int(nt, ld, "target_file", -1), mark);
  int may = prog_files_may_raise_load_error(c, mark);
  free(mark);
  return may;
}
/* The constant an autoload whose load runs file f registers, "Owner::Name" (the owner by its last name, none on
   main), into buf; 0 when no autoload's load runs f */
int prog_autoload_const_of_file(Compiler *c, int f, char *buf, size_t bn) {
  const NodeTable *nt = c->nt;
  int n = nt_nroots(nt);
  if (f < 0 || f >= n) return 0;
  unsigned char *mark = sp_xcalloc((size_t)n + 1, 1);
  int found = 0;
  NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
    if (!nt_int(nt, ld, "autoload", 0) || !nt_str(nt, ld, "au_name")) continue;
    memset(mark, 0, (size_t)n + 1);
    prog_load_closure(c, (int)nt_int(nt, ld, "target_file", -1), mark);
    if (!mark[f]) continue;
    const char *ow = nt_str(nt, ld, "au_owner");
    if (ow && !sp_streq(ow, "Object")) snprintf(buf, bn, "%s::%s", ow, nt_str(nt, ld, "au_name"));
    else snprintf(buf, bn, "%s", nt_str(nt, ld, "au_name"));
    found = 1;
    break;
  }
  free(mark);
  return found;
}

/* The warning a require of no file gets where the program runs it (seen,
   prog_reach), unless an enclosing rescue clause catches the LoadError it
   raises (prog_missing_require_rescued: the fat-binary fallback,
   `require "x/#{v}/x_native" rescue LoadError require "x/x_native"`). */
static void prog_warn_missing(Compiler *c, const unsigned char *seen) {
  const NodeTable *nt = c->nt;
  const int *parent = comp_parent_map(c);
  ProgConstSetIdx cs_idx = { 0 };
  unsigned char *dstate = NULL;   /* prog_stamp_deferred's, for a file only a conditional require runs */
  NT_FOREACH_KIND(nt, NK_LoadNode, id) {
    if (seen[id] != 1 || !is_load_how_missing(nt_str(nt, id, "how"))) continue;
    if (prog_missing_require_rescued(c, parent, &cs_idx, id)) continue;
    int r = prog_root_of(c, parent, id);
    const char *file = r >= 0 ? nt_str(nt, r, "file_path") : nt_file_path(nt, (int)nt_int(nt, id, "node_file", 0));
    /* --strict-require (spin build): a require no file answers is a
       compile-time refusal */
    /* (a file only a require that may not run loads is not run for sure, so its missing require raises where the
       file runs, as CRuby's does: the warning below, not a refusal) */
    int in_deferred = 0;
    if (g_strict_require) {
      if (!dstate) dstate = sp_xcalloc((size_t)nt_nroots(nt) + 1, 1);
      int f = prog_file_of(nt, id);
      in_deferred = f > 0 && prog_stamp_deferred(c, f, dstate);
    }
    if (g_strict_require && !in_deferred) {
      fprintf(stderr, "spinel: %s:%lld: cannot load such file -- %s (%s \"%s\")\n",
              file ? file : "-", nt_int(nt, id, "node_line", 0), nt_str(nt, id, "path"), nt_str(nt, id, "method"),
              nt_str(nt, id, "path"));
      exit(1);
    }
    char au[256];
    const char *an = nt_int(nt, id, "autoload", 0) ? nt_str(nt, id, "au_name") : NULL, *ow = an ? nt_str(nt, id, "au_owner") : NULL;
    if (ow) snprintf(au, sizeof au, "%s%s%s", sp_streq(ow, "Object") ? "" : ow, sp_streq(ow, "Object") ? "" : "::", an);
    if (ow || prog_autoload_const_of_file(c, prog_file_of(nt, id), au, sizeof au))
      fprintf(stderr, "warning: %s:%lld: cannot load such file -- %s (the LoadError is raised where %s is first used)\n",
              file ? file : "-", nt_int(nt, id, "node_line", 0), nt_str(nt, id, "path"), au);
    else
      fprintf(stderr, "warning: %s:%lld: cannot load such file -- %s (the %s raises LoadError when it runs)\n",
              file ? file : "-", nt_int(nt, id, "node_line", 0), nt_str(nt, id, "path"), nt_str(nt, id, "method"));
  }
  /* ...and a gem no gem answers (Kernel#gem's Gem::MissingSpecError) */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (seen[id] != 1) continue;
    const char *g = prog_missing_gem(nt, id);
    if (!g || prog_missing_require_rescued(c, parent, &cs_idx, id)) continue;
    int r = prog_root_of(c, parent, id);
    const char *file = r >= 0 ? nt_str(nt, r, "file_path") : nt_file_path(nt, (int)nt_int(nt, id, "node_file", 0));
    char au[256];
    if (prog_autoload_const_of_file(c, prog_file_of(nt, id), au, sizeof au))
      fprintf(stderr, "warning: %s:%lld: could not find gem '%s' (the Gem::MissingSpecError is raised where %s is first used)\n",
              file ? file : "-", nt_int(nt, id, "node_line", 0), g, au);
    else
      fprintf(stderr, "warning: %s:%lld: could not find gem '%s' (the gem raises Gem::MissingSpecError when it runs)\n",
              file ? file : "-", nt_int(nt, id, "node_line", 0), g);
  }
  free(dstate);
  free(cs_idx.shared.slots);
  free(cs_idx.owners.slots);
}

/* A file a computed require may name is placed at its own require only if
   that require, a statement of a top level, runs before the computed one
   does: before the top-level statement holding it, a method or block it
   stands in being made no earlier than that statement. Any other file the
   require may name could be run by it first, and has no place (a region of
   its own). A placed file whose require is no longer in the order, since
   its file lost its place, has none either. (A window that tells when a
   method can first be called would tighten this: the statement holding the
   require is the earliest it can run.) A require in a file with no place
   runs no earlier than the first statement of the order that may load that
   file (prog_file_earliest). */
typedef struct { int from, ts; } ProgLoadEdge;
typedef struct {
  int n, built, nopen;
  int *in_off;
  ProgLoadEdge *in_edges, *open_edges;
  unsigned char *memo_state, *memo_h;
  int *memo_val, *own;
} ProgEarliestCtx;

static void prog_earliest_init(ProgEarliestCtx *ec, const Compiler *c, const int *parent, const unsigned char *seen) {
  const NodeTable *nt = c->nt;
  int n = ec->n, nopen = 0;
  ec->built = 1;
  ec->in_off = sp_xcalloc((size_t)n + 1, sizeof(int));
  ec->memo_state = sp_xcalloc((size_t)n, 1);
  ec->memo_h = sp_xcalloc((size_t)n, 1);
  ec->memo_val = sp_xcalloc((size_t)n, sizeof(int));
  ec->own = sp_xcalloc((size_t)n, sizeof(int));
  NT_FOREACH_KIND(nt, NK_LoadNode, id) {
    if (!seen[id]) continue;
    if (prog_load_open(nt, id)) { nopen++; continue; }
    int tf = (int)nt_int(nt, id, "target_file", -1);
    if (tf > 0 && tf < n) ec->in_off[tf + 1]++;
    for (int k = 0, nc = prog_load_ncand(nt, id); k < nc; k++) {
      int cf = prog_load_cand(nt, id, k);
      if (cf > 0 && cf < n && cf != tf) ec->in_off[cf + 1]++;
    }
  }
  for (int f = 1; f <= n; f++) ec->in_off[f] += ec->in_off[f - 1];
  int total = ec->in_off[n];
  ec->in_edges = total ? sp_xmalloc(sizeof(ProgLoadEdge) * (size_t)total) : NULL;
  ec->open_edges = nopen ? sp_xmalloc(sizeof(ProgLoadEdge) * (size_t)nopen) : NULL;
  int *cur = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
  memcpy(cur, ec->in_off, sizeof(int) * (size_t)(n + 1));
  NT_FOREACH_KIND(nt, NK_LoadNode, id) {
    if (!seen[id]) continue;
    ProgLoadEdge e = { prog_file_of(nt, id), prog_top_stmt_of(c, parent, id) };
    if (prog_load_open(nt, id)) { ec->open_edges[ec->nopen++] = e; continue; }
    int tf = (int)nt_int(nt, id, "target_file", -1);
    if (tf > 0 && tf < n) ec->in_edges[cur[tf]++] = e;
    for (int k = 0, nc = prog_load_ncand(nt, id); k < nc; k++) {
      int cf = prog_load_cand(nt, id, k);
      if (cf > 0 && cf < n && cf != tf) ec->in_edges[cur[cf]++] = e;
    }
  }
  free(cur);
}

static void prog_earliest_free(ProgEarliestCtx *ec) {
  free(ec->in_off); free(ec->in_edges); free(ec->open_edges);
  free(ec->memo_state); free(ec->memo_h); free(ec->memo_val); free(ec->own);
}

/* The earliest position in the order (pos) at which file f's top level can
   begin: the least of the statements holding the requires that may load it,
   a require in a file with no place counting from that file's own earliest
   in turn. A requirer the walk is already asking about (a cycle of
   requires) adds no way in. -1 when no bound is known: an autoload, a
   require no statement holds, or a file nothing loads. Clean acyclic
   subgraphs are memoized per round (memo_state: 0 unseen, 1 visiting, 2
   cached) while preserving exact cycle-breaking and depth-limit semantics. */
static int prog_file_earliest(ProgEarliestCtx *ec, const int *pos, int f, int depth, int *out_clean, int *out_h) {
  enum { DEPTH = 32 };
  if (f <= 0 || f >= ec->n) { *out_clean = 1; *out_h = 0; return -1; }
  if (depth >= DEPTH) { *out_clean = 0; *out_h = 0; return -1; }
  if (ec->memo_state[f] == 2 && depth + ec->memo_h[f] < DEPTH) {
    *out_clean = 1; *out_h = ec->memo_h[f];
    return ec->memo_val[f];
  }
  unsigned char saved = ec->memo_state[f];
  ec->memo_state[f] = 1;
  int best = -1, any = 0, clean = 1, max_h = 0;
  for (int pass = 0; pass < 2; pass++) {
    const ProgLoadEdge *es = pass ? ec->open_edges : ec->in_edges + ec->in_off[f];
    int ne = pass ? ec->nopen : ec->in_off[f + 1] - ec->in_off[f];
    for (int i = 0; i < ne; i++) {
      int from = es[i].from, ts = es[i].ts;
      if (from == f) continue;
      if (from > 0 && from < ec->n && ec->memo_state[from] == 1) { clean = 0; continue; }
      int at = ts >= 0 ? pos[ts] : -1;
      if (at < 0) {
        int c_clean = 1, c_h = 0;
        at = prog_file_earliest(ec, pos, from, depth + 1, &c_clean, &c_h);
        clean &= c_clean;
        if (c_h + 1 > max_h) max_h = c_h + 1;
      }
      if (at < 0) {
        if (clean && max_h < DEPTH) { ec->memo_state[f] = 2; ec->memo_val[f] = -1; ec->memo_h[f] = (unsigned char)max_h; }
        else ec->memo_state[f] = saved;
        *out_clean = clean; *out_h = max_h;
        return -1;
      }
      if (!any || at < best) best = at;
      any = 1;
    }
  }
  int res = any ? best : -1;
  if (clean && max_h < DEPTH) { ec->memo_state[f] = 2; ec->memo_val[f] = res; ec->memo_h[f] = (unsigned char)max_h; }
  else ec->memo_state[f] = saved;
  *out_clean = clean; *out_h = max_h;
  return res;
}

/* prog_file_earliest of file f asked by itself, kept until the order changes (a file in a cycle of requires is
   not in the walk's own memo) */
static int prog_file_first(ProgEarliestCtx *ec, const int *pos, int f) {
  int clean = 1, h = 0;
  if (f <= 0 || f >= ec->n) return -1;
  if (!ec->own[f]) ec->own[f] = prog_file_earliest(ec, pos, f, 0, &clean, &h) + 2;
  return ec->own[f] - 2;
}

/* The last segment a class header or a superclass names, NULL for another form */
static const char *prog_const_leaf(const NodeTable *nt, int n) {
  if (n < 0) return NULL;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ConstantReadNode) return nt_str(nt, n, "name");
  if (k == NK_ConstantPathNode) return nt_str(nt, n, "name");
  return NULL;
}
/* The one ClassNode whose header names leaf, -1 for none or more than one */
static int prog_class_named(const NodeTable *nt, const char *leaf) {
  int found = -1;
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    const char *nm = prog_const_leaf(nt, nt_ref(nt, k, "constant_path"));
    if (!nm || !sp_streq(nm, leaf)) continue;
    if (found >= 0) return -1;
    found = k;
  }
  return found;
}
/* The instance initialize the body of ClassNode cls defines, -1 for none */
static int prog_class_initialize(const NodeTable *nt, int cls) {
  int body = nt_ref(nt, cls, "body"), n = 0, found = -1;
  const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  for (int i = 0; i < n; i++)
    if (nt_kind(nt, b[i]) == NK_DefNode && nt_ref(nt, b[i], "receiver") < 0 && nt_name_is(nt, b[i], SYM_INITIALIZE)) {
      /* (not one of two: the later is the one `new` runs) */
      if (found >= 0) return -1;
      found = b[i];
    }
  return found;
}
static int prog_stmts_never_complete(const NodeTable *nt, int st);
/* Does statement n never complete: a bare raise, a begin whose body and
   every rescue end so, or an if both of whose arms do? */
/* Does the body of class or module node k define an instance raise or fail? */
static int prog_body_defines_raise(const NodeTable *nt, int k) {
  int body = k >= 0 ? nt_ref(nt, k, "body") : -1, n = 0;
  const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    const char *nm = nt_kind(nt, b[i]) == NK_DefNode && nt_ref(nt, b[i], "receiver") < 0 ? nt_str(nt, b[i], "name") : NULL;
    if (nm && (is_raise_alias(nm))) return 1;
  }
  return 0;
}
/* May a bare raise or fail in an instance method of ClassNode cls answer a
   method of the program's, which may return: one cls, a class above it, a
   module either mixes in (or one not read off the tree), or a reopening of
   Object or Kernel defines (parslet's Parslet::Cause#raise is none of
   these for tzinfo's RubyDataSource)? */
static int prog_class_may_own_raise(const NodeTable *nt, int cls) {
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    const char *nm = prog_const_leaf(nt, nt_ref(nt, k, "constant_path"));
    if (nm && (sp_streq(nm, "Object") || sp_streq(nm, "BasicObject")) && prog_body_defines_raise(nt, k)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_ModuleNode, k) {
    const char *nm = prog_const_leaf(nt, nt_ref(nt, k, "constant_path"));
    if (nm && sp_streq(nm, "Kernel") && prog_body_defines_raise(nt, k)) return 1;
  }
  for (int c = cls, d = 0; c >= 0 && d < 32; d++) {
    if (prog_body_defines_raise(nt, c)) return 1;
    int body = nt_ref(nt, c, "body"), n = 0;
    const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    for (int i = 0; i < n; i++) {
      const char *call = nt_kind(nt, b[i]) == NK_CallNode && nt_ref(nt, b[i], "receiver") < 0 ? nt_str(nt, b[i], "name") : NULL;
      if (!call || !(sp_streq(call, "include") || sp_streq(call, "extend") || sp_streq(call, "prepend"))) continue;
      int a = nt_ref(nt, b[i], "arguments"), an = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      for (int j = 0; j < an; j++) {
        const char *mn = prog_const_leaf(nt, av[j]);
        if (!mn) return 1;
        NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
          const char *nm = prog_const_leaf(nt, nt_ref(nt, m, "constant_path"));
          if (nm && sp_streq(nm, mn) && prog_body_defines_raise(nt, m)) return 1;
        }
      }
    }
    const char *sup = prog_const_leaf(nt, nt_ref(nt, c, "superclass"));
    c = sup ? prog_class_named(nt, sup) : -1;
    if (sup && c < 0) {
      /* (a superclass not one class of the tree: a builtin's, which defines no raise, or one not read) */
      int any = 0;
      NT_FOREACH_KIND(nt, NK_ClassNode, k) {
        const char *nm = prog_const_leaf(nt, nt_ref(nt, k, "constant_path"));
        if (nm && sp_streq(nm, sup)) any = 1;
      }
      if (any) return 1;
    }
  }
  return 0;
}
/* Does node n leave its statements early: a return, break, next or retry
   under it? */
static int prog_exits_early(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ReturnNode || k == NK_BreakNode || k == NK_NextNode || k == NK_RetryNode) return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (prog_exits_early(nt, ch)) return 1;
  return 0;
}
static int prog_never_completes(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_CallNode && nt_ref(nt, n, "receiver") < 0) {
    const char *nm = nt_str(nt, n, "name");
    return nm && (is_raise_alias(nm));
  }
  if (k == NK_BeginNode) {
    if (!prog_stmts_never_complete(nt, nt_ref(nt, n, "statements"))) return 0;
    for (int rc = nt_ref(nt, n, "rescue_clause"), d = 0; rc >= 0 && d < 64; rc = nt_ref(nt, rc, "subsequent"), d++)
      if (!prog_stmts_never_complete(nt, nt_ref(nt, rc, "statements"))) return 0;
    return 1;
  }
  return 0;
}
static int prog_stmts_never_complete(const NodeTable *nt, int st) {
  if (st < 0 || nt_kind(nt, st) != NK_StatementsNode) return prog_never_completes(nt, st);
  int n = 0; const int *b = nt_arr(nt, st, "body", &n);
  for (int i = 0; i < n; i++) {
    if (prog_never_completes(nt, b[i])) return 1;
    /* (not one a statement before it leaves past: `return; raise`) */
    if (prog_exits_early(nt, b[i])) return 0;
  }
  return 0;
}
/* Does node n call a method on self (receiverless but raise and fail, or on
   self), yield, super or pass a block on? */
static int prog_calls_on_self(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  /* (a require too: one in an ensure runs though the statement raises) */
  if (k == NK_YieldNode || k == NK_BlockArgumentNode || k == NK_SuperNode || k == NK_ForwardingSuperNode || k == NK_LoadNode) return 1;
  if (k == NK_CallNode) {
    int r = nt_ref(nt, n, "receiver");
    const char *nm = nt_str(nt, n, "name");
    if ((r < 0 && !(nm && (is_raise_alias(nm)))) || (r >= 0 && nt_kind(nt, r) == NK_SelfNode)) return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (prog_calls_on_self(nt, ch)) return 1;
  return 0;
}
/* Is load in an instance method of a class no object of which is ever made,
   read off the tree alone (the classes are not registered yet): the one
   class of its name, which no class names as its superclass, whose own
   initialize runs a statement that never completes with only a bare `super`
   before it, the superclass's initialize and that statement calling nothing
   on the object (tzinfo's RubyDataSource without tzinfo-data). */
/* Does the body of ClassNode cls define a class method `new` (`def self.new`,
   or one in a `class << self`), which may build an object without initialize? */
static int prog_class_defines_new(const NodeTable *nt, int cls) {
  int body = nt_ref(nt, cls, "body"), n = 0;
  const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, b[i]);
    if (k == NK_DefNode && nt_ref(nt, b[i], "receiver") >= 0 && nt_name_is(nt, b[i], SYM_NEW)) return 1;
    if (k == NK_SingletonClassNode) {
      int sb = nt_ref(nt, b[i], "body"), sn = 0;
      const int *sv = sb >= 0 && nt_kind(nt, sb) == NK_StatementsNode ? nt_arr(nt, sb, "body", &sn) : NULL;
      for (int j = 0; j < sn; j++)
        if (nt_kind(nt, sv[j]) == NK_DefNode && nt_name_is(nt, sv[j], SYM_NEW)) return 1;
    }
  }
  return 0;
}
/* Is `leaf.allocate` called anywhere: an object made without initialize */
static int prog_class_allocated(const NodeTable *nt, const char *leaf) {
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    if (!nt_name_is(nt, k, SYM_ALLOCATE)) continue;
    const char *rn = prog_const_leaf(nt, nt_ref(nt, k, "receiver"));
    if (rn && sp_streq(rn, leaf)) return 1;
  }
  return 0;
}
static int prog_load_in_unmade_class(const NodeTable *nt, const int *parent, int load) {
  int def = -1, cls = -1;
  for (int p = parent[load], d = 0; p >= 0 && d < 256; p = parent[p], d++) {
    NodeKind k = nt_kind(nt, p);
    if (def < 0 && k == NK_DefNode) { if (nt_ref(nt, p, "receiver") >= 0) return 0; def = p; continue; }
    if (k == NK_SingletonClassNode || k == NK_ModuleNode) return 0;
    if (k == NK_ClassNode) { cls = p; break; }
  }
  if (def < 0 || cls < 0) return 0;
  const char *leaf = prog_const_leaf(nt, nt_ref(nt, cls, "constant_path"));
  if (!leaf || prog_class_named(nt, leaf) != cls) return 0;
  /* (an object made past initialize: a class method `new` of its own, or an allocate) */
  if (prog_class_defines_new(nt, cls) || prog_class_allocated(nt, leaf)) return 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    const char *sup = prog_const_leaf(nt, nt_ref(nt, k, "superclass"));
    if (sup && sp_streq(sup, leaf)) return 0;
  }
  int init = prog_class_initialize(nt, cls), body = init >= 0 ? nt_ref(nt, init, "body") : -1, n = 0;
  /* (not where a bare raise may be a method of the program's that returns) */
  if (prog_class_may_own_raise(nt, cls)) return 0;
  /* (its parameters' defaults run before the body) */
  if (init >= 0 && prog_calls_on_self(nt, nt_ref(nt, init, "parameters"))) return 0;
  const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    if (prog_never_completes(nt, b[i])) return !prog_calls_on_self(nt, b[i]);
    if (nt_kind(nt, b[i]) != NK_ForwardingSuperNode) return 0;
    const char *sup = prog_const_leaf(nt, nt_ref(nt, cls, "superclass"));
    int scls = sup ? prog_class_named(nt, sup) : -1, sinit = scls >= 0 ? prog_class_initialize(nt, scls) : -1;
    if (sinit < 0 || prog_calls_on_self(nt, nt_ref(nt, sinit, "body")) || prog_calls_on_self(nt, nt_ref(nt, sinit, "parameters"))) return 0;
  }
  return 0;
}

/* def: for a load in a method of a program whose methods are called by
   the names it spells (program_called_names), or by those and run-time
   names, the innermost def, else -1; dyn: the program may also call a
   method by a name made at run time (program_name_makers) */
typedef struct { int id, from, ts, nc, open, def, dyn; } ProgCandLoad;

/* The nodes that name a method, by name, kept across the rounds below:
   each one's top-level statement, file and innermost def */
typedef struct { const char *name; int n, *top, *file, *def; } ProgMention;
typedef struct {
  Compiler *c; const int *parent; const unsigned char *seen; const ANameHash *named;
  ProgMention *m; int nm, cm;
  const char *stack[8]; int depth;
} ProgFirstRun;
static const ProgMention *prog_mentions(ProgFirstRun *fr, const char *nm) {
  for (int i = 0; i < fr->nm; i++) if (sp_streq(fr->m[i].name, nm)) return &fr->m[i];
  SP_VEC_ENSURE(fr->m, fr->cm, fr->nm + 1, 4);
  ProgMention *e = &fr->m[fr->nm++];
  int *ms = NULL;
  e->name = nm;
  e->n = name_mention_nodes(fr->c, nm, &ms);
  e->top = sp_xmalloc(sizeof(int) * (size_t)(e->n > 0 ? e->n : 1));
  e->file = sp_xmalloc(sizeof(int) * (size_t)(e->n > 0 ? e->n : 1));
  e->def = sp_xmalloc(sizeof(int) * (size_t)(e->n > 0 ? e->n : 1));
  for (int i = 0; i < e->n; i++) {
    int d = -1;
    for (int p = fr->parent[ms[i]], k = 0; p >= 0 && k < 256 && d < 0; p = fr->parent[p], k++)
      if (nt_kind(fr->c->nt, p) == NK_DefNode) d = p;
    e->top[i] = prog_top_stmt_of(fr->c, fr->parent, ms[i]);
    e->file[i] = prog_file_of(fr->c->nt, ms[i]);
    e->def[i] = d;
  }
  free(ms);
  return e;
}
/* The earliest position in the order (pos) at which a method named nm can
   first run: the least over the nodes that name it of where each can run,
   a top-level statement's position, or for one in another method that
   method's own first run (one in a method on the stack, nm's own body
   among them, runs only after a way in from outside). INT_MAX where no
   node outside such bodies names it; -1 where it cannot be bounded (a
   name builtin code calls unspelled, a file with no place, a chain too
   deep). Here and in the functions below the caller tells apart only the
   answers between lo and hi: for one of at most lo any such answer will
   do, for one of at least hi any such, so a way in that cannot change the
   caller's answer is not walked. */
static int prog_first_run(ProgFirstRun *fr, ProgEarliestCtx *ec, const int *pos, const char *nm, int lo, int hi);
/* The place of top-level statement `top` of file `file`: its own in the order, or the file's earliest */
static int prog_stmt_first(ProgFirstRun *fr, ProgEarliestCtx *ec, const int *pos, int top, int file) {
  int at = top >= 0 ? pos[top] : -1;
  if (at >= 0) return at;
  if (!ec->built) prog_earliest_init(ec, fr->c, fr->parent, fr->seen);
  return prog_file_first(ec, pos, file);
}
/* Where a node of method `def`, which stands under `top` of `file`, can first run: the method's first run, and no
   earlier than that statement, which makes the method. The statement alone bounds one whose calls are not all seen
   (one a callback runs, `def inherited(sub)`). */
static int prog_in_def_first(ProgFirstRun *fr, ProgEarliestCtx *ec, const int *pos, int def, int top, int file,
                             int lo, int hi) {
  int at = prog_stmt_first(fr, ec, pos, top, file);
  if (at >= hi) return at;
  int r = prog_first_run(fr, ec, pos, nt_str(fr->c->nt, def, "name"), at > lo ? at : lo, hi);
  return r > at ? r : at;
}
/* Where a mention of a name, at node `top`/`file`/`def` as prog_mentions
   keeps them, can first run: its statement's place, or its method's first run */
static int prog_mention_at(ProgFirstRun *fr, ProgEarliestCtx *ec, const int *pos, int top, int file, int def,
                           int lo, int hi) {
  if (def >= 0) {
    if (fr->named && def_never_named(fr->c, fr->named, def)) return INT_MAX;
    return prog_in_def_first(fr, ec, pos, def, top, file, lo, hi);
  }
  return prog_stmt_first(fr, ec, pos, top, file);
}
/* Can the program reach a class by no name it writes (a const_get, an
   eval, ObjectSpace, a class's subclasses, an object Marshal or YAML
   makes)? */
static int prog_reaches_class_unnamed(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *n = nt_str(nt, id, "name");
    if (n && (is_constant_or_object_reflection(n) || sp_streq(n, "subclasses") || sp_streq(n, "descendants") ||
              sp_streq(n, "instance_eval") || sp_streq(n, "class_eval") || sp_streq(n, "module_eval")))
      return 1;
  }
  static const char *const mk[] = { "Marshal", "YAML", "Psych", "ObjectSpace", "JSON", NULL };
  for (int pass = 0; pass < 2; pass++) {
    int n = 0;
    const int *v = nt_nodes_of_kind(nt, pass ? NK_ConstantPathNode : NK_ConstantReadNode, &n);
    for (int i = 0; i < n; i++) {
      const char *cn = nt_str(nt, v[i], "name");
      for (int j = 0; cn && mk[j]; j++) if (sp_streq(cn, mk[j])) return 1;
    }
  }
  return 0;
}
/* The least of where the nodes that name nm can run, -1 where one is not bounded */
static int prog_mentions_first(ProgFirstRun *fr, ProgEarliestCtx *ec, const int *pos, const char *nm, int lo, int hi) {
  /* (by index: a nested call may add a mention and move fr->m) */
  const ProgMention *m0 = prog_mentions(fr, nm);
  int mi = (int)(m0 - fr->m), first = INT_MAX;
  /* (the statements, then the nodes in methods, fewer of which are then worth a walk) */
  for (int in_def = 0; in_def < 2; in_def++)
    for (int i = 0; i < fr->m[mi].n && first > lo; i++) {
      const ProgMention *e = &fr->m[mi];
      if ((e->def[i] >= 0) != in_def) continue;
      int at = prog_mention_at(fr, ec, pos, e->top[i], e->file[i], e->def[i], lo, first < hi ? first : hi);
      if (at < first) first = at;
    }
  return first;
}
/* Where node id can run (prog_mention_at) */
static int prog_node_first(ProgFirstRun *fr, ProgEarliestCtx *ec, const int *pos, int id, int lo, int hi) {
  int d = -1;
  for (int p = fr->parent[id], k = 0; p >= 0 && k < 256 && d < 0; p = fr->parent[p], k++)
    if (nt_kind(fr->c->nt, p) == NK_DefNode) d = p;
  return prog_mention_at(fr, ec, pos, prog_top_stmt_of(fr->c, fr->parent, id), prog_file_of(fr->c->nt, id), d,
                         lo, hi);
}
/* The first run of an `inherited` hook: no earlier than a class statement with a superclass, a mention of Class
   (`Class.new(Base)`), or a node that names the hook (its def and the classes' statements, which name_mention_nodes
   lists too, apart). -1 where that is no bound: a class made by no name or by a text. */
static int prog_inherited_first(ProgFirstRun *fr, ProgEarliestCtx *ec, const int *pos, int lo, int hi) {
  const NodeTable *nt = fr->c->nt;
  if (prog_reaches_class_unnamed(nt) || an_calls_named_first(fr->c, "eval") >= 0) return -1;
  static const NodeKind kinds[] = { NK_ClassNode, NK_ConstantReadNode, NK_ConstantPathNode };
  int first = INT_MAX, *ms = NULL, nm = name_mention_nodes(fr->c, "inherited", &ms);
  for (int i = 0; i < nm && first > lo; i++) {
    NodeKind k = nt_kind(nt, ms[i]);
    int at = k == NK_ClassNode || k == NK_DefNode ? INT_MAX :
             prog_node_first(fr, ec, pos, ms[i], lo, first < hi ? first : hi);
    if (at < first) first = at;
  }
  free(ms);
  for (int k = 0; k < 3; k++) {
    int n = 0;
    const int *v = nt_nodes_of_kind(nt, kinds[k], &n);
    for (int i = 0; i < n && first > lo; i++) {
      if (k ? !sp_streq(nt_str(nt, v[i], "name"), "Class") : nt_ref(nt, v[i], "superclass") < 0) continue;
      int at = prog_node_first(fr, ec, pos, v[i], lo, first < hi ? first : hi);
      if (at < first) first = at;
    }
  }
  return first < 0 ? -1 : first;
}
/* The first run of an instance's implicit callback (method_missing,
   respond_to_missing?), which no call spells: no earlier than an object
   of a class that defines it can be reached, which is no earlier than a
   mention of the class's name. -1 where that is no bound: a def outside a
   plain class body of the program's own, a class the program may reach
   by no name, the callback named anywhere but its defs. */
static int prog_instance_callback_first(ProgFirstRun *fr, ProgEarliestCtx *ec, const int *pos, const char *nm,
                                        int lo, int hi) {
  const NodeTable *nt = fr->c->nt;
  if (sp_streq(nm, "inherited")) return prog_inherited_first(fr, ec, pos, lo, hi);
  if (!sp_streq(nm, "method_missing") && !sp_streq(nm, "respond_to_missing?")) return -1;
  if (prog_reaches_class_unnamed(nt)) return -1;
  int first = INT_MAX, any = 0;
  /* (a call that spells it, a super in it, runs where its statement or method does) */
  first = prog_mentions_first(fr, ec, pos, nm, lo, hi);
  if (first <= lo) return first;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (!dn || !sp_streq(dn, nm)) continue;
    any = 1;
    if (nt_ref(nt, d, "receiver") >= 0) return -1;
    /* (the def's owner: a class whose body holds it directly) */
    int p = fr->parent[d];
    if (p >= 0 && nt_kind(nt, p) == NK_StatementsNode) p = fr->parent[p];
    if (p < 0 || nt_kind(nt, p) != NK_ClassNode) return -1;
    int cp = nt_ref(nt, p, "constant_path");
    if (cp < 0 || nt_kind(nt, cp) != NK_ConstantReadNode) return -1;
    const char *cn = nt_str(nt, cp, "name");
    if (!cn || is_builtin_class_name(cn)) return -1;
    /* every mention of the class's name but the one the class statement
       opens it with */
    for (int pass = 0; pass < 2 && first > lo; pass++) {
      int n = 0;
      const int *v = nt_nodes_of_kind(nt, pass ? NK_ConstantPathNode : NK_ConstantReadNode, &n);
      for (int i = 0; i < n && first > lo; i++) {
        int id = v[i];
        if (id == cp || !sp_streq(nt_str(nt, id, "name"), cn)) continue;
        int pp = fr->parent[id];
        if (pp >= 0 && nt_kind(nt, pp) == NK_ClassNode && nt_ref(nt, pp, "constant_path") == id) continue;
        int at = prog_node_first(fr, ec, pos, id, lo, first < hi ? first : hi);
        if (at < first) first = at;
      }
    }
    if (first <= lo) return first;
  }
  return any ? first : -1;
}
static int prog_first_run(ProgFirstRun *fr, ProgEarliestCtx *ec, const int *pos, const char *nm, int lo, int hi) {
  if (nm && pum_name_is_callback(nm) && fr->depth < 8) {
    for (int i = 0; i < fr->depth; i++) if (sp_streq(fr->stack[i], nm)) return INT_MAX;
    fr->stack[fr->depth++] = nm;
    int r = prog_instance_callback_first(fr, ec, pos, nm, lo, hi);
    fr->depth--;
    return r;
  }
  if (!nm || pum_name_is_callback(nm) || fr->depth >= 8) return -1;
  for (int i = 0; i < fr->depth; i++) if (sp_streq(fr->stack[i], nm)) return INT_MAX;
  fr->stack[fr->depth++] = nm;
  int first = prog_mentions_first(fr, ec, pos, nm, lo, hi);
  fr->depth--;
  return first;
}

/* The earliest position at which one of the nodes that make a name at
   run time (makers) can run: a top-level one's statement, one in a method
   no earlier than the def's statement and the method's first run. A
   method reached only by such a name runs no earlier. -1 where one cannot
   be bounded. */
static int prog_makers_first(ProgFirstRun *fr, ProgEarliestCtx *ec, const int *pos, const int *makers, int n, int lo) {
  int first = INT_MAX;
  for (int i = 0; i < n && first > lo; i++) {
    int d = -1;
    for (int p = fr->parent[makers[i]], k = 0; p >= 0 && k < 256 && d < 0; p = fr->parent[p], k++)
      if (nt_kind(fr->c->nt, p) == NK_DefNode) d = p;
    int top = prog_top_stmt_of(fr->c, fr->parent, makers[i]), file = prog_file_of(fr->c->nt, makers[i]);
    int at = d >= 0 ? prog_in_def_first(fr, ec, pos, d, top, file, lo, first) : prog_stmt_first(fr, ec, pos, top, file);
    if (at < first) first = at;
  }
  return first;
}

/* ---- where a method can first run, asked forward ----
   prog_first_run asks back from a method to the nodes that name it, and has no bound for one a callback runs or a name
   made at run time may call. This walk goes the other way: the top-level statements in the order they run, and from
   each the code it may run, until a method is reached. What a name in that code reaches:
   - a call on a constant that names a class, the class methods of that class and those above it;
   - a call on self, the methods an object with that code may have (prog_walk_self_call);
   - any other call, a Symbol, an alias, a String handed to a call that takes a method's name: every method so named of a
     class that has been made (ProgWalk.made): its name read as a value, or a `new` run in its class methods; a `new` on
     a receiver nothing is known of makes one of each.
   A class made may have its callbacks run (`to_s`, `method_missing`) from then on. A name the program does not spell
   reaches every method, where the call that takes it is reached (ProgWalk.all). The classes are not registered yet: they
   are told apart by the last segment of their names, two of one name taken together. A block runs where it stands, a
   lambda a constant is given where the constant is read. */
typedef struct { int node, name, owner, next; unsigned char inst, cb, done; } ProgWDef;
typedef struct { int node, def, owner; } ProgWork;
typedef struct {
  Compiler *c; const int *parent, *pos;
  ANameHash names, classes, lams;      /* methods' names, class and module names, constants given a lambda */
  ANameHash written;                   /* the constants a write gives a value */
  int *first; unsigned char *named;    /* by name: its first def; whether reached code calls it, on any object (1) or on self (2) */
  ProgWDef *d; int nd, cd;
  unsigned char *made, *mod; int cmade;   /* by class: may an instance exist; is it a module */
  unsigned char *value;                   /* by class: a module read elsewhere than in an include, which any object may extend */
  unsigned char *above, *rel; int row;    /* by class and class, in bits: prog_walk_below, prog_walk_related */
  int *sub, *sup; int nsup, csup, csup2;  /* a class under its superclass, or under a module its body includes */
  int *lam; int clam;                     /* by lams: the lambda, -1 once walked */
  ProgWork *w; int nw, cw;
  unsigned char *file_done; int *at;      /* by file; by node id of a def: the statement that reaches it, -1 none */
  int k, stmt, all, made_all, made_name, takes_name;
} ProgWalk;

static int prog_walk_class(ProgWalk *w, const char *leaf, int mod) {
  int i = anh_find(&w->classes, leaf);
  if (i < 0) {
    anh_add(&w->classes, leaf);
    i = w->classes.n - 1;
    if (i >= w->cmade) {
      int cap = w->cmade ? w->cmade * 2 : 64;
      while (cap <= i) cap *= 2;
      w->made = sp_xrealloc(w->made, (size_t)cap); w->mod = sp_xrealloc(w->mod, (size_t)cap); w->value = sp_xrealloc(w->value, (size_t)cap);
      memset(w->value + w->cmade, 0, (size_t)(cap - w->cmade));
      memset(w->made + w->cmade, 0, (size_t)(cap - w->cmade)); memset(w->mod + w->cmade, 0, (size_t)(cap - w->cmade));
      w->cmade = cap;
    }
  }
  w->mod[i] |= (unsigned char)mod;
  return i;
}
/* The class or module whose body holds def node d, by name (-1: none, or one the tree does not name), and in *single
   whether d is a singleton method */
static int prog_walk_owner(ProgWalk *w, int d, int *single) {
  const NodeTable *nt = w->c->nt;
  int recv = nt_ref(nt, d, "receiver");
  *single = recv >= 0;
  /* (`def Loader.file` may stand in any body) */
  if (nt_kind(nt, d) == NK_DefNode && recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return -1;
  for (int p = w->parent[d]; p >= 0; p = w->parent[p]) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_block_kind(k) || k == NK_DefNode) return -1;
    if (k == NK_SingletonClassNode) {
      *single = 1;
      if (nt_kind(nt, nt_ref(nt, p, "expression")) != NK_SelfNode) return -1;
    }
    if (nt_is_class_or_mod_kind(k)) {
      const char *leaf = prog_const_leaf(nt, nt_ref(nt, p, "constant_path"));
      return leaf ? prog_walk_class(w, leaf, k == NK_ModuleNode) : -1;
    }
  }
  return -1;
}
static void prog_walk_push(ProgWalk *w, int node, int def, int owner) {
  if (node < 0) return;
  SP_VEC_ENSURE(w->w, w->cw, w->nw + 1, 64);
  w->w[w->nw++] = (ProgWork){ node, def, owner };
}
static void prog_walk_reach(ProgWalk *w, int i) {
  ProgWDef *d = &w->d[i];
  if (d->done) return;
  d->done = 1;
  w->at[d->node] = w->stmt;
  prog_walk_push(w, nt_ref(w->c->nt, d->node, "parameters"), i, d->owner);
  prog_walk_push(w, nt_ref(w->c->nt, d->node, "body"), i, d->owner);
}
/* May def i's method run once its name is called on an object nothing is known of: is there one that has it, an
   instance or, for a class method, the class itself read as a value? */
static int prog_walk_has(const ProgWalk *w, const ProgWDef *d) {
  return d->owner < 0 || w->made[d->owner];
}
static void prog_walk_name(ProgWalk *w, const char *nm) {
  int n = nm ? anh_find(&w->names, nm) : -1;
  if (n < 0 || (w->named[n] & 1)) return;
  w->named[n] |= 1;
  for (int i = w->first[n]; i >= 0; i = w->d[i].next) if (prog_walk_has(w, &w->d[i])) prog_walk_reach(w, i);
}
#define PROG_WALK_BIT(m, i, j, n) (((m)[(size_t)(i) * (size_t)(n) + (size_t)(j) / 8] >> ((j) % 8)) & 1)
/* Is class cls top, or below it? */
static int prog_walk_below(const ProgWalk *w, int cls, int top) { return PROG_WALK_BIT(w->above, cls, top, w->row); }
/* May one object have the methods of both a and b: is a class of the program below both? */
static int prog_walk_related(const ProgWalk *w, int a, int b) { return PROG_WALK_BIT(w->rel, a, b, w->row); }
static void prog_walk_above(ProgWalk *w, int cls, int at) {
  if (PROG_WALK_BIT(w->above, cls, at, w->row)) return;
  w->above[(size_t)cls * (size_t)w->row + (size_t)at / 8] |= (unsigned char)(1 << (at % 8));
  for (int i = 0; i < w->nsup; i++) if (w->sub[i] == at) prog_walk_above(w, cls, w->sup[i]);
}
static void prog_walk_relate(ProgWalk *w) {
  int n = w->classes.n;
  w->row = n / 8 + 1;
  w->above = sp_xcalloc((size_t)n + 1, (size_t)w->row);
  w->rel = sp_xcalloc((size_t)n + 1, (size_t)w->row);
  for (int i = 0; i < n; i++) prog_walk_above(w, i, i);
  for (int i = 0; i < n; i++)
    for (int a = 0; a < n; a++) {
      if (!prog_walk_below(w, i, a)) continue;
      for (int b = 0; b < w->row; b++) w->rel[(size_t)a * (size_t)w->row + (size_t)b] |= w->above[(size_t)i * (size_t)w->row + (size_t)b];
    }
}
/* An instance of class cls may exist, or module cls be mixed into some object, or either be a value itself */
static void prog_walk_make(ProgWalk *w, int cls) {
  if (cls < 0 || w->made[cls]) return;
  w->made[cls] = 1;
  for (int i = 0; i < w->nd; i++)
    if (w->d[i].owner == cls && ((w->d[i].inst && w->d[i].cb) || (w->named[w->d[i].name] & (w->mod[cls] && w->value[cls] ? 3 : 1)))) prog_walk_reach(w, i);
  for (int i = 0; i < w->nsup; i++) if (w->sub[i] == cls) prog_walk_make(w, w->sup[i]);
}
static void prog_walk_make_all(ProgWalk *w) {
  if (w->made_all) return;
  w->made_all = 1;
  for (int i = 0; i < w->classes.n; i++) prog_walk_make(w, i);
}
/* An instance of the class self is, in a class method of owner or its body, or of one below it */
static void prog_walk_make_self(ProgWalk *w, int owner) {
  if (owner < 0 || w->mod[owner]) { prog_walk_make_all(w); return; }
  for (int i = 0; i < w->classes.n; i++) if (!w->made[i] && prog_walk_below(w, i, owner)) prog_walk_make(w, i);
}
/* Does class cls, or one above it, define class method nm itself? */
static int prog_walk_own_class_method(const ProgWalk *w, int cls, const char *nm) {
  int n = cls >= 0 && nm ? anh_find(&w->names, nm) : -1;
  for (int i = n >= 0 ? w->first[n] : -1; i >= 0; i = w->d[i].next)
    if (!w->d[i].inst && w->d[i].owner >= 0 && prog_walk_below(w, cls, w->d[i].owner)) return 1;
  return 0;
}
/* Does constant leaf name a class or module, and nothing else the program gives the name? In *cls the program's, -1
   for a builtin's. */
static int prog_walk_const_class(const ProgWalk *w, const char *leaf, int *cls) {
  *cls = leaf ? anh_find(&w->classes, leaf) : -1;
  return leaf && !anh_has(&w->written, leaf) && (*cls >= 0 || is_builtin_class_name(leaf));
}
/* Method nm is called on class or module cls (prog_walk_const_class): its own class methods and those above it, what a
   module may give it, what every object or class has */
static void prog_walk_class_call(ProgWalk *w, int cls, const char *nm) {
  int n = nm ? anh_find(&w->names, nm) : -1;
  for (int i = n >= 0 ? w->first[n] : -1; i >= 0; i = w->d[i].next) {
    int o = w->d[i].owner;
    const char *on = o >= 0 ? w->classes.key[o] : NULL;
    if (o < 0 || is_object_root(on) || is_module_const_name(on) || is_class_const_name(on) ||
        (w->d[i].inst ? w->mod[o] && w->made[o] : cls >= 0 && prog_walk_below(w, cls, o))) prog_walk_reach(w, i);
  }
}
/* nm is called on self in owner's code, a class method or the body (single) or an instance method: a method an object
   with that code may have, its class's, a relative's, or one of a module it may extend */
static void prog_walk_self_call(ProgWalk *w, int owner, int single, const char *nm) {
  int n = nm && owner >= 0 ? anh_find(&w->names, nm) : -1;
  if (n >= 0) w->named[n] |= 2;
  for (int i = n >= 0 ? w->first[n] : -1; i >= 0; i = w->d[i].next) {
    int o = w->d[i].owner;
    const char *on = o >= 0 ? w->classes.key[o] : NULL;
    if (o < 0 || is_object_root(on) || (w->d[i].inst && w->mod[o] && w->value[o] && w->made[o]) ||
        (single && (is_module_const_name(on) || is_class_const_name(on) || (w->d[i].inst && o == owner))) ||
        (w->d[i].inst == !single && (prog_walk_related(w, owner, o)))) prog_walk_reach(w, i);
  }
}
/* Does builtin method m call, or find, a method by the name it is given? */
static int prog_walk_calls_by_name(const char *m) {
  static const char *const DYN[] = { "send", "__send__", "public_send", "method", "public_method", "singleton_method",
    "instance_method", "public_instance_method", "alias_method", "try", "try!", "enum_for", "to_enum", NULL };
  for (int i = 0; m && DYN[i]; i++) if (sp_streq(m, DYN[i])) return 1;
  return 0;
}
/* May literal node id, a String or a Symbol, name a method some code then calls? A String handed to a call that takes a
   method's name (one made into a Symbol, or sent by way of a variable, is a name the program makes); a Symbol anywhere
   but in a declaration of the method, or a question about it. */
static int prog_walk_literal_names(const ProgWalk *w, int id) {
  static const char *const DECL[] = { "attr", "attr_reader", "attr_writer", "attr_accessor", "ruby2_keywords", "define_method",
    "define_singleton_method", "undef_method", "remove_method", "private_constant", "public_constant", "respond_to?",
    "method_defined?", "public_method_defined?", "private_method_defined?", "protected_method_defined?",
    "instance_variable_get", "instance_variable_set", "instance_variable_defined?", NULL };
  const NodeTable *nt = w->c->nt;
  int a = w->parent[id], call = a >= 0 && nt_kind(nt, a) == NK_ArgumentsNode ? w->parent[a] : -1;
  const char *m = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
  if (nt_kind(nt, id) == NK_SymbolNode) {
    if (!m) return 1;
    if (nt_ref(nt, call, "receiver") < 0 && visibility_of_name(m)) return 0;
    if (nt_ref(nt, call, "receiver") < 0 && (sp_streq(m, "module_function") || sp_streq(m, "private_class_method") ||
        sp_streq(m, "public_class_method"))) return 0;
    for (int i = 0; DECL[i]; i++) if (sp_streq(m, DECL[i])) return 0;
    return 1;
  }
  return m && (prog_walk_calls_by_name(m) || sp_streq(m, "inject") || sp_streq(m, "reduce") || !strncmp(m, "def_", 4) ||
               strstr(m, "delegate"));
}
/* ...answer the names of methods */
static int prog_walk_lists_names(const char *m) {
  static const char *const LIST[] = { "instance_methods", "public_instance_methods", "private_instance_methods",
    "protected_instance_methods", "methods", "public_methods", "private_methods", "protected_methods",
    "singleton_methods", NULL };
  for (int i = 0; m && LIST[i]; i++) if (sp_streq(m, LIST[i])) return 1;
  return 0;
}
/* ...run a text */
static int prog_walk_evals(const char *m) {
  return m && (sp_streq(m, "eval") || sp_streq(m, "instance_eval") || sp_streq(m, "class_eval") || sp_streq(m, "module_eval"));
}
/* Does builtin method m run a block with its receiver as self? */
static int prog_walk_runs_as_self(const char *m) {
  static const char *const E[] = { "instance_eval", "class_eval", "module_eval", "instance_exec", "class_exec", "module_exec",
    "define_singleton_method", NULL };
  for (int i = 0; m && E[i]; i++) if (sp_streq(m, E[i])) return 1;
  return 0;
}
/* The hooks named hook of the classes and modules args name (all of them where one is no constant) */
static void prog_walk_hook(ProgWalk *w, const char *hook, const int *av, int an) {
  const NodeTable *nt = w->c->nt;
  int n = anh_find(&w->names, hook);
  for (int i = n >= 0 ? w->first[n] : -1; i >= 0; i = w->d[i].next) {
    int hit = w->d[i].inst || w->d[i].owner < 0;
    for (int j = 0; j < an && !hit; j++) {
      const char *leaf = prog_const_leaf(nt, av[j]);
      int cls = leaf ? anh_find(&w->classes, leaf) : -1;
      hit = cls < 0 || prog_walk_below(w, cls, w->d[i].owner);
    }
    if (hit) prog_walk_reach(w, i);
  }
}
/* ...of those the mixin call m of the modules args name runs; every module's with no args */
static void prog_walk_mixin(ProgWalk *w, const char *m, const int *av, int an) {
  static const char *const H[][2] = { { "included", "append_features" }, { "extended", "extend_object" }, { "prepended", "prepend_features" } };
  const char *const *h = H[sp_streq(m, "include") ? 0 : sp_streq(m, "extend") ? 1 : 2];
  for (int i = 0; i < 2; i++) {
    if (an) prog_walk_hook(w, h[i], av, an);
    else prog_walk_name(w, h[i]);
  }
}
/* The callbacks only a library that stores objects runs */
static const char *const PROG_WALK_STORED[] = { "_load", "_dump", "marshal_load", "marshal_dump", "init_with", "encode_with", "to_json",
  "json_create", NULL };
static int prog_walk_is_stored(const char *m) {
  for (int i = 0; m && PROG_WALK_STORED[i]; i++) if (sp_streq(m, PROG_WALK_STORED[i])) return 1;
  return 0;
}
/* Constant leaf is read as a value */
static void prog_walk_const(ProgWalk *w, const char *leaf) {
  static const char *const MAKES[] = { "Marshal", "YAML", "Psych", "ObjectSpace", "JSON", NULL };
  if (!leaf) return;
  prog_walk_make(w, anh_find(&w->classes, leaf));
  for (int i = 0; MAKES[i]; i++) if (sp_streq(leaf, MAKES[i])) {
    prog_walk_make_all(w);
    w->made_name = 1;
    for (int j = 0; PROG_WALK_STORED[j]; j++) prog_walk_name(w, PROG_WALK_STORED[j]);
  }
}
/* The constant node id gives a lambda, or NULL */
static const char *prog_walk_lambda_const(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if ((k != NK_ConstantWriteNode && k != NK_ConstantPathWriteNode) || nt_kind(nt, nt_ref(nt, id, "value")) != NK_LambdaNode) return NULL;
  return k == NK_ConstantWriteNode ? nt_str(nt, id, "name") : prog_const_leaf(nt, nt_ref(nt, id, "target"));
}
static void prog_walk_lambda(ProgWalk *w, const char *leaf) {
  int i = leaf ? anh_find(&w->lams, leaf) : -1;
  if (i < 0 || w->lam[i] < 0) return;
  int l = w->lam[i];
  w->lam[i] = -1;
  prog_walk_push(w, l, -1, -1);
}
static void prog_walk_reflects(ProgWalk *w) {
  prog_walk_make_all(w);
  w->made_name = 1;
  for (int i = 0; i < w->lams.n; i++) if (w->lam[i] >= 0) { prog_walk_push(w, w->lam[i], -1, -1); w->lam[i] = -1; }
}
/* The block parameter of def i, read by its own name */
static int prog_walk_own_block(const ProgWalk *w, int i, int read) {
  const NodeTable *nt = w->c->nt;
  if (i < 0 || nt_kind(nt, read) != NK_LocalVariableReadNode) return 0;
  int b = nt_ref(nt, nt_ref(nt, w->d[i].node, "parameters"), "block");
  const char *bn = b >= 0 ? nt_str(nt, b, "name") : NULL;
  if (!bn || !sp_streq(bn, nt_str(nt, read, "name"))) return 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, x) if (sp_streq(nt_str(nt, x, "name"), bn)) return 0;
  return 1;
}
static void prog_walk_file(ProgWalk *w, int f) {
  if (f <= 0 || f >= nt_nroots(w->c->nt) || w->file_done[f]) return;
  w->file_done[f] = 1;
  prog_walk_push(w, nt_root(w->c->nt, f), -1, -1);
}
static void prog_walk_node(ProgWalk *w, int id, int def, int owner, int in_block);
static void prog_walk_call(ProgWalk *w, int id, int def, int owner, int in_block) {
  const NodeTable *nt = w->c->nt;
  const char *m = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), an = 0;
  const int *av = nt_call_args(nt, id, &an);
  const char *rl = recv >= 0 ? prog_const_leaf(nt, recv) : NULL;
  if (!m) { w->all = 1; return; }
  if (sp_streq(m, "new") || sp_streq(m, "allocate")) {
    int rk_self = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
    int self_class = recv >= 0 && nt_kind(nt, recv) == NK_CallNode && nt_name_is(nt, recv, SYM_CLASS) &&
                     (nt_ref(nt, recv, "receiver") < 0 || nt_kind(nt, nt_ref(nt, recv, "receiver")) == NK_SelfNode);
    /* (the receiver may be Class where it is no class the program names, nor self's) */
    int known = rl && !anh_has(&w->written, rl) && !is_class_const_name(rl) && (anh_find(&w->classes, rl) >= 0 || is_builtin_class_name(rl));
    if (rl ? !known : !rk_self && !self_class) prog_walk_hook(w, "inherited", av, an);
    if (rl) prog_walk_const(w, rl);
    else if ((rk_self || self_class) && !in_block) prog_walk_make_self(w, owner);
    else prog_walk_make_all(w);
  }
  else if (rl && (anh_has(&w->written, rl) || !prog_walk_own_class_method(w, anh_find(&w->classes, rl), m))) prog_walk_const(w, rl);
  /* (a module's own functions: `module_function`, `extend self`) */
  if (sp_streq(m, "module_function") || (sp_streq(m, "extend") && an > 0 && nt_kind(nt, av[0]) == NK_SelfNode)) prog_walk_make(w, owner);
  if (is_mixin_call(m)) prog_walk_mixin(w, m, av, an);
  if (is_constant_or_object_reflection(m) || sp_streq(m, "subclasses") || sp_streq(m, "descendants")) prog_walk_reflects(w);
  if (sp_streq(m, "binding") || (prog_walk_evals(m) && an > 0)) w->all = 1;
  if (is_symbol_conversion(m) || prog_walk_lists_names(m)) w->made_name = 1;
  int computed = 0;
  for (int i = 0; i < an && i < (sp_streq(m, "alias_method") ? 2 : 1); i++) computed |= !nt_is_str_or_sym_kind(nt_kind(nt, av[i]));
  if (prog_walk_calls_by_name(m) && computed) w->all = 1;
  if ((sp_streq(m, "inject") || sp_streq(m, "reduce")) && an > 0 && nt_ref(nt, id, "block") < 0 &&
      !nt_is_str_or_sym_kind(nt_kind(nt, av[an - 1]))) w->all = 1;
}
/* A hook a mixin or a subclass runs, asked at each (prog_walk_hook) */
static int prog_walk_is_hook(const char *m) {
  static const char *const H[] = { "inherited", "included", "append_features", "extended", "extend_object", "prepended",
    "prepend_features", NULL };
  for (int i = 0; m && H[i]; i++) if (sp_streq(m, H[i])) return 1;
  return 0;
}
/* Is constant node id an argument of a bare `include` or `prepend`? */
static int prog_walk_included(const ProgWalk *w, int id) {
  const NodeTable *nt = w->c->nt;
  int a = w->parent[id], call = a >= 0 && nt_kind(nt, a) == NK_ArgumentsNode ? w->parent[a] : -1;
  const char *m = call >= 0 && nt_kind(nt, call) == NK_CallNode && nt_ref(nt, call, "receiver") < 0 ? nt_str(nt, call, "name") : NULL;
  return m && is_mixin_call(m) && !sp_streq(m, "extend");
}
/* The code under node id runs: in def (-1: none) of class or module owner */
static void prog_walk_node(ProgWalk *w, int id, int def, int owner, int in_block) {
  const NodeTable *nt = w->c->nt;
  if (id < 0 || w->all) return;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NilNode) return;   /* (code dropped in place keeps its fields) */
  if (k == NK_DefNode) {
    if (nt_kind(nt, nt_ref(nt, id, "receiver")) != NK_SelfNode) prog_walk_node(w, nt_ref(nt, id, "receiver"), def, owner, in_block);
    /* (a callback of an object that may exist already: main, a builtin's, one of a class the tree does not name) */
    for (int n = anh_find(&w->names, nt_str(nt, id, "name")), i = n >= 0 ? w->first[n] : -1; i >= 0; i = w->d[i].next)
      if (w->d[i].node == id && w->d[i].cb && (w->d[i].owner < 0 || (w->d[i].inst && w->made[w->d[i].owner]))) prog_walk_reach(w, i);
    return;
  }
  if (k == NK_LoadNode) {
    if (prog_load_open(nt, id)) { w->all = 1; return; }
    int nc = prog_load_ncand(nt, id);
    for (int i = 0; i < (nc ? nc : 1); i++) {
      int f = nc ? prog_load_cand(nt, id, i) : (int)nt_int(nt, id, "target_file", -1), by = f > 0 ? prog_load_by(w->c, f) : -1;
      if (by >= 0 && w->pos[by] >= 0 && w->pos[by] <= w->k) continue;   /* (it has run, or runs next) */
      prog_walk_file(w, f);
    }
    return;
  }
  if (nt_is_class_or_mod_kind(k)) {
    const char *leaf = prog_const_leaf(nt, nt_ref(nt, id, "constant_path"));
    int cls = leaf ? anh_find(&w->classes, leaf) : -1, sup = k == NK_ClassNode ? nt_ref(nt, id, "superclass") : -1;
    if (sup >= 0) {
      if (!prog_const_leaf(nt, sup)) prog_walk_node(w, sup, def, owner, in_block);
      prog_walk_hook(w, "inherited", &sup, 1);
    }
    /* (a class's own callbacks, `def self.method_missing`, once its body runs) */
    for (int i = 0; cls >= 0 && i < w->nd; i++)
      if (!w->d[i].inst && w->d[i].cb && !w->d[i].done && w->d[i].owner >= 0 && prog_walk_below(w, cls, w->d[i].owner)) prog_walk_reach(w, i);
    prog_walk_node(w, nt_ref(nt, id, "body"), -1, cls, 0);
    return;
  }
  if (prog_walk_lambda_const(nt, id)) {
    int i = anh_find(&w->lams, prog_walk_lambda_const(nt, id));
    if (i >= 0 && w->lam[i] == nt_ref(nt, id, "value")) return;
  }
  if (k == NK_SingletonClassNode) {   /* (`class << self` reads no self) */
    int e = nt_ref(nt, id, "expression");
    if (nt_kind(nt, e) != NK_SelfNode) prog_walk_node(w, e, def, owner, in_block);
    prog_walk_node(w, nt_ref(nt, id, "body"), def, owner, in_block);
    return;
  }
  if (nt_is_const_ref_kind(k)) {
    const char *leaf = nt_str(nt, id, "name");
    int p = w->parent[id];
    /* (a module a class's body includes is in an object once the class has one) */
    if (owner >= 0 && def < 0 && !in_block && !w->made[owner] && prog_walk_included(w, id) && anh_find(&w->classes, leaf) >= 0) return;
    int recv = p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id;   /* (asked at the call) */
    int path = p >= 0 && nt_kind(nt, p) == NK_ConstantPathNode;
    if (!recv && !path) prog_walk_const(w, leaf);
    prog_walk_lambda(w, leaf);
    if (k == NK_ConstantPathNode) prog_walk_node(w, nt_ref(nt, id, "parent"), def, owner, in_block);
    return;
  }
  if (k == NK_CallNode) prog_walk_call(w, id, def, owner, in_block);
  if (nt_is_op_write_kind(k) && nt_ref(nt, id, "receiver") >= 0) {   /* (its receiver is no value only) */
    const char *rl = prog_const_leaf(nt, nt_ref(nt, id, "receiver"));
    if (rl) prog_walk_const(w, rl);
  }
  if (k == NK_InterpolatedSymbolNode) w->made_name = 1;
  if (k == NK_SymbolNode || (k == NK_StringNode && prog_walk_literal_names(w, id))) {
    const char *s = nt_str(nt, id, k == NK_SymbolNode ? "value" : "content");
    if (prog_walk_calls_by_name(s) || prog_walk_evals(s) || (s && sp_streq(s, "binding"))) w->all = 1;
    if (prog_walk_lists_names(s) || is_symbol_conversion(s)) w->made_name = 1;
    if (s && (sp_streq(s, "new") || sp_streq(s, "allocate"))) { prog_walk_make_all(w); prog_walk_name(w, "inherited"); }
    if (s && is_mixin_call(s)) prog_walk_mixin(w, s, NULL, 0);
  }
  if (k == NK_BlockArgumentNode) {
    int e = nt_ref(nt, id, "expression");
    if (e >= 0 && nt_kind(nt, e) != NK_SymbolNode && nt_kind(nt, e) != NK_LambdaNode && !prog_walk_own_block(w, def, e)) w->takes_name = 1;
  }
  if (k == NK_SuperNode || k == NK_ForwardingSuperNode) {
    const char *dn = def >= 0 ? nt_str(nt, w->d[def].node, "name") : NULL;
    if (!dn) w->all = 1;
    prog_walk_name(w, dn);
    if (def >= 0) prog_walk_self_call(w, owner, !w->d[def].inst, dn);
    if (dn && (sp_streq(dn, "new") || sp_streq(dn, "allocate"))) prog_walk_make_self(w, in_block ? -1 : owner);
  }
  int on_class = 0, rcls = -1, on_self = owner >= 0 && (def < 0 || !w->d[def].inst);   /* (self is the class) */
  if (k == NK_SelfNode && on_self) {
    int p = w->parent[id];
    if (!(p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id)) prog_walk_make_self(w, owner);
  }
  int self_call = owner >= 0 && (k == NK_CallNode || nt_is_op_write_kind(k)) &&
                  (nt_ref(nt, id, "receiver") < 0 || nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_SelfNode);
  if (self_call)
    for (int j = 0, n = nt_num_strs(nt, id); j < n; j++) prog_walk_self_call(w, owner, on_self, nt_str_val_at(nt, id, j));
  if (self_call && on_self && k == NK_CallNode && prog_walk_runs_as_self(nt_str(nt, id, "name"))) prog_walk_make_self(w, owner);
  /* (a block may run with another self, and a module's code in an object that extends it) */
  self_call = self_call && !in_block && !(w->mod[owner] && w->value[owner]);
  if (k == NK_CallNode && nt_ref(nt, id, "receiver") >= 0 &&
      prog_walk_const_class(w, prog_const_leaf(nt, nt_ref(nt, id, "receiver")), &rcls)) {
    on_class = 1;
    prog_walk_class_call(w, rcls, nt_str(nt, id, "name"));
  }
  if (!nt_is_lvar_kind(k) && !nt_is_param_kind(k) && k != NK_BlockLocalVariableNode && !(nt_kind_traits(k) & (NTK_CONST | NTK_CPATH)) &&
      ((k != NK_StringNode && k != NK_SymbolNode) || prog_walk_literal_names(w, id)) &&
      /* (a Symbol alone in a class body is the value a def left there) */
      !(k == NK_SymbolNode && def < 0 && !in_block && w->parent[id] >= 0 && nt_kind(nt, w->parent[id]) == NK_StatementsNode))
    for (int j = 0, n = nt_num_strs(nt, id); j < n; j++) {
      const char *key = nt_str_key_at(nt, id, j);
      if ((on_class && sp_streq(key, "name")) || self_call) continue;
      if (!sp_streq(key, "wname") && !sp_streq(key, "locals")) prog_walk_name(w, nt_str_val_at(nt, id, j));
    }
  if (nt_implied_possible(nt, id)) {
    NtImplied im[16];
    int n = nt_implied_calls(nt, id, im, 16);
    for (int j = 0; j < n && j < 16; j++) prog_walk_name(w, im[j].name);
  }
  if (w->made_name && w->takes_name) w->all = 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, id); nt_child_next(nt, &ci, &ch); )
    if (ch >= 0) prog_walk_node(w, ch, def, owner, in_block || nt_is_block_kind(k));
}
/* The top-level statement of the order seq[0..sn) that first may run each def's body, into at[def's node], -1 for one
   no statement reaches; *all: the statement from which any may run, -1 none */
static int *prog_walk_program(Compiler *c, const int *parent, const int *pos, const int *seq, int sn, int *all) {
  const NodeTable *nt = c->nt;
  ProgWalk w = { .c = c, .parent = parent, .pos = pos, .stmt = -1 };
  w.at = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
  for (int i = 0; i < nt->count; i++) w.at[i] = -1;
  w.file_done = sp_xcalloc((size_t)nt_nroots(nt) + 1, 1);
  int cfirst = 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *nm = nt_str(nt, d, "name");
    int single = 0, owner = prog_walk_owner(&w, d, &single);
    if (!nm) continue;
    int n = anh_find(&w.names, nm);
    if (n < 0) { anh_add(&w.names, nm); n = w.names.n - 1; SP_VEC_ENSURE(w.first, cfirst, n + 1, 64); w.first[n] = -1; }
    /* (an operator too: Array#sum adds with the elements' own `+`) */
    unsigned char cb = !prog_walk_is_hook(nm) && !prog_walk_is_stored(nm) &&
                       (pum_name_is_implicit_callback(nm) || (!single && !isalpha((unsigned char)nm[0]) && nm[0] != '_'));
    SP_VEC_ENSURE(w.d, w.cd, w.nd + 1, 64);
    w.d[w.nd] = (ProgWDef){ d, n, owner, w.first[n], (unsigned char)!single, cb, 0 };
    w.first[n] = w.nd++;
  }
  w.named = sp_xcalloc((size_t)w.names.n + 1, 1);
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    const char *a = prog_const_leaf(nt, nt_ref(nt, k, "constant_path")), *b = prog_const_leaf(nt, nt_ref(nt, k, "superclass"));
    int ca = a ? prog_walk_class(&w, a, 0) : -1, cb = b ? prog_walk_class(&w, b, 0) : -1;
    if (ca < 0 || cb < 0) continue;
    SP_VEC_ENSURE(w.sub, w.csup, w.nsup + 1, 64);
    SP_VEC_ENSURE(w.sup, w.csup2, w.nsup + 1, 64);
    w.sub[w.nsup] = ca; w.sup[w.nsup++] = cb;
  }
  for (int pass = 0; pass < 2; pass++)
    NT_FOREACH_KIND(nt, pass ? NK_ConstantPathNode : NK_ConstantReadNode, k) {
      const char *b = nt_str(nt, k, "name");
      int single = 0, ca = b ? prog_walk_owner(&w, k, &single) : -1, p = parent[k];
      if (ca < 0 || single || !prog_walk_included(&w, k)) {
        /* (not a header's, a path's scope or a receiver) */
        int m = b ? anh_find(&w.classes, b) : -1;
        if (m >= 0 && !(p >= 0 && (nt_is_class_or_mod_kind(nt_kind(nt, p)) || nt_kind(nt, p) == NK_ConstantPathNode ||
                                   (nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == k)))) w.value[m] = 1;
        continue;
      }
      int cb = prog_walk_class(&w, b, 1);
      SP_VEC_ENSURE(w.sub, w.csup, w.nsup + 1, 64);
      SP_VEC_ENSURE(w.sup, w.csup2, w.nsup + 1, 64);
      w.sub[w.nsup] = ca; w.sup[w.nsup++] = cb;
    }
  for (int pass = 0; pass < 2; pass++)
    NT_FOREACH_KIND(nt, pass ? NK_ConstantPathWriteNode : NK_ConstantWriteNode, k) {
      const char *nm = prog_walk_lambda_const(nt, k), *wn = pass ? prog_const_leaf(nt, nt_ref(nt, k, "target")) : nt_str(nt, k, "name");
      if (wn && !anh_has(&w.written, wn)) anh_add(&w.written, wn);
      if (!nm || anh_has(&w.lams, nm)) continue;   /* (a second of the name runs where it stands) */
      anh_add(&w.lams, nm);
      SP_VEC_ENSURE(w.lam, w.clam, w.lams.n, 8);
      w.lam[w.lams.n - 1] = nt_ref(nt, k, "value");
    }
  for (int i = 0; i < w.classes.n; i++) {   /* (a builtin's instances are there before the program) */
    const char *cn = w.classes.key[i];
    w.made[i] = (unsigned char)(is_builtin_class_name(cn) || is_object_root(cn) || sp_streq(cn, "Comparable") || sp_streq(cn, "Enumerable"));
  }
  prog_walk_relate(&w);
  *all = -1;
  for (int k = 0; k < sn && !w.all; k++) {
    w.k = k; w.stmt = seq[k];
    prog_walk_push(&w, seq[k], -1, -1);
    while (w.nw > 0 && !w.all) { ProgWork x = w.w[--w.nw]; prog_walk_node(&w, x.node, x.def, x.owner, 0); }
    if (w.all) *all = seq[k];
  }
  anh_free(&w.names); anh_free(&w.classes); anh_free(&w.lams); anh_free(&w.written);
  free(w.first); free(w.named); free(w.d); free(w.made); free(w.mod); free(w.value); free(w.above); free(w.rel);
  free(w.sub); free(w.sup); free(w.lam); free(w.w); free(w.file_done);
  return w.at;
}

/* The loads whose path is computed, with what bounds the first run of each (prog_cand_first) */
typedef struct {
  ProgCandLoad *v; int n, cap;
  ANameHash named; int *makers, nmakers;
  ProgFirstRun fr; ProgEarliestCtx ec;
  int *at, all;   /* where a def's body first runs (prog_walk_program), NULL before it is asked */
} ProgCands;
static void prog_cands_init(Compiler *c, const unsigned char *seen, ProgCands *q) {
  const NodeTable *nt = c->nt;
  const int *parent = comp_parent_map(c);
  memset(q, 0, sizeof *q);
  int names = -1;   /* program_called_names, once a load in a method asks */
  q->nmakers = -2;   /* program_name_makers, when names is 0 */
  NT_FOREACH_KIND(nt, NK_LoadNode, id) {
    int nc = prog_load_ncand(nt, id), open = prog_load_open(nt, id);
    if (!seen[id] || (!nc && !open)) continue;
    /* (not one in an instance method of a class no object of which is
       ever made: it never runs, tzinfo's RubyDataSource#require_data
       without tzinfo-data) */
    if (prog_load_in_unmade_class(nt, parent, id)) continue;
    /* (nor one in a method the program never names, which nothing calls:
       a plugin loader no code of the program runs) */
    int def = -1;
    for (int p = parent[id], d = 0; p >= 0 && d < 256 && def < 0; p = parent[p], d++)
      if (nt_kind(nt, p) == NK_DefNode) def = p;
    if (def >= 0) {
      if (names < 0) names = program_called_names(c, &q->named);
      if (names && def_never_named(c, &q->named, def)) continue;
      if (!names && q->nmakers == -2) q->nmakers = program_name_makers(c, &q->makers);
      if (!names && q->nmakers < 0) def = -1;
    }
    SP_VEC_ENSURE(q->v, q->cap, q->n + 1, 8);
    q->v[q->n++] = (ProgCandLoad){ id, prog_file_of(nt, id), prog_top_stmt_of(c, parent, id), nc, open, def, def >= 0 && !names };
  }
  q->fr = (ProgFirstRun){ .c = c, .parent = parent, .seen = seen, .named = names == 0 ? NULL : &q->named };
  q->ec.n = nt_nroots(nt);
}
static void prog_cands_free(ProgCands *q) {
  prog_earliest_free(&q->ec);
  free(q->makers);
  anh_free(&q->named);
  for (int i = 0; i < q->fr.nm; i++) { free(q->fr.m[i].top); free(q->fr.m[i].file); free(q->fr.m[i].def); }
  free(q->fr.m);
  free(q->v);
  free(q->at);
}
/* The order (pos) changed: what the files' first runs were found from it is asked again */
static void prog_cands_reorder(ProgCands *q) {
  if (!q->ec.built) return;
  memset(q->ec.memo_state, 0, (size_t)q->ec.n);
  memset(q->ec.own, 0, sizeof(int) * (size_t)q->ec.n);
}
/* The earliest position in the order at which q's load ci can run, -1 where none bounds it */
static int prog_cand_first(ProgCands *q, const int *pos, int ci) {
  const ProgCandLoad *l = &q->v[ci];
  int sp = l->ts >= 0 ? pos[l->ts] : -1;
  if (sp < 0) {
    if (!q->ec.built) prog_earliest_init(&q->ec, q->fr.c, q->fr.parent, q->fr.seen);
    sp = prog_file_first(&q->ec, pos, l->from);
  }
  /* (one in a method runs no earlier than the method's first call:
     `Loader.load_named(path)` after the program's own requires leaves
     them their places) */
  if (sp >= 0 && l->def >= 0) {
    int first = prog_first_run(&q->fr, &q->ec, pos, nt_str(q->fr.c->nt, l->def, "name"), sp, INT_MAX);
    /* (or after a name made at run time can first reach it) */
    if (l->dyn && first >= 0) {
      int m = prog_makers_first(&q->fr, &q->ec, pos, q->makers, q->nmakers, sp);
      first = m < 0 ? -1 : m < first ? m : first;
    }
    if (first > sp) sp = first;
  }
  if (q->at && l->def >= 0) {
    int s = q->at[l->def], at = s < 0 ? INT_MAX : pos[s], any = q->all < 0 ? INT_MAX : pos[q->all];
    if (any < at) at = any;
    if (at > sp) sp = at;
  }
  return sp;
}
/* Does each load of q whose path is computed from a known set that holds file f run after top-level statement
   stmt? (An open one's files are asked of prog_open_may_run_first.) */
static int prog_cands_run_after(ProgCands *q, const int *pos, int f, int stmt) {
  const NodeTable *nt = q->fr.c->nt;
  if (!pos || stmt < 0 || pos[stmt] < 0) return 0;
  for (int ci = 0; ci < q->n; ci++) {
    int names = 0;
    for (int k = 0; k < q->v[ci].nc && !names; k++) names = prog_load_cand(nt, q->v[ci].id, k) == f;
    if (names && prog_cand_first(q, pos, ci) <= pos[stmt]) return 0;
  }
  return 1;
}

static void prog_unplace_candidates(Compiler *c, ProgCands *q, const unsigned char *live) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = nt_nroots(nt);
  int *pos = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
  if (!pos) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int i = 0; i < nt->count; i++) pos[i] = -1;
  for (int again = 1; again; ) {
    int sn = 0, *seq = prog_top_seq(c, &sn, NULL);
    for (int k = 0; k < sn; k++) pos[seq[k]] = k;
    again = 0;
    for (int f = 1; f < n; f++) {   /* a require that is no statement of the order places nothing */
      int l = prog_load_by(c, f);
      if (l >= 0 && pos[l] < 0) { nt_node_set_int(nt, nt_root(nt, f), "load_by", -1); again = 1; }
    }
    prog_cands_reorder(q);
    int in_def = 0;
    for (int ci = 0; ci < q->n; ci++) in_def |= q->v[ci].def >= 0;
    free(q->at);
    q->at = in_def ? prog_walk_program(c, q->fr.parent, pos, seq, sn, &q->all) : NULL;
    for (int ci = 0; ci < q->n; ci++) {
      int id = q->v[ci].id, nc = q->v[ci].nc, open = q->v[ci].open, sp = prog_cand_first(q, pos, ci);
      for (int k = 0; k < (open ? n - 1 : nc); k++) {
        int f = open ? k + 1 : prog_load_cand(nt, id, k), l = f > 0 && f < n && (open ? live[f] : 1) ? prog_load_by(c, f) : -1;
        if (l >= 0 && (sp < 0 || pos[l] > sp)) { nt_node_set_int(nt, nt_root(nt, f), "load_by", -1); again = 1; }
      }
    }
    /* (the order is settled: the statement each open load runs no earlier than, for the load record's order of the
       files it may load, elab_req_cache_ensure) */
    for (int ci = 0; !again && ci < q->n; ci++) {
      int sp = q->v[ci].open ? prog_cand_first(q, pos, ci) : -1;
      if (q->v[ci].open) nt_node_set_int(nt, q->v[ci].id, "runs_from", sp >= 0 && sp < sn ? seq[sp] : -1);
    }
    if (again) for (int k = 0; k < sn; k++) pos[seq[k]] = -1;
    free(seq);
  }
  free(pos);
}

/* See analyze.h. */
int prog_node_in_dropped_file(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0) return 0;
  int f = prog_file_of(nt, node);
  return f > 0 && nt_int(nt, nt_root(nt, f), "file_dropped", 0) != 0;
}

/* Climb top-level statements *a and *b, each through the require its file is placed at (load_stmt), to the first
   file that holds both: 0 where none does within the loads placed so far. */
static int prog_stmt_meet(const Compiler *c, int *a, int *b) {
  const NodeTable *nt = c->nt;
  for (int ha = 0, xa = *a; xa >= 0 && ha < 64; ha++) {
    int fa = prog_file_of(nt, xa);
    for (int hb = 0, xb = *b; xb >= 0 && hb < 64; hb++) {
      if (prog_file_of(nt, xb) == fa) { *a = xa; *b = xb; return 1; }
      int fb = prog_file_of(nt, xb);
      xb = fb > 0 ? (int)nt_int(nt, nt_root(nt, fb), "load_stmt", -1) : -1;
    }
    xa = fa > 0 ? (int)nt_int(nt, nt_root(nt, fa), "load_stmt", -1) : -1;
  }
  return 0;
}

/* May a require whose path only the run knows (an open one, prog_load_open), which may name any file, run
   file f's top level before the site under top-level statement S does? Not one that is a statement of f's own
   (f is loaded before any of them runs), nor one in a file only f's top level loads (at any depth, by the
   loads placed so far); any other runs no earlier than the top-level statement T holding it, so not before S
   when both are in the order and T comes after S, compared in the first file that holds both (prog_stmt_meet; in
   one statement it may run ahead of the site). Otherwise it may: f keeps its own region. Asked of the
   loads the program runs (seen). */
typedef struct { int file, top_stmt, cand; } ProgOpenLoad;

static int prog_open_may_run_first(const Compiler *c, ProgCands *q, const ProgOpenLoad *opens, int nopens, const int *pos,
                                   const int *seq, int sn, int f, int S) {
  const NodeTable *nt = c->nt;
  for (int i = 0; i < nopens; i++) {
    int g = opens[i].file;
    if (g == f) continue;
    int through = 0;
    for (int x = g; x > 0 && !through; ) {
      int by = prog_load_by(c, x);
      if (by < 0) break;
      x = prog_file_of(nt, by);
      through = x == f;
    }
    if (through) continue;
    int T = opens[i].top_stmt, U = S;
    /* (one in a method: the statement from which the method may first run) */
    int first = pos && opens[i].cand >= 0 && q->v[opens[i].cand].def >= 0 ? prog_cand_first(q, pos, opens[i].cand) : -1;
    if (first >= sn) continue;
    if (first >= 0) T = seq[first];
    /* (a file placed at a require runs within that require's statement, load_stmt, wherever the order lists its own
       statements: the two are compared in the first file that holds both, each climbed to its statement there) */
    if (T >= 0 && U >= 0 && !prog_stmt_meet(c, &T, &U)) return 1;
    if (T < 0 || U < 0 || T == U || !pos || pos[T] < 0 || pos[U] < 0 || pos[T] < pos[U]) return 1;
  }
  return 0;
}

void prog_settle_files(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = nt_nroots(nt);
  prog_note_rescues(c);
  unsigned char *seen = sp_xcalloc((size_t)nt->count + 1, 1), *live = sp_xcalloc((size_t)n, 1), *ok = sp_xcalloc((size_t)n, 1);
  int *nsite = sp_xcalloc((size_t)n, sizeof(int)), *site = sp_xcalloc((size_t)n, sizeof(int)), *at = sp_xcalloc((size_t)n, sizeof(int));
  prog_reach(c, seen, live);
  prog_warn_missing(c, seen);
  if (n < 2) { free(seen); free(live); free(ok); free(nsite); free(site); free(at); return; }
  int *nnest = sp_xcalloc((size_t)n, sizeof(int)), *nest_site = sp_xcalloc((size_t)n, sizeof(int)), *nest_at = sp_xcalloc((size_t)n, sizeof(int));
  unsigned char *nest_sure = sp_xcalloc((size_t)n, 1), *spoil = sp_xcalloc((size_t)n, 1);
  int *first_site = sp_xmalloc(sizeof(int) * (size_t)n), *first_at = sp_xmalloc(sizeof(int) * (size_t)n);
  for (int f = 0; f < n; f++) first_site[f] = first_at[f] = -1;
  ProgSites q = { c, -1, n, 0, nsite, site, at, ok, nnest, nest_site, nest_at, nest_sure, spoil, NULL, NULL, 0, 0, NULL, NULL, 0, 0, NULL,
                  first_site, first_at };
  for (int f = 0; f < n; f++) {
    int st = prog_root_stmts(c, f), m = 0;
    const int *v = st >= 0 && live[f] ? nt_arr(nt, st, "body", &m) : NULL;
    for (int k = 0; k < m; k++) { q.stmt = v[k]; elab_load_sites(c, v[k], prog_site_note, &q); }
  }
  /* (an open require, one whose path only the run knows, may run a file first: asked of each file as it is
     placed, prog_open_may_run_first, where the file's own statements, and those of the files it loads, cannot) */
  const int *parent = comp_parent_map(c);
  ProgCands cands;
  prog_cands_init(c, seen, &cands);
  prog_unplace_candidates(c, &cands, live);
  int sn = 0, *seq = q.ntop ? prog_top_seq(c, &sn, NULL) : NULL, *pos = NULL;
  if (seq) {
    pos = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
    for (int i = 0; i < nt->count; i++) pos[i] = -1;
    for (int k = 0; k < sn; k++) pos[seq[k]] = k;
  }
  for (int f = 1; f < n; f++) {
    int st = live[f] ? -1 : prog_root_stmts(c, f);
    if (st >= 0) { nt_node_set_arr(nt, st, "body", NULL, 0); nt_node_set_int(nt, nt_root(nt, f), "file_dropped", 1); }
  }
  /* Each file the parse did not place, at the require that loads it, where one does (see above): at its one
     require; at its one nested require, which surely runs, when its top-level `require` statements all come
     after it; at the first of its requires when every one of them is nested in the same top-level statement,
     where the walk reaches each (the branches of an `if`, one in a block: whichever runs first loads it, the
     others load nothing, all inside that statement, as a lone nested require loads it inside its own); or,
     with several requires, each a top-level `require` statement or one nested in a statement that runs after
     the first of those, at that first one -- once every one of them is in the order (`pos`: a statement of a
     placed file). Not where an open require may run it first (prog_open_may_run_first). Placing a file puts
     its statements in the order, so the files settle in rounds (the program and a package it requires both
     require another package; an open require in a file placed in one round is ordered in the next). */
  ProgOpenLoad *opens = NULL;
  int nopens = 0, capopens = 0;
  if (q.open) {
    NT_FOREACH_KIND(nt, NK_LoadNode, o) {
      if (!seen[o] || !prog_load_open(nt, o)) continue;
      SP_VEC_ENSURE(opens, capopens, nopens + 1, 8);
      int ci = 0;
      while (ci < cands.n && cands.v[ci].id != o) ci++;
      opens[nopens++] = (ProgOpenLoad){ prog_file_of(nt, o), prog_top_stmt_of(c, parent, o), ci < cands.n ? ci : -1 };
    }
  }
  for (int round = 0, again = 1; again && round <= n; round++) {
    int unplaced = 0;
    again = 0;
    prog_cands_reorder(&cands);
    for (int f = 1; f < n; f++) {
      if (!live[f] || prog_load_by(c, f) >= 0) continue;
      int by = -1, stmt = -1;
      if (nsite[f] == 1 && ok[f]) { by = site[f]; stmt = at[f]; }
      else if (pos && nnest[f] == 1 && nest_sure[f] && pos[nest_at[f]] >= 0) {
        int after = 1;
        for (int k = 0; k < q.ntop && after; k++)
          if (q.top_file[k] == f) after = pos[q.top_load[k]] > pos[nest_at[f]];
        if (after) { by = nest_site[f]; stmt = nest_at[f]; }
      }
      else if (nsite[f] >= 2 && nnest[f] == nsite[f] && first_site[f] >= 0) {
        /* (every require of it nested in that one statement, each where the walk reaches it: a file required
           under a condition and again later keeps a region of its own, as before) */
        int one = 1, S = first_at[f];
        for (int k = 0; k < q.nnf && one; k++)
          if (q.nf_file[k] == f) one = q.nf_at[k] == S && q.nf_ok[k];
        if (one) { by = first_site[f]; stmt = S; }
      }
      if (by < 0 && pos && nsite[f] >= 2) {
        int first = -1, firstpos = -1, all = 1;
        for (int k = 0; k < q.ntop && all; k++) {
          if (q.top_file[k] != f) continue;
          int p = pos[q.top_load[k]];
          if (p < 0) all = 0;
          else if (first < 0 || p < firstpos) { first = q.top_load[k]; firstpos = p; }
        }
        for (int k = 0; k < q.nnf && all; k++)
          if (q.nf_file[k] == f && (first < 0 || pos[q.nf_at[k]] <= firstpos)) all = 0;   /* may run it first */
        if (all && first >= 0) { by = first; stmt = first; }
      }
      if (by < 0 || (nopens && prog_open_may_run_first(c, &cands, opens, nopens, pos, seq, sn, f, stmt)) ||
          (spoil[f] && !prog_cands_run_after(&cands, pos, f, stmt))) { unplaced++; continue; }
      nt_node_set_int(nt, nt_root(nt, f), "load_by", by);
      nt_node_set_int(nt, nt_root(nt, f), "load_stmt", stmt);
      again = 1;
    }
    if (!again || !unplaced || round == n) break;
    if (pos) {   /* the placed files' statements join the order */
      for (int k = 0; k < sn; k++) pos[seq[k]] = -1;
      free(seq); seq = prog_top_seq(c, &sn, NULL);
      for (int k = 0; k < sn; k++) pos[seq[k]] = k;
    }
  }
  prog_cands_free(&cands);
  free(opens); free(seq); free(pos);
  free(nnest); free(nest_site); free(nest_at); free(nest_sure); free(spoil); free(q.top_file); free(q.top_load);
  free(q.nf_file); free(q.nf_at); free(q.nf_ok); free(first_site); free(first_at);
  unsigned char *state = sp_xcalloc((size_t)n, 1);
  for (int f = 1; f < n; f++) prog_stamp_deferred(c, f, state);
  free(state);
  free(seen); free(live); free(ok); free(nsite); free(site); free(at);
}
