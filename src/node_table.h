/* In-memory AST node table for the C Spinel compiler.
 *
 * Mirrors the text node-table schema emitted by spinel_parse.c
 * (N/S/I/F/R/A lines): every node has a type string and a set of named
 * fields. Fields come in four flavors that match the text tags:
 *   S  string field   (e.g. CallNode "name" = "puts")
 *   I  int field      (e.g. IntegerNode "value" = 1)
 *   R  ref field      (a child node id, -1 if absent)
 *   A  array field    (a list of child node ids)
 * plus an F "content" string (floats, raw literals).
 *
 * The parser (sp_parse_file, src/spinel_parse.c) fills the table as it
 * walks Prism's tree, through the nt_put_* calls below; nt_dump prints it
 * in the text form for --dump-ast.
 */
#ifndef SPINEL_NODE_TABLE_H
#define SPINEL_NODE_TABLE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "types.h"   /* sp_streq -- used by the node-table accessors below */
#include "builtin_names.h"   /* BnTraits, BN_TRAIT_COUNT -- per-symbol trait cache */

/* Field lookups are by NAME and are the compiler's hottest operation
   (nt_str alone: ~160M calls and ~20% of self time on a 37k-line compile).
   Each field carries a 2-byte discriminator -- first character plus length --
   so the scan rejects a non-matching key with one 16-bit compare instead of
   dereferencing its string. The query side folds to a constant: the callers
   pass string literals, and the accessors below are inline, so
   sp_field_disc("receiver") is computed at compile time. */
#if defined(__GNUC__) || defined(__clang__)
#define NT_INLINE static inline __attribute__((always_inline))
/* The by-name scans behind the fast paths stay out of line: inlined at each
   of the ~25k call sites they cost the C compiler far more than the call
   costs at run time. */
#define NT_COLD static __attribute__((noinline, unused))
/* Folded by the compiler's front end for a literal key, with no loop to
   unroll at each inlined call site. */
#define NT_KEY_EQ(a, b) (__builtin_strcmp((a), (b)) == 0)
#else
#define NT_INLINE static inline
#define NT_COLD static
#define NT_KEY_EQ(a, b) (strcmp((a), (b)) == 0)
#endif
#define SP_FIELD_DISC(k, klen) ((unsigned)(unsigned char)(k)[0] | ((unsigned)(klen) << 8))
NT_INLINE unsigned sp_field_disc(const char *k) {
  return SP_FIELD_DISC(k, __builtin_strlen(k));
}
NT_INLINE int nt_key_eq(const char *a, const char *b) {
  return NT_KEY_EQ(a, b);
}
typedef struct { char *held, *written; } NtBoundName;
/* Interned AST symbol identifier owned by a NodeTable (0 = absent/none,
   1..sym_count = arena-backed NUL-terminated strings with exact byte lengths).
   Seeded directly from Prism's pm_constant_pool_t during parsing so repeated
   identifiers bypass hashing/malloc and carry O(1) integer identity. */
typedef uint32_t SpSymId;
#define SP_SYM_NONE ((SpSymId)0)
typedef struct { SpSymId from, to; } NtSofRen;
#define NT_SOF_LIT_MAX 16
#define NT_SOF_REN_MAX 32

typedef struct { const char *key; unsigned disc; unsigned char pooled; char *val; size_t val_len; } SpStrField;
typedef struct { const char *key; unsigned disc; long long val; }    SpIntField;
typedef struct { const char *key; unsigned disc; int ref; }          SpRefField;
typedef struct { const char *key; unsigned disc; int *ids; int n; }  SpArrField;

/* Hot inline integer presence bits in SpNode.himask (bits 0..3). */
#define NT_HI_DECL   (1u << 0)  /* SpNode.decl holds "decl" */
#define NT_HI_DEPTH  (1u << 1)  /* SpNode.depth holds "depth" (when 0..255) */
#define NT_HI_VALUE  (1u << 2)  /* SpNode.hval holds "value" */
#define NT_HI_FLAGS  (1u << 3)  /* SpNode.hval holds "flags" */
/* Hot inline array key tag in SpNode.himask (bits 4..5):
   0 = none, 1 = "body", 2 = "arguments", 3 = "elements". */
#define NT_HARR_SHIFT 4
#define NT_HARR_MASK  (3u << NT_HARR_SHIFT)
#define NT_HARR_NONE  0u
#define NT_HARR_BODY  1u
#define NT_HARR_ARGS  2u
#define NT_HARR_ELEMS 3u
#define NT_HARR_TAG(nd) (((unsigned)(nd)->himask & NT_HARR_MASK) >> NT_HARR_SHIFT)

typedef struct {
  SpStrField *s;
  SpIntField *i;
  SpRefField *r;
  SpArrField *a;
  /* inline hot array slot for "body" / "arguments" / "elements" (key tag in
     himask bits 4..5 via NT_HARR_*; element count in harr_n). */
  int *harr;
  long long hval;      /* inline hot int slot: "value" or "flags" (per himask) */
  /* the four position ints nearly every node has (node_line, node_file,
     node_col, node_bi: nt_pos_slot), held here instead of among i.
     posmask bit k: slot k is set */
  int pos[4];
  /* the six hottest ref keys (receiver, arguments, block, body, statements,
     value: nt_hot_ref_slot), held inline instead of heap-allocating
     SpRefField entries; rmask bit k says slot k is set, and hpos[k] records
     its 0-based insertion index among all refs (hot + cold) so iteration
     preserves exact field insertion order. */
  int href[6];
  /* the hottest string key ("name", >5,400 call sites and ~85% of string
     fields), held inline as an interned SpSymId (SP_SYM_NONE when absent). */
  SpSymId name_sym;
  /* inline "decl" scope node id (valid when himask & NT_HI_DECL). */
  int decl;
  /* element count of inline hot array harr (valid when NT_HARR_TAG != 0). */
  int harr_n;
  unsigned short ns, cs;
  unsigned short ni, ci;
  /* packed Prism call/literal/desugar boolean int flags (bits 0..15, tracked
     in cmask for nt_int default and nt_dump). */
  unsigned short cflags, cmask;
  unsigned char nr, cr;
  unsigned char na, ca;
  unsigned char posmask, himask, kind, pm_flags, rmask, depth;
  unsigned char hpos[6];
} SpNode;
/* 128 bytes with 64-bit pointers; a 32-bit target's pointers make it smaller,
   so there it only has to fit in the same two cache lines. */
_Static_assert(sizeof(void *) == 8 ? sizeof(SpNode) == 128 : sizeof(SpNode) <= 128,
               "SpNode fits in 2 cache lines (128 bytes)");

/* Candidate graph file ids for a computed LoadNode (`how == "set"`).
   Stored off-node instead of dynamic `"cand_%d"` int fields (and off
   `nd->a[]`, which nt_child_next iterates as child node ids). */
typedef struct { int node; int *files; int n; } LoadCands;
typedef struct { int id, slot, val, was, had; } NtRefView;   /* was, had: what the slot held, while the view is on */

/* Opaque destructor-bearing side-cache slots attached to a NodeTable so
   analysis helpers that take only `const NodeTable *` can keep per-table
   derived indices without exposing their structs or teardown to node_table. */
typedef enum {
  NT_CACHE_HOLDERS = 0,
  NT_CACHE_BUILDERS,
  NT_CACHE_BLOCK_PARAMS,
  NT_CACHE_FFI_LIBS,
  NT_CACHE_COUNT
} NtCacheSlot;

typedef struct {
  void *ptr;
  void (*free_fn)(void *);
} NtCache;

enum { NT_LOW_UNCHANGED = -1, NT_LOW_REBUILD = -2, NT_LOW_MAX = 128, NT_ELAB_MAX = 256, NT_SWAP_MAX = 16384 };

#define NT_EDITED_MAX 4096
typedef struct {
  LoadCands *load_cands; int nload_cands, cload_cands;
  SpNode *nodes;
  int count;           /* number of allocated node slots */
  int node_cap;        /* capacity of `nodes`; >= count (for append growth) */
  int root_id;
  int has_cext_decls; /* syntactic opt-in; avoids a declaration scan in ordinary programs */
  char *source_file;   /* SOURCE_FILE path (unescaped), NULL if none */
  char **files;        /* FILE id -> path (unescaped); for multi-file #line maps */
  int nfiles, cfiles;  /* length and capacity of `files` */
  unsigned char *file_defers; /* FILE id -> 1 when the file's `# spinel: defer-refusals`
                          magic comment turns its refusals into raises where they
                          run (nt_put_file_defers); nfile_defers/cfile_defers its length/cap */
  int nfile_defers, cfile_defers;
  int other_encoding;      /* a file's magic comment names another encoding than UTF-8 */
  unsigned char *file_tier;   /* FILE id -> the resolver's SP_LIB_* tier of a
                          library file (nt_put_file_tier); 0 (SP_LIB_NONE) for
                          the program's own; nfile_tier/cfile_tier its length/cap */
  int nfile_tier, cfile_tier;
  /* Each file the program loads is a root (#9898): its ProgramNode, by
     graph id (0 is the entry, the table's root). None on a table no parse
     of a program made, whose one root is root_id (nt_root). */
  int *file_roots;
  int nfile_roots;
  /* Bumped whenever a node is added or a string field is rewritten, i.e. by
     exactly the edits that can change which node carries which name. Caches
     keyed on node identity or name can revalidate against it. */
  unsigned version;
  /* Bumped only when an existing node changes NodeKind, nodes are swapped,
     or the table is truncated (not on pure appends or string edits). */
  unsigned kind_retype_ver;
  /* Bumped only when nki_drop runs (a renumbering or truncation) or two
     nodes are swapped, and per-kind when a node is retyped into kind k
     (kind_join_ver[k], allocated lazily). */
  unsigned kind_drop_ver;
  unsigned *kind_join_ver;
  /* Bumped only when a local-variable write/target node is created, cloned,
     retyped to/from, renamed, swapped, or truncated. */
  unsigned lvw_ver;
  /* The part of lvw_ver that touched a node below lvw_mark, the count an
     index of those nodes covers (lw_sync): appends leave it unchanged. */
  unsigned lvw_low_ver;
  int lvw_mark;
  /* The part of lvw_ver that is not an append: a write node that exists
     retyped to or from one, renamed, swapped, cut back. An index of the
     writes adds the ones appended since it was built while this stands. */
  unsigned lvw_edit_ver;
  /* The count an index of the writes covers (lvw_build/lvw_extend set it):
     a write at or past it is one the index has yet to add, and naming or
     retyping it edits nothing the index holds. */
  int lvw_edit_mark;
  /* Bumped only when a constant-write or class/module header node is created,
     cloned, retyped, renamed, modified, swapped, or truncated, or when an
     existing ConstantReadNode/ConstantPathNode is edited or retyped. Pure
     appends of non-constant/non-class nodes (e.g. desugar splits) leave it
     unchanged. */
  unsigned const_ver;
  /* Bumped whenever a SymbolNode or StringNode is created, cloned, retyped
     to/from, reset, string-edited, swapped, or truncated, or on an unnoted
     version bump. Pure appends/edits of other node kinds leave it unchanged. */
  unsigned lit_str_ver;
  /* Bumped whenever parent/child edges, node kinds, or node slots below
     cref_mark change (truncation, reparenting, array splice, reset, swap,
     or retype). Pure appends of new nodes >= cref_mark leave it unchanged. */
  unsigned par_ver;
  int cref_mark;
  /* The count the named-call index covers (low_mark) and whether an ID below
     it was edited since nt_low_watch: NT_LOW_UNCHANGED, the last one edited,
     with each of them in low_ids[0..nlow_ids), or NT_LOW_REBUILD past what
     the list holds. Appends leave the watch unchanged. */
  int low_mark;
  int low_edited_id;
  int *low_ids;
  int nlow_ids;
  /* The count SelfOnlyFacts (call_plan.c) last scanned to (sof_mark, set by
     nt_sof_watch), whether an edit since mutated a CallNode, AliasMethodNode,
     ArgumentsNode, DefNode, or node kind below it (sof_touched), the
     SymbolNode/StringNode ids below it whose value/content changed (sof_lit),
     and the renames of a CallNode below it, by the name each replaced and
     the one it set (sof_ren; more than it holds touch the table). */
  int sof_mark;
  unsigned char sof_touched;
  /* The count the index of the names the program may define (md_pred_defined_in_ast) covers (mdx_mark, set by
     nt_mdx_watch), and whether an edit since touched a node below it that the index reads: a CallNode, DefNode,
     AliasMethodNode, UndefNode, ArgumentsNode, ArrayNode, SymbolNode or StringNode, or the table was cut below
     it (mdx_touched) */
  int mdx_mark;
  unsigned char mdx_touched;
  /* The count the feature-hook scan (analyze_elab.c, lr_feat_scan_sync) last
     covered (feat_mark, set by nt_feat_watch), and whether a mutation below
     it touched any node kind the scan reads (excluding feat_ck tags). */
  int feat_mark;
  unsigned char feat_touched;
  unsigned char has_nul_str;      /* 1 if any string/symbol value with an embedded NUL was stored */
  int *sof_lit;
  int nsof_lit;
  NtSofRen *sof_ren;
  int nsof_ren;
  unsigned char pm_flags_stale;   /* NT_PMF_STALE_* bits: invalidated when a retype occurs without nt->par */
  /* The count the load record's points were last placed over (elab_mark, set
     by nt_elab_watch), a version bumped only on elab-relevant mutations
     (elab_ver), and a bounded log of edited/unlinked/adopted node ids below
     elab_mark (elab_ids[0..nelab_ids)); overflow or non-local edits set
     elab_touched = 1, forcing a full elab_points_walk. */
  int elab_mark;
  int elab_low_edit;   /* lowest id >= elab_mark edited since last build/extend, or INT_MAX */
  unsigned elab_ver;
  int *elab_ids;
  int nelab_ids;
  unsigned char elab_touched;
  /* The children nt_swap_nodes handed to the other node since a holder of a
     parent map last looked (nt_swap_watch): (child, old parent, new parent)
     triples, in order, so the holder moves them as the table's own map does
     (par_trade), and the count of swaps they came from (each bumps
     kind_drop_ver). swaps_over where the log ran out or a swap it cannot follow. */
  int *swaps;
  int nswaps, nswap_events;
  unsigned char swaps_over;
  /* Bumped by every edit of a node, an int, ref or array field's included,
     which version leaves out. infer_type keeps an earlier query's answers
     only while neither it nor version has moved (#8852). */
  unsigned long edits;
  /* The part of edits nt_node_set_int and nt_pass_flag_{set,clear} made:
     a cache of what no int field or pass flag decides (the tree's shape and
     names) keeps its answer across them, as a re-entry that sets a flag on
     its call and puts it back makes. */
  unsigned long int_edits;
  /* The nodes edited since nt_edited_reset, NT_EDITED_MAX at most; past
     that, or an edit no one node of the table names (a version moved from
     outside, nt_version_bump_unnoted), edited_over. Nodes appended since are
     in the list too: the reader leaves out what was not there before.
     Lazily allocated on first noted edit. */
  int *edited;
  int nedited, edited_over;
  /* The nodes edited since nt_watch_start, each as edited counts it, for one
     reader that keeps a table over the program (nt_watch_start empties it);
     watch_over where an edit named no node. Off (watching 0) but there. */
  int *watched, nwatched, cwatched; unsigned char watching, watch_over;
  /* Per node (node_table.c): where a node appended from orig_lo on came
     from and the pass that appended it (nt_origin), and the scratch
     nt_clone_subtree marks its subtree with (a node is in the clone being
     made while its mark is clone_gen), so a clone costs its subtree, not
     the table. orig_lo is 0 until nt_track_origins. */
  struct NtAux *aux;
  int aux_cap, orig_lo;
  unsigned clone_gen;
  /* how many nodes each pass has given each origin (node_table.c), for the
     k nt_origin answers */
  struct NtCount *counts;
  int counts_cap, ncounts;
  /* the analysis pass appending nodes now (nt_set_pass), NULL outside one */
  const char *pass;
  /* The ids of each kind, ascending (nt_nodes_of_kind): kind k's are
     kind_ids[k][0 .. kind_n[k]), over the nodes below kind_count; NULL
     until the first ask. kind_moved notes the nodes retyped since the last
     ask, as (id, kind listed under) pairs; kind_live counts the open
     NT_FOREACH_KIND loops, and kind_retired holds the arrays they may still
     be reading. */
  int **kind_ids;
  int *kind_n, *kind_cap;
  unsigned *kind_gen;
  int kind_count;
  int *kind_moved, nkind_moved, ckind_moved;
  unsigned char *kind_dirty;   /* a noted node leaves or joins the kind: an ask of another kind leaves the notes */
  int kind_live;
  int **kind_retired, nkind_retired, ckind_retired;
  /* the strings an edit replaced (a string field's value or key, a type, a
     content), kept until nt_free: a caller may hold the pointer nt_str or
     nt_type answered across a call that renames the node */
  char **str_retired;
  int nstr_retired, cstr_retired;
  /* opaque per-table side caches owned by analysis passes (freed in nt_free) */
  NtCache caches[NT_CACHE_COUNT];
  /* the names of each scope's `locals`, split once (nt_scope_locals): node
     id's split is splits[split_at[id] - 1] where split_at[id] is set, few
     nodes being scopes; NULL until the first ask */
  int *split_at, nsplit_at;
  struct NtScopeSplit *splits;
  int nsplits, csplits;
  /* the name written for each slot a pass named (nt_slot_name, nt_set_local_name) */
  struct NtSlots *slots;
  /* arena-backed interned symbol table (node_table.c), owned by and freed
     with the table. sym_cstr[sid] / sym_len[sid] / sym_hash[sid] / sym_traits[sid]
     are mirrored directly here for O(1) inline lookup from SpSymId (0 = none, 1..sym_count). */
  struct NtSymTable *syms;
  const char *const *sym_cstr;
  const size_t *sym_len;
  const unsigned *sym_hash;
  const BnTraits *sym_traits;
  int sym_count;
  uint64_t sym_table_id; /* unique monotonic id of syms (0 when syms == NULL) */
  /* transient per-file Prism constant-id -> SpSymId cache during parse */
  SpSymId *pm_sym_map;
  size_t pm_sym_cap;
  /* the scopes the parse is flattening, outermost first (nt_build_scope_push): freed with the table */
  int *build_scope, nbuild_scope, cbuild_scope;
  /* how many times a call was marked to bind the builtin's own method
     (nt_mark_builtin_call): none, and no call is marked, which an ask can
     tell without a node read (a clone copies a marked node's mark) */
  int builtin_marks;
  /* lazy per-node 64-bit bitset of compiler-pass boolean annotations (NT_PF_*),
     kept out of SpNode.i string-keyed int bags and carried across clone/swap/import */
  uint64_t *pass_flags;
  int pass_flags_cap;
  /* lazy dense per-node value-constant entity id (ConstId + 1, 0 = none),
     seeded by elab_const_keys, carried across clone/swap/import, cleared on
     node reset or name edit */
  int *const_id;
  int const_id_cap;
  unsigned const_id_gen;
  /* Target node ids kept from dropped self-alias constant path writes
     (desugar_constant_path_self_alias), so readers don't scan all NK_NilNode. */
  int *dropped_targets, ndropped_targets, cdropped_targets;
  /* Each node's parent, as an_parent_map answers it, kept up by the edits
     that move a child (nt_parents): par[ch] is the highest id that holds ch,
     and nref[ch] how many ref and array slots hold it. par_old holds the
     maps a growth replaced, which a caller may still be reading, until the
     next ask. par is NULL until the first ask and after an edit it cannot
     follow. par_ahead is the lowest id past the count a slot names (0:
     none), which the map counts once the node is made. par_prev[ch] is
     the holder par[ch] replaced (-1: none): the one an unlink from par[ch]
     falls back to when its slot is the one left. */
  int *par, *par_nref, *par_prev, par_cap, par_ahead, par_live;
  int **par_old, npar_old, cpar_old;
  /* Long-identifier bounded-name table (nt_name_bounded / nt_name_written),
     owned by this NodeTable and freed in nt_free. */
  NtBoundName *bound_names;
  size_t bound_n, bound_cap;
  size_t *bound_slots;   /* the held names' index, of bound_cap * 2 slots */
  /* the table the last import took names from (its sym_table_id), and how many it had */
  uint64_t bound_src;
  size_t bound_src_n;
  /* Transient hot-ref overrides installed by codegen views (view_push_ref),
     lazily allocated and freed in nt_free. A view stands in the node's own
     slot, so that a read asks nothing; the functions that write or copy the
     stored tree take the views out for as long (nt_views_off). */
  NtRefView *ref_views;
  int ref_views_n, ref_views_cap, ref_views_off;
} NodeTable;
_Static_assert(sizeof(NodeTable) <= 1024, "NodeTable stays compact; scratch buffers are lazily allocated");

static inline void *nt_cache_get(const NodeTable *nt, NtCacheSlot slot) {
  return (nt && (unsigned)slot < (unsigned)NT_CACHE_COUNT) ? nt->caches[slot].ptr : NULL;
}
static inline void nt_cache_set(NodeTable *nt, NtCacheSlot slot, void *ptr, void (*free_fn)(void *)) {
  if (!nt || (unsigned)slot >= (unsigned)NT_CACHE_COUNT) return;
  if (nt->caches[slot].ptr && nt->caches[slot].ptr != ptr && nt->caches[slot].free_fn)
    nt->caches[slot].free_fn(nt->caches[slot].ptr);
  nt->caches[slot].ptr = ptr;
  nt->caches[slot].free_fn = free_fn;
}

/* A scope node's `locals` split into names, kept on the table it was asked
   of: entry id holds the names of the string it was split from (src), and
   counts only while the node still holds that string. An edit retires a
   replaced string and never frees it before nt_free, so its pointer names its
   content and an edit clears nothing. Freed with the table. */
struct NtScopeSplit {
  const char *src;
  char *buf;
  const char **names;
  int n;
};

struct NtSlots {
  char **slot, **written;
  unsigned char *minted;
  int n, cap;
  int *hash, hcap;   /* open addressing over slot[]: index + 1, 0 empty */
};

/* The roots of the program's files, entry first (see file_roots). */
static inline int nt_nroots(const NodeTable *nt) { return nt->nfile_roots ? nt->nfile_roots : 1; }
static inline int nt_root(const NodeTable *nt, int i) { return nt->nfile_roots ? nt->file_roots[i] : nt->root_id; }


/* Node-type kinds. The parser emits the type as a string ("CallNode"); to
   avoid an strcmp ladder on every per-node dispatch in the (iterated) analysis
   passes, each node caches an integer kind, computed once by nt_kind.
   The list is src/node_kinds.inc, generated from Prism's node list (and
   sorted, as nt_kind_resolve searches it by name), so every node type
   Prism has is here and a new Prism version cannot leave one out; the
   compiler's own types are named in tools/gen_node_kinds.rb. A type that is
   not on the list answers NK_NONE. */
#include "node_kinds.inc"

typedef enum {
  NK_NONE = 0,
#define X(n) NK_##n,
  SP_NODE_KINDS(X)
#undef X
  NK__COUNT
} NodeKind;
_Static_assert(NK__COUNT <= 255, "NodeKind fits in SpNode.kind (unsigned char)");
extern const char *const sp_kind_names[];

/* Orthogonal per-NodeKind trait bitmask (nt_nk_traits[k], defined in
   node_table.c). Replaces duplicated switch(nt_kind) write/slot/literal/
   effect classification tables across analysis, call_plan, and codegen. */
enum {
  /* Storage slot family (bits 0..7) */
  NTK_LOCAL      = 1u << 0,   /* LocalVariable{Read,Write,OrWrite,AndWrite,OperatorWrite,Target} */
  NTK_IVAR       = 1u << 1,   /* InstanceVariable{Read,Write,OrWrite,AndWrite,OperatorWrite,Target} */
  NTK_CVAR       = 1u << 2,   /* ClassVariable{Read,Write,OrWrite,AndWrite,OperatorWrite,Target} */
  NTK_GVAR       = 1u << 3,   /* GlobalVariable{Read,Write,OrWrite,AndWrite,OperatorWrite,Target} */
  NTK_CONST      = 1u << 4,   /* Constant{Read,Write,OrWrite,AndWrite,OperatorWrite,Target} */
  NTK_CPATH      = 1u << 5,   /* ConstantPath{Node,Write,OrWrite,AndWrite,OperatorWrite,Target} */
  NTK_INDEX_W    = 1u << 6,   /* Index{OrWrite,AndWrite,OperatorWrite,Target} */
  NTK_CALL_W     = 1u << 7,   /* Call{OrWrite,AndWrite,OperatorWrite,Target} */
  /* Slot access / write form (bits 8..14) */
  NTK_READ       = 1u << 8,   /* {Local,Instance,Class,Global,Constant}ReadNode, ConstantPathNode */
  NTK_PLAIN_W    = 1u << 9,   /* plain *WriteNode (local/ivar/cvar/gvar/const/cpath) */
  NTK_OR_W       = 1u << 10,  /* *OrWriteNode */
  NTK_AND_W      = 1u << 11,  /* *AndWriteNode */
  NTK_OP_W       = 1u << 12,  /* *OperatorWriteNode */
  NTK_TARGET     = 1u << 13,  /* *TargetNode (including MultiTargetNode) */
  NTK_MULTI_W    = 1u << 14,  /* MultiWriteNode, MatchWriteNode */
  /* Expression / control-flow / declaration traits (bits 15..27) */
  NTK_SIMPLE_LIT = 1u << 15,  /* Nil, True, False, Integer, Float, String, Symbol */
  NTK_EXTRA_LIT  = 1u << 16,  /* Rational, Imaginary, RegularExpression, Source{File,Line,Encoding} */
  NTK_CALL       = 1u << 17,  /* CallNode, SuperNode, ForwardingSuperNode, YieldNode */
  NTK_JUMP       = 1u << 18,  /* BreakNode, NextNode, RedoNode, RetryNode, ReturnNode */
  NTK_DEF_SCOPE  = 1u << 19,  /* DefNode, ClassNode, ModuleNode, SingletonClassNode */
  NTK_BLOCK      = 1u << 20,  /* BlockNode, LambdaNode */
  NTK_MOD_STMT   = 1u << 21,  /* AliasMethodNode, AliasGlobalVariableNode, UndefNode */
  NTK_PARAM      = 1u << 22,  /* the 9 *ParameterNode kinds */
  NTK_LOOP       = 1u << 23,  /* WhileNode, UntilNode, ForNode */
  NTK_COND       = 1u << 24,  /* IfNode, UnlessNode */
  NTK_LOGICAL    = 1u << 25,  /* AndNode, OrNode */
  NTK_CONTAINER  = 1u << 26,  /* ArrayNode, HashNode, KeywordHashNode */
  NTK_SUPER      = 1u << 27   /* SuperNode, ForwardingSuperNode */
};
#define NTK_VAR_SLOT      (NTK_LOCAL | NTK_IVAR | NTK_CVAR | NTK_GVAR)
#define NTK_CONST_SLOT    (NTK_CONST | NTK_CPATH)
#define NTK_NAMED_SLOT    (NTK_VAR_SLOT | NTK_CONST_SLOT)
#define NTK_NONLOCAL_SLOT (NTK_IVAR | NTK_CVAR | NTK_GVAR | NTK_CONST | NTK_CPATH)
#define NTK_LOGICAL_W     (NTK_OR_W | NTK_AND_W)
#define NTK_COMPOUND_W    (NTK_OR_W | NTK_AND_W | NTK_OP_W)
#define NTK_ASSIGN_W      (NTK_PLAIN_W | NTK_COMPOUND_W)
#define NTK_WRITE         (NTK_ASSIGN_W | NTK_MULTI_W)
#define NTK_ANY_WRITE     (NTK_WRITE | NTK_TARGET)
#define NTK_LITERAL       (NTK_SIMPLE_LIT | NTK_EXTRA_LIT)

extern const uint32_t nt_nk_traits[NK__COUNT];
static inline uint32_t nt_kind_traits(NodeKind k) {
  return (unsigned)k < (unsigned)NK__COUNT ? nt_nk_traits[k] : 0u;
}

/* Work accounting for the scaling test (make scale-test): with SP_WORK_COUNT
   defined, every node access and kind-list step counts one unit, and the
   compiler prints the total at exit. The count is deterministic, so the test
   can compare two program sizes without timing anything; a pass that rescans
   the table per node shows up as a ratio far above the size ratio
   (rubys/roundhouse#72). Off in every normal build: the macro is empty. */
#ifdef SP_WORK_COUNT
#define NT_WORK() (g_nt_work++)
#else
#define NT_WORK() ((void)0)
#endif
/* ...and of one step: the units since `since` (nt_work_now at the step's
   start), printed on stderr as `spinel-work-step: <name> <units>`, so the
   test can take the work of the step a program shape stresses apart from
   the rest of the compile. In a normal build nt_work_now answers 0 and
   nt_work_step prints nothing. Not nt_set_pass: its name tags the nodes a
   pass appends. */
unsigned long long nt_work_now(void);
void nt_work_step(const char *name, unsigned long long since);

/* Integer node-type, stored directly on SpNode as unsigned char (NK_NONE = 0). */
static inline NodeKind nt_kind(const NodeTable *nt, int id) {
  NT_WORK();
  if (id < 0 || id >= nt->count) return NK_NONE;
  return (NodeKind)nt->nodes[id].kind;
}
/* Is `id` a jump: `break`, `next`, `redo`, `retry` or `return`? (One that
   ends a block's body leaves the block with no value of the body's own.) */
static inline int nt_is_jump(const NodeTable *nt, int id) {
  return (nt_kind_traits(nt_kind(nt, id)) & NTK_JUMP) != 0;
}
static inline int nt_is_const_ref_kind(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  return (t & NTK_CONST_SLOT) != 0 && (t & NTK_READ) != 0;
}
int sp_is_fiber_storage_recv(const NodeTable *nt, int recv);
static inline int nt_is_super_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_SUPER) != 0;
}
static inline int nt_is_block_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_BLOCK) != 0;
}
static inline int nt_is_cond_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_COND) != 0;
}
static inline int nt_is_class_or_mod_kind(NodeKind k) {
  return k == NK_ClassNode || k == NK_ModuleNode;
}
static inline int nt_is_scope_owner_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_DEF_SCOPE) != 0;
}
static inline int nt_is_class_mod_def_kind(NodeKind k) {
  return k == NK_ClassNode || k == NK_ModuleNode || k == NK_DefNode;
}
static inline int nt_is_module_body_kind(NodeKind k) {
  return k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode;
}
static inline int nt_is_callable_kind(NodeKind k) {
  return k == NK_DefNode || (nt_kind_traits(k) & NTK_BLOCK) != 0;
}
static inline int nt_is_while_or_until_kind(NodeKind k) {
  return k == NK_WhileNode || k == NK_UntilNode;
}
/* Is `node` in the subtree of `top` (parent: comp_parent_map's)? */
static inline int nt_within(const int *parent, int node, int top) {
  for (; node >= 0; node = parent[node]) if (node == top) return 1;
  return 0;
}
static inline int nt_is_loop_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_LOOP) != 0;
}
static inline int nt_is_str_or_sym_kind(NodeKind k) {
  return k == NK_StringNode || k == NK_SymbolNode;
}
static inline int nt_is_lvar_or_ivar_read_kind(NodeKind k) {
  return k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode;
}
static inline int nt_is_logical_op_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_LOGICAL) != 0;
}
static inline int nt_is_lvar_write_kind(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  return (t & NTK_LOCAL) != 0 && (t & NTK_ANY_WRITE) != 0;
}
static inline int nt_is_lvar_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_LOCAL) != 0;
}
static inline int nt_is_hash_kind(NodeKind k) {
  return k == NK_HashNode || k == NK_KeywordHashNode;
}
static inline int nt_is_nonpos_arg_kind(NodeKind k) {
  return k == NK_SplatNode || k == NK_KeywordHashNode || k == NK_BlockArgumentNode;
}
static inline int nt_is_const_target_kind(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  return (t & NTK_CONST_SLOT) != 0 && (t & NTK_TARGET) != 0;
}
static inline int nt_is_multi_src_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_CALL) != 0;
}
static inline int nt_is_lvar_only_write_kind(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  return (t & NTK_LOCAL) != 0 && (t & NTK_ASSIGN_W) != 0;
}
static inline int nt_is_ivar_write_kind(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  return (t & NTK_IVAR) != 0 && (t & NTK_ASSIGN_W) != 0;
}
static inline int nt_is_ivar_assign_kind(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  return (t & NTK_IVAR) != 0 && (t & NTK_ANY_WRITE) != 0;
}
static inline int nt_is_ivar_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_IVAR) != 0;
}
static inline int nt_is_cvar_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_CVAR) != 0;
}
static inline int nt_is_const_path_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_CPATH) != 0;
}
static inline int nt_is_var_write_kind(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  return (t & NTK_VAR_SLOT) != 0 && (t & NTK_ASSIGN_W) != 0;
}
static inline int nt_is_var_target_kind(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  return (t & NTK_VAR_SLOT) != 0 && (t & NTK_TARGET) != 0;
}
static inline int nt_is_write_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_WRITE) != 0;
}
static inline int nt_is_target_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_TARGET) != 0;
}
static inline int nt_is_param_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_PARAM) != 0;
}
static inline int nt_is_op_write_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_OP_W) != 0;
}
static inline int nt_is_and_write_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_AND_W) != 0;
}
static inline int nt_is_simple_literal_kind(NodeKind k) {
  return (nt_kind_traits(k) & NTK_SIMPLE_LIT) != 0;
}
static inline int nt_is_read_or_lit_kind(NodeKind k) {
  return (nt_kind_traits(k) & (NTK_READ | NTK_SIMPLE_LIT)) != 0 || k == NK_SelfNode;
}
/* Expression node kinds that syntactically always evaluate to a non-nil
   value (or raise before producing one): non-nil literals, container/range/
   lambda/def constructors, and interpolated string/symbol/regexp literals.
   Excludes NK_SelfNode (nil inside NilClass) and NK_XStringNode /
   NK_InterpolatedXStringNode (which dispatch Kernel#`). */
static inline int nt_is_never_nil_expr_kind(NodeKind k) {
  if (k == NK_NilNode) return 0;
  if (nt_kind_traits(k) & NTK_LITERAL) return 1;
  switch (k) {
  case NK_ArrayNode: case NK_HashNode: case NK_RangeNode:
  case NK_InterpolatedStringNode: case NK_InterpolatedSymbolNode:
  case NK_InterpolatedRegularExpressionNode:
  case NK_LambdaNode: case NK_DefNode:
    return 1;
  default:
    return 0;
  }
}

/* Node ids of a given kind, in ascending id order (the table's kind index).
   Lets a pass iterate only the nodes it cares about instead of scanning the
   whole table and filtering by kind. *count receives the number of ids. */
const int *nt_nodes_of_kind(const NodeTable *nt, NodeKind k, int *count);
/* Generation counter for kind `k`'s id list: bumped whenever a node of kind
   `k` is added, removed, retyped, swapped, or renumbered. */
unsigned nt_kind_gen(const NodeTable *nt, NodeKind k);
static inline unsigned nt_kind_join_ver(const NodeTable *nt, NodeKind k) {
  return (nt->kind_join_ver && k >= 0 && k < NK__COUNT) ? nt->kind_join_ver[k] : 0;
}

/* Iterate the ids of kind KIND (ascending), binding each to a fresh `int IDV`:
     NT_FOREACH_KIND(nt, NK_CallNode, id) { ... use id ... }
   Replaces `for (int id=0; id<nt->count; id++) { if (kind!=K) continue; ... }`.
   The inner one-shot loop scopes IDV; nesting/multiple uses don't collide. */
typedef struct { const NodeTable *nt; const int *ids; int n, i, id, broke; } NtKindIter;
/* A loop body may append or retype nodes (a desugar pass does) and, through
   anything that asks for a kind's ids again, replace the array the iterator
   is reading. The table keeps a count of its live iterators and retires a
   superseded id array instead of freeing it while one is open; the
   iterator's cleanup (run at the loop's end, a break or a return alike) is
   what lets the retired arrays go. */
void nt_kind_iter_open(const NodeTable *nt);
void nt_kind_iter_close(NtKindIter *it);
static inline NtKindIter nt_kind_iter_begin(const NodeTable *nt, NodeKind k) {
  NtKindIter it; it.nt = nt; it.ids = nt_nodes_of_kind(nt, k, &it.n); it.i = 0; it.id = -1; it.broke = 0;
  nt_kind_iter_open(nt);
  return it;
}
static inline int nt_kind_iter_next(NtKindIter *it) {
  NT_WORK();
  if (it->i >= it->n) return 0;
  it->id = it->ids[it->i++];
  return 1;
}
/* the ids of kind k from id `from` on */
static inline NtKindIter nt_kind_iter_begin_from(const NodeTable *nt, NodeKind k, int from) {
  NtKindIter it = nt_kind_iter_begin(nt, k);
  int lo = 0, hi = it.n;
  while (lo < hi) { int mid = lo + (hi - lo) / 2; if (it.ids[mid] < from) lo = mid + 1; else hi = mid; }
  it.i = lo;
  return it;
}
/* `broke` stays 1 if the body exits the inner loop via `break`, exiting the
   outer loop too; direct while (nt_kind_iter_next(&it)) callers are unaffected. */
#define NT_FOREACH_KIND(NT, KIND, IDV) \
  for (NtKindIter _it_##IDV __attribute__((cleanup(nt_kind_iter_close))) = nt_kind_iter_begin((NT), (KIND)); \
       !_it_##IDV.broke && nt_kind_iter_next(&_it_##IDV); ) \
    for (int IDV = _it_##IDV.id, _once_##IDV = (_it_##IDV.broke = 1); _once_##IDV; _once_##IDV = _it_##IDV.broke = 0)
/* NT_FOREACH_KIND over the ids of KIND from FROM on */
#define NT_FOREACH_KIND_FROM(NT, KIND, FROM, IDV) \
  for (NtKindIter _it_##IDV __attribute__((cleanup(nt_kind_iter_close))) = nt_kind_iter_begin_from((NT), (KIND), (FROM)); \
       !_it_##IDV.broke && nt_kind_iter_next(&_it_##IDV); ) \
    for (int IDV = _it_##IDV.id, _once_##IDV = (_it_##IDV.broke = 1); _once_##IDV; _once_##IDV = _it_##IDV.broke = 0)

/* ---- filling a table from the parser ----
   The parser's walk numbers the nodes as it reaches them and hands each
   node's type and fields over in the order it finds them. A put to an id
   past the end extends the table to it; a node's fields keep their arrival
   order, a second field of the same key is appended after the first (which
   the accessors answer), and a second type or content replaces the first. */
/* Cached Prism node flags in SpNode.pm_flags (bit 7 = NT_PMF_VALID, bits 2..6
   mirror Prism's own flags verbatim, verified by _Static_assert in
   spinel_parse.c). Cleared automatically when the node or a relevant child is
   mutated after parse. */
#define NT_PMF_VALID            0x80u
#define NT_PMF_ARGS_FORWARDING  0x04u  /* PM_ARGUMENTS_NODE_FLAGS_CONTAINS_FORWARDING */
#define NT_PMF_ARGS_KEYWORDS    0x08u  /* PM_ARGUMENTS_NODE_FLAGS_CONTAINS_KEYWORDS */
#define NT_PMF_ARGS_KWSPLAT     0x10u  /* PM_ARGUMENTS_NODE_FLAGS_CONTAINS_KEYWORD_SPLAT */
#define NT_PMF_ARGS_SPLAT       0x20u  /* PM_ARGUMENTS_NODE_FLAGS_CONTAINS_SPLAT */
#define NT_PMF_ARGS_MULTI_SPLAT 0x40u  /* PM_ARGUMENTS_NODE_FLAGS_CONTAINS_MULTIPLE_SPLATS */
#define NT_PMF_ARR_SPLAT        0x04u  /* PM_ARRAY_NODE_FLAGS_CONTAINS_SPLAT */
#define NT_PMF_KWH_SYMBOL_KEYS  0x04u  /* PM_KEYWORD_HASH_NODE_FLAGS_SYMBOL_KEYS */
#define NT_PMF_ISTR_FROZEN      0x04u  /* PM_INTERPOLATED_STRING_NODE_FLAGS_FROZEN */
#define NT_PMF_ISTR_MUTABLE     0x08u  /* PM_INTERPOLATED_STRING_NODE_FLAGS_MUTABLE */

#define NT_PMF_STALE_ARGS       0x01u
#define NT_PMF_STALE_ARR        0x02u
#define NT_PMF_STALE_KWH        0x04u
#define NT_PMF_STALE_ISTR       0x08u

#include "well_known_syms.inc"

enum {
  SP_WK_SYM_NONE = 0,
#define X(id, str) id,
  SP_WELL_KNOWN_SYMS(X)
#undef X
  SYM__COUNT
};
_Static_assert(SYM__COUNT <= 256, "well-known symbols fit in NtSymTable.seen_wk[4]");

NodeTable *nt_new_table(void);
/* A local's name as the compiler holds it: the name as written up to NT_NAME_BOUND bytes, a longer one its first
   bytes and a hash of the whole (the same text always the same name, two texts never one), so every C name made
   of it fits the emitters' buffers. nt_name_written answers the text written for a held name. */
#define NT_NAME_BOUND 64
const char *nt_name_bounded(NodeTable *nt, const char *s, size_t len, size_t *olen);
const char *nt_name_written(const NodeTable *nt, const char *held);
SpSymId nt_sym_intern(NodeTable *nt, const char *s, size_t len);
SpSymId nt_sym_lookup(const NodeTable *nt, const char *s, size_t len);
SpSymId nt_sym_find_raw(const NodeTable *nt, const char *s, size_t len);
/* 1 iff `s` is an arena-owned or pre-seeded symbol pointer of `nt` (immutable
   for the lifetime of `nt->syms`), given precomputed `hash = sp_strhash(s)`. */
int nt_sym_is_ptr(const NodeTable *nt, const char *s, unsigned hash);
static inline const char *nt_sym_cstr(const NodeTable *nt, SpSymId sym) {
  return (sym && sym <= (SpSymId)nt->sym_count) ? nt->sym_cstr[sym] : NULL;
}
/* A name held across edits that add or reset nodes, whatever its length: the
   text of its interned symbol, which the table neither moves nor frees. (A
   copy into a fixed buffer cut a long method name short.) */
static inline const char *nt_name_hold(NodeTable *nt, const char *s) {
  return s ? nt_sym_cstr(nt, nt_sym_intern(nt, s, strlen(s))) : NULL;
}
static inline size_t nt_sym_len(const NodeTable *nt, SpSymId sym) {
  return (sym && sym <= (SpSymId)nt->sym_count) ? nt->sym_len[sym] : 0;
}
static inline unsigned nt_sym_hash(const NodeTable *nt, SpSymId sym) {
  return (sym && sym <= (SpSymId)nt->sym_count) ? nt->sym_hash[sym] : 0u;
}
static inline SpSymId nt_name_sym(const NodeTable *nt, int id) {
  NT_WORK();
  if (id < 0 || id >= nt->count) return SP_SYM_NONE;
  return nt->nodes[id].name_sym;
}
static inline int nt_name_is(const NodeTable *nt, int id, SpSymId sym) {
  return sym != SP_SYM_NONE && nt_name_sym(nt, id) == sym;
}
static inline int nt_name_is2(const NodeTable *nt, int id, SpSymId a, SpSymId b) {
  SpSymId s = nt_name_sym(nt, id);
  return s != SP_SYM_NONE && (s == a || s == b);
}
static inline int nt_sym_has(const NodeTable *nt, SpSymId sym, unsigned bit) {
  if (!sym || sym > (SpSymId)nt->sym_count || bit >= BN_TRAIT_COUNT) return 0;
  return (nt->sym_traits[sym].w[bit >> 6] & (UINT64_C(1) << (bit & 63))) != 0;
}
static inline int nt_name_has(const NodeTable *nt, int id, unsigned bit) {
  return nt_sym_has(nt, nt_name_sym(nt, id), bit);
}
#ifndef SP_CODEGEN_TU
void nt_put_kind(NodeTable *nt, int id, NodeKind kind);
void nt_put_pm_flags(NodeTable *nt, int id, unsigned flags);
void nt_put_name_sym(NodeTable *nt, int id, SpSymId sym);
void nt_put_str_sym(NodeTable *nt, int id, const char *key, SpSymId sym);
void nt_put_str(NodeTable *nt, int id, const char *key, const char *val, size_t len);  /* copied */
void nt_put_int(NodeTable *nt, int id, const char *key, long long val);
void nt_put_ref(NodeTable *nt, int id, const char *key, int child);
void nt_put_arr(NodeTable *nt, int id, const char *key, int *ids /*owned*/, int n);
void nt_put_content(NodeTable *nt, int id, const char *content);  /* copied */
#endif
/* Record the source path, or the path of file id `fid` (copied). */
void nt_put_source_file(NodeTable *nt, const char *path);
void nt_put_file(NodeTable *nt, int fid, const char *path);
/* Shift existing file entries at index `>= at` (and nodes' `node_file`
   references to them) up by `count` to open `count` empty slots at `at`.
   No-op when `at >= nt->nfiles` (subsequent `nt_put_file` calls append). */
void nt_insert_file_slots(NodeTable *nt, int at, int count);

/* Print the table in its text form (docs/internals/AST.md): the ROOT,
   SOURCE_FILE and FILE header lines, then each node's N line followed by
   its S, I, F, R and A lines, in id order. --dump-ast writes it. */
void nt_dump(const NodeTable *nt, FILE *out);
/* A hash of every node's type, content and fields (SPINEL_LOWER_CHECK). */
unsigned long long nt_content_hash(const NodeTable *nt);

#ifndef SP_CODEGEN_TU
void nt_add_load_cands(NodeTable *nt, int node, const int *files, int n);
#endif
const int *nt_load_cands(const NodeTable *nt, int node, int *out_n);
void nt_free(NodeTable *nt);

#ifndef SP_CODEGEN_TU
/* Deep-clone the subtree rooted at `root`; returns the new root id (or -1).
   Appends nodes and grows nt->count -- parallel per-node arrays must be
   resized to match afterward. */
int nt_clone_subtree(NodeTable *nt, int root);
/* The same for the nodes of root's own scope: a block, lambda, def or class body written under it is not copied, the
   copy holds the written one (root itself, where it is one). */
int nt_clone_outer(NodeTable *nt, int root);
/* The one node, whose copy holds the children it has: for a change to a node that another parent may hold too. */
int nt_clone_node(NodeTable *nt, int id);
#endif
/* Does any node under `root` have kind `k`? (descends every ref and array field) */
int nt_subtree_has_kind(const NodeTable *nt, int root, NodeKind k);
/* Does any node under `root` have a kind in ks[0..nk)? */
int nt_subtree_has_any_kind(const NodeTable *nt, int root, const NodeKind *ks, int nk);
/* Does the subtree rooted at `root` contain node `target`? */
int nt_subtree_contains(const NodeTable *nt, int root, int target);
int nt_subtree_has_super(const NodeTable *nt, int root);   /* a super anywhere under root, nested defs included */
/* Does any node under `root` carry the name `name` (a local, a parameter, a call)? */
int nt_subtree_has_name(const NodeTable *nt, int root, const char *name);
/* Set mark[id] for every node under `root`; one marked already is not entered */
void nt_subtree_mark(const NodeTable *nt, int root, unsigned char *mark);
/* The name a constant write (`Pt = ...`, `::Pt = ...`, `Box::Pt ||= ...`, a
   multiple assignment's target) gives a value, or NULL for another node */
const char *nt_const_write_name(const NodeTable *nt, int id);
/* Is node id (par[] its parents) an unconditional statement of a file's top
   level, or of class and module bodies that are: never inside a branch, loop,
   method, block, singleton class or a value? */
int nt_in_top_or_class_body(const NodeTable *nt, const int *par, int id);
/* The ids of the subtrees at roots[0..n), each once, in walk order (a node
   two roots share is listed once): a malloc'd list the caller frees, its
   length in *out. A walk of those subtrees alone. */
int *nt_subtree_ids(NodeTable *nt, const int *roots, int n, int *out);
/* Where node `id` came from, for a node appended after nt_track_origins:
   the node it is a copy of (*how 'c'), or the node it was first linked
   under (*how 'r', *a the ref field's index; *how 'a', *a the array
   field's index). *pass is a hash of the name of the pass that appended it
   (nt_set_pass; 0 outside one), and *k counts from 1 the nodes that pass
   gave this same origin. -1 for any other node, or one not linked anywhere
   yet. comp_node_tag names an appended node from this, so the name is the
   same whenever it is asked and whichever passes ran before. */
int nt_origin(const NodeTable *nt, int id, char *how, int *a, unsigned *pass, int *k);
/* The node `id` is a copy of (nt_origin's 'c' link: nt_clone_subtree made
   it), or -1 for any other node: one parsed, one first linked under a
   parent, one linked nowhere yet. A clone's own source may be a clone, so
   a caller that follows the chain bounds its steps. */
int nt_clone_source(const NodeTable *nt, int id);
void nt_track_origins(NodeTable *nt);   /* from the nodes appended next on */
const char *nt_set_pass(NodeTable *nt, const char *pass);   /* the one before */
#ifndef SP_CODEGEN_TU
void nt_subtree_blank(NodeTable *nt, int id);   /* every node of the subtree a NilNode */
void nt_swap_nodes(NodeTable *nt, int a, int b);
/* Copy the subtree at root of src into dst; the new root's id, or -1. */
int nt_import_subtree(NodeTable *dst, const NodeTable *src, int root);
/* `node`, appended since nt_track_origins, given its origin by hand: `from`
   (how, a) as the first link under a parent would give it, for a node named
   before it is linked (a grafted text's statement, from the class_eval that
   held the text) */
void nt_origin_set(NodeTable *nt, int node, int from, char how, int a);
#endif
/* Are a call's arguments all positional -- no splat, no block argument? (A
   braceless trailing hash is one positional argument to the builtin surface.)
   The face table's rows describe positional calls, and the two halves that
   read it treat the other shapes alike. */
int nt_call_args_plain(const NodeTable *nt, int id);
void nt_interp_flatten(const NodeTable *nt, int id, int **out, int *n, int *cap);
int interp_is_literal_fold(const NodeTable *nt, int id);
int str_literal_ascii(const NodeTable *nt, int id);

/* ---- synthetic node construction ----
   Append a freshly-typed node and populate its fields, for desugaring AST
   in-place (e.g. a forwarded `&callable` into an equivalent block). Each
   nt_new_node grows nt->count; like nt_clone_subtree, callers must resize the
   parallel per-node arrays (comp_grow_node_arrays) afterward. The set_* helpers
   overwrite a field of the same key if present, else append it. */
#ifndef SP_CODEGEN_TU
int  nt_new_kind(NodeTable *nt, NodeKind kind);                    /* new id, -1 on OOM */
int  nt_new_node(NodeTable *nt, const char *type);                 /* new id, -1 on OOM */
void nt_node_set_kind(NodeTable *nt, int id, NodeKind kind);       /* retype in place */
void nt_node_set_type(NodeTable *nt, int id, const char *type);    /* retype in place */
/* Hide node id from its kind (a NilNode, its fields kept), its kind and flags kept in *kind and *flags; and back */
void nt_node_park(NodeTable *nt, int id, unsigned char *kind, unsigned char *flags);
void nt_node_unpark(NodeTable *nt, int id, unsigned char kind, unsigned char flags);
void nt_node_reset_kind(NodeTable *nt, int id, NodeKind kind);
void nt_node_reset_kind_keep_loc(NodeTable *nt, int id, NodeKind kind);
void nt_node_reset(NodeTable *nt, int id, const char *type);
void nt_node_reset_keep_loc(NodeTable *nt, int id, const char *type);
void nt_node_set_str(NodeTable *nt, int id, const char *key, const char *val);
void nt_node_set_name_sym(NodeTable *nt, int id, SpSymId sym);
void nt_node_set_int(NodeTable *nt, int id, const char *key, long long val);
#endif
#if !defined(SP_CODEGEN_TU) || defined(SP_CODEGEN_ALLOW_NODE_MUT)
void nt_node_set_ref(NodeTable *nt, int id, const char *key, int child);
#endif
#ifndef SP_CODEGEN_TU
void nt_node_set_arr(NodeTable *nt, int id, const char *key, const int *ids, int n);
#endif
/* see NodeTable.edited */
static inline void nt_edited_reset(NodeTable *nt) { nt->nedited = 0; nt->edited_over = 0; }
void nt_version_bump_unnoted(NodeTable *nt);
/* see NodeTable.watched */
static inline void nt_watch_start(NodeTable *nt) { nt->watching = 1; nt->nwatched = 0; nt->watch_over = 0; }
void nt_watch_stop(NodeTable *nt);
/* Point parent's references to child old, in its ref fields and its array
   fields, at with instead. */
#ifndef SP_CODEGEN_TU
void nt_replace_child(NodeTable *nt, int parent, int old, int with);
#endif
/* Each node's parent (-1 for a root and for a node no slot holds), the same
   map an_parent_map makes, kept on the table and updated by its edits
   rather than rebuilt after each. Borrowed: it changes under a caller that
   edits. A node added, nt_swap_nodes, nt_truncate, and a node the highest
   of two holders lets go of replace it (the last three rebuild
   it at the next ask), and the next ask frees the one replaced. */
const int *nt_parents(NodeTable *nt);
/* Borrow-counted parent map: pins retired par_old maps until matching
   nt_parents_unpin so nested nt_parents calls cannot free a borrowed map. */
const int *nt_parents_pin(const NodeTable *nt);
void       nt_parents_unpin(const NodeTable *nt);
/* Fresh heap copy of the maintained parent map (populating nt->par if absent
   without freeing par_old). Caller frees the returned array. */
int       *nt_parents_copy(const NodeTable *nt);
#ifndef SP_CODEGEN_TU
/* Drop the nodes from `count` on, which nothing may hold. */
void nt_truncate(NodeTable *nt, int count);
/* Record target node id of a dropped constant path write (self-alias). */
void nt_note_dropped_target(NodeTable *nt, int target);
/* A slot of `parent` that held `old` holds `with` now, written without the
   table's setters (nt_parents follows it). */
void nt_parents_moved(NodeTable *nt, int parent, int old, int with);
int  nt_new_int(NodeTable *nt, long long v);                     /* a new IntegerNode */
/* Gives node id the source position (line, file, column) of node like,
   as a node a rewrite makes in like's place. */
void nt_copy_loc(NodeTable *nt, int id, int like);
/* A new StringNode of text s, positioned like `like` (none for -1). */
int  nt_new_str_like(NodeTable *nt, int like, const char *s);
/* Marks a String literal a rewrite made (`n`, answered) frozen, as the
   parser makes every literal of the program's: one the rewrite's own code
   reads and never hands out (a table key, a bound, an operand of a
   comparison, a part or the head of a message it builds), or an answer
   CRuby freezes (defined?'s). Its handle is the literal's static object;
   an unfrozen one is a new String at each evaluation, allocated where it
   is read as a handle. A literal that becomes a value of the program's
   where CRuby's is a new String (an error's message) stays unfrozen. */
int  nt_str_freeze(NodeTable *nt, int n);
/* nt_new_str_like, frozen (nt_str_freeze). */
int  nt_new_frozen_str_like(NodeTable *nt, int like, const char *s);
#endif
/* Are the nodes appended at or after id `from` all local variable reads?
   Such a read is a leaf, so a whole-tree index built before it was appended
   (one that reads no local variable read) is still the index of the table. */
int  nt_appended_only_local_reads(const NodeTable *nt, int from);
/* Start watching the nodes below the count for edits (low_mark, low_edited_id). */
void nt_low_watch(NodeTable *nt);
/* Start watching the nodes below the count for SelfOnlyFacts (sof_mark). */
void nt_sof_watch(NodeTable *nt);
/* ...and for the index of the names the program may define (mdx_mark). */
void nt_mdx_watch(NodeTable *nt);
/* ...and for the feature-hook scan (feat_mark). */
void nt_feat_watch(NodeTable *nt, int mark);
/* True for `@x op= v`, `@x ||= v`, or `@x &&= v`. */
static inline int nt_is_ivar_compound_write(NodeKind k) {
  return k == NK_InstanceVariableOperatorWriteNode ||
         k == NK_InstanceVariableOrWriteNode ||
         k == NK_InstanceVariableAndWriteNode;
}
/* Is node `id` attached to a live program root (not in a detached clone or
   discarded branch)? */
static inline int nt_in_program_tree(const NodeTable *nt, const int *par, int id) {
  if (id < 0 || !par) return 0;
  int q = id;
  while (par[q] >= 0) q = par[q];
  return nt_kind(nt, q) == NK_ProgramNode;
}
/* Splice `ins[0..nins)` into array field `key` of node `id`, replacing `del`
   elements starting at `pos` (`pos < 0` or `pos > len` appends at the end).
   Uses a stack buffer for <= 64 elements to avoid transient heap allocations. */
void nt_arr_splice(NodeTable *nt, int id, const char *key, int pos, int del, const int *ins, int nins);
/* Replace element `pos` of array field `key` on node `id` (no-op if out of bounds). */
void nt_arr_replace(NodeTable *nt, int id, const char *key, int pos, int elem);
static inline void nt_arr_prepend(NodeTable *nt, int id, const char *key, int elem) {
  nt_arr_splice(nt, id, key, 0, 0, &elem, 1);
}
static inline void nt_arr_append(NodeTable *nt, int id, const char *key, int elem) {
  nt_arr_splice(nt, id, key, -1, 0, &elem, 1);
}
/* Insert `elem` at `pos` (`pos < 0` is a no-op; `pos > len` appends). */
static inline void nt_arr_insert(NodeTable *nt, int id, const char *key, int pos, int elem) {
  if (pos >= 0) nt_arr_splice(nt, id, key, pos, 0, &elem, 1);
}
/* Start watching the nodes below the count for the load record (elab_mark). */
void nt_elab_watch(NodeTable *nt);
void nt_swap_watch(NodeTable *nt);
/* Reset elab_low_edit after an incremental lr_points_extend. */
void nt_elab_ext_watch(NodeTable *nt);
/* A new ConstantPathNode `parent::name` (`::name` for parent -1), its place
   copied from like, named and linked as it is made. Its making bumps no
   const_ver, as nt_new_node's append of a constant read does not: no
   reader keyed on const_ver has seen the node. A caller whose name a
   by-name scan of the constant reads looks for (program_has_basic_object's
   BasicObject) names the node by nt_node_set_str instead, which bumps it.
   -1 on OOM. */
#ifndef SP_CODEGEN_TU
int  nt_new_const_path(NodeTable *nt, int like, const char *name, int parent);
/* ...and a new ConstantReadNode `name`, on the same terms. */
int  nt_new_const_read(NodeTable *nt, const char *name);
#endif
/* The table's version when an index was built. */
typedef struct { unsigned version; } NtStamp;
NtStamp nt_stamp(const NodeTable *nt);
int  nt_stamp_holds(const NodeTable *nt, NtStamp s);

/* Accessors. id must be in [0, nt->count). Out-of-range ids return the
   given defaults so callers can walk freely without bounds checks. */
/* Resolve a `node_file` id to its source path, or NULL if out of range.
   Used by codegen to emit `#line N "path"` directives in multi-file builds.
   One path can have two ids (a `#<SPINEL_SOURCE>` marker's name that a file
   of that path and the file the marker is in disagree about deferring), so
   two nodes are in the same file when their paths are equal, not their ids. */
const char *nt_file_path(const NodeTable *nt, int fid);
/* The file's `# spinel: defer-refusals` magic comment: set, and asked */
void nt_put_file_defers(NodeTable *nt, int fid);
int nt_file_defers(const NodeTable *nt, int fid);
/* Where `require` found a file (the parser's sp_lib_lookup): lib/, a `-I`
   root, builtins/ or a pre-installed package; SP_LIB_NONE for a file of
   the program's own (the entry, a require_relative, a load). */
enum { SP_LIB_NONE, SP_LIB_LIB, SP_LIB_ROOT, SP_LIB_BUILTIN, SP_LIB_PACKAGE };
/* The file's tier: set, and asked */
void nt_put_file_tier(NodeTable *nt, int fid, int tier);
int nt_file_tier(const NodeTable *nt, int fid);

/* Node type string ("CallNode"), or NULL if unset (NK_NONE). */
static inline const char *nt_type(const NodeTable *nt, int id) {
  NT_WORK();
  if (id < 0 || id >= nt->count) return NULL;
  unsigned char k = nt->nodes[id].kind;
  return k ? sp_kind_names[k - 1] : NULL;
}          /* NULL if unset */
#define NT_CF_IGNORE_VIS      (1u << 0)
#define NT_CF_SAFE_NAV        (1u << 1)
#define NT_CF_ATTR_WRITE      (1u << 2)
#define NT_CF_VCALL           (1u << 3)
#define NT_CF_DYN_ARM         (1u << 4)
#define NT_CF_SELF_CALL       (1u << 5)
#define NT_CF_FZL             (1u << 6)
#define NT_CF_SELF_MADE       (1u << 7)
#define NT_CF_MADE_TO_A       (1u << 8)
#define NT_CF_KERNEL_RECV     (1u << 9)
#define NT_CF_ROOT_ANCHORED   (1u << 10)
#define NT_CF_STANDS_WRITTEN  (1u << 11)
#define NT_CF_ALIAS_FORWARDER (1u << 12)
#define NT_CF_IMPLICIT_IT     (1u << 13)
#define NT_CF_VIS_ENFORCE     (1u << 14)
#define NT_CF_SEND_BLIND      (1u << 15)
#define NT_CF_COUNT           16
extern const char *const NT_CFLAG_KEYS[NT_CF_COUNT];
static inline unsigned short nt_cflags(const NodeTable *nt, int id) {
  return (id >= 0 && id < nt->count) ? nt->nodes[id].cflags : 0;
}
NT_INLINE int nt_is_name_key(const char *key) {
  return nt_key_eq(key, "name");
}
NT_COLD const char *nt_str_cold(const SpNode *nd, const char *key, unsigned d) {
  for (int j = 0; j < nd->ns; j++)
    if (nd->s[j].disc == d && sp_streq(nd->s[j].key, key)) return nd->s[j].val;
  return NULL;
}
NT_INLINE const char *nt_str(const NodeTable *nt, int id, const char *key) {
  NT_WORK();
  if (id < 0 || id >= nt->count) return NULL;
  const SpNode *nd = &nt->nodes[id];
  if (nt_is_name_key(key)) {
    SpSymId sid = nd->name_sym;
    return sid ? nt->sym_cstr[sid] : NULL;
  }
  return nd->ns ? nt_str_cold(nd, key, sp_field_disc(key)) : NULL;
}
/* Overwrite an existing string field's value (no-op if the key is absent).
   Returns 1 if the field was found and updated. */
#ifndef SP_CODEGEN_TU
int         nt_set_str(NodeTable *nt, int id, const char *key, const char *val);
#endif
NT_COLD size_t nt_str_len_cold(const SpNode *nd, const char *key, unsigned d) {
  for (int j = 0; j < nd->ns; j++)
    if (nd->s[j].disc == d && sp_streq(nd->s[j].key, key)) return nd->s[j].val_len;
  return 0;
}
NT_INLINE size_t nt_str_len(const NodeTable *nt, int id, const char *key) {
  if (id < 0 || id >= nt->count) return 0;
  const SpNode *nd = &nt->nodes[id];
  if (nt_is_name_key(key)) {
    SpSymId sid = nd->name_sym;
    return sid ? nt->sym_len[sid] : 0;
  }
  return nd->ns ? nt_str_len_cold(nd, key, sp_field_disc(key)) : 0;
}
/* Whether the string field `key` is `lit` over its whole stored length: a
   value with an embedded NUL (`:"half\0x"`) is another string. */
static inline int nt_str_is(const NodeTable *nt, int id, const char *key, const char *lit) {
  const char *v = nt_str(nt, id, key);
  return v && nt_str_len(nt, id, key) == strlen(lit) && sp_streq(v, lit);
}
static const char *const NT_POS_KEYS[4] = { "node_line", "node_file", "node_col", "node_bi" };
/* The slot a position key is held in (SpNode.pos), -1 for any other key.
   With a literal key, as the callers pass, it folds to a constant. */
NT_INLINE int nt_pos_slot(const char *key) {
  if (nt_key_eq(key, "node_line")) return 0;
  if (nt_key_eq(key, "node_file")) return 1;
  if (nt_key_eq(key, "node_col")) return 2;
  if (nt_key_eq(key, "node_bi")) return 3;
  return -1;
}
NT_INLINE int nt_cflag_slot(const char *key) {
  if (nt_key_eq(key, "ignore_visibility")) return 0;
  if (nt_key_eq(key, "safe_nav")) return 1;
  if (nt_key_eq(key, "attr_write")) return 2;
  if (nt_key_eq(key, "vcall")) return 3;
  if (nt_key_eq(key, "dyn_arm")) return 4;
  if (nt_key_eq(key, "self_call")) return 5;
  if (nt_key_eq(key, "fzl")) return 6;
  if (nt_key_eq(key, "self_made")) return 7;
  if (nt_key_eq(key, "made_to_a")) return 8;
  if (nt_key_eq(key, "kernel_recv")) return 9;
  if (nt_key_eq(key, "root_anchored")) return 10;
  if (nt_key_eq(key, "stands_written")) return 11;
  if (nt_key_eq(key, "alias_forwarder")) return 12;
  if (nt_key_eq(key, "implicit_it")) return 13;
  if (nt_key_eq(key, "vis_enforce")) return 14;
  if (nt_key_eq(key, "send_blind")) return 15;
  return -1;
}
NT_COLD long long nt_int_cold(const SpNode *nd, const char *key, unsigned d, long long dflt) {
  for (int j = 0; j < nd->ni; j++)
    if (nd->i[j].disc == d && sp_streq(nd->i[j].key, key)) return nd->i[j].val;
  return dflt;
}
NT_INLINE long long nt_int(const NodeTable *nt, int id, const char *key, long long dflt) {
  NT_WORK();
  if (id < 0 || id >= nt->count) return dflt;
  const SpNode *nd = &nt->nodes[id];
  int ps = nt_pos_slot(key);
  if (ps >= 0) return (nd->posmask >> ps) & 1 ? nd->pos[ps] : dflt;
  int cs = nt_cflag_slot(key);
  if (cs >= 0) return (nd->cmask >> cs) & 1 ? (long long)((nd->cflags >> cs) & 1) : dflt;
  if (nt_key_eq(key, "decl")) {
    if (nd->himask & NT_HI_DECL) return (long long)nd->decl;
    return nd->ni ? nt_int_cold(nd, key, sp_field_disc(key), dflt) : dflt;
  }
  if (nt_key_eq(key, "depth")) {
    if (nd->himask & NT_HI_DEPTH) return (long long)nd->depth;
    return nd->ni ? nt_int_cold(nd, key, sp_field_disc(key), dflt) : dflt;
  }
  if (nt_key_eq(key, "value")) {
    if (nd->himask & NT_HI_VALUE) return nd->hval;
    return ((nd->himask & NT_HI_FLAGS) && nd->ni) ? nt_int_cold(nd, key, sp_field_disc(key), dflt) : dflt;
  }
  if (nt_key_eq(key, "flags")) {
    if (nd->himask & NT_HI_FLAGS) return nd->hval;
    return ((nd->himask & NT_HI_VALUE) && nd->ni) ? nt_int_cold(nd, key, sp_field_disc(key), dflt) : dflt;
  }
  return nd->ni ? nt_int_cold(nd, key, sp_field_disc(key), dflt) : dflt;
}
/* PM_PARAMETER_FLAGS_REPEATED_PARAMETER (bit 2 of a parameter node's
   "flags"): the node repeats a name an earlier parameter of the same list
   bound, which Ruby allows for an underscore-prefixed name. */
#define NT_PARAM_REPEATED 4
static inline int nt_param_repeated(const NodeTable *nt, int id) {
  return (nt_int(nt, id, "flags", 0) & NT_PARAM_REPEATED) != 0;
}
/* Prism's node flags that flatten_node keeps in a node's "flags" integer: a
   RangeNode's, a WhileNode's and UntilNode's, and a regexp literal's. Their
   bits overlap (a range's EXCLUDE_END, a loop's BEGIN_MODIFIER and a
   regexp's IGNORE_CASE are all 4), so a bit is read through the predicate for
   its node kind, which answers 0 for any other kind, never by testing
   "flags" against a number. spinel_parse.c asserts each value below against
   Prism's own constant. */
#define NT_RANGE_EXCLUDE_END 4     /* PM_RANGE_FLAGS_EXCLUDE_END */
#define NT_LOOP_BEGIN_MODIFIER 4   /* PM_LOOP_FLAGS_BEGIN_MODIFIER */
#define NT_RE_IGNORE_CASE 4        /* PM_REGULAR_EXPRESSION_FLAGS_IGNORE_CASE */
#define NT_RE_EXTENDED 8           /* PM_REGULAR_EXPRESSION_FLAGS_EXTENDED */
#define NT_RE_MULTI_LINE 16        /* PM_REGULAR_EXPRESSION_FLAGS_MULTI_LINE */
#define NT_RE_ONCE 32              /* PM_REGULAR_EXPRESSION_FLAGS_ONCE */
#define NT_RE_EUC_JP 64            /* PM_REGULAR_EXPRESSION_FLAGS_EUC_JP */
#define NT_RE_ASCII_8BIT 128       /* PM_REGULAR_EXPRESSION_FLAGS_ASCII_8BIT */
#define NT_RE_WINDOWS_31J 256      /* PM_REGULAR_EXPRESSION_FLAGS_WINDOWS_31J */
#define NT_RE_UTF_8 512            /* PM_REGULAR_EXPRESSION_FLAGS_UTF_8 */
/* Map NT_RE_* Prism option flags to the regexp engine's bitmask. */
static inline int nt_regexp_engine_flags(int pf) {
  int f = 0;
  if (pf & NT_RE_IGNORE_CASE) f |= 1;
  if (pf & NT_RE_EXTENDED) f |= 8;
  if (pf & NT_RE_MULTI_LINE) f |= 6;
  if (pf & NT_RE_UTF_8) f |= 16;
  if (pf & NT_RE_EUC_JP) f |= 16 | 64;
  if (pf & NT_RE_WINDOWS_31J) f |= 16 | 128;
  if (pf & NT_RE_ASCII_8BIT) f |= 32;
  return f;
}
/* A range literal that excludes its end (`a...b`). */
static inline int nt_range_excl(const NodeTable *nt, int id) {
  return nt_kind(nt, id) == NK_RangeNode && (nt_int(nt, id, "flags", 0) & NT_RANGE_EXCLUDE_END) != 0;
}
/* Does range literal id build without raising: an end absent or nil, or
   both ends literals of one family that compares (two numbers, two Strings,
   two Symbols)? Any other pair makes Range.new ask `<=>`, and an answer of
   nil raises ArgumentError (`1.."a"`); an end that is no literal makes the
   call nt_implied_calls lists. */
int nt_range_lit_builds(const NodeTable *nt, int id);
#ifndef SP_CODEGEN_TU
/* A range a desugar builds says whether it excludes its end the way the
   parser does. */
static inline void nt_range_set_excl(NodeTable *nt, int id, int excl) {
  nt_node_set_int(nt, id, "flags", excl ? NT_RANGE_EXCLUDE_END : 0);
}
#endif
/* A `while` or `until` loop that tests after its body (`begin ... end while
   c`): the body runs once before the first test. */
static inline int nt_loop_post(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  return (k == NK_WhileNode || k == NK_UntilNode) &&
         (nt_int(nt, id, "flags", 0) & NT_LOOP_BEGIN_MODIFIER) != 0;
}
/* A regexp literal's option bits, a mask of the NT_RE_* values (0 for any
   other node). */
static inline int nt_regexp_opts(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (k != NK_RegularExpressionNode && k != NK_InterpolatedRegularExpressionNode) return 0;
  return (int)nt_int(nt, id, "flags", 0);
}
/* PM_CALL_NODE_FLAGS_SAFE_NAVIGATION: the call is written `recv&.name`
   (also on the call-operator write nodes, `recv&.name += 1`). The parser
   exports it as the `safe_nav` flag, set only when Prism set it, and a
   desugar that turns the call into a plain one clears it, as it clears
   `vcall`. A node without the field is not a safe navigation. */
static inline int nt_safe_nav(const NodeTable *nt, int id) {
  return nt_int(nt, id, "safe_nav", 0) != 0;
}
#ifndef SP_CODEGEN_TU
static inline void nt_set_safe_nav(NodeTable *nt, int id, int on) {
  if (on || nt_safe_nav(nt, id)) nt_node_set_int(nt, id, "safe_nav", on ? 1 : 0);
}
#endif
/* PM_CALL_NODE_FLAGS_VARIABLE_CALL: the call is a bare identifier (`foo`,
   no receiver, no parentheses, no arguments), which Ruby resolves as a local
   variable first and only then as a method. The parser exports it as the
   `vcall` flag, set only when Prism set it, and a desugar that gives the call
   a receiver clears it with nt_set_vcall. A node without the field is not a
   variable call. */
static inline int nt_vcall(const NodeTable *nt, int id) {
  return nt_int(nt, id, "vcall", 0) != 0;
}
#ifndef SP_CODEGEN_TU
static inline void nt_set_vcall(NodeTable *nt, int id, int on) {
  if (on || nt_vcall(nt, id)) nt_node_set_int(nt, id, "vcall", on ? 1 : 0);
}
#endif
/* PM_CALL_NODE_FLAGS_IGNORE_VISIBILITY: a receiverless call or a literal
   `self` receiver may call a private method. Parenthesized self does not.
   Index targets deny it: CRuby refuses private []= in masgn and for.
   Desugars preserve this permission when spelling the same call differently,
   set it for a synthesized self call, and clear it for a different receiver. */
static inline int nt_ignore_visibility(const NodeTable *nt, int id) {
  return nt_int(nt, id, "ignore_visibility", 0) != 0;
}
#ifndef SP_CODEGEN_TU
static inline void nt_set_ignore_visibility(NodeTable *nt, int id, int on) {
  nt_node_set_int(nt, id, "ignore_visibility", on ? 1 : 0);
}
#endif
/* Visibility-enforcing rewrite (e.g., `recv.public_send(:m)`): enforces
   public visibility even on implicit/explicit `self`. */
static inline int nt_vis_enforce(const NodeTable *nt, int id) {
  return nt_int(nt, id, "vis_enforce", 0) != 0;
}
#ifndef SP_CODEGEN_TU
static inline void nt_set_vis_enforce(NodeTable *nt, int id, int on) {
  if (on || nt_vis_enforce(nt, id)) nt_node_set_int(nt, id, "vis_enforce", on ? 1 : 0);
}
#endif
/* Visibility-bypassing rewrite (e.g., `recv.send(:m)`): reaches private
   methods on explicit receivers and routes through send-blind dispatch. */
static inline int nt_send_blind(const NodeTable *nt, int id) {
  return nt_int(nt, id, "send_blind", 0) != 0;
}
/* Any of the marks of `mask` (NT_CF_SEND_BLIND, NT_CF_VIS_ENFORCE), read in one
   step: for the paths that ask it of every value or call. */
static inline int nt_send_marks(const NodeTable *nt, int id, unsigned mask) {
  return id >= 0 && id < nt->count && (nt->nodes[id].cflags & mask) != 0;
}
#ifndef SP_CODEGEN_TU
static inline void nt_set_send_blind(NodeTable *nt, int id, int on) {
  if (on || nt_send_blind(nt, id)) nt_node_set_int(nt, id, "send_blind", on ? 1 : 0);
}
/* A synthesized implicit-self call spells its receiver explicitly while
   retaining the private-call permission of the receiverless form. An
   explicit denial from a public_send rewrite stays denied. The call is
   marked (nt_self_receiver_made): a desugar of a written `self.` leaves it. */
static inline void nt_set_self_receiver(NodeTable *nt, int id, int receiver) {
  nt_node_set_ref(nt, id, "receiver", receiver);
  nt_set_ignore_visibility(nt, id, nt_ignore_visibility(nt, id));
  nt_node_set_int(nt, id, "self_made", 1);
}
#endif
static inline int nt_self_receiver_made(const NodeTable *nt, int id) {
  return nt_int(nt, id, "self_made", 0) != 0;
}
/* PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE: the call is written as an assignment,
   `recv.name = v`, `recv.name=(v)` or `recv[i] = v`, so its value is the
   argument whatever the writer returns. The parser exports it as the
   `attr_write` flag, set only when Prism set it, and a desugar that builds
   such an assignment sets it with nt_set_attr_write (a desugar that makes
   the call plain clears it). `recv.send(:name=, v)` and `recv.[]=(i, v)` are
   not assignments, and a node without the field is not one. */
static inline int nt_attr_write(const NodeTable *nt, int id) {
  return nt_int(nt, id, "attr_write", 0) != 0;
}
#ifndef SP_CODEGEN_TU
static inline void nt_set_attr_write(NodeTable *nt, int id, int on) {
  if (on || nt_attr_write(nt, id)) nt_node_set_int(nt, id, "attr_write", on ? 1 : 0);
}
#endif
/* Typed compiler-pass boolean annotations stored in NodeTable.pass_flags
   (64-bit per node) instead of string-keyed SpNode.i entries. Cloned, swapped,
   imported, and reset automatically alongside the node. */
#define NT_PF_BUILTIN_ONLY        (UINT64_C(1) << 0)
#define NT_PF_ENGINE_CHECK        (UINT64_C(1) << 1)
#define NT_PF_SCLASS_VALUE        (UINT64_C(1) << 2)
#define NT_PF_ENUM_PROG_DEF       (UINT64_C(1) << 3)
#define NT_PF_NODE_IN_PLACE       (UINT64_C(1) << 4)
#define NT_PF_HASH_BRACKETS       (UINT64_C(1) << 5)
#define NT_PF_BIV_SHARED          (UINT64_C(1) << 6)
#define NT_PF_PRIVATE_HELPER      (UINT64_C(1) << 7)
#define NT_PF_EVENT_HOOK          (UINT64_C(1) << 8)
#define NT_PF_DESUGAR_BUILTIN     (UINT64_C(1) << 9)
#define NT_PF_BX_DONE             (UINT64_C(1) << 10)
#define NT_PF_SG_UNTRACED_REFUSED (UINT64_C(1) << 11)
#define NT_PF_MASGN_EV            (UINT64_C(1) << 12)
#define NT_PF_DIR_AREF            (UINT64_C(1) << 13)  /* a Dir.glob call written as Dir[] */
#define NT_PF_YIELDER_WAIT        (UINT64_C(1) << 14)  /* recheck << after constructor registration */
#define NT_PF_TO_H_PAIRS          (UINT64_C(1) << 15)  /* a to_h lowered from a Hash's, a Range's or an Enumerator's block form */
#define NT_PF_PUBLIC_CAPTURE      (UINT64_C(1) << 16)
#define NT_PF_RT_PROBE            (UINT64_C(1) << 17)
#define NT_PF_MM_SPLIT            (UINT64_C(1) << 18)
#define NT_PF_COND_LONE_DISP      (UINT64_C(1) << 19)
#define NT_PF_IE_SELF             (UINT64_C(1) << 20)
#define NT_PF_DISP_MADE           (UINT64_C(1) << 21)
#define NT_PF_MIXIN_BY_RECORD     (UINT64_C(1) << 22)
#define NT_PF_COND_DISPATCH       (UINT64_C(1) << 23)
#define NT_PF_ENUM_SUPER          (UINT64_C(1) << 24)
#define NT_PF_COND_ARM            (UINT64_C(1) << 25)
#define NT_PF_STP_ARITY           (UINT64_C(1) << 26)
#define NT_PF_IE_USITE            (UINT64_C(1) << 27)
#define NT_PF_RSELF_VCALL         (UINT64_C(1) << 28)
#define NT_PF_COND_LONE           (UINT64_C(1) << 29)
#define NT_PF_SYM_PROC_BLOCK      (UINT64_C(1) << 30)
#define NT_PF_BAM_ACCESSOR        (UINT64_C(1) << 31)
#define NT_PF_FWD_YIELD            (UINT64_C(1) << 32)
#define NT_PF_CMX_BI               (UINT64_C(1) << 33)
#define NT_PF_NIL_SPLIT_KEPT       (UINT64_C(1) << 34)
#define NT_PF_IMPLIED_CONV         (UINT64_C(1) << 35)
#define NT_PF_BODY_MIXIN_DECLINED  (UINT64_C(1) << 36)
#define NT_PF_ENUM_OWN_DEF         (UINT64_C(1) << 37)
#define NT_PF_RSELF_MAKER          (UINT64_C(1) << 38)
#define NT_PF_BX_OPAQUE            (UINT64_C(1) << 39)
#define NT_PF_ALIAS_RECV           (UINT64_C(1) << 40)
#define NT_PF_KERNEL_MOD_CALL      (UINT64_C(1) << 41)
#define NT_PF_DSEND_MM             (UINT64_C(1) << 42)
#define NT_PF_BLOCK_MADE_BODY      (UINT64_C(1) << 43)
#define NT_PF_COND_RAISE_ELS       (UINT64_C(1) << 44)
#define NT_PF_ENUM_STREAM_SPLIT    (UINT64_C(1) << 45)
#define NT_PF_COND_DEF_REFL        (UINT64_C(1) << 46)
#define NT_PF_SELF_REBOUND         (UINT64_C(1) << 47)
#define NT_PF_ATTR_NAME            (UINT64_C(1) << 48)
#define NT_PF_ATTR_SPLAT           (UINT64_C(1) << 49)
#define NT_PF_DYN_CBT              (UINT64_C(1) << 50)
#define NT_PF_CLASS_TEST           (UINT64_C(1) << 51)
#define NT_PF_BS_LOWERED           (UINT64_C(1) << 52)
#define NT_PF_BODY_EXTEND_DECLINED (UINT64_C(1) << 53)
#define NT_PF_MM_SUPER_RAISE       (UINT64_C(1) << 54)
#define NT_PF_OSTRUCT_KEPT         (UINT64_C(1) << 55)
#define NT_PF_RTM_OR               (UINT64_C(1) << 56)
#define NT_PF_DTB_INNER            (UINT64_C(1) << 57)
#define NT_PF_ENV_KEY              (UINT64_C(1) << 58)
#define NT_PF_DYN_SEND_COMPLETE    (UINT64_C(1) << 59)
#define NT_PF_DISP_RECV_DESC       (UINT64_C(1) << 60)
#define NT_PF_RAISE_EXC_CALL       (UINT64_C(1) << 61)
#define NT_PF_FWD_NIL_TESTED       (UINT64_C(1) << 62)
#define NT_PF_PRINTF_WAIT         (UINT64_C(1) << 63)  /* a splatted bare printf whose self may have one of its own */
#ifndef SP_CODEGEN_TU
void nt_pass_flag_set(NodeTable *nt, int id, uint64_t flag);
void nt_pass_flag_clear(NodeTable *nt, int id, uint64_t flag);
/* Gives dst every pass flag src has, for a copy made field by field. */
void nt_pass_flags_copy(NodeTable *nt, int dst, int src);
#endif
static inline int nt_pass_flag(const NodeTable *nt, int id, uint64_t flag) {
  if (id < 0 || id >= nt->pass_flags_cap || !nt->pass_flags) return 0;
  return (nt->pass_flags[id] & flag) != 0;
}
/* Was the call, on a self an instance_eval block runs with, written as a bare name? Where that self answers none of the
   name it is CRuby's NameError. (bare_miss: the mark of one that asks the classes as `self.name` does) */
static inline int nt_bare_miss(const NodeTable *nt, int id) {
  return nt_pass_flag(nt, id, NT_PF_RSELF_VCALL) || nt_int(nt, id, "bare_miss", 0);
}
/* Is call id a `Hash[...]`: of one argument, written as its to_h until the argument's type is known (hash_brackets_desugar),
   or read by the runtime (sp_hash_brackets_splat)? */
static inline int nt_is_hash_brackets(const NodeTable *nt, int id) {
  const char *nm = nt_str(nt, id, "name");
  return nm && (nt_name_is(nt, id, SYM_TO_H) ? nt_pass_flag(nt, id, NT_PF_HASH_BRACKETS) : strcmp(nm, "__hash_brackets_splat") == 0);
}
#ifndef SP_CODEGEN_TU
void nt_const_id_set(NodeTable *nt, int id, int cid);
void nt_const_id_clear(NodeTable *nt);
#endif
static inline int nt_const_id(const NodeTable *nt, int id) {
  if (!nt || id < 0 || id >= nt->const_id_cap || !nt->const_id) return -1;
  return nt->const_id[id] - 1;
}

#ifndef SP_CODEGEN_TU
/* The call binds the builtin's own method of its name, whatever the program
   defines: a call a desugar wrote for the compiler's own use, or an alias
   that captured the builtin. The desugars write the record through these two,
   and only the call plan reads it (cplan_builtin_call, call_plan.h). The
   record stays on the node, so a clone of the subtree carries it. */
static inline void nt_mark_builtin_call(NodeTable *nt, int id) {
  nt_pass_flag_set(nt, id, NT_PF_BUILTIN_ONLY);
}
/* Call id is Kernel's own module function, called bare: no receiver (a constant the caller drops it from, it blanks),
   and no method the program defines of the name answers it (kernel_recv: a reopening's pass that gives a bare call
   self leaves it, and `def warn(m) = Kernel.warn(m)` did not call itself). */
static inline void nt_set_kernel_fn_call(NodeTable *nt, int id) {
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_pass_flag_set(nt, id, NT_PF_KERNEL_MOD_CALL);
  nt_node_set_int(nt, id, "kernel_recv", 1);
  nt_mark_builtin_call(nt, id);
}
#endif
/* Is some call marked (nt_mark_builtin_call)? 0 says none is. */
static inline int nt_any_builtin_call(const NodeTable *nt) {
  return nt->builtin_marks != 0;
}
#ifndef SP_CODEGEN_TU
static inline void nt_clear_builtin_call(NodeTable *nt, int id) {
  nt_pass_flag_clear(nt, id, NT_PF_BUILTIN_ONLY);
}
/* A desugar that writes a value it computes in place of call id makes the
   call the builtin's identity, `recv.itself`, which binds the builtin
   unconditionally (a program's own `itself` — public, private, attr_reader,
   or reopened on Object — is not what it runs). */
static inline void nt_set_itself_call(NodeTable *nt, int id) {
  nt_node_set_str(nt, id, "name", "itself");
  nt_node_set_int(nt, id, "itself_readback", 1);
  nt_set_ignore_visibility(nt, id, 1);
  nt_mark_builtin_call(nt, id);
  if (nt_int(nt, id, "bx_copy", -1) >= 0) nt_node_set_int(nt, id, "bx_copy", -1);
}
#endif
#define NT_HREF_COUNT 6
extern const char *const NT_HREF_KEYS[NT_HREF_COUNT];
/* The inline slot a hot ref key is held in (SpNode.href), -1 for any other
   key. With a literal key, as callers pass, it folds to a constant. */
NT_INLINE int nt_hot_ref_slot(const char *key) {
  if (nt_key_eq(key, "receiver"))   return 0;
  if (nt_key_eq(key, "arguments"))  return 1;
  if (nt_key_eq(key, "block"))      return 2;
  if (nt_key_eq(key, "body"))       return 3;
  if (nt_key_eq(key, "statements")) return 4;
  if (nt_key_eq(key, "value"))      return 5;
  return -1;
}
extern int g_nt_ref_views;
NT_INLINE int nt_ref_views_active(void) { return __builtin_expect(g_nt_ref_views > 0, 0); }
#ifdef SP_NODE_FACT_OWNER
int  nt_ref_view_push(NodeTable *nt, int id, const char *key, int val);
void nt_ref_view_pop(NodeTable *nt, int idx);
#endif
NT_COLD int nt_ref_cold(const SpNode *nd, const char *key, unsigned d) {
  for (int j = 0; j < nd->nr; j++)
    if (nd->r[j].disc == d && sp_streq(nd->r[j].key, key)) return nd->r[j].ref;
  return -1;
}
NT_INLINE int nt_ref(const NodeTable *nt, int id, const char *key) {
  NT_WORK();
  if (id < 0 || id >= nt->count) return -1;
  const SpNode *nd = &nt->nodes[id];
  int hs = nt_hot_ref_slot(key);
  if (hs >= 0) {
    if ((nd->rmask >> hs) & 1) return nd->href[hs];
    if (nd->nr < 249) return -1;
  }
  return nd->nr ? nt_ref_cold(nd, key, sp_field_disc(key)) : -1;
}
/* The node that names a slot. A constant path assignment carries
   the path on its target, other writes carry the name themselves. */
static inline int nt_slot_node(const NodeTable *nt, int id) {
  uint32_t t = nt_kind_traits(nt_kind(nt, id));
  return (t & NTK_CPATH) && (t & NTK_ASSIGN_W) ? nt_ref(nt, id, "target") : id;
}
/* Is `id` a constant reference whose parent chain contains only constant
   references (no computed parent expression such as `(expr)::D`)? */
static inline int nt_is_static_const_ref(const NodeTable *nt, int id) {
  if (id < 0 || !nt_is_const_ref_kind(nt_kind(nt, id))) return 0;
  for (int x = id; x >= 0; x = nt_kind(nt, x) == NK_ConstantPathNode ? nt_ref(nt, x, "parent") : -1)
    if (!nt_is_const_ref_kind(nt_kind(nt, x))) return 0;
  return 1;
}
extern const char *const NT_HARR_KEYS[4];
NT_INLINE unsigned nt_hot_arr_tag(const char *key) {
  if (nt_key_eq(key, "body"))      return NT_HARR_BODY;
  if (nt_key_eq(key, "arguments")) return NT_HARR_ARGS;
  if (nt_key_eq(key, "elements"))  return NT_HARR_ELEMS;
  return NT_HARR_NONE;
}
NT_COLD const int *nt_arr_cold(const SpNode *nd, const char *key, unsigned d, int *out_n) {
  for (int j = 0; j < nd->na; j++)
    if (nd->a[j].disc == d && sp_streq(nd->a[j].key, key)) {
      if (out_n) *out_n = nd->a[j].n;
      return nd->a[j].ids;
    }
  return NULL;
}
NT_INLINE const int *nt_arr(const NodeTable *nt, int id, const char *key, int *out_n) {
  NT_WORK();
  if (out_n) *out_n = 0;
  if (id < 0 || id >= nt->count) return NULL;
  const SpNode *nd = &nt->nodes[id];
  unsigned tag = nt_hot_arr_tag(key);
  if (tag && (unsigned)(nd->himask & NT_HARR_MASK) == (tag << NT_HARR_SHIFT)) {
    if (out_n) *out_n = nd->harr_n;
    return nd->harr;
  }
  return nd->na ? nt_arr_cold(nd, key, sp_field_disc(key), out_n) : NULL;
}
/* Return the argument array of a CallNode / YieldNode / SuperNode `id`,
   setting *out_n to 0 and returning NULL when it has no ArgumentsNode. */
static inline const int *nt_call_args(const NodeTable *nt, int id, int *out_n) {
  return nt_arr(nt, nt_ref(nt, id, "arguments"), "arguments", out_n);
}
static inline const int *call_args(const NodeTable *nt, int id, int *argc) {
  return nt_call_args(nt, id, argc);
}
enum {
  NT_CP_TARGET            = 1u << 0, /* accept NK_ConstantPathTargetNode */
  NT_CP_WRITE             = 1u << 1, /* accept NK_ConstantWriteNode */
  NT_CP_WRITTEN_NAME      = 1u << 2, /* prefer "written_name" over "name" when set */
  NT_CP_STRIP_OBJECT      = 1u << 3, /* drop one leading "Object::" when n > 1 */
  NT_CP_STRIP_ROOT_OBJECT = 1u << 4, /* drop repeated leading "Object::" when rooted */
  NT_CP_PREFIX_ROOT       = 1u << 5, /* prepend "::" when rooted */
  NT_CP_PARTIAL           = 1u << 6, /* stop at non-const prefix and truncate on overflow */
};
int nt_const_path_text(const NodeTable *nt, int id, char *out, size_t cap,
                       unsigned flags, int *rooted);
/* Same spelling in a caller-owned allocation, or NULL for an invalid path. */
char *nt_const_path_dup(const NodeTable *nt, int id, unsigned flags, int *rooted);
void const_path_written(const NodeTable *nt, int id, char *out, size_t cap);
/* The jump (nt_is_jump) that ends the body of the literal block `blk`, or -1:
   a block ending so never hands its call a value of the body's own. */
static inline int nt_block_tail_jump(const NodeTable *nt, int blk) {
  int bn = 0;
  const int *bd = nt_arr(nt, nt_ref(nt, blk, "body"), "body", &bn);
  return bn > 0 && nt_is_jump(nt, bd[bn - 1]) ? bd[bn - 1] : -1;
}
/* The pattern pat stands for: `in PATTERN if GUARD` (or `unless GUARD`)
   parses as an If/UnlessNode wrapping the real pattern, the wrapper an `in`
   clause's pattern; any other pattern stands for itself */
static inline int nt_unguarded_pattern(const NodeTable *nt, int pat) {
  if (!nt_is_cond_kind(nt_kind(nt, pat)) || nt_ref(nt, pat, "predicate") < 0) return pat;
  int st = nt_ref(nt, pat, "statements"), n = 0;
  const int *body = st >= 0 ? nt_arr(nt, st, "body", &n) : NULL;
  return n >= 1 ? body[0] : pat;
}
/* ---- an argument list's shape ----
   Prism sets ArgumentsNodeFlags on an ArgumentsNode (CONTAINS_SPLAT,
   CONTAINS_MULTIPLE_SPLATS, CONTAINS_KEYWORDS, CONTAINS_KEYWORD_SPLAT,
   CONTAINS_FORWARDING). The table does not keep them: the desugars rewrite
   argument lists (a `foo(*a)` turned into a literal list, arguments added by
   a splice, a SplatNode retyped), so a bit exported at parse time would
   describe the list as written, not as it is. These predicates ask the list
   itself, each time, so they answer from its current children after any
   rewrite and keep nothing to invalidate. A list is a few elements, and the
   scan costs what reading a cached field would: a lookup of the node's
   array, then one kind load per element. A cache on the ArgumentsNode
   would also answer for the whole list, where callers ask about a prefix
   or a tail of it, and would have to be dropped by every edit of the
   array and every retyping of an argument node.

   They take the list the caller already holds, an `arguments` array and its
   length (a call's `arguments`, a yield's, a super's, an index write's; also
   a slice of one), and answer 0 for a missing list. A call's `&blk` is not
   in the list: it is the call's `block`, a BlockArgumentNode
   (nt_call_has_block_arg), except `&:name` for a word-character name or a
   unary operator, which the parser makes a literal block; `&:+`, `&:&` and
   the other binary operators stay a BlockArgumentNode. */
#define NT_ARG_SPLAT 1        /* SplatNode: `*a`, and the anonymous `*` */
#define NT_ARG_KEYWORDS 2     /* KeywordHashNode: `k: v`, `**h` (a trailing hash without braces) */
#define NT_ARG_BLOCK 4        /* BlockArgumentNode as a list element: defensive, Prism and the desugars put `&blk` on the call's block, and the loops that tested for one keep asking */
#define NT_ARG_FORWARDING 8   /* ForwardingArgumentsNode: `...` */
static inline unsigned nt_arg_shape(NodeKind k) {
  switch (k) {
  case NK_SplatNode: return NT_ARG_SPLAT;
  case NK_KeywordHashNode: return NT_ARG_KEYWORDS;
  case NK_BlockArgumentNode: return NT_ARG_BLOCK;
  case NK_ForwardingArgumentsNode: return NT_ARG_FORWARDING;
  default: return 0;
  }
}
/* Does keyword hash kwh hold a `**` (or anything but plain pairs, or none: a `**{}` folded away)? */
static inline int nt_kwh_spreads(const NodeTable *nt, int kwh) {
  int en = 0;
  const int *el = nt_arr(nt, kwh, "elements", &en);
  if (en == 0) return 1;
  for (int j = 0; j < en; j++) if (nt_kind(nt, el[j]) != NK_AssocNode) return 1;
  return 0;
}
/* Is any of argv[0..argc) one of the shapes (a mask of NT_ARG_*)? The single
   shapes below name the common questions; a caller that asks for several
   at once ("no splat, keyword or block argument") passes the mask. */
static inline int nt_argv_has(const NodeTable *nt, const int *argv, int argc, unsigned shapes) {
  if (!argv) return 0;
  for (int i = 0; i < argc; i++)
    if (nt_arg_shape(nt_kind(nt, argv[i])) & shapes) return 1;
  return 0;
}
/* PM_ARGUMENTS_NODE_FLAGS_CONTAINS_SPLAT: does the call spread an array into
   its positionals (`*args`)? */
static inline int nt_argv_has_splat(const NodeTable *nt, const int *argv, int argc) {
  return nt_argv_has(nt, argv, argc, NT_ARG_SPLAT);
}
/* How many of the arguments are splats (CONTAINS_MULTIPLE_SPLATS is
   `> 1`). */
static inline int nt_argv_splat_count(const NodeTable *nt, const int *argv, int argc) {
  int n = 0;
  for (int i = 0; argv && i < argc; i++)
    if (nt_kind(nt, argv[i]) == NK_SplatNode) n++;
  return n;
}
/* Does an ArrayNode contain a SplatNode (`*a`)? Fast-path from Prism's
   PM_ARRAY_NODE_FLAGS_CONTAINS_SPLAT cached in SpNode.pm_flags. */
static inline int nt_array_has_splat(const NodeTable *nt, int arr) {
  if (arr < 0 || arr >= nt->count) return 0;
  const SpNode *nd = &nt->nodes[arr];
  if (nd->kind == NK_ArrayNode && (nd->pm_flags & NT_PMF_VALID) && !(nt->pm_flags_stale & NT_PMF_STALE_ARR))
    return (nd->pm_flags & NT_PMF_ARR_SPLAT) != 0;
  int n = 0; const int *el = nt_arr(nt, arr, "elements", &n);
  for (int i = 0; i < n; i++)
    if (nt_kind(nt, el[i]) == NK_SplatNode) return 1;
  return 0;
}
/* Is every element of KeywordHashNode `kwh` an AssocNode with a SymbolNode key
   (no `**h` splat and no computed/string key)? Fast-path from Prism's
   PM_KEYWORD_HASH_NODE_FLAGS_SYMBOL_KEYS cached in SpNode.pm_flags. */
static inline int nt_kwh_symbol_keys(const NodeTable *nt, int kwh) {
  if (kwh < 0 || kwh >= nt->count) return 1;
  const SpNode *nd = &nt->nodes[kwh];
  if (nd->kind == NK_KeywordHashNode &&
      (nd->pm_flags & (NT_PMF_VALID | NT_PMF_KWH_SYMBOL_KEYS)) == (NT_PMF_VALID | NT_PMF_KWH_SYMBOL_KEYS) &&
      !(nt->pm_flags_stale & NT_PMF_STALE_KWH))
    return 1;
  int n = 0; const int *el = nt_arr(nt, kwh, "elements", &n);
  for (int i = 0; i < n; i++)
    if (nt_kind(nt, el[i]) != NK_AssocNode || nt_kind(nt, nt_ref(nt, el[i], "key")) != NK_SymbolNode)
      return 0;
  return 1;
}
/* Query a Prism PM_ARGUMENTS_NODE_FLAGS_* bit on an ArgumentsNode id in O(1),
   falling back to scanning `arguments` when the node was mutated or synthesized. */
static inline int nt_args_has_splat(const NodeTable *nt, int args) {
  if (args < 0 || args >= nt->count) return 0;
  const SpNode *nd = &nt->nodes[args];
  if (nd->kind == NK_ArgumentsNode && (nd->pm_flags & NT_PMF_VALID) && !(nt->pm_flags_stale & NT_PMF_STALE_ARGS))
    return (nd->pm_flags & NT_PMF_ARGS_SPLAT) != 0;
  int ac = 0; const int *av = nt_arr(nt, args, "arguments", &ac);
  return nt_argv_has_splat(nt, av, ac);
}
static inline int nt_args_has_keywords(const NodeTable *nt, int args) {
  if (args < 0 || args >= nt->count) return 0;
  const SpNode *nd = &nt->nodes[args];
  if (nd->kind == NK_ArgumentsNode && (nd->pm_flags & NT_PMF_VALID) && !(nt->pm_flags_stale & NT_PMF_STALE_ARGS))
    return (nd->pm_flags & NT_PMF_ARGS_KEYWORDS) != 0;
  int ac = 0; const int *av = nt_arr(nt, args, "arguments", &ac);
  return nt_argv_has(nt, av, ac, NT_ARG_KEYWORDS);
}
static inline int nt_args_has_forwarding(const NodeTable *nt, int args) {
  if (args < 0 || args >= nt->count) return 0;
  const SpNode *nd = &nt->nodes[args];
  if (nd->kind == NK_ArgumentsNode && (nd->pm_flags & NT_PMF_VALID) && !(nt->pm_flags_stale & NT_PMF_STALE_ARGS))
    return (nd->pm_flags & NT_PMF_ARGS_FORWARDING) != 0;
  int ac = 0; const int *av = nt_arr(nt, args, "arguments", &ac);
  return nt_argv_has(nt, av, ac, NT_ARG_FORWARDING);
}
/* O(1) fast-path from Prism's PM_INTERPOLATED_STRING_NODE_FLAGS_{FROZEN,MUTABLE}:
   returns 0 when Prism cleared both flags (proving dynamic interpolation),
   or -1 when callers should inspect the parts tree. */
static inline int nt_istr_literal_fold_hint(const NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return -1;
  const SpNode *nd = &nt->nodes[id];
  if (nd->kind == NK_InterpolatedStringNode && (nd->pm_flags & NT_PMF_VALID) &&
      !(nt->pm_flags_stale & NT_PMF_STALE_ISTR) &&
      (nd->pm_flags & (NT_PMF_ISTR_FROZEN | NT_PMF_ISTR_MUTABLE)) == 0)
    return 0;
  return -1;
}
/* A keyword hash of `**h` splats alone (`f(**h)`, `f(**a, **b)`), which
   passes nothing when they are all empty, where a `k: v` always passes. */
static inline int nt_kwh_splats_only(const NodeTable *nt, int kwh) {
  if (kwh >= 0 && kwh < nt->count) {
    const SpNode *nd = &nt->nodes[kwh];
    if (nd->kind == NK_KeywordHashNode &&
        (nd->pm_flags & (NT_PMF_VALID | NT_PMF_KWH_SYMBOL_KEYS)) == (NT_PMF_VALID | NT_PMF_KWH_SYMBOL_KEYS) &&
        !(nt->pm_flags_stale & NT_PMF_STALE_KWH))
      return 0;
  }
  int en = 0;
  const int *els = nt_kind(nt, kwh) == NK_KeywordHashNode ? nt_arr(nt, kwh, "elements", &en) : NULL;
  for (int e = 0; e < en; e++)
    if (nt_kind(nt, els[e]) != NK_AssocSplatNode) return 0;
  return en > 0;
}
/* CONTAINS_KEYWORDS: does the call pass keyword arguments -- a literal
   `k: v` or a `**h`? A sole keyword hash counts too (the Struct/Data member
   form, `d.class.new(x: 1)`, is built as the static `D.new(x: 1)` is). */
static inline int nt_argv_has_keywords(const NodeTable *nt, const int *argv, int argc) {
  return nt_argv_has(nt, argv, argc, NT_ARG_KEYWORDS);
}
/* CONTAINS_FORWARDING: does the call forward `...`? */
static inline int nt_argv_has_forwarding(const NodeTable *nt, const int *argv, int argc) {
  return nt_argv_has(nt, argv, argc, NT_ARG_FORWARDING);
}
/* The trailing keyword hash of the arguments (`f(a, k: 1)`), or -1. Prism
   puts the keywords after the positionals, so it is the last element. */
static inline int nt_argv_kwh(const NodeTable *nt, const int *argv, int argc) {
  return argv && argc > 0 && nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode ? argv[argc - 1] : -1;
}
/* A socket's recv, recvfrom or recv_nonblock whose arguments the runtime
   takes as a list, answering a boxed value: a splat among them, or more than
   the calls emitted on their own take (a buffer, recv_nonblock's flags) */
static inline int nt_socket_recv_list(const NodeTable *nt, const char *name, const int *argv, int argc) {
  int nb = name && strcmp(name, "recv_nonblock") == 0;
  if (!name || (!nb && strcmp(name, "recv") != 0 && strcmp(name, "recvfrom") != 0)) return 0;
  return nt_argv_has_splat(nt, argv, argc) || argc - (nt_argv_kwh(nt, argv, argc) >= 0) > (nb ? 1 : 2);
}
/* Split trailing KeywordHashNode (if any) from positional arguments; writes
   positional count to *pos_argc and returns the kwh node id or -1. */
static inline int nt_argv_split_kwh(const NodeTable *nt, const int *argv, int argc, int *pos_argc) {
  int kwh = nt_argv_kwh(nt, argv, argc);
  if (pos_argc) *pos_argc = kwh >= 0 ? argc - 1 : argc;
  return kwh;
}
/* Value node for keyword `kname` inside a KeywordHashNode, the last when the
   key is written twice, or -1. */
int kwh_lookup(const NodeTable *nt, int kwh, const char *kname);
/* 1 when MatchData#named_captures(kwh) asks for String keys (literal false or
   nil symbolize_names: with no later `**` splat). */
int kwh_named_captures_string_keys(const NodeTable *nt, int kwh);
/* 1 when `kwh` is a KeywordHashNode made solely of `**` spreads (`m(**a)`). */
int kwh_only_spreads(const NodeTable *nt, int kwh);
/* 1 when the subtree rooted at `id` reads a local variable named `name`. */
int subtree_reads_local(const NodeTable *nt, int id, const char *name);
/* Is the argument list exactly `(...)`? */
static inline int nt_argv_only_forwarding(const NodeTable *nt, const int *argv, int argc) {
  return argv && argc == 1 && nt_kind(nt, argv[0]) == NK_ForwardingArgumentsNode;
}
/* Does a Hash or KeywordHash literal spread another hash (`**h`)? */
static inline int nt_hash_has_splat(const NodeTable *nt, int hash) {
  if (hash >= 0 && hash < nt->count) {
    const SpNode *nd = &nt->nodes[hash];
    if (nd->kind == NK_KeywordHashNode &&
        (nd->pm_flags & (NT_PMF_VALID | NT_PMF_KWH_SYMBOL_KEYS)) == (NT_PMF_VALID | NT_PMF_KWH_SYMBOL_KEYS) &&
        !(nt->pm_flags_stale & NT_PMF_STALE_KWH))
      return 0;
  }
  int n = 0; const int *el = hash >= 0 ? nt_arr(nt, hash, "elements", &n) : NULL;
  for (int e = 0; e < n; e++)
    if (nt_kind(nt, el[e]) == NK_AssocSplatNode) return 1;
  return 0;
}
/* CONTAINS_KEYWORD_SPLAT: does an argument's keyword hash carry a `**h`? */
static inline int nt_argv_has_kwsplat(const NodeTable *nt, const int *argv, int argc) {
  for (int i = 0; argv && i < argc; i++)
    if (nt_kind(nt, argv[i]) == NK_KeywordHashNode && nt_hash_has_splat(nt, argv[i])) return 1;
  return 0;
}
static inline int nt_args_has_kwsplat(const NodeTable *nt, int args) {
  if (args < 0 || args >= nt->count) return 0;
  const SpNode *nd = &nt->nodes[args];
  if (nd->kind == NK_ArgumentsNode && (nd->pm_flags & NT_PMF_VALID) && !(nt->pm_flags_stale & NT_PMF_STALE_ARGS))
    return (nd->pm_flags & NT_PMF_ARGS_KWSPLAT) != 0;
  int ac = 0; const int *av = nt_arr(nt, args, "arguments", &ac);
  return nt_argv_has_kwsplat(nt, av, ac);
}
/* Do the arguments bind a block's required parameters one to one -- no splat,
   block argument or `...`? A keyword hash is one positional Hash (a `**h`
   one too, unless h is empty at run time, which a caller that cannot see it
   asks nt_argv_has_kwsplat about). A class_exec / module_exec call whose
   block takes only required parameters binds them from such arguments
   (desugar_class_eval_value and desugar_body_class_exec_args_left check the
   parameters). */
static inline int nt_argv_binds_one_to_one(const NodeTable *nt, const int *argv, int argc) {
  return !nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_FORWARDING);
}
/* The call's `&blk` or `&`: its block when that is a BlockArgumentNode, -1
   for a literal block or none. */
static inline int nt_call_block_arg(const NodeTable *nt, int call) {
  int b = nt_ref(nt, call, "block");
  return nt_kind(nt, b) == NK_BlockArgumentNode ? b : -1;
}
static inline int nt_call_has_block_arg(const NodeTable *nt, int call) {
  return nt_call_block_arg(nt, call) >= 0;
}
/* Is the Symbol key of element `at` of the n keyword elements `els` given
   again by a later one? (the last one stands) */
int kw_key_again(const NodeTable *nt, const int *els, int at, int n);
/* Does statement list `stmts` read local `nm` before unconditionally writing
   it (1), unconditionally write it first (0), or neither (-1)? */
int stmts_read_local_first(const NodeTable *nt, int stmts, const char *nm);
/* The name a constant reference is written with: the last segment of a
   qualified one (`Outer::Parent`). NULL for another expression. */
static inline const char *nt_const_leaf(const NodeTable *nt, int id) {
  return nt_is_const_ref_kind(nt_kind(nt, id)) ? nt_str(nt, id, "name") : NULL;
}
/* Is call id on the body's own self: bare, or `self.m`? */
static inline int nt_on_self(const NodeTable *nt, int id) {
  int r = nt_ref(nt, id, "receiver");
  return r < 0 || nt_kind(nt, r) == NK_SelfNode;
}
/* The last statement of a StatementsNode, which a body evaluates to; -1 for none. */
static inline int nt_stmts_last(const NodeTable *nt, int stmts) {
  int n = 0;
  const int *b = stmts >= 0 ? nt_arr(nt, stmts, "body", &n) : NULL;
  return b && n > 0 ? b[n - 1] : -1;
}

/* The expression inside a run of parentheses that each hold exactly one
   statement: `((x))` is x. It answers the syntactic question, "is this one
   wrapped expression, and which?", so parentheses holding anything else
   (`()`, `(a; b)`) are not peeled and the answer is the ParenthesesNode
   itself, and any other node comes back as it is: a node never turns into -1.
   It says nothing of the expression's value, which `(a; b)` takes from b and
   `()` from nil; a caller that asks that does not use this. The statements
   are counted rather than read from Prism's MULTIPLE_STATEMENTS flag: a
   desugar builds ParenthesesNodes the parser never saw and edits a body in
   place, and the flag is not exported. */
static inline int nt_paren_single(const NodeTable *nt, int n) {
  while (nt_kind(nt, n) == NK_ParenthesesNode) {
    int body = nt_ref(nt, n, "body"), cnt = 0;
    const int *stmts = body >= 0 ? nt_arr(nt, body, "body", &cnt) : NULL;
    if (cnt != 1) break;
    n = stmts[0];
  }
  return n;
}
/* Also look through synthetic `itself` readbacks, not calls in the source. */
static inline int nt_value_unwrap(const NodeTable *nt, int n) {
  for (;;) {
    n = nt_paren_single(nt, n);
    if (!nt_int(nt, n, "itself_readback", 0)) return n;
    int recv = nt_ref(nt, n, "receiver");
    if (recv < 0) return n;
    n = recv;
  }
}
/* The arm that continues the ladder `n` (an IfNode or UnlessNode) is an arm
   of, or -1: its `subsequent` when that is an `elsif`, or an `else` whose
   statements are exactly one IfNode or UnlessNode (a hand-written `else`
   holding an `if ... end`, and a nested ternary's else arm). It answers the
   syntactic question "is the else arm one more conditional?", so a ladder
   of any length is walked by a loop instead of by recursion. Parentheses
   around the inner conditional are the program's own nesting and are left
   alone. It says nothing of a value or a type. */
static inline int nt_ladder_next(const NodeTable *nt, int n) {
  int sub = nt_ref(nt, n, nt_kind(nt, n) == NK_UnlessNode ? "else_clause" : "subsequent");
  if (sub < 0) return -1;
  if (nt_kind(nt, sub) == NK_IfNode) return sub;
  if (nt_kind(nt, sub) != NK_ElseNode) return -1;
  int st = nt_ref(nt, sub, "statements"), cnt = 0;
  const int *body = st >= 0 ? nt_arr(nt, st, "body", &cnt) : NULL;
  if (cnt != 1) return -1;
  NodeKind k = nt_kind(nt, body[0]);
  return k == NK_IfNode || k == NK_UnlessNode ? body[0] : -1;
}
/* nt_paren_single's answer for n, with the parentheses it peels taken out
   of the table: each one and its statements become NilNodes that hold
   nothing, so no walk by id and no parent map (an_parent_map) still finds
   the expression in them. For a desugar that puts the expression in their
   place. */
#ifndef SP_CODEGEN_TU
int nt_paren_peel(NodeTable *nt, int n);
#endif
/* A def's receiver `recv` as written inside its parentheses: `def (expr).m`,
   where Prism gives the receiver's own parentheses the expression itself
   as body; parentheses inside it hold statements as usual (nt_paren_single) */
static inline int nt_def_receiver(const NodeTable *nt, int recv) {
  if (nt_kind(nt, recv) == NK_ParenthesesNode) {
    int b = nt_ref(nt, recv, "body");
    if (b >= 0 && nt_kind(nt, b) != NK_StatementsNode) recv = b;
  }
  return nt_paren_single(nt, recv);
}
static inline int nt_kind_is_constant(NodeKind k) {
  return k == NK_ConstantReadNode || k == NK_ConstantPathNode;
}
int nt_pred_const(const NodeTable *nt, int pred);   /* a predicate's constant truth: 1, 0, -1 not constant */
const char *nt_content(const NodeTable *nt, int id);

/* Generic string-field iteration (inline "name" first when set, then cold
   string fields), matching nt_num_refs / nt_num_arrs. */
static inline int nt_num_strs(const NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return 0;
  const SpNode *nd = &nt->nodes[id];
  return (nd->name_sym ? 1 : 0) + (int)nd->ns;
}
static inline const char *nt_str_key_at(const NodeTable *nt, int id, int i) {
  if (id < 0 || id >= nt->count || i < 0) return NULL;
  const SpNode *nd = &nt->nodes[id];
  int has_name = nd->name_sym ? 1 : 0;
  if (has_name && i == 0) return "name";
  int j = i - has_name;
  return j < (int)nd->ns ? nd->s[j].key : NULL;
}
static inline const char *nt_str_val_at(const NodeTable *nt, int id, int i) {
  if (id < 0 || id >= nt->count || i < 0) return NULL;
  const SpNode *nd = &nt->nodes[id];
  int has_name = nd->name_sym ? 1 : 0;
  if (has_name && i == 0) return nt->sym_cstr[nd->name_sym];
  int j = i - has_name;
  return j < (int)nd->ns ? nd->s[j].val : NULL;
}
#ifndef SP_CODEGEN_TU
void       nt_copy_strs(NodeTable *nt, int dst_id, int src_id);
void       nt_copy_ints(NodeTable *nt, int dst_id, int src_id);
#endif
/* Structural equality of two subtrees, ignoring source-location int values
   (pos[] values and cold "node_*" int values). */
int        nt_nodes_equal(const NodeTable *nt, int a, int b);

/* Generic child iteration (for structural walks that don't know field
   names). Ref fields and array-field elements are the node's children. */
static inline int nt_node_ref_count(const SpNode *nd) {
  return __builtin_popcount((unsigned)nd->rmask) + (int)nd->nr;
}
/* Locate the i-th ref in exact insertion order: returns hot slot 0..NT_HREF_COUNT-1
   or -(cold_idx + 1) for nd->r[cold_idx]. */
static inline int nt_node_ref_locate(const SpNode *nd, int i) {
  int hbefore = 0;
  for (unsigned m = nd->rmask; m; m &= m - 1) {
    int k = __builtin_ctz(m);
    int p = nd->hpos[k];
    if (p == i) return k;
    if (p < i) hbefore++;
  }
  return -(i - hbefore + 1);
}
static inline int nt_num_refs(const NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return 0;
  return nt_node_ref_count(&nt->nodes[id]);
}
static inline int nt_ref_at(const NodeTable *nt, int id, int i) {
  if (id < 0 || id >= nt->count || i < 0) return -1;
  const SpNode *nd = &nt->nodes[id];
  if (i >= nt_node_ref_count(nd)) return -1;
  int loc = nt_node_ref_locate(nd, i);
  return loc >= 0 ? nd->href[loc] : nd->r[-loc - 1].ref;
}
const char *nt_ref_key_at(const NodeTable *nt, int id, int i);
#ifndef SP_CODEGEN_TU
void       nt_set_ref_at(NodeTable *nt, int id, int i, int child);
void       nt_copy_refs(NodeTable *nt, int dst_id, int src_id);
void       nt_replace_ref_in_place(NodeTable *nt, int parent, int old_child, int new_child);
#endif
static inline int nt_num_arrs(const NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return 0;
  const SpNode *nd = &nt->nodes[id];
  return (NT_HARR_TAG(nd) ? 1 : 0) + (int)nd->na;
}
static inline const int *nt_arr_at(const NodeTable *nt, int id, int i, int *out_n) {
  if (out_n) *out_n = 0;
  if (id < 0 || id >= nt->count || i < 0) return NULL;
  const SpNode *nd = &nt->nodes[id];
  if (NT_HARR_TAG(nd)) {
    if (i == 0) { if (out_n) *out_n = nd->harr_n; return nd->harr; }
    i--;
  }
  if (i >= nd->na) return NULL;
  if (out_n) *out_n = nd->a[i].n;
  return nd->a[i].ids;
}
static inline const char *nt_arr_key_at(const NodeTable *nt, int id, int i) {
  if (id < 0 || id >= nt->count || i < 0) return NULL;
  const SpNode *nd = &nt->nodes[id];
  unsigned htag = NT_HARR_TAG(nd);
  if (htag) {
    if (i == 0) return NT_HARR_KEYS[htag];
    i--;
  }
  return i < nd->na ? nd->a[i].key : NULL;
}
#ifndef SP_CODEGEN_TU
void       nt_set_arr_elem_at(NodeTable *nt, int id, int arr_i, int elem_j, int child);
void       nt_copy_arrs(NodeTable *nt, int dst_id, int src_id);
void       nt_replace_arr_in_place(NodeTable *nt, int parent, int old_child, int new_child);
#endif

/* Flat iterator over a node's non-negative children (refs first, then each
   array field's elements in field order). Function-based so break, continue
   and return work normally:
     int ch;
     for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) { ... } */
typedef struct {
  int id, phase, i, j, nr, na, n;
  const int *arr;
} NtChildIter;

static inline NtChildIter nt_children(const NodeTable *nt, int id) {
  NtChildIter it = { id, 0, 0, 0, nt_num_refs(nt, id), nt_num_arrs(nt, id), 0, NULL };
  return it;
}

static inline int nt_child_next(const NodeTable *nt, NtChildIter *it, int *out) {
  if (it->phase == 0) {
    while (it->i < it->nr) {
      int ch = nt_ref_at(nt, it->id, it->i++);
      if (ch >= 0) { *out = ch; return 1; }
    }
    it->phase = 1;
    it->i = 0;
  }
  for (;;) {
    while (it->j < it->n) {
      int ch = it->arr[it->j++];
      if (ch >= 0) { *out = ch; return 1; }
    }
    if (it->i >= it->na) return 0;
    it->arr = nt_arr_at(nt, it->id, it->i++, &it->n);
    it->j = 0;
  }
}

/* Preorder iterative walk of the subtree rooted at `root` (refs first, then
   each array field's elements in field order). Uses a small stack-allocated
   worklist and grows onto the heap for deep/wide trees so it never overflows
   the C stack. Returns 1 if `fn` returned NT_WALK_STOP, 0 otherwise. */
typedef enum {
  NT_WALK_CONTINUE = 0,
  NT_WALK_SKIP     = 1,
  NT_WALK_STOP     = 2
} NtWalkAction;

typedef NtWalkAction (*NtWalkFn)(const NodeTable *nt, int id, int depth, void *ud);

int nt_walk_preorder(const NodeTable *nt, int root, NtWalkFn fn, void *ud);

/* The frame an eval's text is parsed in (sp_parse_snippet_in, in
   src/spinel_parse.c): the locals of the scopes around it, outermost
   first; the line the text starts on; the path `__FILE__` answers in it
   (NULL: "(eval at FILE:LINE)" of the site); and the site's line and file,
   which its nodes take for `#line` and the reports (site_line 0: none). */
typedef struct SnipScope { const char *const *names; int n; } SnipScope;
typedef struct SnipFrame {
  const SnipScope *scopes; int nscopes;
  long long line;
  const char *path;
  long long site_line; int site_file;
} SnipFrame;
NodeTable *sp_parse_snippet(const char *src);   /* compiler-written text: no frame */
NodeTable *sp_parse_snippet_in(const char *src, const SnipFrame *f);

/* What the driver's flags ask of the parse, the analysis and codegen:
   src/main.c sets them, spinel_parse.c defines them. A string is a path to
   write, or NULL. */
typedef struct {
  int debug, line_map, warn_widen, warn_boxed_builtin, warn_conditional_def, check_stores,
      defer_refusals, emit_types_keep_c, strict_rbs, warn_verbose;
  const char *emit_types, *emit_rbs, *emit_symbol_map, *profile_symbol_map,
             *rbs_seed, *eval_path;
  int lazy_values;   /* the second compile of a program that holds a Lazy as a value (lazy_retry_begin) */
} SpCliOpts;
extern SpCliOpts g_opt;
#define g_opt_debug              (g_opt.debug)
#define g_opt_line_map           (g_opt.line_map)
#define g_opt_warn_widen         (g_opt.warn_widen)
#define g_opt_warn_boxed_builtin (g_opt.warn_boxed_builtin)
#define g_opt_warn_conditional_def (g_opt.warn_conditional_def)
#define g_opt_check_stores       (g_opt.check_stores)
#define g_opt_defer_refusals     (g_opt.defer_refusals)
#define g_opt_emit_types_keep_c  (g_opt.emit_types_keep_c)
#define g_opt_strict_rbs         (g_opt.strict_rbs)
#define g_opt_warn_verbose       (g_opt.warn_verbose)
#define g_opt_emit_types         (g_opt.emit_types)
#define g_opt_emit_rbs           (g_opt.emit_rbs)
#define g_opt_emit_symbol_map    (g_opt.emit_symbol_map)
#define g_opt_profile_symbol_map (g_opt.profile_symbol_map)
#define g_opt_rbs_seed           (g_opt.rbs_seed)
#define g_opt_eval_path          (g_opt.eval_path)
#define g_lazy_values            (g_opt.lazy_values)


/* ---- a scope's local names ----
   A block's, lambda's, def's or class body's `locals` is one comma-joined
   string, which every pass edits as a whole (nt_scope_locals_set); these
   answer it as names, split once per string. */

/* The names in scope node id's `locals`, in order, and their count in *out_n
   (none: an empty list). The array is the table's own and holds until the
   node's locals are next asked after an edit of them: a caller that edits
   them while it reads the names copies them first. */
const char *const *nt_scope_locals(const NodeTable *nt, int id, int *out_n);
/* Does scope node id list a local named name? */
int nt_scope_has_local(const NodeTable *nt, int id, const char *name);
#ifndef SP_CODEGEN_TU
/* Replace scope node id's locals with the n names given. */
void nt_scope_locals_set(NodeTable *nt, int id, const char *const *names, int n);
#endif
/* Does a parameter in the subtree at id, a block's or def's parameters,
   bind name, spelled so (a renamed parameter's node holds its new spelling)?
   A block-local does not bind it as a parameter. */
int nt_param_binds(const NodeTable *nt, int id, const char *name);
/* The BlockLocalVariableNode with which block or lambda blk declares name as
   a block-local (`|a; name|`), -1 if it declares none. */
int nt_block_local_node(const NodeTable *nt, int blk, const char *name);

/* The name a local-binding or local-reference node was written with: its `wname`, which the bridge
   writes where the slot's name (`name`) differs from it, else its `name`. A node a desugar made has no
   Prism origin, so its name is what it wrote. */
static inline const char *nt_wname(const NodeTable *nt, int id) {
  const char *w = nt_str(nt, id, "wname");
  return w ? w : nt_str(nt, id, "name");
}
/* The parse step's stack of the scope nodes it is flattening, outermost first: a local's Prism `depth` names the
   scope that declares it, `depth` scopes out from the innermost (nt_build_scope_at; -1 for none, as for a
   snippet's host scopes). */
void nt_build_scope_push(NodeTable *nt, int id);
void nt_build_scope_pop(NodeTable *nt);
int nt_build_scope_at(const NodeTable *nt, int depth);
/* The slot name of local `written` declared by a scope that is no frame root (a block, lambda or class body):
   `B<n>_<tag>_<written>`, `tag` being the scope node's comp_node_tag and `n` its length, so a name is one
   variable wherever it is seen, the name does not move when code elsewhere in the program does, and no two
   (tag, written) pairs make one name. A frame root's locals (the program's, a def's) keep the name they were
   written with. A Ruby local never begins with an uppercase letter, so no name a program writes is a minted
   slot name (the slots a pass names for itself, `P_<slot>` and `D<n>_<slot>`, are as unspellable), and `lv_`
   plus a slot is a plain C identifier. The table remembers the name written for each slot
   (nt_slot_written): nothing reads it back out of the spelling. The result is the table's own. */
const char *nt_slot_name(NodeTable *nt, const char *written, const char *tag);
/* The name a program wrote for slot `name` (minted, or a pass's own: nt_set_local_name), NULL for a name that is
   not a recorded slot. */
const char *nt_slot_written(const NodeTable *nt, const char *name);
/* Is `name` a slot nt_slot_name minted (not one a pass named for itself)? */
int nt_slot_minted(const NodeTable *nt, const char *name);
/* Local node id's name is `name` from now on, its written name kept (`wname`, the name it has now when it has
   none yet): the one entry for a pass that gives a slot a name of its own (a repeated `_`'s, a snippet's own
   locals) and for the bridge's naming of the table (comp_name_locals). */
#ifndef SP_CODEGEN_TU
void nt_set_local_name(NodeTable *nt, int id, const char *name);
#endif
/* The slot scope node `scope` holds for the local its program wrote as `written` (a name in scope's `locals`),
   NULL when it declares none. */
const char *nt_scope_slot_of(const NodeTable *nt, int scope, const char *written);
#ifndef SP_CODEGEN_TU
/* A new node of `type` for the variable local or parameter node `model` is one of: its name, written name and
   decl. A pass that makes a read, write or target of a program's variable makes it so, not from a bare name. */
int nt_new_local_of(NodeTable *nt, const char *type, int model);
/* ...and the written name and decl alone, for a node that takes another name of the same variable. */
void nt_local_facts_from(NodeTable *nt, int id, int model);
/* Local node id names a variable scope `scope` declares: its decl, and its written name (what the table
   records for its slot name, nt_slot_written). */
void nt_decl_in(NodeTable *nt, int id, int scope);
/* The locals of the subtree at id that scope `from` declares become the frame root's `to`'s: a
   block whose parameters and body a pass makes a def's (define_method's) holds plain names there, so
   each takes the name the program wrote (nt_wname) and `to` as its decl. */
void nt_rekey_scope(NodeTable *nt, int id, int from, int to);
#endif

/* Is e the read of the temp a boxed `&x`'s conversion is held in ahead of its call (`__tpconv_`): a Proc, or nil for a
   nil x, which nothing converts again? */
static inline int nt_held_block_conv(const NodeTable *nt, int e) {
  const char *n = nt_kind(nt, e) == NK_LocalVariableReadNode ? nt_str(nt, e, "name") : NULL;
  return n && strncmp(n, "__tpconv_", 9) == 0;
}

/* The name a class or module header's constant path is keyed by: the one
   elab_prov_apply gave a colliding header ("qc_name"), else the one the
   program wrote. */
static inline const char *nt_key_name(const NodeTable *nt, int n) {
  const char *q = nt_str(nt, n, "qc_name");
  return q ? q : nt_str(nt, n, "name");
}

/* Parser globals and builtin-name tables (spinel_parse.c) */
extern int sp_target_int_bits;
extern int g_strict_require_cli;
extern int g_dump_load_graph;
extern int sp_parse_reported;
extern int sp_inline_rbs_enabled;
extern int sp_inline_rbs_failed;
extern char **sp_builtin_enum_names;
extern int sp_builtin_enum_names_n;
int sp_builtin_extra_names_n(int idx);
int sp_builtin_extra_name_index(int idx, const char *name);
NodeTable *sp_parse_file(const char *source_file, const char *argv0);
int sp_splice_lazy_boot(NodeTable *nt, const char *argv0);
int sp_path_lookup(const char *name, char *out, size_t outsz);
#endif
