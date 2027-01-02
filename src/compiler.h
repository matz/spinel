/* Shared compiler state for the C Spinel compiler.
 *
 * In the single-binary design the analyzer and code generator share one
 * in-memory state object instead of serializing an IR file. This struct
 * is that object; its field set corresponds to the legacy .ir dump. It
 * grows milestone by milestone -- M2 adds method scopes (one Scope per
 * `def`, plus the top-level scope) on top of M1's node type cache.
 */
#ifndef SPINEL_COMPILER_H
#define SPINEL_COMPILER_H

#include <stdint.h>
#include <string.h>
#include "node_table.h"
#include "types.h"
#include "builtin_names.h"
#include "builtin_ops.h"

/* strict-require (defined in spinel_parse.c). sp_feature_enabled(name) is 1 when
   feature `name` may be provided: always when the gate is off (g_strict_require
   == 0), else only if `require "name"` appeared in the program. Used to gate
   require-only stdlib (stringio, io/console, ...) so they match CRuby's
   uninitialized-constant / NoMethodError when the require is absent. */
extern int g_strict_require;
/* the program may load a file the compiler did not read (spinel_parse.c):
   what that file would define is not in the node table */
extern int g_require_unread;
/* a feature the program requires that is not a boot library loaded at start */
int sp_requires_non_boot_feature(void);
/* ...one the runtime provides with no Ruby file: no node shows its methods */
int sp_requires_fileless_feature(void);
int sp_feature_enabled(const char *name);
int        sp_feature_required(const char *name); /* require was actually written (gate-independent) */
int        sp_features_required_count(void);
/* Add a `-I <dir>` feature search root. */
void sp_add_feature_root(const char *dir);
int sp_feature_root_list(const char *const **out);

/* Method visibility (see ClassInfo.vis_names). Default/absent is public. */
enum { SP_VIS_PUBLIC = 0, SP_VIS_PRIVATE = 1, SP_VIS_PROTECTED = 2 };
enum { SP_VIS_ABOVE = 3 };   /* (a visibility cell's: no word of the class has run, the one above it tells) */

/* Where a slot's type degraded to untyped: the answer to "why did this
   widen", which --warn-widen prints as notes under the warning and
   --emit-types carries as `why`. A poly is born at an expression and a slot
   only inherits it (#4509), so the record is the NODE whose value made the
   slot degrade; the node's own origin (Compiler.norigin) leads on from there
   to the expression the poly was born at. */
/* SP_TY_FIELD marks a table whose writers are named: the field is const
   under SP_TY_GUARD (`make ty-setter-check`), so a direct write does not
   compile there. The tables infer_type reads have setters that count each
   change in comp_ty_edits, so that its memo can tell whether an earlier
   query's answer still holds (#8852). Per-node fact arrays
   (ntype, nilnarrow) are written through
   the setters, by the storage (compiler.c) and
   by the views (codegen_view.c). */
#ifdef SP_TY_GUARD
#define SP_TY_FIELD const
#else
#define SP_TY_FIELD
#endif
/* ClassInfo.presence_observed: a read of presence reaches the class
   (an_presence_observe), one that shows the ivars' values (inspect) or
   dumps them (Marshal.dump), one that lists their names (instance_variables):
   those three observe the order the ivars were assigned in (OBS_ORDER) */
enum { OBS_SEEN = 1, OBS_INSPECT = 2, OBS_DUMP = 4, OBS_LIST = 8, OBS_ORDER = OBS_INSPECT | OBS_DUMP | OBS_LIST };
/* Slot-owner version and table-generation state for infer_type's memo and
   poly-candidate caches (defined in compiler.c). */
#define COMP_TOUCH_LOG_CAP (1 << 22)
typedef struct {
  unsigned long ty_edits;
  unsigned long view_ty_edits; /* subset of ty_edits from balanced view_open/view_close */
  unsigned long *scope_ver, *class_ver, global_ver;
  int scope_ver_cap, class_ver_cap;
  int *touch_count, *lv_touch_count;
  int *touch_log;
  unsigned long global_moves, slot_global_moves;
  unsigned long owner_moves;   /* every move of an owner's version, by any setter */
  /* comp_global_ver as of its last move that was no transient one: the
     moves infer_type makes for a probe that takes a call's block off and
     puts it back (transient set) leave it */
  unsigned long global_real_ver;
  int transient;
  unsigned table_gen;
  unsigned vis_gen;          /* bumped when a visibility or an undef table changes */
  unsigned instantiated_gen; /* bumped whenever a class's instantiated flag may have moved */
} CompVerState;
extern CompVerState g_cver;
#define comp_ty_edits          (g_cver.ty_edits)
#define comp_view_ty_edits     (g_cver.view_ty_edits)
static inline unsigned long comp_settled_ty_edits(void) { return comp_ty_edits - comp_view_ty_edits; }
#define comp_scope_ver         (g_cver.scope_ver)
#define comp_class_ver         (g_cver.class_ver)
#define comp_global_ver        (g_cver.global_ver)
#define comp_scope_ver_cap     (g_cver.scope_ver_cap)
#define comp_class_ver_cap     (g_cver.class_ver_cap)
#define comp_touch_count       (g_cver.touch_count)
#define comp_lv_touch_count    (g_cver.lv_touch_count)
#define comp_touch_log         (g_cver.touch_log)
#define comp_global_moves      (g_cver.global_moves)
#define comp_owner_moves       (g_cver.owner_moves)
#define comp_slot_global_moves (g_cver.slot_global_moves)
#define comp_table_gen         (g_cver.table_gen)
#define comp_vis_gen           (g_cver.vis_gen)
#define comp_instantiated_gen  (g_cver.instantiated_gen)
static inline void comp_touch_note(int key) { if (comp_touch_log) comp_touch_log[comp_ty_edits & (COMP_TOUCH_LOG_CAP - 1)] = key; }
static inline void comp_touch_global_r(int why) {
  (void)why; comp_global_moves++; comp_owner_moves++; comp_global_ver = ++comp_ty_edits; comp_touch_note(-1);
  if (!g_cver.transient) g_cver.global_real_ver = comp_global_ver;
}
static inline void comp_touch_global(void) { comp_touch_global_r(0); }
static inline void comp_touch_scope(int idx) {
  if (idx >= 0 && idx < comp_scope_ver_cap) { comp_owner_moves++; comp_scope_ver[idx] = ++comp_ty_edits; comp_touch_note(idx); if (comp_touch_count) comp_touch_count[idx]++; }
  else comp_touch_global();
}
static inline void comp_touch_class(int idx) {
  if (idx >= 0 && idx < comp_class_ver_cap) { comp_owner_moves++; comp_class_ver[idx] = ++comp_ty_edits; comp_touch_note(-(idx + 2)); }
  else comp_touch_global();
}
extern int imemo_dep_on;   /* an inference that records what it reads is open */
#define IMEMO_STEP_DEPS 512   /* the owners a step (imemo_step_open) lists, at most */
#define IMEMO_DEPS_MAX 16   /* the owners one kept answer lists; more leave it program-wide */
void imemo_dep_scope(int idx);
void imemo_dep_class(int idx);
void imemo_dep_global(void);
/* A record of the owners a whole step reads (a pass's work on one scope),
   opened and closed around it like an inference's own: the owners its
   inferences and lookups note join it. close answers their count, -1 for
   the program (more than fit, or a reader of every owner). */
int imemo_step_open(int scope);
int imemo_step_close(int rec, int *dep);
/* A record of the owners one computation reads, opened and closed around
   it whether or not an inference is open (a memo beside infer_type's keeps
   them with its answer): close answers their count, up to IMEMO_DEPS_MAX,
   -1 for the program, and they join the record open beneath it, as a
   nested inference's do. A kept answer's owners join the record open now
   through imemo_deps_join (n < 0: the program). */
int imemo_sub_open(void);
int imemo_sub_close(int rec, int *dep);
void imemo_deps_join(const int *dep, int n);
/* The owners of the answers of a memo that drops them all at once (when the
   edit count moves): keep answers where in the pool n owners went, and the
   memo joins them (imemo_deps_join) each time it gives the answer. One that
   did not left its asker's kept answer standing on fewer owners than it read. */
typedef struct { int *v, n, cap; } ImemoDepPool;
int imemo_pool_keep(ImemoDepPool *p, const int *dep, int n);
/* no owner in dep[0..n) (n < 0: none at all) has moved past edit count at */
int imemo_owners_stand(const int *dep, int n, unsigned long at);
/* the node table's edits less those of the probes that put the tree back as it was, and whether one is under way
   (analyze_infer.c, infer_call_without_block) */
extern unsigned long g_nt_transient_edits;
extern int g_nt_probe_depth;
static inline unsigned long an_nt_net_edits(const NodeTable *nt) { return nt->edits - g_nt_transient_edits; }
static inline int an_nt_in_probe(void) { return g_nt_probe_depth > 0; }
/* The edits that count for what reads the tree's names and shape alone: not an int field's or a pass flag's, nor, outside a
   probe, those a probe made and took back. A cache keyed on it keeps an_nt_in_probe beside it. */
static inline unsigned long an_nt_shape_edits(const NodeTable *nt) {
  return (an_nt_in_probe() ? nt->edits : an_nt_net_edits(nt)) - nt->int_edits;
}
#define IMEMO_DEP_SCOPE(i) do { if (imemo_dep_on) imemo_dep_scope(i); } while (0)
#define IMEMO_DEP_CLASS(i) do { if (imemo_dep_on) imemo_dep_class(i); } while (0)
#define IMEMO_DEP_GLOBAL() do { if (imemo_dep_on) imemo_dep_global(); } while (0)
void imemo_dep_struct(void);   /* the method tables' and classes' shape, as the candidate memos stamp it */
#define IMEMO_DEP_STRUCT() do { if (imemo_dep_on) imemo_dep_struct(); } while (0)
void imemo_dep_edits(void);    /* any real node-table edit, for an answer that reads every call site */
void imemo_dep_scopes(void);   /* the scopes' names and shapes, as the by-name scope memos stamp them */
#define IMEMO_DEP_SCOPES() do { if (imemo_dep_on) imemo_dep_scopes(); } while (0)
int imemo_group_key(const void *ent);
/* A group of the scopes sc[0], sc[stride], ... (n of them): its version is
   the latest of theirs and of the class structure's (IMEMO_KEY_STRUCT), so
   one key stands for a list too long for an answer's owners. -1 for none. */
int imemo_group_key_scopes(const int *sc, int n, int stride);
void imemo_group_reset(void);
void imemo_dep_group(int key);
unsigned long comp_pc_group_ver(const void *ent);
/* One of those fields, for code that picks the slot first and writes it
   after: carries its owner key alongside the pointer so ty_ref_set touches
   the right owner in O(1) without scanning tables or probing outside the
   slot's object (below, after Compiler). */
#define COMP_REF_NONE (-0x7fffffff)   /* (below every class key) */
typedef struct {
  SP_TY_FIELD TyKind *ptr;
  int owner;
} TyRef;
#define TY_REF_NULL ((TyRef){ NULL, COMP_REF_NONE })
static inline int ty_ref_valid(TyRef r) { return r.ptr != NULL; }
static inline TyKind ty_ref_get(TyRef r) { return *r.ptr; }
static inline int ty_ref_eq(TyRef a, TyRef b) { return a.ptr == b.ptr; }
/* an owner by key: a scope's index, a class as -(index + 2), the program as -1 */
static inline void comp_touch_key(int key) {
  if (key >= 0) comp_touch_scope(key);
  else if (key == -1) comp_touch_global_r(3);
  else comp_touch_class(-(key + 2));
}

/* The user classes a value can hold (analyze_cls.c, #8530): `all` for every
   class, else a set of class indices with no bound on how many: a sparse
   bitset, its nw nonzero words w at word indices wi (ascending), n members.
   A member at or past nclasses is the Class object of (member - nclasses),
   which a call dispatches to class methods. `bv`: the value may also be a
   builtin (a container, a Proc), whose own methods then answer too; `os`
   an OpenStruct; `pr` (with bv) a Proc, whose `[]` is its call. Read with cls_set_has and cls_set_next.
   `bk` is the builtin part by class: bit k (0 <= k < CORE_N) says the value may be an instance of exactly
   CORE_k, bit CLS_BK_OTHER one of a builtin class the core table does not list, and every bit set is any
   builtin. nil is not tracked (the nil fact's). Read with cls_bk_has and cls_fact_may_hold_builtin.
   `ec` (with bc): the builtin Class object may be Enumerator's, whose `new`
   takes a block that a yielder is handed to (cls_fact_may_be_enum_class). */
#define CLS_BK_OTHER CORE_N
#define CLS_BK_WORDS ((CORE_N + 64) / 64)
typedef struct { unsigned char all, bv, os, pr, bc, ec; unsigned long long bk[CLS_BK_WORDS]; int n, nw; unsigned long long *w; int *wi; } ClsSet;
/* A hashed name set (keys borrowed, not copied); zero-initialize to start (anh_*, analyze_internal.h). */
typedef struct { const char *key; unsigned hash; int idx; } AnhSlot;
typedef struct { const char **key; int *next; AnhSlot *tab; int n, cap, nb, ndistinct; } ANameHash;
static inline int cls_bk_has(const ClsSet *s, int k) { return (int)((s->bk[k >> 6] >> (k & 63)) & 1); }
/* does the builtin part by class hold any class (a literal's seed has it with bv 0)? */
static inline int cls_bk_any(const ClsSet *s) {
  for (int i = 0; i < CLS_BK_WORDS; i++) if (s->bk[i]) return 1;
  return 0;
}
/* the position of the first word at word index q or past it */
static inline int cls_set_word_from(const ClsSet *s, int q) {
  int lo = 0, hi = s->nw;
  while (lo < hi) { int m = (lo + hi) >> 1; if (s->wi[m] < q) lo = m + 1; else hi = m; }
  return lo;
}
static inline int cls_set_has(const ClsSet *s, int k) {
  if (k < 0) return 0;
  int p = cls_set_word_from(s, k >> 6);
  return p < s->nw && s->wi[p] == (k >> 6) && ((s->w[p] >> (k & 63)) & 1);
}
/* the member after k (k = -1 for the first), -1 past the last */
static inline int cls_set_next(const ClsSet *s, int k) {
  int i = k + 1, q = i >> 6;
  for (int p = cls_set_word_from(s, q); p < s->nw; p++) {
    unsigned long long m = s->w[p];
    if (s->wi[p] == q) m &= ~0ULL << (i & 63);
    if (m) return s->wi[p] * 64 + __builtin_ctzll(m);
  }
  return -1;
}
void cls_pool_free(ClsSet *pool, int n);   /* a pool of sets and their words */

typedef struct {
  int node;      /* the argument, written value or returned value whose type degraded the slot; -1 = untraced */
  int other;     /* the node whose value last gave the slot the concrete type it had before; -1 = none */
  TyKind prev;   /* the slot's type just before it degraded (TY_UNKNOWN: it degraded from nothing) */
  TyKind then;   /* `node`'s type at that moment (its final type may differ: a transient) */
  int round;     /* the fixpoint round it happened on */
  const char *reason;  /* a rule's own words, when a rule rather than a value degraded the
                          slot (a `= nil` default, no call site, a splat); NULL otherwise.
                          `node` is then the rule's subject (the default) or -1 */
} SlotWhy;

/* The bits of nullable_int_elem / ivar_nullable_int_elem. NIE_MARKED types
   the elements read out (an oint where it is set). NIE_REACH: a nil can be in
   the array at run time through some other name of it -- a store through a
   parameter it was passed as, a local assigned from it, what a method
   answered, or a gap a write past the end left -- which the mark of this
   name does not see; the loop read hc_index_in_range proves in range asks
   it (repr elem_nil_reach) before it reads the element untested. NIE_STORED:
   such a nil can be stored THROUGH this name, so the names it was assigned
   or bound from reach it too (mark_elem_slot). NIE_GAP: the nil stored
   through this name is shown (a nil-able value, a write past the end
   index_write_gaps shows), so those names are typed for it too
   (nie_alias_bits). */
enum { NIE_MARKED = 1, NIE_STORED = 2, NIE_REACH = 4, NIE_GAP = 8 };
/* The literal indices of a rest's elements whose stores are kept apart
   (LocalVar.rest_elem_at): the first REST_ELEM_HEAD and the last
   REST_ELEM_TAIL. ELEM_ANY: an index not known, or past them. */
enum { REST_ELEM_HEAD = 4, REST_ELEM_TAIL = 2, ELEM_ANY = -1000 };
/* The frame a $_ local is of (LocalVar.is_lastline, a node's ll_local): a def or a class body, or the block of a
   thread or a fiber. */
enum { LL_DEF = 1, LL_BLOCK = 2 };

typedef struct {
  char *name;       /* Ruby local name (without sigil) */
  char *wname;      /* (a parameter) the name the program wrote where a pass renamed it
                       (nt_wname of its node), NULL when that is `name`; lv_wname */
  SP_TY_FIELD TyKind type; /* written by the local slot setters */
  SpSymId name_sym; /* cached SpSymId of `name` in Scope.lidx_nt (SP_SYM_NONE until matched) */
  SlotWhy why;      /* how `type` came to be untyped, if it is */
  int last_src;     /* the node whose value last set `type` while it was concrete; -1 = none */
  int gc_root;      /* scratch during analysis; rooting is type-derived in codegen */
  int is_param;     /* declared as a method parameter (C function param) */
  int is_block_param; /* bound by a block; typed by block-param inference */
  SP_TY_FIELD int proc_ret;    /* when type==TY_PROC: the proc's body return type (TyKind),
                       TY_UNKNOWN if not statically known */
  int is_cell;      /* captured by an escaping proc: lives in a heap cell
                       (sp_int *_cell_<name>) so the closure and the enclosing
                       scope share mutable storage */
  int cell_outlives; /* the cell was made for a proc that can OUTLIVE the call
                       (a proc/lambda, a Fiber/Thread body, a handler, a block
                       forwarded into a poly callee). A cell only lifted
                       iteration blocks made is consumed while the call runs. */
  int proc_rebinds; /* a proc or block that captures it assigns the cell:
                       any later call may run it and rebind the local, so a
                       read ahead of one is taken first (read_rebound_by) */
  int cell_shadow;  /* the cell belongs to a param of an INLINED iteration
                       block, which the loop emitters bind by writing the plain
                       C slot. Keep that slot alongside the cell and copy it in
                       at the top of the body, so a proc lifted out of the block
                       reads this iteration's value through the cell. */
  int init_guarded; /* (consts) initialized via `CONST = Class.new(...)`: reads
                       during the init raise NameError (uninitialized constant) */
  int nil_default_boxed; /* (params) a Time, Complex, Rational or Tms
                       parameter boxed for its `= nil` default: it holds no
                       Integer, so a Range of it stays boxed in promote mode */
  int rbs_box;      /* (params) a seed's Array or String (1, 3) taken boxed because a subclass value
                       can reach it: the entry checks the value is one of that builtin or a subclass */
  int rbs_seeded;   /* param type pinned from an --rbs advisory seed: the
                       fixpoint must not widen it (see apply_rbs_seeds) */
  unsigned char rbs_nilable; /* (params) that seed was RBS's nilable form (`Mutex?`) */
  TyKind rbs_decl_type; /* original type declared by an --rbs / inline RBS
                       signature for this parameter, preserved even if
                       param_seed_holds drops rbs_seeded (for --strict-rbs) */
  TyKind rbs_parsed_type; /* (params) that declaration as written, before a container a subclass
                       value may reach is taken boxed (seed_slot_type) */
  int oa_seed;      /* (params) a seed's `Array[Class]`: 1 + the class index.
                       Not a pin -- the parameter is a boxed array the seed
                       left unpinned -- but the element evidence
                       narrow_object_arrays starts its slot from, as an
                       ivar's ivar_oa_seed is a request (seed_method) */
  int ext_abi;      /* (params) of an --ext-entry or an --ext-class method:
                       its C type is the ABI a host calls, so a seed keeps
                       it (param_seed_holds) */
  int rbs_box_held; /* (params) a box reached the container seed while the
                       fixpoint ran and the seed held: it may have been a
                       transient, so the settled types decide whether the
                       seed gives way (param_seed_holds, an_settle_seed_boxes) */
  int nullable_int; /* an int local that was assigned a value which can be
                       nil (a search miss, a pop off an empty array): its
                       slot holds its nil beside the value, and boxing it
                       has to yield nil, not the number */
  int nil_passed;   /* (proc params) some call passes a literal nil: an
                       Integer another call passes keeps the param an
                       Integer, which the nil then no longer overrides as it
                       does the bare-int guess (cs_type_params) */
  int site_boxed;   /* (block params) 1 when what its sites bind boxed it,
                       2 when it was boxed before they did (see
                       block_settle_types, narrow_site_boxed_block_params) */
  int obj_nilable;  /* an object-typed parameter some call site passes nil
                       (#5088): a seed of the nil fact (analyze_nil.c) */
  int obj_may_nil;  /* (object-typed slots: locals, parameters, block
                       parameters, globals, constants) the nil fact
                       (analyze_nil.c, #7444): a read of the slot may answer
                       nil -- a write stores a value that may be nil, a read
                       can run before any write, a call site binds nil. Read
                       through repr_of_slot's may_nil. Nonzero: where the
                       nil comes from (NFW_*, analyze.h). */
  int obj_elem_may_nil; /* (Array slots whose elements are pointers: an
                       object's, a String's, an Array's) the nil fact one
                       level in (analyze_nil.c): an element read out of it,
                       or a block parameter an iteration over it binds, may
                       be nil -- a write stored one, or left a gap a write
                       past the end fills with nil. Nonzero when so; its
                       NF_EL_STORED bit says a nil was stored through this
                       name, which reaches the slots the Array came from.
                       Read through repr_of_slot's elem_nil_marked. */
  int box_nullable; /* an int parameter bound from an ivar that can be read
                       before anything assigned it: only BOXING it has to
                       yield nil. Kept apart from nullable_int, which also
                       arms the typed nil checks (optcarrot's CPU reads such
                       ivars on its hot path, #5085) */
  int arr_or_nil;   /* a poly slot proven to hold only a poly array or nil, so
                       an index read of it takes the runtime's inline array arm
                       -- which neither allocates nor re-enters Ruby code. That
                       is what lets its GC root be elided: the value stays
                       reachable from the container it was read out of. */
  int nullable_int_elem; /* the same, one level in: an int/float ARRAY local
                       some element of which can be nil (its nil bit), so
                       reading an element or binding a block parameter from
                       it carries the nil out (#3505): NIE_MARKED. The other
                       NIE_ bits say where a nil can come from at run time. */
  int bounded_counter; /* (codegen, lazily) 1: an Integer local that only ever
                          takes a small literal or `+= / -= <small literal>`
                          inside iterator blocks over containers (never a
                          while/until/loop), so it cannot overflow the word
                          and its adds need no check; -1: not; 0: unknown */
  int poly_dispatch_widened; /* (params) a receiver that settled on no type
                       reaches this parameter with an argument that settled on
                       none either, so the value arrives BOXED and the arm's
                       conversion would take it apart as whatever another call
                       site pinned. It must stay POLY -- and survive the
                       re-narrow reset, which clears poly params (#4294) */
  const char *widen_from_name; /* (params) set when the reverse binding widened this
                       parameter on behalf of a callee's push-widened parameter
                       (widen_from_scope, widen_from_name): the widening is
                       retracted when that parameter stops being a general Array */
  int widen_from_scope;
  unsigned char widen_blocked; /* (params) retracted once: the reverse binding does not widen it again */
  unsigned char range_float_end; /* a TY_RANGE reaching this slot may retain a Float end */
  unsigned char range_held; /* a value that may be a Range was written into it
                       (slot_set, value_may_be_range): a boxed index read
                       from it may be a Range at run time */
  int push_widened; /* (params) a push through this parameter carried an element
                       its bound type could not hold, so it must stay the POLY
                       ARRAY: the call-site unification would otherwise collapse
                       it to the poly SCALAR and lose the container (#2989) */
  TyKind boxed_push_elem; /* (params, boxed) the element type a push through
                       this BOXED parameter carried, unified across the pushes
                       (TY_POLY if they disagree, TY_UNKNOWN if none). The
                       container is invisible at the call site when the
                       parameter arrives poly, so the caller's slot cannot be
                       checked there; this carries the evidence out to the
                       ivar-widening pass, which knows both sides. An
                       Integer-keyed element write counts as a push. */
  TyKind push_fill_elem; /* (params, untyped or array) the element type a
                       push through this parameter stores, unified as
                       boxed_push_elem is. The binding gives a caller's empty
                       `[]`, which the push fills, that element
                       (fill_empty_array_arg). */
  TyKind boxed_known_elem; /* (params, boxed) the same, of the stores whose
                       kind is known: a value decided at run time is checked
                       as it lands (#4481), and a concat of no Array raises
                       rather than stores. What a boxed argument's arrays
                       widen for (widen_boxed_array_sources). */
  TyKind rest_elem_store; /* (a method's rest) the element type a store
                       through one of the rest's elements carries
                       (`r[i] << 1`), unified as boxed_push_elem is: the
                       binding widens, for it, the arrays each call hands
                       the rest (widen_rest_arg_arrays). */
  TyKind rest_elem_at[REST_ELEM_HEAD + REST_ELEM_TAIL]; /* (a method's rest)
                       the same, of a store through the element at a literal
                       index (`r[0] << 1`, `r.last`): 0 to REST_ELEM_HEAD - 1
                       first, then -1 to -REST_ELEM_TAIL. The binding widens
                       for it only the array a call lays there, where the
                       count is the call's own; another index counts as any. */
  TyKind boxed_store_key, boxed_store_val; /* (params, boxed) the key and the
                       value an element write through this BOXED parameter
                       stores, unified as boxed_push_elem is: the evidence
                       the binding checks a caller's hash against. */
  int boxed_dproc_store; /* (params, boxed) a `replace` through this BOXED
                       parameter may store a Hash that carries a default
                       block: the Hashes each caller hands it are the general
                       Hash where they are built (widen_boxed_hash_sources),
                       the one variant that holds the block through a box. */
  unsigned long long store_key_src, store_val_src; /* (params, containers)
                       bit j set: an element write through this parameter
                       stores the method's own positional parameter j as
                       the key (value). Boxed when the callers disagree, so
                       the binding checks each call's argument j against the
                       container instead. */
  unsigned long long store_push_src; /* (params, containers) the bits of
                       store_val_src whose store lands in an Array: a push,
                       unshift or insert, or an element write by an Integer
                       key. A boxed argument's Arrays widen for each call's
                       argument j (widen_boxed_arg_by_sources); a Hash's
                       value does not reach them. */
  unsigned long long store_splat_src; /* (params, arrays) bit j set: a push
                       of the method's own parameter j splatted, or a concat
                       of it, stores its ELEMENTS through this parameter,
                       each one a value: the binding checks each call's
                       argument j's elements as a splat's are
                       (array_elems_foreign), a boxed one as it lands. */
  unsigned long long store_elems_src; /* (params, arrays) bit j set: a splice
                       through this parameter stores the ELEMENTS of the
                       method's own positional parameter j (`a[i, n] = src`),
                       boxed when its callers disagree: the binding checks
                       each call's argument j's elements the same way. */
  unsigned long long store_merge_src; /* (params, hashes) bit j set: a merge!,
                       update or replace into this parameter takes the method's
                       own parameter j, positional or keyword, boxed when its callers
                       disagree: the binding checks each call's hash for it,
                       its keys and values, the same way. */
  int store_merge_blocks[4], store_merge_nblocks; /* (params, hashes) the merge!
                       or update calls through this parameter with a conflict
                       block and a boxed source: the binding checks each
                       block's value against each call's hash as well. A fifth
                       is left to the store. */
  int store_rest_src; /* (params, containers) one past the first element of the
                       method's rest parameter that a push, unshift or insert
                       through this parameter stores, or 0: the rest
                       collects them boxed, so the binding checks each call's
                       own rest arguments against the container. */
  int const_def_write; /* (consts) has a definite (non-or/and) assignment; an
                          or/and-write-only const is nil-defaulted (poly) so its
                          `||=` truthiness check fires on first use */
  int const_early; /* (consts) some read can run before an assignment of it: the
                      slot has a presence flag (cst_NAME__set) that every
                      assignment sets and every read, defined?, const_defined?
                      and const_get tests (analyze_const.c) */
  int const_removed; /* (consts) a remove_const takes it away: flagged whatever its type */
  int const_lit;   /* (consts) 1 + the Integer or Float literal node the
                      constant's only write assigns, or 0: a read emits the
                      literal rather than loading the slot (analyze_const.c) */
  int gvar_seeded; /* (globals) gvar_seeded_before_read's answer, asked once:
                      0 not asked yet, 1 a read can see its first nil, 2 a
                      non-nil value is written before anything can read it */
  unsigned char is_lastline; /* The frame owns $_ even when only a proc reads it: LL_DEF or LL_BLOCK. */
  unsigned char ver_cell; /* (globals) a version cell the call plan made
                             (ver_cell_node), not a global of the program's */
  int or_written; /* some write to this local is a `||=`, which can run before
                     any definite assignment (`v ||= 5; v += 2`, a definite
                     write in one branch only, a block local reset each
                     iteration), so its truthiness check must be able to see
                     nil. The slot starts as its type's nil (an Integer or
                     Float one an oint with its nil flag set) rather than the
                     zero value, so a kind whose zero is a real value (sp_int
                     0, 0.0) can still tell the two apart (mirrors
                     ConstantVar's const_def_write). */
  int nil_only;     /* only ever saw nil: the late widening made it a boxed
                       nil (TY_POLY), so an Integer or Float parameter it is
                       handed to has to hold nil (nullable_int_value) */
  int maybe_unset;  /* (Integer / Float) some read can run before any write:
                       every write to it ahead of the read is conditional (a
                       modifier `if`, one branch, a loop body), so the read
                       answers nil, and the slot starts nil as an
                       or-written one does */
  int poly_hash_pin; /* an empty-`{}` local handed to a TY_POLY parameter: the
                       callee writes through the reference with the boxed
                       accessors, which only persist to a PolyPoly hash, so the
                       reverse binding types the caller's slot PolyPoly (#3158).
                       Durable, like oa_pin: the slot's own element writes
                       re-derive a narrower kind every round, and the binding
                       widened it back -- to the cap. */
  unsigned char store_typed; /* a constant an element store typed before its
                         write's value was (infer_global_const_types): the
                         value's container kind replaces the store's */
  int store_rest;   /* ...and the join of what its other writes assigned
                       while store_typed was set (a TyKind) */
  int poly_array_pin; /* a local whose writes are all array literals, handed
                       to a parameter an element write widened to the general
                       Array: the reverse binding types it that Array, and the
                       type is re-asserted each round, as poly_hash_pin is,
                       since the literals re-derive the narrower kind. */
  TyKind oa_pin;    /* the pointer-array type the narrowing pass gave this slot,
                       re-asserted on every fixpoint round. infer_write_types
                       clears every local back to UNKNOWN and re-derives it from
                       the writes, which still read the poly array -- and the
                       two array kinds unify to the plain poly SCALAR, strictly
                       worse than either. TY_UNKNOWN = not narrowed. */
  unsigned char oa_grace; /* narrow_object_arrays reached no decision on this
                       slot last round and kept its own pin once; a second
                       such round drops the pin (#4962) */
  TyKind rbs_type;  /* the type an --rbs seed declared for this slot, kept
                       beside `type` because inference may narrow the slot
                       afterwards. A narrowing of an `untyped` (poly) seed is
                       not a declaration, so it must not be trusted the way a
                       concrete one is: taking it as declared made a
                       String-passing call site reinterpret the pointer, and
                       the program segfaulted with no diagnostic (#3977).
                       TY_UNKNOWN = no seed. */
  int poly_ctr;     /* (TY_POLY) a builtin Array or Hash is among the values
                       that flow into this slot. TY_POLY is a top type with no
                       member list, so a call on it cannot otherwise tell
                       "union that includes a container" from "user object the
                       fixpoint has not pinned down yet". Without the
                       distinction a user class owning a container method name
                       stripped the builtin answer from the dispatch (#3459),
                       and widening unconditionally instead poisoned classes
                       whose poly slots never hold a container (Set's @data). */
  unsigned char plain_int; /* (TY_INT) int_value_plain's complete-result memo:
                       0 unknown, 2 never holds nil, 3 may */
  signed char hcp_int; /* (--int-overflow=promote, codegen) hcp_compute's fact: 1 the
                       boxed slot only ever holds an Integer or nil, -1 not proven */
  TyKind body_write; /* (parameter) the join of what its own body assigns it, as
                        infer_write_types last folded the writes; TY_UNKNOWN when
                        nothing does */
  unsigned char key_operand; /* (parameter) the operand of a `<=>` that a builtin calls on the
                       values a block answers, left untyped by widen_block_key_cmp_params:
                       the runtime hands it any class, so the body-usage inferences leave
                       it alone and the method backstop boxes it after the fixpoint */
  unsigned char pat_part; /* (parameter) a pattern or another target gives it more than a whole subject of its
                       type, so its nil mark is left as the callers make it (mark_nullable_pattern_locals) */
  int owner;        /* the scope that holds the slot (Scope.idx), -1 for a global
                       or a constant: the owner its writes move (comp_touch_scope) */
  int *ctr_sites, nctr_sites;  /* (#10930) the allocation sites (indices
                       into Compiler.ctr_site_node) of the containers this
                       slot may hold that another slot may hold too (the
                       directed class walk's per-site objects): slots of
                       containers that share a site take one kind */
  TyKind ctr_join;  /* (#10930) the kind the group's join gave the slot last
                       round: a round that re-derives the slot and joins it
                       to the same kind again is no change */
  int gets_default_proc;  /* the program writes default_proc= on this local (demr_note_default_procs) */
} LocalVar;

#ifndef SP_CODEGEN_TU
/* Record a binding's type (Layer 1 only; cg_type_mut == 0). */
static inline TyKind lv_set_storage_type(LocalVar *lv, TyKind t) {
  if (lv->type != t) {
    *(TyKind *)&lv->type = t;
    if (comp_lv_touch_count && lv->owner >= 0 && lv->owner < comp_scope_ver_cap) comp_lv_touch_count[lv->owner]++;
    if (lv->owner < 0) comp_slot_global_moves++;
    comp_touch_scope(lv->owner);
  }
  return t;
}
static inline TyKind lv_set_type(LocalVar *lv, TyKind t) {
  return lv_set_storage_type(lv, t);
}
#endif
static inline int lv_set_proc_ret(LocalVar *lv, int t) {
  if (lv->proc_ret != t) {
    *(int *)&lv->proc_ret = t;
    if (comp_lv_touch_count && lv->owner >= 0 && lv->owner < comp_scope_ver_cap) comp_lv_touch_count[lv->owner]++;
    if (lv->owner < 0) comp_slot_global_moves++;
    comp_touch_scope(lv->owner);
  }
  return t;
}

enum { RBS_CONT_HASH = 1, RBS_CONT_ARRAY = 2 };   /* Scope.ret_rbs_cont: the class a container return seed checks */
enum { SHADOW_NONE = 0, SHADOW_INC, SHADOW_PREP };   /* Scope.shadow: the kind of hidden copy */
enum { CS_INIT = 1, CS_SET_INT, CS_SET_STR, CS_SET_SA, CS_SET_IA };   /* Scope.cs_synth */
typedef struct {
  char *name;       /* method name; NULL for the top-level scope */
  int idx;          /* its index in Compiler.scopes: the owner its slots' writes move */
  char *c_name;     /* optional unique C symbol for a method without changing its Ruby name */
  int def_node;     /* DefNode id; -1 for top-level */
  int body;         /* StatementsNode id (-1 if empty) */
  int class_id;     /* owning class index, or -1 for free functions */
  int yields;       /* body contains a YieldNode (inlined at call sites) */
  int upl_id;       /* mark_warn_uplevel: a method whose frame a warn(uplevel: n) counts records it
                       from entry to return (sp_upl_enter); 2 + the index of its name among the
                       needing names, which a call's site carries, 1 for another name, 0 for none */
  int reachable;    /* method name is referenced somewhere (else dead code) */
  /* how compute_reachable reached it: by a call that passes a count of
     arguments it cannot take (miscalled, the "\x09<scope>" mark or a
     "\x04<count>m <name>" one), or by
     anything else (called); see comp_scope_only_miscalled. Sent: by an arm
     of a computed send, or a class method by a call on a receiver nothing is
     known of, which name every method it could be; see comp_scope_only_sent */
  unsigned char reach_miscalled, reach_called, reach_sent;
  /* a method's versions (#9898), from the load record once it is made:
     versioned, the record holds more than one version of the name (in any
     class), so call_target binds a call of it to the version it runs;
     replaced, a later version replaces this one in its class's history, so
     only the calls bound to it reach it; version_n, codegen's number for a
     replaced version in its C name (mc_method), 0 for none; entry, the
     method a call whose version is known only at run time reaches
     (call_plan.c's version entries): it calls the version the run-time
     cells name, one per parameter count the calls need (version_n
     numbers the later ones in C). It has the method's name, as a replaced
     version does; ENTRY_DISPATCH marks this argument-specific forwarding
     entry. No lookup of the method by name answers it (sm_owns),
     only the calls call_target binds to it reach it. entry == ENTRY_TABLE is a
     general prepend guard: the table answers it under the ordinary name,
     and its guard_behind names the hidden copy; ENTRY_NAMED the entry of a
     history the load phase leaves open (elab_history_open), which is the
     method by name: the table answers it, and the versions it arms are
     replaced; main_n, codegen's
     number for a method of main's own whose name Object's methods have
     too (both are top-level functions in C); attr_version, the method
     made of a class-side accessor a later def replaces
     (register_attr_versions), whose calls the slot stands in for
     (cplan_sg_accessor) */
  unsigned char versioned, replaced, attr_version;
  /* A visible accessor declaration keeps the attr call's own location
     and parameters. Only aliases need the original declaration below. */
  unsigned char accessor_decl;
  /* the method made of an accessor an alias names
     (alias_accessor_method): 1 + the node of the attr_* call that declares
     it, 0 for none */
  int accessor_of;
  /* the copy of a def an alias is (register_alias_methods: an ancestor
     class's def, or an initialize, the class's own too): 1 + the scope
     that def's method is in the alias's class's ancestry (the owner's own,
     a mixin's copy or a prepend's), whose super the copy's is
     (cplan_super_target); for a version entry whose else arm supers, 1 +
     the farthest version, whose super its is (ver_entry_make); 0 for none */
  int super_of;
  /* a yielding method's proc-form clone (make_yield_proc_forms) and the
     method it was cloned from, each 1 + the other's scope; 0 for none. The
     clone is no method of the program's table, so the two know each other
     by index, not by the spelling of the clone's name. Only the def that
     was cloned holds pf_clone; pf_by_name marks a yielding def that lost
     its name to a later one in its class (comp_scope_pf_clone) */
  int pf_clone;
  int pf_source;
  /* a method of an object's singleton class: 1 + which of the class's statements (`def o.m`, `class << o`,
     `o.extend(M)`) makes it, 0 for none known. Where a class has several, an object keeps which of them have run
     (sg_def_bits). */
  int sg_def;
  int pf_by_name;
  /* a proc-form clone made only because a block of the body reads the `&b`,
     of a method no other path reaches the clone of (pf_blk_cell_only_ok):
     whether that block runs as a proc, and b needs its cell, is known only
     once the yield lowering and the capture marking have run; pf_unrun is the
     settled answer (pf_settle_blk_cell_clones): b is no cell, every call
     splices the source, and nothing runs the clone (proc_form_live) */
  unsigned char pf_blk_cell_only;
  /* Is the `&b` of this yielding method read by a block of its body
     (make_yield_proc_forms' blk_captured)? No call splices it then: every
     call runs the proc-form clone, whose answer is the call's. */
  unsigned char blk_captured;
  unsigned char pf_unrun;
  /* a type clone (make_type_clones): 1 + the method it copies, the copy
     the calls passing one settled argument type bind instead (Compiler
     ts_site); 0 for none */
  int ts_source;
  /* a method every call of which binds one of its type clones, and no
     send or method reference may name (make_type_clones): its body no
     longer runs, so its calls bind no parameter and its `= nil` default
     seeds nothing */
  int ts_all_cloned;
  /* a type clone's key: the settled type its calls pass the parameter it
     was copied for (make_type_clones reuses the copy for later calls) */
  int ts_key;
  /* the copy of a method an alias is (register_alias_methods: an
     ancestor's, or an initialize, the class's own too): a method of its
     class, not an inherited copy, and the name of the method it is the
     copy of (Method#original_name of a define_method's, which no def
     names) */
  char *alias_of;
  /* an initialize a super in a copy of an initialize reaches
     (register_alias_methods): compiled with its value, not void
     (method_is_void). It is set whether or not the super's value is read,
     a superset that costs only a returned value nothing reads */
  unsigned char init_value;
  /* nothing reads the method's value (an_unread_returns): compiled as a
     void C function whatever its body answers (method_is_void) */
  unsigned char ret_unread;
  /* no code holds the method's value, though its C may answer it (a method
     named as a core one, `take`): ret_unread's looser half */
  unsigned char ret_unheld;
  enum { ENTRY_NONE, ENTRY_DISPATCH, ENTRY_TABLE, ENTRY_NAMED } entry;
  struct VerArms *entry_arms;   /* version targets and cell tests, in dispatch order */
  int version_n, main_n;
  unsigned char cand_bound; /* a call on a poly receiver bound its arguments
                               here as one of the methods it may reach
                               (analyze_pass.c): what its parameters hold is
                               what that call hands, should it reach this one */
  int is_cmethod;   /* `def self.foo`: a class (singleton) method, no instance self */
  unsigned char params_later;   /* a `...` def's: its parameters wait for the forwarding lowering (scope_forwarding_params) */
  int copy_sets_vis;      /* an include's copy whose visibility is the class's own entry of the name
                             (a module function's), which a later include's copy replaces */
  int is_module_function; /* `module_function`: ALSO a private instance method of
                             every includer. The body cannot depend on the
                             receiver (its self differs per call form), so the
                             one emitted function serves both spellings and a
                             receiverless call in an includer is rewritten onto
                             it rather than cloned (#3734). */
  int is_transplanted_source; /* method was copied into another class via include/prepend */
  int origin_module_ci;      /* +1-based module this copy came from (0 = none):
                                Method#owner names the module, not the includer */
  int def_module_ci;         /* a hidden copy's inner module, once asked
                                (mixin_def_module): +1-based, -1 none, 0 not
                                asked yet */
  int is_include_copy;        /* this scope IS such a copy: a later include of a
                                 module defining the same name replaces it, and
                                 the replacement's super chains to it (#3731) */
  int is_prepend_copy;        /* the instance method a `prepend` copied in, in
                                 front of the class's own (its super reaches
                                 that one -- the builtin's, for a builtin) */
  int mixin_guarded;          /* such a copy of a prepend a later top-level
                                 reopening makes: the number of the cell that
                                 statement sets (n_prepend_cells), 0 for
                                 none. A call reaches it through its guard
                                 entry (call_plan.c), which runs the method
                                 behind it, guard_behind, until the cell is
                                 set */
  int guard_behind;
  int mixin_guard_value;      /* nonzero for a later placement sharing the first prepend's cell */
  unsigned char mixin_conditional;   /* an instance prepend guarded at a placed conditional statement */
  unsigned char mixin_unversioned;   /* a plain copy of a mixin that may
                                        not run and is not guarded
                                        (include_module_methods' plain),
                                        or of an include in a reopening
                                        the record does not order after
                                        the first body (one in a block,
                                        include_late_stmt): the module's
                                        later versions of its name are
                                        layers of their own, and a call
                                        takes no entry over them
                                        (mixin_copies_module) */
  unsigned char super_behind;   /* the method a later include's copy stands
                                   in front of where the class had none of
                                   its own: a hidden `def = super`
                                   (inc_super_behind), which a Method made
                                   of it does not hold: it holds what the
                                   super reaches */
  unsigned char unwritten;      /* a method the compiler wrote and the
                                   program did not: the hidden method behind
                                   a later include's copy (super_behind, and
                                   a String reader's stand-in), placed at the
                                   def it stands for. --emit-types and
                                   --warn-widen leave it out, as it has no
                                   text of its own to report at */
  unsigned char super_lowered;  /* a super of the method became the
                                   builtin's own call on self
                                   (lower_builtin_supers): it calls super
                                   still, where no super node is left */
  unsigned char else_super;     /* a singleton method whose body runs the
                                   builtin's for an object without it
                                   (sg_body_else_super) */
  unsigned char sg_argc1;       /* sg_body_else_super: arguments its super
                                   passes, plus one (0: by shape) */
  unsigned char mixin_plain_late;   /* a plain copy an include or prepend
                                       that may not run made where its
                                       guard could not tell a brought
                                       module's hidden copies apart
                                       (mixin_rebrought_behind): a later
                                       mixin's guard entry never runs it as
                                       the method behind, so that mixin
                                       makes plain copies too
                                       (mixin_meets_plain_late) */
  /* a hidden copy: a body the compiler moved behind another method of its
     name. A SHADOW_PREP copy is named apart from every method the program
     names (comp_shadow_name); a SHADOW_INC copy's name is not checked against
     them. SHADOW_PREP: a prepend's `__prep <n> m` (the class's own body
     behind the module's copy, or a later prepend's guarded copy); SHADOW_INC:
     an include's, extend's or alias's `__inc <n> m`. shadow_user is m, the
     name the program wrote (a proc-form clone's with its "#pf"). SHADOW_NONE
     and NULL for every method the program names, however it is spelled. */
  unsigned char shadow;
  char *shadow_user;
  int is_extend_copy;         /* the class method an `extend` copied in: a later
                                 extend of a module defining the same name
                                 replaces it the same way */
  int is_cmethod_copy;        /* a class method specialize_cmethod_for copied
                                 into class_id from another class or module (an
                                 inherited class method, an extend's method):
                                 no method of class_id's own singleton. An
                                 extend's copy carries its module as
                                 origin_module_ci; an inherited one no origin */
  int is_proc_form;  /* a clone of a yielding method whose `yield` is a call on
                        a real &blk parameter, for the poly dispatch. Its body
                        is typed independently of the inlined original: the
                        yield answers poly, so everything it feeds widens with
                        it and one body serves every call site (#3399). */
  int is_lowered_yield; /* self-recursive yield method lowered to &block (sp_Proc) form */
  int entry_yields;     /* a yielding version an entry runs: spliced there once, its yield a call on the entry's block
                           parameter for every caller's block */
  int ctor_cycle;       /* a yielding initialize on a cycle of `new` sites that
                           splice it, or a yielding method on such a cycle
                           (mark_ctor_cycles): its strongly connected
                           component, numbered from 1; 0 on none */
  int lowered_lifted_yield; /* lowered because a yield sits in a Thread/Fiber
                               body: the method's value is its own tail, not
                               the block's, unlike the self-recursive form */
  int lowered_ret_open; /* a lowered method whose return was not typed yet
                           when it was lowered, or was typed by the first of
                           call sites whose blocks answer different types:
                           it follows the body after (analyze_pass). 2 while
                           it holds the TY_INT slot the lowering declared,
                           which the body replaces; 3 where the sites differ */
  int lowered_carries_block_value; /* the self-recursive lowering, for a method
                               whose RETURN VALUE comes out of a `yield`
                               (`return yield if ...`). Then the call site is
                               typed from the block, and the function's own C
                               type is the raw slot the proc side-channel hands
                               back. A lowered method whose tail is its own
                               expression carries THAT, and both the call site
                               and the signature follow `ret` (#4145). */
  int blk_param_value_use; /* the named &block is read for its VALUE -- handed
                            to another method, assigned to a local, captured by
                            a nested proc. Not merely unapproved for splicing:
                            `blk.nil?`, `!blk` and a bare `blk` in a condition
                            ask only whether a block was given, which an inline
                            site answers by folding. A real value use has no
                            such answer -- the block must be an sp_Proc *. */
  char *blk_param;  /* name of the `&block` parameter, or NULL (anon -> "") */
  /* cplan_block_value_ignored's answer for this method while
     Compiler.bvi_epoch stands: BVI_BUSY while it is asked, at method depth
     bvi_depth; BVI_HELD for one the open ask took as throwing the values
     away on a method still being asked (Compiler.bvi.held) */
  int bvi_epoch, bvi_depth;
  unsigned char bvi_state;

  /* A define_method or define_singleton_method block in a def's body that reads or writes that def's locals
     (scope_env_link): the def's scope index + 1 (0 for none), and the names of those locals (the strings are the
     nodes'). A lookup of one of them in this scope answers the def's own LocalVar (scope_local), which is a heap
     cell, and the method the block defines reads them through the environment the definer
     stored (emit_env_store). */
  int env_host;
  int has_env_child;  /* 1 if some define_method/define_singleton_method scope sets env_host to this scope */
  const char **env_names;
  int nenv_names;

  /* A compiler_state initializer or setter with no AST body. The dump
     is an ordinary method with a generated body (cs_synth == 0). */
  int cs_synth;

  char **pnames;    /* parameter names, in order (requireds then optionals) */
  int *pdefault;    /* per-param default-value node id, or -1 if required */
  int nparams;
  int pcap;         /* allocated length of pnames and pdefault (scope_reserve_param grows it) */
  int nrequired;    /* index past the LAST required param, not a count:
                       scope_add_param sets it to nparams on every required
                       one, so `def f(x = 1, y)` reports 2. Kept as-is because
                       three dozen sites read it that way. */
  int rest_idx;     /* index in pnames[] of *rest param, -1 if none */
  TyKind rest_splice_join;  /* a yielding method's *rest, which each call that
                               splices the body packs at the site: the element
                               type every one of those calls lays into it
                               (spliced_rest_join), TY_POLY once one lays a
                               boxed, mixed or uncounted value; TY_UNKNOWN for
                               none yet */
  int npost_rest;   /* number of required params AFTER the rest param (Prism "posts") */
  int kwrest_idx;   /* index in pnames[] of **kwrest param, -1 if none */
  int fwd_target1;  /* a `def m(...)` the __fwd_N model binds (#1288): the
                       scope its `...` reaches, plus one; 0 if none */
  /* What the def's parameter list says, read off its ParametersNode by
     scope_param_shape (compiler.c) and kept while the node table has
     no edit: a call's layout asks it of every candidate the call may reach. */
  const void *ps_nt;      /* the table it was read from; NULL until read */
  unsigned long ps_edits; /* ... at its edit count */
  int ps_def;             /* ... for this def_node */
  int ps_pn;              /* the parameters node, or -1 */
  int ps_nkw;             /* the declared keywords, ps_kws */
  const int *ps_kws;
  int ps_fwd;             /* a `...` keyword rest: every name binds by keyword */
  int ps_obr;             /* an optional with posts beside it; -1: no list says */
  /* How its calls enter it (an_block_presence's BP_* bits), kept while
     infer_type's memo keeps this edit count, plus one (0: not read). */
  unsigned long bp_edits;
  int bp_bits;
  int bp_dep, bp_ndep;   /* the owners it was read from (ImemoDepPool) ... */
  unsigned bp_gen;       /* ... in the pool of this generation */

  SP_TY_FIELD TyKind ret;     /* inferred return type */
  SlotWhy ret_why;  /* how `ret` came to be untyped, if it is */
  int ret_poly_ctr; /* the return value can be a builtin Array/Hash even
                       though `ret` collapsed to poly (see LocalVar.poly_ctr) */
  int ret_specialized; /* ret was set by specialization (inherited-cls-new copy);
                          don't overwrite it from the shared body in the fixpoint */
  SP_TY_FIELD TyKind ret_noblock;  /* a yielding method's value when called WITHOUT a block:
                          the type of its `return x unless block_given?`
                          returns, kept out of `ret` so a call with a block
                          (which the inliner specializes, folding the guard
                          away) reads the value of the body proper. UNKNOWN
                          when the method has no such guard. */
  int ret_pin_guard;   /* a method whose `ret` was pinned to the Enumerator its
                          `return enum_for(:m) unless block_given?` answers: the
                          node of that call, whose value a call WITH a block
                          does not answer (method_call_ret reads the other
                          values instead). -1 otherwise. */
  int is_ext_entry;    /* designated --ext-entry: emitted non-static, a DCE
                          root, declared in the emitted extension header (#M1
                          of docs/internals/ext-design.md) */
  int is_ext_method;   /* an instance method of an --ext-class class: a DCE
                          root, called by name through the method table the
                          library exports (ext_emit_method_tables) */
  int rbs_own_sig;     /* a mixed-in copy that an --rbs signature written for its
                          own class seeded: the module's signature leaves it */
  int ret_rbs_seeded;  /* ret pinned from an --rbs advisory seed: the fixpoint
                          must not recompute it from the body */
  TyKind ret_rbs_type; /* original return type declared by an --rbs / inline RBS
                          signature, preserved if ret_seed_holds drops the pin
                          or infer_return_types widens it (for --strict-rbs) */
  TyKind ret_rbs_parsed_type; /* return type as parsed before seed_slot_type
                          boxes a container or String for a subclass value */
  unsigned char ret_rbs_type_nilable; /* ret_rbs_type was written nilable
                          (`Integer?`), kept likewise when the pin is dropped
                          (ret_rbs_nilable goes with the pin) */
  int ret_rbs_box_held; /* a box reached that container seed while the
                          fixpoint ran and the seed held: the settled types
                          decide (ret_seed_holds, an_settle_seed_boxes) */
  unsigned char ret_rbs_void; /* declared `void`: the value is inferred, and
                                 nobody is to use it (param_answered) */
  unsigned char ret_rbs_cont; /* a container return seed (RBS_CONT_HASH, a
                          Hash; RBS_CONT_ARRAY, an Array) gave way to the box
                          the body answers (ret_seed_holds): the slot stays
                          boxed, the return is checked to be a container of
                          that class in any form, once and always
                          (emit_rbs_cont_ret_wrapper), and a call of the
                          method answers no proc or Method */
  unsigned char ret_rbs_cont_nil; /* that seed was nilable (`Hash[..]?`): nil passes */
  int ret_rbs_nilable; /* that seed was RBS's nilable form (`Integer?`), and the
                          pinned kind is an unboxed scalar: the return can be
                          nil (an oint), so a caller boxing it has to answer
                          nil rather than the raw number (#3493) */
  int ret_nullable_int; /* the same property, INFERRED rather than seeded: this
                           method's scalar return can be nil because its own
                           return expression can be. Seeded from
                           ret_rbs_nilable, then propagated through pass-through
                           methods (`def pass(x) = x.p_`) and methods whose value
                           is their block's (`def key_of(x) = yield x`), which no
                           RBS signature covers (#3505). */
  int ret_obj_may_nil; /* the nil fact for the method's value (analyze_nil.c,
                          #7444): its body's value or a `return` may be nil;
                          nonzero, where the nil comes from (NFW_*) */
  TyKind ret_oa_pin;   /* the pointer-array return type the narrowing pass gave
                          this method, re-asserted every round for the same
                          reason LocalVar.oa_pin is. TY_UNKNOWN = not narrowed. */
  unsigned char ret_oa_grace;   /* LocalVar.oa_grace for the return slot */
  int ret_poly_array_pin; /* the method's value reaches a parameter that stores
                          elements of another kind into it, so the arrays it
                          answers are built as the general Array
                          (widen_array_sources). Re-asserted each round, as
                          LocalVar.poly_array_pin is: the values re-derive
                          their typed kinds, and a new array of another kind
                          (`Array.new(n, 0)`) is converted where it is
                          returned, which nothing else holds to notice. */
  unsigned char ret_range; /* a Range can be the method's value: its tail or a
                       `return` (value_may_be_range), set by the return pass */
  SP_TY_FIELD int ret_proc_ret; /* when ret==TY_PROC: the returned proc's body return type
                       (TyKind), so a caller's `m.call` knows the result type */
  SP_TY_FIELD int blk_ret;     /* for a method with a &block param: the unified value type
                       its block yields across all call sites, so blocks passed
                       to it are emitted returning that (common) type */

  LocalVar *locals; /* params + body locals */
  int nlocals, clocals;
  struct ScopeLidx *lidx; /* scope_local's open-addressing index storing (name, hash, sym, idx)
                             inline to avoid chasing cold LocalVar structs on probe misses */
  const NodeTable *lidx_nt; /* NodeTable whose SpSymIds are cached in locals[].name_sym and lidx[].sym */
  int lidx_cap;     /* a power of two, at least 4 * nlocals */
} Scope;
/* Does s's yield call a block it holds as a Proc, in its block parameter? A method that yields is written into its
   caller otherwise, and has no function of its own. */
static inline int scope_yields_by_proc(const Scope *s) { return s->is_proc_form || s->is_lowered_yield; }

/* Is s a method of its class's side cm (1 the class side): a module function
   is both, the module's own method and its private instance method */
static inline int scope_on_side(const Scope *s, int cm) {
  return cm ? s->is_cmethod : !s->is_cmethod || s->is_module_function;
}

/* Is s a method no lookup by name answers, and which shadows none: a
   version entry (ENTRY_DISPATCH), or the method made of an accessor a
   later def replaces (attr_version)? Only the calls call_target binds to
   it reach it. */
static inline int scope_by_name_hidden(const Scope *s) {
  return s->entry == ENTRY_DISPATCH || s->attr_version;
}

/* Is s a method made of an accessor, one an alias names or one a later def
   replaces: CRuby's Method of it has the accessor's parameter list (`_`
   for a writer's one), not the synthesized def's */
static inline int scope_of_accessor(const Scope *s) {
  return s->attr_version || s->accessor_decl || s->accessor_of;
}

static inline TyKind scope_set_ret(Scope *s, TyKind t) {
  if (s->ret != t) { *(TyKind *)&s->ret = t; comp_touch_scope(s->idx); }
  return t;
}
static inline TyKind scope_set_ret_noblock(Scope *s, TyKind t) {
  if (s->ret_noblock != t) { *(TyKind *)&s->ret_noblock = t; comp_touch_scope(s->idx); }
  return t;
}
static inline int scope_set_ret_pin_guard(Scope *s, int t) {
  if (s->ret_pin_guard != t) { *(int *)&s->ret_pin_guard = t; comp_touch_scope(s->idx); }
  return t;
}
static inline int scope_set_ret_proc_ret(Scope *s, int t) {
  if (s->ret_proc_ret != t) { *(int *)&s->ret_proc_ret = t; comp_touch_scope(s->idx); }
  return t;
}
static inline int scope_set_blk_ret(Scope *s, int t) {
  if (s->blk_ret != t) { *(int *)&s->blk_ret = t; comp_touch_scope(s->idx); }
  return t;
}

/* A hashed index over one of a class's append-only name lists (ivars,
   readers, writers): the position of a name. It indexes the list as it
   grows and starts over when the list is another (a rebuild) or shorter.
   A class with N attributes asked N names took N*N compares (#10325). */
typedef struct {
  char *const *list;   /* the list it indexes */
  int n;               /* how many of its entries are in the table */
  int cap;             /* table slots, a power of two, or 0 */
  int *slot;           /* entry index + 1, 0 empty */
} NameIdx;
int name_idx_find(NameIdx *x, char *const *list, int n, const char *name);

enum { RT_SITE_NONE, RT_SITE_OWN, RT_SITE_BARE };   /* ClassInfo.rt_site */
typedef struct {
  char *name;          /* class name ("Point"); also drives semantic checks
                          (builtin reopen, name matching) and Ruby-visible output */
  int idx;             /* its index in Compiler.classes: the owner its slots' writes move */
  char *c_name;        /* C-identifier stem for `sp_<c_name>` emission: == name,
                          unless name collides with a runtime typedef (sp_RbVal,
                          sp_IntArray, ...) in which case it is disambiguated so a
                          user `class RbVal` does not redefine the runtime type */
  int def_node;        /* ClassNode id */
  unsigned char presence_read; /* constant pass: a read consumes the creation flag */
  unsigned char path_ns;       /* constant pass: encloses a path builder's class (an_class_needs_presence) */
  int au_err;          /* the global $__spinel_au_err_<au_err> holds the LoadError the autoload of this class kept
                          (guard_autoload_load_errors), 0 for none */
  int parent;          /* superclass index, or -1 */
  char **ivars;        /* instance variable names, incl. leading '@' */
  NameIdx ivars_ix;    /* comp_ivar_index's index of ivars */
  unsigned char *ivar_side; /* per ivar, which object holds it (IVS_*): an
                               instance (its field iv_<x>), the class object
                               itself or main for the Toplevel pseudo-class
                               (the static civ_<Class>_<x>), or both, when
                               the program names it on both. In Ruby they
                               are different variables; a name used on one
                               side lays out nothing on the other. */
  SP_TY_FIELD TyKind *ivar_types;
  unsigned char *ivar_nullable_int; /* the slot holds a nilable scalar: some
                                     write to it can leave nil (its nil byte),
                                     so a read of it (or of its attr_reader)
                                     has to box as nil rather than as the
                                     number. Set by the marking fixpoint,
                                     alongside LocalVar.nullable_int and
                                     Scope.ret_nullable_int (#3505). */
  unsigned char *ivar_arr_elem_arr_or_nil; /* every element of this container
                                     slot is a poly array or nil (see
                                     LocalVar.arr_or_nil) */
  unsigned char *ivar_nullable_int_elem; /* the same one level in: an int/float
                                     ARRAY slot some element of which can be
                                     nil (its nil bit) */
  TyKind *ivar_oa_type;  /* the homogeneous pointer-array type narrow_object_arrays
                            gave the slot (a table of int arrays or an array of one
                            user class), TY_UNKNOWN when it made no decision. Set
                            together with ivar_int_table, which is the pin every
                            re-derivation site honours; this is the type the
                            per-round re-assert restores (#4444). */
  int *ivar_oa_seed;            /* an --rbs seed asked for one of the unboxed
                                   pointer arrays: 1 + the class index for
                                   `Array[Class]`, or a negative table sentinel
                                   for Integer, Float or String rows. It is not a type pin:
                                   the narrowing pass decides from the uses, and
                                   a request it could not honour is reported
                                   after the fixpoint (#4444). Pinning a nested
                                   array's type instead would be worse than
                                   saying nothing -- the seed's own type would
                                   stop the pass that produces it. A nested seed
                                   is instead ELEMENT EVIDENCE inside that pass,
                                   so it supplies the row kind when the rows are
                                   empty literals, and a row of the other kind
                                   is a contradiction (#4484). */
#define SEED_OA_INT_TABLE (-1)
#define SEED_OA_FLT_TABLE (-2)
#define SEED_OA_STR_TABLE (-3)
  unsigned char *ivar_oa_conflict;  /* a nested-array seed met a row of another
                                       kind in narrow_object_arrays: the
                                       signature and the program disagree,
                                       reported after the fixpoint (#4484) */
  unsigned char *ivar_int_table;  /* the slot is a table of int arrays, narrowed
                                     to TY_INT_ARRAY_ARRAY while the fixpoint
                                     runs so a parameter bound from `@t[k][j]`
                                     sees an Integer. The write it was derived
                                     from still reads TY_POLY_ARRAY, and those
                                     two array kinds unify to the plain poly
                                     SCALAR -- so without this flag the next
                                     write pass replaced the narrowed type with
                                     something strictly worse. */
  unsigned char *ivar_alias_wide;  /* the alias propagation widened the slot
                                      to the general Array because another
                                      name of its Array is one
                                      (propagate_alias_widening): the
                                      re-narrow keeps it, as its own
                                      pushes do not show why */
  int nivars, civars;
  unsigned char *ivar_obj_may_nil; /* the nil fact per ivar (analyze_nil.c,
                                     #7444), where its nil comes from (NFW_*)
                                     or 0, indexed as ivars was when the
                                     analysis computed it, so read by name
                                     (nil_fact_ivar); n_ivar_obj_may_nil
                                     entries */
  int n_ivar_obj_may_nil;
  unsigned char *ivar_elem_may_nil; /* the same one level in, per ivar (an
                                     Array whose elements may be nil,
                                     LocalVar.obj_elem_may_nil), as many
                                     entries, indexed the same way */
  char **rbs_pin_ivars; /* ivar names (incl '@') pinned by an --rbs seed: the
                           fixpoint must not widen their type */
  int n_rbs_pin_ivars, c_rbs_pin_ivars;
  char **rbs_nil_ivars; /* the pinned ivars whose seed was nilable (`@cv: ConditionVariable?`) */
  int n_rbs_nil_ivars, c_rbs_nil_ivars;
  char **rbs_orig_ivars;       /* ivars explicitly declared on this class by RBS */
  TyKind *rbs_orig_ivar_types; /* declared TyKinds, kept if a pin drops (--strict-rbs) */
  unsigned char *rbs_orig_ivar_cls; /* 1: the class object's variable; 0: an instance's */
  TyKind *rbs_orig_ivar_parsed; /* the type as written, before a container a subclass value may
                                   reach is taken boxed (seed_slot_type): a Hash's is a Hash still */
  int n_rbs_orig_ivars, c_rbs_orig_ivars;
  int ivar_box_held;    /* a box reached one of those container pins while the
                           fixpoint ran and the pin held: the settled types
                           decide (class_ivar_pin_holds, an_settle_seed_boxes) */
  char **cvars;        /* class variable names, incl. leading '@@' */
  SP_TY_FIELD TyKind *cvar_types;
  unsigned char *cvar_nullable_int; /* the Integer or Float class variable can
                                       hold nil (an oint), as
                                       ivar_nullable_int for an ivar */
  unsigned char *cvar_nullable_int_elem; /* NIE_ bits for numeric arrays */
  int ncvars, ccvars;
  char **readers;      /* attr reader method names (no '@') */
  int nreaders, creaders;
  NameIdx readers_ix;
  char **writers;      /* attr writer base names (no '@', no '=') */
  int nwriters, cwriters;
  NameIdx writers_ix;
  char **undefs;       /* method names removed via `undef` */
  int nundefs, cundefs;
  char **mod_undefs;   /* of undefs, the names an included module's undef takes */
  int nmod_undefs, cmod_undefs;
  char **removes;      /* instance method names a `remove_method` takes from the class's own,
                          with no later def (register_removes): the table answers the chain
                          past the class for them */
  int nremoves, cremoves;
  unsigned char has_cm_undef_remove; /* class side has any `undef_method` / `undef` / `remove_method` */
  unsigned char has_im_undef_remove; /* instance side has any, which a class extending the module meets on its class side */
  /* Method visibility: parallel name/kind arrays (SP_VIS_*). Covers both
     def-defined methods and attr readers/writers (writers stored as "x=").
     A name absent here is public; an explicit entry records private/protected
     (or an explicit re-`public`). Populated by register_method_visibility. */
  char **vis_names;
  int  *vis_kinds;
  int nvis, cvis;
  int *vis_ix, vis_ix_cap;   /* the entries' places by name (vis_ix_find, compiler.c): open addressing, -1 empty */
  /* The same for class (singleton) methods: `class << self` sections and
     `private_class_method` / `public_class_method`. */
  char **cm_vis_names;
  int  *cm_vis_kinds;
  int ncm_vis, ccm_vis;
  /* The visibility an `extend` copy brings from its module. The class body's
     own entry above wins over it, whichever comes first. */
  char **xcm_vis_names;
  int  *xcm_vis_kinds;
  int nxcm_vis, cxcm_vis;
  int *xcm_vis_ix, xcm_vis_ix_cap;   /* as vis_ix */
  /* class << self attr_accessor/reader/writer: singleton-level accessors
     stored in static globals (cst_<Class>_<field>), not in per-instance ivars */
  char **sg_readers;   /* singleton reader names */
  int nsg_readers, csg_readers;
  char **sg_writers;   /* singleton writer base names (no '=') */
  int nsg_writers, csg_writers;
  /* singleton accessors whose storage IS the class-level ivar: the class body
     assigns `@x` and `class << self` declares an accessor for it, so both
     must read one slot (civ_<Class>_<x>) rather than diverging (#3776) */
  char **sg_civ;
  int nsg_civ, csg_civ;
  /* singleton accessor names inherited from an ancestor's `class << self`
     (resolve_parents copies them in): reflection lists them only with all */
  char **sg_inh;
  int nsg_inh, csg_inh;
  /* the singleton accessors this class's own body declares, by method name
     (`x`, `x=`): an inherited one of the same name is in the lists too */
  char **sg_decl;
  int nsg_decl, csg_decl;
  int *sg_decl_node;     /* by entry of sg_decl: the declaring call, the latest */
  char **alias_new;    /* `alias new old`: alias_new[i] redirects to alias_old[i] */
  char **alias_old;
  int   *alias_cls;    /* class the lookup resumes from (an alias of an
                          INHERITED method keeps naming the ancestor's body
                          even when this class redefines the name), or -1 */
  int   *alias_node;   /* the alias statement's node id, so the pass that runs
                          once superclasses are wired can fill alias_cls */
  int   *alias_sg;       /* 1: the alias is a singleton one; 2: a module's, bound to the class (`class << self; alias a b`):
                            only these name class methods (chain_lookup) */
  int   *alias_builtin; /* 1: the alias captured the builtin method of a
                           reopened primitive, which the class had not
                           defined where the alias appeared.
                           2: a captured builtin singleton method */
  int naliases, caliases;
  int enum_yield_arity; /* widest `yield` arity in this class's each, so the
                           Enumerable collector packs a multi-value yield into
                           one element and `for` still binds only the first */
  int enum_yield_packed; /* its yields differ in count (or splat): an element
                            is the single value itself, several an Array */
  int is_struct;       /* defined via Struct.new(:a, :b): readers[] are the
                          positional members; the constructor takes them in
                          order and there is no user `initialize`. */
  int is_data;         /* defined via Data.define(...): a Struct-like value class
                          that additionally supports the `#with` copy-update. */
  int nmembers;        /* is_struct/is_data: ivars[0..nmembers) back the
                          members, in declaration order; any later ivar is an
                          attr's or a method's own instance variable. */
  int rt_site;         /* the site class of a Class.new or Module.new evaluated
                          more than once, whose family and body let each
                          evaluation make a class of its own at run time, with
                          this one's code and layout: RT_SITE_BARE for a call
                          with no block, which is one only where the program
                          answers class identity per evaluation, RT_SITE_OWN
                          for any other (register_rt_sites;
                          read through cplan_rt_site) */
  unsigned char rt_family; /* this class or one below it is a site class
                          (cplan_rt_site): its instances may carry a class made
                          at run time (register_rt_sites; read through
                          cplan_rt_family) */
  int is_anon_struct;  /* k = Struct.new(:a, :b): synthesized for a local-held
                          anonymous struct class; #inspect omits the name. */
  int record_call1;    /* + 1: the record call (`Struct.new(:a)`) whose class a header of
                          the class reopens, the call one branch of a split constant write
                          (`S = (w = Struct; ...; w).new(:a)` then `class S`); 0 for none */
  int is_singleton_of; /* +1-based parent class index (0 = not one): a
                          synthesized anonymous subclass carrying a constant's
                          / local's singleton methods (def obj.m). It must
                          masquerade as its parent everywhere Ruby-visible
                          (#class, inspect, name), like CRuby's hidden
                          singleton class. See singleton_visible_ci. */
  int sg_ndefs;        /* of an is_singleton_of class, the statements that put methods on it (Scope.sg_def) */
  unsigned char sg_self;   /* 1: a class one of whose methods gives self accessors of its own (`class << self;
                              attr_accessor :x; end`, register_self_accessors); 2: the singleton class made for that,
                              of the class or of one below it, of any object they may run on */
  int kw_init;         /* Struct#keyword_init?: 0 unspecified (nil), 1 true,
                          -1 explicit false. */
  /* Native-bound class (Path B typed object): C-backed, declared by a package
     via native_struct/native_new/native_method. It is a first-class object
     (ty_object(i), a runtime cls_id, GC-managed) whose methods dispatch to
     declared C symbols instead of generated bodies. c_struct is the carried C
     struct name; free_sym its optional finalizer. Method bindings live in the
     compiler's native_methods registry, keyed by this class's index. */
  int cext_layout; /* a TypedData family has this prefix, including ancestors */
  int cext_extension; /* +1 extension index for a TypedData allocator */
  int cext_allocator; /* recorder registration slot */
  int is_native_class;
  int native_decl;     /* the `native_struct` call that declared it, +1 (0: none) */
  int is_builtin_const; /* builtin class/module name, classified at registration */
  /* a native class whose binding declares that its object
     keeps a String (`native_share ... "keeps"`): its objects are holders */
  int native_share_keeps;
  /* (a native class some binding of which is `native_share ... "nil"`) the
     program can make one that holds no String: a constructor is handed a
     nil String (native_none, the nil fact's, analyze_nil.c), or an object
     a block of its `open` lets out runs `__open_none` (native_none_open,
     desugar_native_open_none). The "nil" bindings' answers may be nil. */
  int native_none, native_none_open;
  /* An Array subclass (#7449): its instances ARE Arrays -- the struct starts
     with the Array by value, so a pointer to one is a pointer to its Array --
     and Array's methods dispatch on them. ary_root is the class right below
     Array in the chain, plus one (0: not an Array subclass); ary_kind, read
     on that root (comp_ary_kind), is the kind of the Array every instance of
     the chain embeds, folded from the elements the program puts in.
     A Hash subclass is the same with its Hash: ary_root names the class
     right below Hash, ary_kind is a Hash kind, and ary_hash is set on every
     class of the chain. The comp_ary_* / comp_arysub_* functions answer for
     both; the Array-only ones say so. A String subclass is the same with its
     String, a mutable handle (sp_String) by value: ary_str is set on every
     class of the chain and ary_kind is TY_STRING. A Time subclass embeds
     its Time value (sp_Time) the same way: ary_time is set on every class of
     the chain and ary_kind is TY_TIME. A Range subclass embeds its Range
     (sp_RangeSub, a Range of whichever kind its ends make it): ary_range is
     set on every class of the chain and ary_kind is TY_POLY, the boxed
     Range its instance is read as. */
  int ary_root;
  TyKind ary_kind;
  int ary_hash;
  int ary_str;
  int ary_time;
  int ary_range;
  char *c_struct;      /* e.g. "sp_StringIO", or NULL */
  char *native_free;   /* finalizer C symbol, or NULL */
  /* native_subclass "header", "scan": the class may be subclassed (#9269);
     the header defines c_struct, and scan is what a subclass's scan calls */
  char *native_sub_header;
  char *native_sub_scan;
  /* A subclass of such a class: 1 + the native class its chain reaches. Its
     instances embed that class's struct ahead of their own ivars, so a
     pointer to one is a pointer to the native object */
  int nsub_root;
  int freeze_observed; /* freeze/frozen? reaches instances of this class: codegen
                          guards its ivar stores with the GC-header frozen bit */
  int computed_ivar_set; /* an instance_variable_set with a computed name can reach
                          instances of this class (#8219): the value's type joined
                          every declared ivar, codegen stores by name, and names
                          the class does not declare live in the object-keyed table */
  int presence_observed; /* a read that tells an assigned ivar from one never
                          assigned reaches instances of this class
                          (an_presence_observe): ivar_set_kind may give
                          its ivars an assigned flag; OBS_SEEN, and the
                          kind of read in the other bits */
  int presence_family; /* 1 + the class that stands for the classes sharing
                          this one's layout or methods (those above and below
                          it, the modules they include or that include them),
                          which agree on an ivar's assigned flag; 0 for none
                          or one shared with Object (an_presence_families) */
  int is_value_type;   /* small immutable scalar-ivar class represented by value
                          (sp_X, not sp_X *): no heap alloc / GC. Set by
                          detect_value_types after analysis. */
  int ctor_reachable;  /* the early census (compute_instantiated before the type
                          fixpoint): a construction site of this class sits in
                          reachable code, or nothing can tell. Read only by the
                          poly-receiver return-type union, for native classes. */
  int ctor_site;       /* a construction of this class (`.new`, `.allocate`, a
                          bare `new` in its class method, `raise Cls`) sits in
                          reachable code, or nothing can tell: what the census
                          saw before a native or Struct class is held live
                          regardless. Read for a native class's Ruby-side defs
                          (comp_native_binding_class). */
  int instantiated;    /* a value with this exact cls_id can come into existence
                          somewhere: `.new`/`.allocate`/`raise Cls`/Struct, or a
                          Marshal.load that can mint any class. When clear, no
                          poly value is ever this class, so the poly-dispatch
                          switch can drop its `case` arm (the referenced method
                          then becomes an unreferenced static the C compiler
                          DCEs). Set by compute_instantiated. */
  int unreferenced;    /* a class the program opens with `class` that no reached
                          code names (compute_reachable, #10592): none of its
                          methods is reached and it has no instance */
  int ctor_late;       /* the census after the last reachability pass found
                          an object of it built where only that pass reached:
                          it gets a constructor, no dispatch arm (#10649) */
  int no_instance;     /* such a class whose instance side no reached code
                          opens: its singleton methods may run, but nothing
                          builds one, and its instance methods stay unreached */
  int no_class_value;  /* a gated class or module that never escapes as a
                          runtime value (compute_reachable held_v) */
  int inst_below;      /* some proper descendant of this class is instantiated
                          (compute_instantiated): the class has no objects of
                          its own, but the methods that descendant inherits
                          run on it */
  int never_made;      /* nothing in the program, reached or not, can make an
                          object of this exact class, whose own initialize is
                          no constructor then (mark_classes_never_made) */
  int live_sides;      /* the sides an earlier compute_reachable opened: 1 its
                          singleton methods, 2 its instances; kept open */
  /* Prepend shadow chain: when `prepend M` is called on this class,
     M's methods overwrite the active slot; the previous slot is
     renamed to a shadow `__prep N <m>`.  The chain maps each name
     (user name or shadow name) to the next shadow in the chain,
     so `emit_super` can follow it rather than the parent class. */
  char **prep_from;      /* source name in the chain link */
  char **prep_to;        /* target shadow name */
  int nprep_chain, cprep_chain;
  int prep_shadow_count; /* next shadow index to assign */
  int enclosing_class;   /* index of enclosing module/class, or -1 for top-level */
  unsigned char ruby_name_derived;   /* (ruby_name_cache is class_ruby_name's, built from the names) */
  char *ruby_name_cache; /* the qualified Ruby name, built once by
                            class_ruby_name. Cached so the pointer it returns
                            STAYS VALID: it used to be a shared static buffer,
                            and a caller that held the name across an
                            emit_expr got whichever class that emission asked
                            about instead. */
  /* Modules included into this class (class indices), recorded when the
     include transplants methods. Consulted by `rescue M` matching: an
     exception matches a module arm when its class (or an ancestor)
     includes that module. */
  int *included_mods;
  int nincluded_mods, cincluded_mods;
  int *inherited_mods;   /* of those, the ones a superclass had where the include ran, which added nothing */
  int ninherited_mods, cinherited_mods;
  int *prepended_mods;   /* the modules it prepends (a program module of the class table) */
  int nprepended_mods, cprepended_mods;
  /* Where Enumerable sits among this class's own includes: 0 when its bodies
     do not include it, else 1 + the number of program modules included
     before it (a later include goes in front in Ruby's lookup). Set where
     the includes are processed (process_include_body). */
  int enum_inc_at;
  int cmp_inc_at;       /* Comparable uses the same include order facts;
                          1 also marks a builtin Comparable superclass. */
  int cmp_prepended;    /* 1: direct prepend Comparable; 2: a prepended module
                          reaches it, behind that module's own methods. */
  int cmp_unplaced;     /* the includes do not tell where Comparable stands for a call: it came by an include or
                          prepend a call may run ahead of (a reopening's, or a module's that has it so), or from a
                          builtin superclass, whose reopening's methods come first */
  int cmp_extended;     /* Comparable is on its singleton chain: `extend
                          Comparable` in a body, `include Comparable` in its
                          `class << self`, `K.extend(Comparable)` */
  int enum_extended;    /* ...and Enumerable, the same ways */
  int enum_prepended;   /* its bodies `prepend Enumerable`: in front of the class itself */
  /* The attr_reader / attr_accessor names this class's own bodies declare,
     as against readers[], which also holds those a module it includes and a
     superclass bring. */
  char **own_readers;
  int nown_readers, cown_readers;
  NameIdx own_readers_ix;
  /* Modules this class extends (class indices), in the order register_extends
     meets them: its singleton's ancestors, which `Klass.is_a?(M)` asks. */
  int *extended_mods;
  int nextended_mods, cextended_mods;
  /* Modules with no class of their own: a BUILTIN one named through its path,
     `include IO::WaitReadable`. Those carry no index into c->classes, and the
     rescue match compares module NAMES anyway, so the qualified string is
     what gets recorded. */
  char **included_mod_names;
  int nincluded_mod_names, cincluded_mod_names;
  /* compiler_state_* declared fields: parallel arrays of field name (no '@')
     and kind ("int"/"str"/"sa"/"ia"). codegen's synthesized init/dump/set
     methods iterate these. */
  char **cs_names;
  char **cs_kinds;
  int ncs, ccs;
  short core_slot; /* cached builtin_core_class_slot(name), -1 if none */
} ClassInfo;

static inline TyKind ivar_set_type(ClassInfo *ci, int k, TyKind t) {
  if (ci->ivar_types[k] != t) { ((TyKind *)ci->ivar_types)[k] = t; comp_touch_class(ci->idx); }
  return t;
}
static inline TyKind cvar_set_type(ClassInfo *ci, int k, TyKind t) {
  if (ci->cvar_types[k] != t) { ((TyKind *)ci->cvar_types)[k] = t; comp_touch_class(ci->idx); }
  return t;
}

/* One `ffi_func` declaration. ret: "ptr"/"int"/"float"/"double"/"str"/"void"/
   "size_t"/"long"/"bool". args: malloc'd array of arg specs. */
typedef struct {
  char *mod;       /* module name */
  char *name;      /* Ruby-visible function name */
  char *csym;      /* C symbol when it differs from name (the ffi gem's
                      4-arg attach_function rename form), or NULL */
  char *ret;       /* return spec */
  char **args;     /* arg specs array (malloc'd) */
  int nargs;
  int blocking;    /* `blocking: true`: the call may block for a while and touches
                      no Ruby object, so the worker leaves the world for it
                      (sp_native_enter/leave): a collection does not wait for it.
                      An ffi_callback from inside it comes back in for the method
                      (sp_native_callback_enter/leave) */
  int offload;     /* `offload: true` (spinel's own, not the ffi gem's): the C
                      function runs on another OS thread (sp_offload_call), and
                      the calling green thread waits as on I/O, its worker free
                      for the others; implies blocking. Its declaration's
                      node + 1, 0 for none */
  int via_fp;      /* a literal attach_function of the bundled ffi package: the
                      callee is the function pointer the attach resolves at run
                      time (FFI::Native.note_fp), not an extern (#11362) */
  int *arg_struct; /* per arg: 1 + the ffi_struct index an arg spec names, the
                      struct then passed by value (its spec rewritten to "ptr":
                      the Ruby side holds the struct's pointer); 0 for none.
                      NULL when no arg names one */
  int ret_struct;  /* likewise for the return: a struct returned by value,
                      copied into a fresh calloc'd one the call answers */
  int mod_cid;     /* class index of the declaring module (-1 if unknown) */
} FfiFunc;

typedef struct { char *mod; char *name; int val; } FfiConst;     /* ffi_const */
typedef struct { char *mod; char *name; int size; } FfiBuf;      /* ffi_buffer */
typedef struct { char *mod; char *name; int offset; char *kind; } FfiReader; /* ffi_read_* ("u32"/"i32"/"ptr") */
/* ffi_callback :name, [arg_specs], ret_spec -- a C function-pointer type. A
   method(:sym) / non-capturing lambda passed to an arg of this type becomes a
   compile-time trampoline that boxes the C args, calls the compiled method, and
   converts the result back. */
typedef struct { char *mod; char *name; char **arg_specs; int nargs; char *ret_spec; int in_package;
                 int package_only;  /* `package_only: true` in a bundled package: C calls it back only inside the package's
                                       own calls, so it does not refuse an offload declared outside the packages */
} FfiCallback;
typedef struct { char *name; char *spec; } FfiField;                 /* one ffi_struct member */
typedef struct { char *mod; char *name; FfiField *fields; int nfields; char *header; } FfiStruct; /* ffi_struct */
/* ffi_struct method dispatch (see ffi_struct_method, declared below Compiler). */
enum { FFI_SM_NONE = 0, FFI_SM_NEW, FFI_SM_GET, FFI_SM_SET };
typedef struct { char *mod; char *names; } FfiLib;   /* names: ;-separated lib names, or "" */
typedef struct { char *mod; char *val; } FfiCflag;   /* val: ;-separated cflags, or "" */
typedef struct { char *mod; char *val; int node; } FfiSource;  /* ffi_source inline C translation-unit fragment; node: its call */

/* host_*: what the C may hand back, as the recorder found it (cext-record.rb host_facts); host_known 0 for a
   declaration that does not say */
typedef struct { char *name, *init; int slots, constants; int host_closed, host_errinfo; char **host_paths; int nhost_paths;
                 int host_known; char **slot_names, **constant_names;
                 int *supers, nsupers; } CextExtension;   /* supers: per slot, the slot and arity of the method of its name an ancestor
                                                    the extension defined has (rb_call_super), -1 when none; NULL when no slot has one */
typedef struct { char *key; int kind, argc, node; } CextStub;
typedef struct { char *path; int module, extension, allocator, site; char *alias, *parent; } CextClass;   /* site: the declaring call; alias: the name the bridge asks for a Struct by; parent: a class's declared superclass */

/* One `native_func` declaration (typed static binding to carried C). Unlike
   FfiFunc, arg/ret specs are the spinel type language ("any"/"string"/"int"/
   "float"/"bool"; ret also takes "cstring" -- a borrowed C string, e.g. a
   static buffer, that the call site dups onto the GC heap) and csym is the
   C symbol to call. feat is the strict-require feature name from the module's
   `native_lib`, or "" (always available). */
typedef struct {
  char *mod;       /* module name */
  char *name;      /* Ruby method name */
  char *ret;       /* return type spec */
  char *csym;      /* C symbol to emit */
  char *feat;      /* strict-require feature name, or "" */
  char **args;     /* arg type specs (malloc'd) */
  int nargs;
  /* ret was `:runtime`: what the runtime may hand back, an object of the
     program's among it (Fluxpinel.eval_with, .call); ret reads "any" */
  int runtime_ret;
  /* codegen emitted a call into csym: a package's further object, which only
     these functions reach, is linked then (native_obj_on_call) */
  int called;
} NativeFunc;

/* One `native_obj` declaration: a carried C object the package links on demand
   (only when its module's feature is required). path is root-relative, e.g.
   "packages/json/sp_json.o"; feat is the strict-require feature or "". */
typedef struct { char *mod; char *path; char *feat; } NativeObj;

/* One `native_method`/`native_new` binding on a native class. class_id indexes
   the class table; kind 0 = instance method, 1 = constructor (class method
   `new`). Arity-keyed: several entries may share a name with different nargs.
   ret uses the spinel type language plus "string?"/"poly?" nullable specs.
   csym is the C symbol; NULL ret means the emitted call yields no value. */
typedef struct {
  int class_id;
  int kind;        /* 0 = instance, 1 = constructor */
  char *name;      /* Ruby method name */
  char *ret;       /* return type spec, or "" */
  char *csym;      /* C symbol to call */
  char **args;     /* arg type specs */
  int nargs;       /* fixed arguments, not counting a trailing :rest */
  int rest;        /* a trailing :rest takes every further argument, boxed,
                      as a count and an array after the fixed ones */
  /* what the binding does with the String its object
     keeps, as the package declares it (`native_share`): NSH_* bits, and
     the C symbol of the form that takes or answers it as the shared
     handle (sp_String *), or NULL */
  unsigned share;
  char *share_csym;
} NativeMethod;
enum {
  NSH_KEEPS   = 1,   /* a constructor: the object keeps its first String
                        argument, or with none a String of its own */
  NSH_ANSWERS = 2,   /* answers the String the object keeps */
  NSH_NONE    = 4    /* a constructor: a nil String makes an object that holds
                        none; a method: answers nil while it holds none */
};
/* Whether a binding accepts a call of argc positional arguments. */
static inline int native_takes(const NativeMethod *m, int argc) {
  return m->nargs == argc || (m->rest && argc > m->nargs);
}

/* A user-method call as inference bound it (--plan-check, #7100): the
   method scope, the class whose chain the binding arm searched (-1 for a
   top-level def), and which arm bound it. via 0 (UC_NONE): no binding. */
enum { UC_NONE, UC_TOP, UC_INST, UC_CMETH, UC_SUPER, UC_SEND_BLIND, UC_IE,
       UC_INCLUDED, UC_REOPEN,
       UC_POLY };   /* a boxed receiver's dispatch: the first user candidate
                       stands for the union the call was typed over */
typedef struct { int mi; short owner_ci; unsigned char via; } UCallInf;

/* A temporary type can itself be TY_UNKNOWN. Its presence is separate
   from its value so a nested arm can also hide a known outer type. */
typedef struct { TyKind type; int active; } NodeTypeView;

/* Hide the viewed node arrays from non-owners during ty-setter-check.
   The renames end with this header, so similarly named fields of other
   records are unaffected. compiler.c owns allocation/growth/free, and
   codegen_view.c owns temporary overrides. */
#if defined(SP_TY_GUARD) && !defined(SP_NODE_FACT_OWNER)
#define ntype sp_guarded_ntype
#define ntype_view sp_guarded_ntype_view
#define nilnarrow sp_guarded_nilnarrow
#endif

/* The refinements in force at a place (refine.c): its activators, the
   `using` statements and `refine` blocks, the latest first. */
typedef struct RfEnv { int n; int *act; } RfEnv;

/* What a program's calls make of every class at once (cv_build): every class a value (reflection), the
   relatives of each (ancestors, subclasses), or every class whose objects ask their class (`.class`). */
typedef struct { int all, rel, cls_call, owner, methods; } CvFlags;

typedef struct {
  const NodeTable *nt;
  int io_builtin_node;  /* only this call sees the builtin instead of its IO reopening, -1 outside */
  int dedit_open_node;  /* call emit_dedit_site emits with visibility opened, -1 outside */
  int sn_hide_node;     /* call whose safe-navigation guard was already emitted by an enclosing wrapper, -1 outside */
  int graph_lambda_nested_returns;   /* a required file's lambda has a return in an inner block */
  SP_TY_FIELD TyKind *ntype;    /* [node_cap] node id -> inferred type */
  NodeTypeView *ntype_view;  /* [node_cap] innermost emission view, owned by codegen_view.c */
  int *norigin;     /* [node_cap] node id -> where its degraded type came from: the
                       child (or the slot's why.node, for a read) that carried the
                       poly in, itself when the poly was born here, -1 when the
                       type is not degraded. Set where ntype is, in infer_type. */
  unsigned char *ffi_str_raw;  /* [node_cap] a String-slot argument to an FFI
                                  or native C call that can borrow the live
                                  buffer directly without copying */
  int args_in_call;     /* the receiver of the call an arm last emitted with
                          every operand a C argument of the one runtime call
                          that raises (sp_poly_add, sp_poly_shl, ...), for
                          the nil arm's trial (nil_target_runs_in_call) */
  int args_in_call_trial; /* nonzero while that trial emits: a call nested
                          in it takes its head without a trial of its own,
                          so nested operators are not emitted 2^depth times */
  SP_TY_FIELD TyKind *nilnarrow; /* [node_cap] param-read narrowed by a `return .. if p.nil?`
                        guard: the read's non-nil type (codegen unboxes the poly
                        slot at the read site); TY_UNKNOWN = not narrowed */
  /* What a statement binds, for codegen's question whether anything in the
     statement around an argument temp can rebind the local the temp copies
     (stmt_may_rebind_local, codegen_util.c). Filled per statement on its first
     query and kept: stmt_wr_state[stmt] is 0 (not yet), 1 (computed) or 2
     (opaque: a binding the walk cannot name); stmt_wr_names[stmt] the
     NULL-terminated local names its subtree writes, targets or takes as
     block parameters; stmt_wr_mark[node] the last statement whose walk
     reached the node. [stmt_wr_cap] each, grown with the node table, NULL
     until a program asks. */
  struct {
    unsigned char *state;
    const char ***names;
    int *mark;
    int cap;
  } stmt_wr;
  unsigned char *nil_fact; /* [nil_fact_n] the nil fact per node (analyze_nil.c,
                        #7444): NF_MAY_NIL when the node's value may be nil,
                        NF_NOT_NIL when it cannot; read through nil_fact_node */
  unsigned char *nil_elem_fact; /* [nil_fact_n] per node: an Array value whose
                        elements are pointers some of which may be nil
                        (LocalVar.obj_elem_may_nil); read through repr_of's
                        elem_nil_marked */
  int nil_fact_n;
  unsigned nil_fact_gen; /* bumped each time nil_fact is rebuilt (analyze_nil.c) */
  unsigned char *unset_key_lit; /* [nil_fact_n] the Hash literals widened to boxed keys
                                   for a key that reads an unset ivar, which a later
                                   inference keeps (nil facts name no such key) */
  unsigned char *scope_may_raise; /* [scope_may_raise_n] 1 if scope may raise or
                        non-locally unwind, 0 if provably nothrow (analyze_raise.c) */
  int scope_may_raise_n;
  unsigned char *node_elide_setjmp; /* [node_elide_setjmp_n] 1 if BeginNode /
                        RescueModifierNode elides setjmp, or RescueNode belongs
                        to an elided BeginNode (analyze_raise.c) */
  int node_elide_setjmp_n;
  int *cls_fact;    /* [cls_fact_n] per node: the index in cls_pool of the
                       set of user classes its value can hold (analyze_cls.c,
                       #8530); 0 is every class. Read through cls_fact_node. */
  ClsSet *cls_pool; int ncls_pool, cls_fact_n;
  /* the class count the facts were solved with: a set holds class k's
     Class object as member k + cls_fact_ncls, and a class registered after
     (k >= cls_fact_ncls) is in no set */
  int cls_fact_ncls;
  unsigned cls_pool_gen;   /* (moves each time cls_pool is replaced: a memo of a set's members keys on it) */
  struct AttrCallIndex *attr_call_ix;   /* per writer name, its calls by the classes the class facts say their receiver may hold (analyze_pass.c, attr_writer_calls), made on first ask */
  struct IvarWalkMemo *ivar_walk_memo;   /* per class ivar, the source walk's answers from a read, kept while no fact moves (analyze_pass.c, ivar_src_walk), made on first ask */
  struct SlotWriteIndex *slot_write_index;   /* each named slot's writes, by family and name (analyze_pass.c, slot_writes_each), made on first ask */
  struct ContainerMemo *container_memo;   /* container_literals' answers, kept while what they rest on stands (analyze_pass.c, container_kept), made on first ask */
  struct PsbIndex *psb_idx;   /* cached iterator-param, mutation, and untraced-ivar indexes for psb_collect (analyze.c) */
  struct {
    unsigned char *flags;
    int *reopen, nreopen, nclasses;
    unsigned shape;
  } exc_classes;
  struct {
    const char **names;
    int n, built;
  } cvar_unset;   /* the class variables no body statement sets (holder.c, cvar_surely_set) */
  struct {
    const char **names;
    int n, built;
  } cvar_written;   /* the class variable names a Symbol is written of (codegen_util.c, emit_cvar_name_error_given) */
  struct CplanMemo *cplan_memo;   /* the call plans kept per node where the node is read as itself, and the storage the plans handed out point into (call_plan.c), made on first use */
  struct SendOwners *send_owners; int nsend_owners, csend_owners;   /* per send name, the builtin classes the tables give as answering it (cplan_send_split_owners) */
  void *both_names;   /* the names defined in a builtin class or a module and in Object or Kernel too (root_name_both) */
  void *guard_names;  /* the names a guard class's reopening defines (mo_guard_class: Regexp, Rational and the like), which Object's method may hold */
  struct RootKinds *root_kinds; int nroot_kinds, croot_kinds;   /* per name, the kinds of value a split default gives the root method (root_kinds_at) */
  struct RootAhead *root_ahead; int nroot_ahead, croot_ahead;   /* per name, the classes a builtin answers it for ahead of Object's (cplan_root_default) */
  unsigned long long (*cls_bk_sub)[CLS_BK_WORDS]; unsigned char *cls_bk_sub_ok;   /* per builtin class, the mask of it and the classes below it, made on first ask (cls_bk_subtree) */
  int range_unheld; /* while the arguments of a call on a receiver of no known
                       class bind to every method of the name: a Range among
                       them makes no parameter range_held (slot_set) */
  /* an_send_name_is_computed's memo of the parameters a caller hands a
     computed name (#8592): one byte per (scope, parameter) slot, 0 unknown,
     1 no, 2 yes; rebuilt when the node table grew */
  unsigned char *send_param_memo; int send_param_memo_n, send_param_memo_nodes;
  unsigned send_name_waits;   /* the reads an_send_name_is_computed met whose receiver or index had no type yet */
  unsigned send_name_waits_from;   /* ...their count where the walk under way began */
  int send_lists_read;        /* ...asked with a block's parameter taken as an element of a list of literals */
  int send_slices_read;       /* ...asked with a String's slice taken as a read of a container's element; 2: but not a name from outside the program (dedit_shape's undefs) */
  int *nscope;      /* [node_cap] node id -> owning scope index */
  int riv_nodes, riv_classes, riv_result;   /* range_may_write_ivar, kept */
  char *touch_name; int touch_nodes, touch_classes, touch_result;   /* an_prog_touches_method, kept */
  /* [ts_site_cap] call node id -> 1 + the type clone it binds
     (make_type_clones, read by call_target), 0 for none */
  int *ts_site;
  int ts_site_cap;
  int *node_cbody;  /* [node_cap] node id -> enclosing class/module-body class id, or -1 */
  int *node_class;  /* [node_cap] node id -> unified ClassRef (>=0 program ClassId, <=-2 builtin CORE_*, -1 none) */
  uint32_t *node_class_epoch; /* [node_cap] 0 unset, UINT32_MAX explicit stamp, == node_class_gen cached */
  uint32_t node_class_gen;    /* monotonic epoch for computed node_class[] entries */
  int node_class_ready;       /* 1 once load-phase class registration settled and map caching is active */
  int node_class_in_prog[64], node_class_n_prog;
  int mix_mod_in[32], mix_mod_n;
  unsigned node_class_edits, node_class_shape, node_class_mixin;
  int node_class_ncls, node_class_nconsts;
  /* const_node_class_ref's answers before the map is ready, while the load
     record is read: [0] once it is made, outside the call plan's frame, [1]
     inside it, [2] under the registration's walk; each entry ep[id] == gen
     is kept, of the state `of` */
  struct NodeClassRecMemo { int *v; uint32_t *ep; int cap; uint32_t gen; unsigned long of[21]; } node_class_rec[3];
  unsigned long node_class_cuts;   /* answers a cycle guard gave for an ask in progress: one made under such an answer is not kept */
  unsigned long node_class_sets;   /* explicit stamps comp_node_set_class changed */
  SP_TY_FIELD char *empty_arr_recv; /* [node_cap] empty `[]` used as a direct receiver/interpolation -> TY_POLY_ARRAY */
  SP_TY_FIELD char *empty_hash_recv; /* [node_cap] empty `{}` used as a direct receiver/interpolation -> TY_STR_POLY_HASH */
  SP_TY_FIELD char *empty_hash_arg;  /* [node_cap] empty `{}` passed as a user-method arg -> TY_POLY_POLY_HASH */
  SP_TY_FIELD char *pow_signed;      /* [node_cap] an Integer power (`b ** e`, `b.pow(e)`, `x **= e`) whose run-time exponent the
                                       facts do not show >= 0: it may be negative, so the power is a boxed Integer or Rational
                                       (mark_int_pow_signed; only ever set) */
  char *store_misfit_arg; /* [node_cap] a typed array passed to a boxed parameter
                          the method stores an element into that the array
                          cannot hold: codegen refuses it unless the binding
                          widened it */
  char *box_lift_arr;   /* [node_cap] a new Array a builtin answers, held in a
                          box a push of an element its kind cannot hold
                          reaches (widen_boxed_array_sources): boxed as the
                          general Array */
  char *ivar_widen_src; /* [node_cap] an ivar read, or a reader call, that a
                          caller's array comes from (through locals and method
                          values) when a parameter it reaches stores elements
                          of another kind into it: widen_ivars_from_pushed_params
                          widens the ivar to the general Array, after the
                          fixpoint, as it does one passed directly */
  SP_TY_FIELD TyKind *hash_want; /* [node_cap] variant a hash literal should take from its use context (#3040) */
  /* (#10930) the allocation sites (an Array or Hash literal, Array.new,
     Hash.new) whose containers two slots may hold, by index: the node, and
     the kind the join of its slots gave it (UNKNOWN for none); and the
     kind of a site by node ([ctr_site_cap]) */
  int *ctr_site_node; TyKind *ctr_site_kind; int nctr_site;
  TyKind *ctr_site_kind_of; int ctr_site_cap;
  /* (#13615) why a site's floor went general: the scope and the value of the
     one group local whose own kind it is (LocalVar.why), -1 when no local
     of the group held it before the join (two kinds that disagree), -2
     when more than one did or a rule set it */
  int *ctr_site_why_scope, *ctr_site_why_node;
  unsigned char *ctr_site_excl;   /* (#12009) a site an --rbs-pinned ivar may hold: it is copied there, so no group holds it */
  SP_TY_FIELD TyKind *arr_want;  /* [node_cap] array kind a node takes from its use context
                        rather than from its own contents: an empty `[]`
                        literal, or a `map` that narrow_object_arrays decided
                        builds a table of rows */
  int *oa_walked_node; TyKind *oa_walked_kind; int oa_walked_n; /* the tables that
                        oa_stamp_walked_tables stamped last round, and their kinds */
  int *arr_want_ptr_ids, arr_want_ptr_n, arr_want_ptr_cap; /* nodes stamped with a ty_is_ptr_array arr_want */
  struct { int *read_slot, *call_ret; char *claimed; unsigned char *flags; int cap; } oa_buf;
  TyKind *lw_joined; /* [node_cap] for a local write: the type its value had when
                        the slot was last joined with it (infer_write_types,
                        rejoin_local_writes). A write whose value reads
                        differently since is what a late re-join follows. */
  SP_TY_FIELD TyKind *poly_builtin_ty; /* [node_cap] for a container read on a poly receiver a
                              user class also owns: the type the builtin surface
                              alone would give, so codegen can shape its arm (#3459) */
  SP_TY_FIELD TyKind *nonnil_str_ty; /* [node_cap] for a call on a String typed boxed because it
                              may reach a method of the program's NilClass: the String
                              method's own answer, for a receiver found never nil */
  const struct BuiltinOp **bop_inf; /* [node_cap] the builtin-op row inference
                                       answered the call with (--plan-check only) */
  UCallInf *ucall_inf; /* [node_cap] the user method inference bound the call
                          to (--plan-check only) */
  int *hash_default_arg_memo; /* [node_cap] hash_new_default_arg(node) memo; INT_MIN = uncomputed */
  unsigned hash_default_arg_memo_gen; /* scope-index generation the memo was built for */
  int hash_default_arg_memo_cap;      /* allocated length of hash_default_arg_memo */
  int node_cap;     /* allocated length of ntype/nscope (>= nt->count) */

  Scope *scopes;    /* scope[0] = top level */
  int nscopes, cscopes;
  /* the scopes of each def node (a method's body and its copies), in
     scope order: def_oldest[d] and def_newest[d] end the chain of def node
     d, def_older[s] and def_newer[s] are scope s's neighbours on it, -1 at
     either end. A scope's def node is fixed at comp_scope_new, which links
     it, so the chains hold however scopes are renamed or moved */
  int *def_oldest, *def_newest, ndef_nodes;
  int *def_older, *def_newer;
  /* the same chains by owner, while the entries' build asks
     (comp_ver_asking), when no scope is made or renamed: per (def node,
     class, -1 for main) a slot of kd/kc, open addressing, with the first
     scope of the chain the class holds (head; tail its last while made),
     next[s] the one after s, in the chain's order; nscopes the count they
     are of; next NULL for none made. Made at an asking period's first ask
     and freed when the period ends */
  struct DefOwners { int *kd, *kc, *head, *tail, *next, cap, nscopes; } def_owners;
  /* the dynamic send's candidate memo (analyze_desugar.c, dsn_memo_begin):
     each class's names, the call plan's list for each class, the program's
     instance-method names, and the names every object answers, kept from
     one run of the passes to the next while nothing they read has moved
     (the stamps); freed with the compiler. lits is the set of literal names dsend_candidates took from the program's
     source (its keys point into that answer, valid until the caller frees
     it), which the pass reads after it. */
  struct DsnMemo { int on, ncls, nscp, keyed; unsigned sgen, shape, tgen;
                   char ***names; int *n; char **inames; int ninames; int *every; int nevery;
                   char ***own; int *nown;
                   /* every class's names but a module's, in class order, each
                      once, send's family left out (dsn_all_names), with the set
                      of them (all_seen) and the set of every name, send's
                      family among them (all_any, its keys); built once */
                   char **all; int nall, all_built; ANameHash all_seen, all_any;
                   char **all_any_keys; int nall_any;
                   /* the names the builtin classes a boxed value may hold
                      answer (dsend_add_builtin_names over each of them, in
                      their order, each name once), for the classes bi_held
                      lists; built once (dsn_builtin_names) */
                   char **bi; int nbi, bi_built; ANameHash bi_seen;
                   const char *bi_held[16]; int nbi_held;
                   /* the names asked which some class has a class method
                      of, and those none has (dsend_cmethod_named) */
                   ANameHash cm_yes, cm_no;
                   /* the methods a class with a method_missing defines, or may undefine from a class above, each with
                      whether an object may lack it where a call runs (late: -1 not asked yet), for the
                      histories, scopes and classes they were read from (dsend_mm_late) */
                   struct DsnLate { const char *nm; int cls, hook, late; } *mml; int nmml, mml_built;
                   unsigned long mml_hgen; unsigned mml_edit, mml_name, mml_shape; int mml_nhist, mml_recorded;
                   ANameHash lits;
                   /* what else may call a method by its name (dsn_unseen_build): the names a literal or a super
                      hands on, the calls that take a name which is no literal, and whether C or a script calls */
                   ANameHash handed; int *by_name; int nby_name, by_name_cap, foreign;
                   /* the sends given the names their method's callers write, how many each has, and the bodies
                      taken back in by then (dsend_param_names_again) */
                   struct { int id, n; } *by_param; int nby_param, by_param_cap, woken; } dsn;
  /* --ext-class: the ivars that a method of class cls reads and the program never sets (ext_ivar_read_unset) */
  struct { int cls; char *name; } *ext_unset_ivars; int n_ext_unset_ivars, ext_unset_ivars_cap;
  ANameHash enum_again;   /* the names of methods whose super with no block is an Enumerator that calls them again (lower_builtin_supers) */
  /* The names a send by a run-time name may reach: the union of the
     candidate names of every send desugar_dynamic_send routes (the literal
     set, or a computed name's list after its prefix and suffix filter),
     each key its own copy. The run-time method table (codegen_dsend.c)
     holds rows for these names only. */
  ANameHash dt_names;
  /* how many of those sends may take each name (by its dt_names index): the
     cases their switches would hold */
  int *dt_name_sites;
  signed char dt_table_on;   /* dsend_table_on cache: 0 unasked, -1 off, 1 on */
  /* the top-level scope of each file root (nt_root), by graph id: 0 for the
     entry (analyze_program.c) */
  int *file_scope;
  /* the load-phase record: where each statement of the load phase runs
     (analyze_elab.c), rebuilt when the node table changes */
  struct LoadRecord *lrec;
  /* per-Compiler RBS seeding and contradiction state (analyze_rbs.c); NULL until used */
  struct RbsState *rbs;
  /* per-Compiler lookup and analysis caches owned by analyze.c; NULL until used */
  struct AnMainCaches *an_main;
  /* the program module's memos of prog_file_tops and prog_load_sets_flag
     (analyze_program.c); NULL until first asked at codegen time */
  unsigned char *file_tops_has;
  unsigned char *load_sets_flag;
  int load_sets_flag_n;
  /* the program names or makes a method by something its text does not
     spell -- a send, a method object or a define_method of a computed name,
     text it evaluates -- as an_note_written_names reads the tree; a module
     mixed in and a file loaded are not counted (elab_runs_unseen) */
  int names_by_value;
  /* the constant reads the program writes, where it has a const_set of a computed name (rtconst_note_reads); a read's
     body is its innermost class or module header, whose own is rtc_up[]. parent is the node a path reads it through,
     -1 for `::X`, -2 for a bare name, -3 where the class is not known, -4 for a bare name in a `class << x` body */
  struct RtConstRead { char *name; int parent, body; } *rtc_reads;
  int n_rtc_reads, rtc_cap, *rtc_up, rtc_nup;
  int rtc_own_def;         /* the program defines a const_set of its own */
  /* the program writes a definition hook's name (is_definition_hook_name)
     as a def's, a Symbol's or a String's, as an_note_written_names reads
     the tree */
  int writes_hook_name;
  char *hook_defs;         /* by node: the def is aliased as its class's method_added hook (in_method_hook) */
  int hook_ndefs;          /* the nodes it was filed over, 0 before */
  /* the program's text names default_proc: it may read a Hash's default Proc back */
  int reads_default_proc;
  /* an alias in a rescued begin may make no method though its original is there: the program defines an alias_method,
     or freezes what may be a class (prog_alias_unsure) */
  int alias_unsure;
  /* an alias of a method_missing defined under a condition was made a dispatcher of its own (cdef_alias_snapshot) */
  int mm_alias_made;
  /* a call on a class value had its unused `&b` taken off (desugar_class_value_unused_block) */
  int cls_drops;

  /* the subset of `classes` synthesized for an anonymous Struct/Data, so
     resolving one does not walk every user class; invalidated wherever
     is_anon_struct is set */
  int *anon_struct_ids;
  int n_anon_struct_ids, anon_struct_ids_valid;
  int has_anonymous_classes; /* Class.new identities with execution-time names */
  int has_value_enum_new;   /* a `new` with a block on a value that may be the Enumerator Class object (an_pin_value_enum_yielders): its block's first parameter is a boxed yielder */
  int has_rt_classes;  /* some class is a run-time class's site (cplan_rt_site) */
  int rt_identity_per_eval; /* the program answers class identity per evaluation: no
                          repeated Class.new with a block, Struct.new or
                          Data.define keeps one class for every evaluation
                          (register_rt_sites; read by cplan_rt_site) */
  ANameHash *method_may_runs; /* [method_may_runs_n] per scope, the locals a read of
                          which may run a Method held in it, as the may policy
                          reads its uses (cplan_method_value_runs): one walk of the
                          program, built at the first lookup */
  int method_may_runs_n;
  struct MvFill *method_fill; /* the sure and element policies' answers, filled on
                          demand (mv_fill_get, call_plan.c) */
  struct UserMethodKinds { char name[32]; int kinds; } user_methods[8];   /* the UDM_ kinds of the program's own methods of a name, by name (an_user_method_kinds) */
  int nuser_methods;

  /* local-write-by-name index; see comp_lvw_first */
  struct {
    int *head;          /* [nbuckets] first write id in each name bucket */
    int *next;          /* [count] next write id sharing the bucket */
    int nbuckets, count;
    unsigned version;   /* nt->lvw_ver the index was built for */
    unsigned edit_ver;  /* nt->lvw_edit_ver then: while it stands, the writes appended since are added */
    int nwrites;        /* the writes in the chains */
    NtStamp stamp;
    int built;
  } lvw;

  /* local-write-by-(scope,name) index; see comp_lvw_first_sc */
  struct {
    int *head;          /* [nbuckets] first write id in each bucket */
    int *next;          /* [count] next write id sharing the bucket */
    int nbuckets, count;
    unsigned version;   /* nt->lvw_ver the index was built for */
    unsigned edit_ver;  /* nt->lvw_edit_ver then: while it stands, the writes appended since are added */
    int nwrites;        /* the writes in the chains */
    NtStamp stamp;
    unsigned rewrites;  /* (nscope_rewrites when it was built) */
    int *ws, *ws_sc;    /* the writes in the chains, each with the scope it was bucketed under (lvws_resettle) */
    int nws, ws_cap;
    int built;
  } lvws;

  /* the class untraced singleton definitions land on (sg_parked_class), plus
     one; 0 for none made */
  int sg_parked;

  /* node-by-kind chains; see comp_kind_first */
  struct {
    int *head;          /* [NK__COUNT] first node id of each kind */
    int *tail;          /* [NK__COUNT] last node id of each kind */
    int *next;          /* [cap] next node id of the same kind */
    int nkinds, count, cap;
    unsigned version;   /* nt->kind_retype_ver the index was built for */
    int built;
  } kind_ix;

  /* CallNode-by-scope chain; see comp_scall_first */
  struct {
    int *head;          /* [nscopes] first CallNode id in each scope */
    int *next;          /* [count] next CallNode id in the same scope */
    int nscopes, count;
    unsigned version;   /* nt_kind_gen(NK_CallNode) */
    unsigned rewrites;
    int built;
  } scall;

  /* CallNode-with-a-literal-block chain, by the block's scope; see
     comp_bcall_first */
  struct {
    int *head;          /* [nscopes] first such CallNode id per scope */
    int *next;          /* [count] next one whose block is in the same scope */
    int nscopes, count;
    unsigned version;
    int built;
  } bcall;

  /* ReturnNode chain, by the scope the return is in; see comp_ret_first */
  struct {
    int *head;          /* [nscopes] first ReturnNode id per scope */
    int *next;          /* [count] next one in the same scope */
    int nscopes, count;
    unsigned version;   /* nt_kind_gen(NK_ReturnNode) */
    unsigned rewrites;
    int built;
  } ret_ix;

  /* YieldNode chain, by the scope the yield is in; see comp_yield_first */
  struct {
    int *head;          /* [nscopes] first YieldNode id per scope */
    int *next;          /* [count] next one in the same scope */
    int nscopes, count;
    unsigned version;   /* nt_kind_gen(NK_YieldNode) */
    unsigned rewrites;
    int built;
  } yield_ix;

  /* variable-site chains by (kind, variable); see comp_vsite_first */
  struct {
    int *head;          /* [nbuckets] first entry of each (kind, variable) bucket */
    int *tail;          /* [nbuckets] last entry of each bucket for O(1) tail append */
    int *site;          /* [count] an entry's site node */
    int *var;           /* [count] the read or write naming its variable */
    int *next;          /* [count] the next entry sharing the bucket */
    unsigned char *kind;/* [count] an entry's site kind (VsKind) */
    int *rparent;       /* [nodes] the call whose receiver a node is, or -1 */
    int *whead, *wnext; /* [nodes] the local writes whose value a node is, in node order */
    int nbuckets, count, cap, nodes, node_cap, toplevel;
    unsigned version, gen;
    int built;
  } vs;

  char **symbols;   /* interned symbol names; index = sp_sym id */
  size_t *symbol_lens;  /* each name's BYTE length: a name may hold a NUL, and
                           strlen would end it there (#nul symbols) */
  int nsymbols, csymbols;

  int core_cls[CORE_N];     /* first class of each core name, -1 before creation */
  ClassInfo *classes;
  int nclasses, cclasses;
  int toplevel_class;
  unsigned char cvar_set_unplaced;   /* a class_variable_set infer_cvar_types could not
                                        give a class and a literal name: any class
                                        variable may be declared at run time */
  int *class_head, *class_next, class_buckets;   /* name -> class index (comp_class_c_name_lookup) */
  int *class_def_head, *class_def_next;   /* def node -> class index (comp_class_of_def), same buckets */
  int *class_cname_slots, class_cname_cap, class_cname_n; /* c_name -> class index + 1 (comp_class_mangled_name_exists) */
  unsigned char class_hash_check;   /* SPINEL_ELAB_CHECK: each lookup also scans the classes */
  int basic_standin_def;  /* node id + 1 of the hidden subclass for BasicObject.new, or zero */
  int n_self_attrs;     /* the statements that give self accessors of its own, each a bit of _sp_sgdefs */
  int sg_held;          /* scope index + 1 whose second entry (sg_held_scope) is being named; 0 otherwise */
  int object_standin;   /* +1-based index (0 = none) of the empty root class an
                          `o = Object.new` binding's singleton subclass stands
                          on: Object has no user class to subclass. It answers
                          as the builtin Object wherever Ruby can see it (its
                          name, #class, instance_of?: visible_cls_id). */
  int has_arysub;      /* some class is an Array or Hash subclass (ClassInfo.ary_root, #7449) */
  int has_record;      /* some class is a Struct or Data class (register_struct_members) */
  unsigned bo_ref_ver; /* nt->const_ver when bo_ref was computed (+1; 0 = uncached) */
  signed char bo_ref;  /* cached program_has_basic_object answer */
  unsigned bs_ref_ver; /* cached program_has_blank_slate stamp */
  int bs_ref_ncls;
  unsigned bs_ref_shape;
  signed char bs_ref;
  int bsub_ncls;       /* cached program_has_{hash,str,time}sub stamp */
  unsigned bsub_shape;
  unsigned char bsub_flags;
  unsigned sock_cls_ver; /* 1 once sock_cls is computed (asked once: program_makes_socket_class) */
  signed char sock_cls;  /* cached program_makes_socket_class answer */
  /* the nodes infer_type answered as an Array subclass instance's Array
     (ary_operand, an_ary_viewed_mark), indexed by node; NULL until one is */
  unsigned char *ary_viewed;
  int ary_viewed_cap;

  LocalVar *gvars;    /* global variables ($g), name without '$' */
  int ngvars, cgvars;
  int *gvar_ix, gvar_ix_cap;   /* open addressing over the names, by index into gvars (-1 free); a program with thousands of globals asks by name on every read */
  LocalVar *consts;   /* top-level constants (FOO) */
  int nconsts, cconsts;
  /* the constant writes of each slot key, as of the node table it was made
     for (analyze_util.c, const_writes_head; NULL before the first ask) */
  struct ConstWrites *const_writes;

  /* alias $copy $orig → gvar_alias_from[i]="copy", gvar_alias_to[i]="orig" */
  char **gvar_alias_from;
  char **gvar_alias_to;
  int ngvar_aliases;

  int *toplevel_includes;  /* class indices of modules included at top level */
  int ntoplevel_includes;
  unsigned char *toplevel_extends;  /* per entry: 1 for `extend` (main alone), 0 for `include` */
  int has_include_math;    /* program has `include Math`: expose bare PI/E/fns */
  /* ARGV's kind: the Array of Strings the runtime builds, or the general
     Array once the program stores another value into it, directly or
     through a name that holds it (named_array_slot), as a constant's is */
  SP_TY_FIELD TyKind argv_type;
  int env_value_flows;   /* ENV is used as a value somewhere, so a boxed value may be ENV (an_env_value_flows) */
  int def_pos_apart;   /* a method may stand at another position than its node: a define_method takes a Proc the program
                          holds, or an eval's text has a file or line of its own (method_makers_stamped) */
  /* some store in the program can put a nil VALUE into a typed Hash of this
     Integer-valued kind (hash_vals_nullable, DESIGN.md D3b-ii) */
  unsigned char hash_vnil_str_int, hash_vnil_int_int;

  /* FFI registry: ffi_func declarations */
  FfiFunc *ffi_funcs;
  int n_ffi_funcs, c_ffi_funcs;

  /* FFI registry: ffi_const declarations */
  FfiConst *ffi_consts;
  int n_ffi_consts, c_ffi_consts;

  /* FFI registry: ffi_buffer declarations */
  FfiBuf *ffi_bufs;
  int n_ffi_bufs, c_ffi_bufs;

  /* FFI registry: ffi_read_* declarations */
  FfiReader *ffi_readers;
  int n_ffi_readers, c_ffi_readers;

  /* FFI registry: ffi_callback declarations (C function-pointer types) */
  FfiCallback *ffi_callbacks;
  int n_ffi_callbacks, c_ffi_callbacks;
  int has_active_ffi_callback;  /* 1 if any user ffi_callback exists or a package callback is reachable */

  /* FFI registry: ffi_struct declarations (named C structs + field accessors) */
  FfiStruct *ffi_structs;
  int n_ffi_structs, c_ffi_structs;

  /* FFI registry: ffi_write_* declarations (symmetric to ffi_read_*) */
  FfiReader *ffi_writers;
  int n_ffi_writers, c_ffi_writers;

  /* FFI library names per module (semicolon-separated) */
  FfiLib *ffi_libs;
  int n_ffi_libs, c_ffi_libs;

  /* FFI cflags per module (semicolon-separated) */
  FfiCflag *ffi_cflags;
  int n_ffi_cflags, c_ffi_cflags;

  /* FFI inline C source fragments, emitted into the generated translation unit */
  FfiSource *ffi_sources;
  int n_ffi_sources, c_ffi_sources;

  CextStub *cext_stubs;
  int n_cext_stubs;
  int cext_to_int_edits;   /* 1 Rational, 2 Complex: its to_int is changed in a form no call on it follows */
  int cext_to_int_own, cext_to_int_undef;   /* 1 Rational, 2 Complex, 4 Numeric: its body defines / undefines to_int */
  CextExtension *cext_extensions;
  int n_cext_extensions;
  int parsed_nodes;     /* the node count analyze_program starts with: a node below it is the program's own text */
  int block_arg_conv;   /* cplan_block_arg: 0 not asked, 1 only the builtins convert a `&` value, 2 the program defines a converter */
  CextClass *cext_classes;
  int n_cext_classes;

  /* native-binding registry: native_func declarations (Path B) */
  NativeFunc *native_funcs;
  int n_native_funcs, c_native_funcs;

  /* native-binding registry: native_obj (carried C objects to link on demand) */
  NativeObj *native_objs;
  int n_native_objs, c_native_objs;

  /* native-binding registry: native_method/native_new on native classes */
  NativeMethod *native_methods;
  int n_native_methods, c_native_methods;

  /* a native package declared `native_obj_reflect`: it consumes the generic
     "plain object -> hash of members" reflection, so codegen emits and installs
     sp_obj_to_hash when the program defines Structs. No feature is named in the
     compiler -- the package's require is the declaration. */
  int native_obj_reflect;
  /* the program calls Kernel#Integer / Kernel#Float somewhere: codegen emits
     and installs the conversion bridge (sp_obj_conv_sw) only then, so a
     program that never converts an object carries no extra dispatch. */
  int uses_exc_hooked;   /* a call asks EXC_HOOKED_CALL */
  int uses_kconv;
  int gen_comparable; /* program needs the boxed Comparable membership callback */
  /* the program has a `**` operand and defines #to_hash: the bridge carries
     the #to_hash row a boxed operand converts through (sp_kw_splat_conv). */
  int uses_kw_to_hash;
  int uses_to_hash_eq;   /* a program with to_hash that calls ==, != or eql?: Hash#== calls the operand's (row 10) */
  /* the program converts a `&` operand ahead of its call (__blk_conv): the bridge carries the #to_proc row. */
  int uses_blk_conv;
  int has_chain;   /* an Enumerator::Chain that holds its sources is made: its size asks a program class's own */
  int md_array_own;
  int io_array_own;      /* sp_io_array_own (8: an Enumerator is wrapped) */
  /* the program calls try_convert and defines #to_regexp: the bridge carries the #to_regexp row (Regexp.try_convert). */
  int uses_re_conv;
  /* cplan_capture_never_made: the names the program gives, sorted; capt_state 0 unread, 1 closed, 2 open */
  const char **capt_names;
  unsigned char *capt_open;
  int ncapt, ccapt, capt_state, capt_open_cap;
  int class_copy_unsure_state; /* cplan_seal: 0 unsealed, 1 no TY_CLASS dup/clone, 2 has TY_CLASS dup/clone */
  /* the program calls Kernel#Rational and defines #to_r or #to_int: the bridge carries the #to_r row (8) and the
     #to_int one (0) a program object converts through (sp_poly_kernel_rational) */
  int uses_time_conv;   /* a Time may be given an object's #to_r or #to_int (uses_rat_conv is set too) */
  int uses_rat_conv;
  /* Kernel#Complex converts a lone program object through its #to_c (row 9
     of the bridge): the program calls Complex and defines a to_c */
  int uses_c_conv;
  /* a warn of the program may be given a category that is no Symbol, and the program has a #to_sym (or a
     method_missing): the bridge carries the #to_sym row (12, sp_warn_opt_cat_name) */
  int uses_sym_conv;
  /* desugar_conv_method_missing made a method for a conversion: without one no class is asked for it */
  int has_conv_mm;
  /* the methods CRuby calls that the program does not name, as the last
     reachability run found them (implicit_calls.h); freed with the Compiler */
  struct IcState *ic;
  struct YvtIndex *yvt;   /* yield_value_type's call-site index (analyze_internal.h), built on first use */
  /* a boxed site converts through sp_obj_to_ary_entry (emit_boxed_to_ary_arms):
     codegen writes that switch after the bodies */
  int uses_obj_to_ary_entry;
  /* the classes that switch serves, with their entries (cplan_to_ary_entries) */
  struct CplanToAryEntries *to_ary_entries;
  /* emitting a body that lands in g_procs ahead of the constructors: a
     fiber's, a Hash default block's (ahead_body_enter, emit_pool_fwd) */
  int ahead_bodies;
  /* body-node id -> enclosing BlockNode id (lazy; emit_stmts block-local
     resets). Covers the first blk_body_map_n nodes, extended as the table
     grows; -1 = not a block body. */
  int *blk_body_map;
  int blk_body_map_n;
  /* parsed node id -> the number a name invented from the node carries
     (comp_node_tag), bit 0 set for one counted in a base, and that base. A
     node counts within its base, the def, class or module it is in or the
     builtin def it was spliced in: per base id, the count so far and the
     text it is named by. */
  struct {
    int *ord, *base;
    int ord_prog, ord_parsed;
    /* appended node id - ord_parsed -> its tag (appended_tag), and how
       many were named with no origin */
    char **tag; int tag_cap, tag_lost;
    /* the texts of the last eight parsed nodes named, and the next to reuse */
    char tag_ring[8][64]; int tag_next;
    int *bi_base_cnt;
    char **bi_base_key;
    int bi_base_cap;
    /* a parsed program node's base: the nearest def, class or module it is in
       (itself, for one of those), or -1 at the top level (comp_node_pbases) */
    int *pbase; int pbase_n;
    /* the base a parsed node's tag counts in: pbase's, and in a required
       file's tree (which node 0's does not reach) its def, class or module,
       else the file's root (comp_node_pbases) */
    int *tbase;
    char **pbase_keys; int *pbase_key_cnt; int pbase_key_slots, pbase_key_n;   /* key -> times seen */
  } ntag;
  /* every String slot is the shared handle (#6765); the share classes
     (share.h) are rebuilt as the
     analysis goes for the questions still asked of them. */
  /* the constant_path of every class and module header, sorted (const_node_names_header), and the table it was read from */
  int *hdr_cp, hdr_cp_n;
  unsigned hdr_cp_ver;
  /* respond_to_missing_defined's answer, 1 + it (0 unasked), and the state it read: the tree's (count, version,
     edits) and the class tables' comp_name_reader_any keys on */
  struct { int ans, nodefs, obj_rtm, count, ncls; unsigned version, tgen, shape; unsigned long edits; } rtm_memo;
  /* fi_fiber_stack_risk's answer (codegen.c), 1 + it (0 unasked), and the
     table/class state it read. */
  struct { int ans, count, ncls; unsigned version, shape; unsigned long edits; } fiber_risk_memo;
  /* Per-class cache for class_builtin_superclass (codegen.c): 0 unasked,
     non-zero cached negative builtin class id. Keyed on nt->const_ver (so
     non-constant desugar splits do not flush it), elab_const_keys_gen,
     nclasses, nconsts, comp_class_shape_gen, and comp_table_gen. */
  struct { int *ans, ncls, nconsts, ckey_gen; unsigned const_ver, tgen, shape; } cbs_memo;
  /* Per-class flag: 1 when another class inherits from this class (repr.c). */
  unsigned char *class_inherited; int class_inherited_n; unsigned class_inherited_shape;
  /* the last eight method C names mc_method spelled, and the next to reuse:
     each grown to its name (mc_ring_setf), which no length bounds */
  char *mc_ring[8]; size_t mc_ring_cap[8]; int mc_ring_next;
  /* does the program make an Enumerator over a String
     handle (str_enum_h_made): 0 not asked yet, 1 no, 2 yes */
  unsigned char str_enum_h;
  /* does any call find no method where it runs (cplan_program_missing):
     0 not asked yet, 1 no, 2 yes */
  unsigned char missing_calls;
  /* per node, once asked: the node cplan_missing_in_order answers for it,
     + 2 (1: none; 0: not asked yet) */
  int *missing_order;
  int missing_order_n;
  /* cplan_bare_arm's answers, per site and self, once the scopes are settled;
     before, within one top-level inference tree (an_infer_tree_gen), in a
     direct-mapped cache of BARE_TREE_MEMO slots that a later tree's answer
     overwrites */
  struct BareMemo *bare_memo;
  unsigned bare_memo_cap, bare_memo_n;
  struct BareTreeMemo *bare_tree_memo;
  /* cplan_bare_selves' self sets, per class, side and method (bare_selves_of),
     dropped when what they read moves (sel_key: the scope index, the scopes'
     shapes, the classes' shapes and mixin records, the tables, the counts;
     open addressing, k -1 for a free slot) */
  struct SelvesMemo { int k, side, e, n, *v; } *selves_memo;
  int selves_memo_n, selves_memo_cap;
  struct SelKey { unsigned index, edit, shape, mixin, table; int nclasses, nscopes; } sel_key;
  /* the whole program's super/alias names self_scope_runs_only_inherited reads, gathered once */
  struct SelfOnlyFacts *self_only;
  /* cplan_hold_self_only_facts: 0 off, 1 on and not gathered yet, 2 held */
  int self_only_hold;
  struct AnRatRewriteCache *an_rat_rw;
  struct AnInferCaches *an_infer;
  struct AnDesugarCaches *an_desugar;
  /* per node, 1 once warn_unrouted_call has warned of it */
  unsigned char *unrouted_warned;
  int unrouted_warned_n;
  /* the warnings warn_unrouted_call printed ("file:line: what"), so that a
     call the compiler copies warns once for its source site */
  char **unrouted_sites;
  int unrouted_nsites;
  /* per local write node, once asked: the source lazy_alias_src_hoist
     answers for it, + 2 (1: none; 0: not asked yet) */
  int *lazy_hoist;
  int lazy_hoist_n;
  int has_capture_definitions;   /* captured definitions identified across installations */
  int has_cm_builtin_alias;   /* check singleton aliases of builtin methods and record constructors */
  /* the scope + 1 whose block a yield under emit_proc_yield hands its
     arguments to (a proc form, or a method with a `&blk` it calls), or 0 */
  int proc_arg_src;
  /* the operand-order record (order_plan.c): per operand list, where each
     operand is evaluated; built by the analysis phase operand_order */
  struct OrderFacts *order;
  /* per-Compiler analysis-utility caches (analyze_util.c; freed in analyze_util_caches_free) */
  struct AnUtilCaches *an_util;
  /* per-Compiler scope/mixin/ivar caches (analyze_scope.c; freed in analyze_scope_caches_free) */
  struct AnScopeCaches *an_scope;
  /* per class, whether its class object can be a value
     (comp_class_may_be_value), built for the node and class counts kept */
  unsigned char *cls_value;
  int cls_value_n, cls_value_nodes;
  unsigned char *cls_nonval;       /* [cls_value_nodes + 1] the positions that are no value, kept for cv_extend */
  unsigned cls_value_retype_ver;   /* nt->kind_retype_ver the table was built for */
  CvFlags cls_value_flags;         /* what the program's calls make of every class (cv_apply_flags) */
  /* per-Compiler class-fact caches (analyze_cls.c; freed in analyze_cls_caches_free) */
  struct AnClsCaches *an_cls;
  /* the names the program's global writes assign, as of the node table it
     was made for (analyze_infer.c, gvar_has_write; NULL before the first ask) */
  struct GvarWrites *gvar_writes;
  /* the (class name, constant name) pairs the program writes a constant
     under, as of the node table it was made for (analyze_util.c,
     program_writes_const_in; NULL before the first ask) */
  struct ConstPairs *const_pairs;
  /* per-Compiler analysis-pass caches (analyze_pass.c; freed in analyze_pass_caches_free) */
  struct AnPassCaches *an_pass;
  /* the inline hint's call counts (codegen.c, mih_count_calls): the first
     scope of each name, hashed (mih_head, mih_cap slots), and each scope's
     first scope of its name (mih_first) */
  struct {
    int *head, *first, cap;
    /* ...and its counts: the AST nodes of each scope (nodes), the call
       sites naming each first scope's method (calls), and the supers and
       calls of another name the plan binds to each scope (bound), for the
       node table nt held ntcount nodes of and nscopes scopes */
    int *nodes, *calls, *bound, nscopes, ntcount;
    int *arms;    /* ...and the calls among them that are arms of a computed send */
    long arm_copies;   /* arms of the names with more than one */
    const NodeTable *nt;
  } mih;
  struct CodegenCaches *cg_caches;           /* lazy per-Compiler caches (codegen.c) */
  struct CodegenCallCaches *cg_call_caches;  /* lazy per-Compiler caches (codegen_call.c) */
  /* the classes a boxed receiver can be an instance of, per call, and the
     name indexes the walk that answers it reads (analyze_scope.c's
     poly_ivar_set_reaches), built on first use and freed with the compiler */
  struct PivsFacts *pivs;
  unsigned mixin_gen;   /* bumped when a class records an include or a prepend */
  signed char *cmp_reach;   /* by class, whether its own includes bring Comparable: -1 not asked (mixin_reaches) */
  int cmp_reach_n;          /* its length, the classes there were */
  unsigned cmp_reach_gen;   /* and the mixin_gen it was filled at */
  struct BuiltinGiven *builtin_given; /* the names the program gives to builtin scopes (analyze_util.c) */
  /* an ivar of a builtin value can be written (desugar_builtin_ivars): a
     reflective read, list or copy of an Array, a Hash or a Random asks the
     runtime's map (sp_bivar_*), and the boxed set gains its builtin arm */
  int ivar_remove_named_made;   /* codegen wrote sp_ivar_remove_named */
  int bivar_table;
  /* per-arm facts (#7483, analyze_arm.c): a block's body typed under one
     arm's type for its first parameter, recorded once by the analysis */
  struct ArmFact *arm_facts; int narm_facts, carm_facts;
  /* the ivar names whose writes or removals an assigned flag cannot follow
     (an_presence_observe, read by ivar_set_kind): PRES_UNMARKED, a write no
     emitter marks reaches one (`for @x in`, `rescue => @x`, a writer reached
     by its name); PRES_REMOVED, the program
     removes one. pres_any: an instance_variable_set of a computed name
     reaches every name; pres_dyn lists those calls (npres_dyn of them), for
     the classes each one's receiver can be (ivs_unmarked_write). pres_seen: a read of presence reaches some class
     (an_presence_class). pres_obs: per method scope, whether the code of
     its body may see the object's ivars (ivs_body_may_observe; the answer
     does not depend on the ivar asked about), sized pres_obs_n. */
  struct {
    char **names;
    unsigned char *flags;
    int n, cap;
    int any;
    int removes_any;   /* a remove_instance_variable of a computed name: PRES_REMOVED of every name */
    int removes_unbounded;   /* one of them has a receiver whose classes can't be bounded */
    int *dyn;
    int ndyn, cdyn;
    int seen;
    unsigned char *obs;
    int obs_n;
    /* ivar_set_kind's answers, 64 ivars per class: the final kinds, then the
       base kinds (ivs_base_kind); memo_n counts both, -1 before the first */
    int *memo;
    int memo_n;
    /* the owner of the listing-order fact (ivar_order): per presence family
       (1 + its index) its answer, 0 not yet asked, 1 in flight, else 2 + the
       IVAR_ORD_ kind; per class (ord_n of them) whether the order initialize
       assigns the ivars in is proven (ordp: 0 not yet asked, 1 no, 2 yes) and
       that order (ord); and the classes whose objects the program makes
       without initialize (noinit, noinit_n of them, 1 for such a class, 2 for
       one only a Marshal load reaches that has a load hook; ivs_noinit) */
    unsigned char *rank;
    int rank_n;
    unsigned char *noinit;
    int noinit_n;
    int **ord;
    unsigned char *ordp;
    int ord_n;
    /* ivs_kind's cycle state: the depth of asks in flight, whether one met a
       cycle, and the generation bumped when the memo is dropped; the indexes
       of the program's ivar writes and attribute op-writes by name */
    int ivs_depth, ivs_cycled;
    /* a listing (inspect, dump, instance_variables) whose classes the
       analysis cannot bound (a boxed value it cannot trace, a computed
       send): every class a read of presence reached counts as listed */
    int list_any;
    /* Object#inspect, through a `super` in an inspect of the program's with
       no inspect of the program's above, or a version dispatcher's arm that
       runs the builtin (sup_site, in class sup_own and method scope sup_sc);
       the inspects of the program's an inspect of class reach_cls runs
       (reach_sc; reach_tab where the record named no version, so a version
       dispatcher may run first); and the inspects one hands a call on to
       (edge_from to edge_to: a super into one above, or a dispatcher's arm,
       edge_pin). A super shows the ivars only of an object whose inspect
       runs its method (an_presence_supers). */
    int *sup_site, *sup_own, *sup_sc, nsup, csup;
    int *reach_cls, *reach_sc, nreach, creach;
    unsigned char *reach_tab;
    int *edge_from, *edge_to, nedge, cedge;
    unsigned char *edge_pin;
    unsigned ivs_gen;
    struct KnIdx *kn_writes, *kn_callwrites;
  } pres;
  /* the cells of the later prepends whose copies a guard entry chooses
     (Scope.mixin_guarded, ver_prepend_cell_name): 1 .. n_prepend_cells */
  int n_prepend_cells;
  unsigned char *top_self_marks;      /* per scope: its top-level def reads self (call_plan.c, cplan_top_name_reads_self) */
  unsigned long top_self_stamp;
  /* the version entries (call_plan.c, ver_entries_build): one method per
     (class, side, name, parameter count) for the calls whose version is
     known only at run time, or by guard (VER_ENTRY_*, call_plan.h), for
     the calls that reach a later prepend's copy (Scope.mixin_guarded), or
     for the supers and calls that reach a layer of a mixin's copies of a
     module's versions (call_plan.c, pos_entry), and each of its arms'
     calls pinned to the method it runs. absent: asked for a call that may
     meet no version of the chain yet, 2 when the entry's else arm answers
     for none, 1 when it keeps the last version (ver_entries_demand);
     cells: its histories' cells are written (ver_cells_write); finds:
     what its else arm finds while no version is live, one of
     VER_FINDS_* (call_plan.c, ver_else_finds); from: 1 + the module
     whose chain's versions its arms test, those of the copies cls holds of
     them (call_plan.c, mixin_copies_module); 0 for cls's chain; behind:
     1 + the method a guard entry's method_missing else arm stands for,
     the one behind the mixins that finds no method (guard_entry_make),
     or the pinned builtin a String history's empty arm captures.
     Zero for none. Face: VF_NONE, or the visibility the arms of the versions
     that are closed to it raise for (call_plan.h); vis, 1 where a class method's respond_to? reads the
     entry's cells (cplan_cmethod_presence), so its versions' visibility cells are written whatever the face
     (ver_entry_vis_mark), or 2 where an instance guard reflects a hidden
     String history; anyform, 1 where its else arm runs a method or
     the core's no-op, raising nothing of its own, so a variable-like call
     takes it as a call with a receiver does (ver_late_make). Each name
     is the entry's own copy (ver_entry_add), as in ver_late and the chain
     counts (ver_memo keys by SpSymId): a caller may ask with a name it
     frees itself (desugar_call_op_write's setter name) */
  struct VerEntry { char *name; int guard, cls, sg, ar, scope, absent, cells, finds, from, behind, face, vis, anyform, end_arm; } *ver_entries;
  int nver_entries;
  /* by scope, 1 where an entry of that scope has a face (cplan_guarded_call_visibility), read again once the entries
     are not the ver_scope_face_n they were */
  unsigned char *ver_scope_face;
  int *ver_scope_entry;   /* (with it: 1 + the first entry whose scope each is, 0 for none) */
  int *ver_scope_next;    /* (...and by entry: 1 + the next entry of the same scope, 0 for none) */
  int ver_scope_face_n, ver_scope_face_ns;
  /* per global (c->gvars' index, the first nver_cell_dropped of them): 1 for
     a version cell no emitted code reads, whose declaration and writes the C
     leaves out (call_plan.c, ver_cells_settle) */
  unsigned char *ver_cell_dropped;
  int nver_cell_dropped;
  /* Reflection reads from the latest demand round. Global slots stay
     stable when inference adds more globals. A list can read many. */
  struct PresenceRead { int call, slot; } *presence_reads;
  int npresence_reads, presence_reads_cap;
  /* the visibility cells a visibility word inside an expression writes as
     its own call runs (`c && public(:m, :n)`), one per cell, with the
     value (call_plan.c, ver_cells_put; cplan_vis_cell_after) */
  struct VerVisAfter { int node, cell, v, elem, cls, entry; } *ver_vis_after;
  int nver_vis_after;
  /* the visibility and liveness cells a call guard reads (CallPlan.vis_cell,
     cplan_top_def_live), one per call and cell: the history's name,
     its cell, the call; written: its cell's writes are placed; live: reads
     the version cell (`$__spinel_ver_N`) for liveness rather than visibility
     (call_plan.c, ver_cells_put); cls: the class whose instance history the
     cell is, -1 main */
  struct VerVisRead { char *name; int cell, call, written, live, cls; } *ver_vis_reads;
  int nver_vis_reads, ver_vis_read_new;
  /* ...each call's own cell + 1, by node (one cell per call), and each scope's state as a history a guard
     may read: 1 its cell is listed, 2 it has none to list (a version the record proves, or more than one) */
  int *ver_vis_call_cell, ver_vis_call_cap;
  unsigned char *ver_vis_scope_mark; int ver_vis_scope_cap;
  unsigned char *ver_vis_hist_seen; int ver_vis_hist_cap;   /* (the cells whose history is listed) */
  unsigned long ver_vis_guard_stamp;   /* the tree's state ver_vis_guard_hists last read (nodes, scopes, edits, version) */
  /* the include calls that may bring Kernel into a class, with the classes whose cell each writes (call_plan.c,
     ver_kern_sites; cplan_vis_cell_after), and what they were made from */
  struct VerKernAfter { int node, cls; } *ver_kern_after;
  int nver_kern_after, ver_kern_made;
  unsigned char has_ver_cell_cls; /* any ver_cell_cls write emitted (cplan_kern_site_by_class) */
  long ver_kern_stamp;   /* the classes, the scopes and the record's mixins the list was made of */
  unsigned char *ver_kern_has;   /* [nclasses] 1 for a class some include of the list writes the cell of */
  /* the chains a typed call may meet with no version made yet, whose
     entry is not asked for that yet (call_plan.c, ver_absent_note); mm:
     whether the method_missing the call reaches has run where it runs
     (MmOwner.run: MM_RAN, MM_NOT_RUN, or both, MM_UNKNOWN) */
  struct VerLate { char *name; int cls, sg, mi, ar, mm, span, face; } *ver_late;   /* span: a call past the build that spans versions; face: the entry's it binds (VF_*) */
  int nver_late;
  /* the late entries a method_missing owner's ask found its hook's chain needs (cplan_mm_owner: a pure query
     keeps them, by the call's node), noted only where a reader lowers the call through the hook's cells
     (cplan_mm_request) */
  struct MmLate { int site; struct VerLate l; } *mm_late;
  int nmm_late, cap_mm_late;
  int nver_refl;   /* the public histories whose name reflection does not answer (call_plan.c, ver_refl_named), the private ones in nver_refl_priv: a public list names none of those */
  int nver_refl_priv, nver_bycount;   /* ...and the histories held by count, whose versions carry the mark (ver_named_make) */
  int ncond_disp;  /* the dispatchers defs under a run-time condition are lowered to (analyze_desugar.c; call_plan.c, ver_list_held), and the histories of a method_missing under one, which only the cells tell has run (call_plan.c, ver_refl_count) */
  char **rsc_names;   /* the names a class or module body defines, which `::Name` must not be read as the bare Name for (analyze_desugar.c, desugar_root_scoped_constants) */
  int n_rsc_names;
  int nvcall_twins;   /* the twins made, VF_VCALL (ver_vcall_twins) and VF_PRIVATE (ver_named_face_twin, ver_disp_face_twins): call_target asks for one only when there are any */
  int has_removes;    /* 1 once any class records a remove_method (comp_add_remove): ct_removed_at skips chain walks when 0 */
  int has_main_split; /* 1 once bare_main_split tags a node with "main_split": call_target / ct_lookup skip nt_int scan when 0 */
  /* the thunks of class methods taking their receiving class (cmethod_takes_self_cls) a
     bind site stamps, one per (method scope, class) (emit_method_thunk): ok 0 where the
     trampoline declines */
  struct BmtCls { int mi, cls, ok, tmin, tmax; char *name; } *bmt_cls;
  int nbmt_cls;
  struct CondGroups *cond_groups;   /* the conditional-def groups formed ahead of the lowering, until it has run (analyze_desugar.c) */
  int ncond_lone_disp;  /* those of them a lone def at the top level, in a module or in Object or BasicObject is lowered to, and those method_missing histories of main's, a module's, Object's or BasicObject's (call_plan.c, feature_limit, ver_refl_count) */
  /* the open histories no reader names yet, sorted by name (call_plan.c,
     ver_named_one): made once a call names one, taken 1 when asked for and
     2 once made (ver_entries_demand) */
  struct VerDefer { const char *name; int cls, sg, taken; } *ver_defer;
  int nver_defer;
  /* the nodes of [0, upto) that make a planned implied conversion whose boxed operand converts through the plan's
     arms, which each round of ver_entries_demand asks (call_plan.c, ver_conversions_ask) */
  struct ConvSites { int *id; int n, upto; } conv_sites;
  struct MainChainMemo *main_chain;   /* the main-chain fact by (name, point or window start, side): call_plan.c, ct_main_chain */
  struct VerChain *ver_chain;   /* how many versions a class's chain holds of a name, by (class, side, name) (call_plan.c, ver_chain_count) */
  struct ScopesByName *scopes_by_name;   /* the scopes of each name, stamped on scope_name_gen (analyze.c, an_sbn) */
  struct NameOwners *name_owners;   /* where a name can be answered, and each class's scopes (compiler.c, name_owners) */
  struct CompCaches *comp_caches;   /* lazy per-Compiler lookup and query caches (compiler.c) */
  struct VerHold *ver_hold;   /* the holders of a name worth asking, by name (call_plan.c, ver_holders) */
  struct VerActive *ver_active;   /* active instance-side classes per versioned name for presence readers (call_plan.c) */
  struct NewInits *new_inits;   /* the initialize methods a `new` of a class may run, by class (call_plan.c, cplan_new_initializers) */
  struct AttrFacts *attr_facts;   /* whether a name's only attr_* call on a class chain comes first, by (class, name) (call_plan.c, ct_attr_point) */
  struct ExcWritersMemo *exc_writers;   /* the exception classes whose writer of an attribute a rescued value's write reaches, by name (call_plan.c) */
  struct ExcOrder *exc_order;   /* the class bodies that touch a method name, and when they run, as written (call_plan.c) */
  struct ExcRespondsMemo *exc_responds;   /* the classes a respond_to? on a rescued value asks, by name (call_plan.c) */
  struct NewSites *new_sites;   /* the initialize each `new` site runs, by (site, class, name) (call_plan.c, cplan_hook_target) */
  /* per method scope, made once (call_plan.c, cplan_scope_facts): whether
     it holds a super that reaches no method, and whether a method_missing
     answers for self or hands the name on */
  unsigned char *scope_super_facts;
  int nscope_super_facts;
  /* compute_reachable's runs past the send desugars (its typed runs): from the first, Scope.reachable counts the
     methods a send reaches, as the sends are calls by then */
  int reach_passes;
  /* whether code the program may run names NameError or NoMethodError: 0 unasked, 1 no, 2 yes, as of reach pass
     names_name_error_at and the reachable marks names_name_error_reach prints (analyze_infer.c,
     an_program_names_name_error) */
  unsigned char names_name_error;
  int names_name_error_at;
  unsigned names_name_error_reach;
  /* a super into BasicObject#method_missing is rewritten into its error (mms_rewrite), which reads the reason the
     call that ran the hook left (sp_exc_mm_why): the calls of a method_missing then set it, and each hook takes it at
     its start (desugar_method_missing_why) */
  unsigned char mm_why_read;
  /* ...by name: ver_ix chains the entries of one (class, side, name, parameter
     count) and ver_names one scope-holding entry of each name (ver_entries_index) */
  int *ver_ix, *ver_ix_next, *ver_names, *ver_names_next;
  unsigned char *ver_init_cls;
  unsigned ver_ix_nb;
  int ver_ix_n, ver_init_ncls;   /* nver_entries / nclasses when ver_ix was built */
  struct VerPin { int node, scope, vis; } *ver_pins;
  int nver_pins;
  unsigned char *ver_pin_bits;
  int ver_pin_bits_cap;
  /* Call guards read main's singleton chain (cls -1) or a class's own
     instance history. Their version cells are written once, as an entry's;
     vis: a module's own presence reader reads its versions' visibility cells
     too (pres_module_cells), written as a face entry's are; chain: a runtime
     hook guard reads the class's chain version cells (cplan_hook_live_cells);
     sg: a builtin's class side, whose presence readers read its chain's cells
     with vis (ver_cside_reads) */
  struct VerGuard {
    char *name;
    int cls, cells, vis, chain, sg;
    struct VerHookCell { int cell, version, present; } *hook;
    int nhook;
  } *ver_guards;
  int nver_guards;
  /* the entries are made (ver_entries_build): the versions the calls get
     are kept, and a call that reaches a later prepend's copy binds its
     guard entry */
  int ver_built;
  unsigned ver_memo_gen;   /* ver_memo_drop counts here (yvt_sup_index) */
  unsigned ver_mark_gen;   /* counts each write of a version's pin, its scope and the scopes' versioned marks (cl_getter_targets) */
  /* --method-table-check: the reads of the method tables made outside
     call_target (method_table_check.h); NULL without the flag */
  struct MethodTableCheck *mtab;
  /* the entries' build asks its calls (ver_entries_build), which make and
     rename no scope: scope_is_shadowed answers from its table, as where
     the scope index is frozen, not by a scan per ask, and a version's
     lookup by def from def_owners (comp_ver_asking sets it) */
  int ver_asking;
  /* the scopes that are hidden copies (Scope.shadow), which
     comp_name_is_shadow_copy reads */
  int *shadow_copies, nshadow_copies, cshadow_copies;
  /* the version each call asked on a class runs, once the entries are
     made (call_plan.c, ct_version): open addressing, name_sym (SpSymId from
     nt->syms, or 0x80000000u | (extra_idx + 1) for rare non-AST names) 0 for
     a free slot; dc the class it answers, -2 for the table's; kind, why,
     copies and n the rest of its MethodLookup (call_plan.h) */
  struct VerMemo { SpSymId name_sym; int id, cls; unsigned flags; int vi, dc; unsigned char kind, why, copies; short n; } *ver_memo;
  int ver_memo_cap, ver_memo_n;
  char **ver_memo_extra;
  int ver_memo_extra_n, ver_memo_extra_cap;
  /* the methods a guard entry chooses from for each scope asked once the
     entries are made (call_plan.c, guard_chain): at[mi] - 1 is where in
     `to` their count and then they are, 0 for a scope not asked yet;
     dropped with ver_memo */
  struct GuardMemo { int *at, nat, *to, nto, cto; } guard_memo, pos_memo, posv_memo, pnext_memo;   /* (call_plan.c: a late layer's runs, pos_runs_front; its versions, pos_versions; the position behind it, pos_next; each dropped when the scope index's generation, a scope's shape edit, a class's shape or mixin record, or the copies made, posv_ns, change (posv_key), and the first and last when the entries are made) */
  /* the builtin's mixins a class reaches, by class and side (call_plan.c, other_builtin_mixins): at[2 * class + side] - 1
     is where in `to` they are; of the record's histories, the constants and the classes it was made for */
  struct OtherMixins { int *at, *to, n, cap, ncls; unsigned const_ver; unsigned long hgen; } other_mixins;
  /* a mixin pass's cell writes, recorded together at its end, and the 0
     seeds it puts ahead of a file's first statement, placed there together,
     one rebuild of each statement list (analyze_scope.c, cell_writes_flush) */
  struct CellWrites { int *w, n, cap, defer; struct CellSeed { int list, g; } *seed; int nseed, cseed; int *at, nat; } cell_writes;
  unsigned scope_edit_gen;   /* (bumped by comp_touch_scope_shape: a scope's shape moved) */
  unsigned scope_name_gen;   /* (bumped by comp_scope_set_name: an existing scope was renamed) */
  unsigned scope_ie_gen;     /* (...and this one only where the scope is then named instance_eval or instance_exec:
                                cplan_ie_own_cands' stamp, which a block's or another method's move leaves alone) */
  int scope_min_dirty;       /* lowest scope index touched since last incremental scan */
  unsigned nscope_rewrites;  /* (bumped when a pass re-homes nodes already in the table: nscope changes, the node version does not) */
  struct PosKey { unsigned index, edit, shape, mixin, table; int nclasses; } posv_key;   /* (what the position memos were filled at, pos_memos_sync) */
  int posv_ns;
  struct LrbMemo { unsigned long long *key; unsigned char *val; int n, cap; } lrb_memo;   /* (call_plan.c, pos_ran_before) */
  /* how each call node meets versions (call_plan.c, ct_meet_after), as
     ct_version_at asks it once the entries are made: at[id] - 1, 0 for a
     node not asked yet; kept as the versions are, and dropped with
     ver_memo */
  struct MeetMemo { unsigned char *at; int cap; } meet_memo;
  /* the operand-local reads splat_dispatch_on_length marked splat_view,
     which desugar_splat_view_scalars rewrites once typed (-1 once seen) */
  int *splat_views;
  int nsplat_views;
  /* the method names a definition query (`method_defined?(:m)`, its public
     form) asked before the walk, where a fold answered it from the program's
     text (desugar_engine_branches, desugar_def_unless_method_defined): a
     method the walk defines at its point under one of them would have
     answered the query the other way, so a form that would declines */
  char **def_asked;
  int ndef_asked, cdef_asked;
  /* the instance_eval / exec self map (analyze.c), sized to the node table:
     per node, the receiver's class id (-1 outside such a block; -2 - the call's
     id where the receivers differ); whether the receiver is of no class of the
     program's (nil, a number, a String), so its ivars are nil; and the class a
     block body's own instance_eval / exec call (or a forwarder to one) runs it
     on, -1 for a body that only sits inside such a block, whose class it shares
     in cls; and whether the receiver has no type yet this round, so the
     block's ivars wait for its class. rb flags (IE_RB_*) the nodes whose
     self is rebound to another object (ie_rebound_marks); rb_ver counts the
     times those flags changed, rb_scan is the node count the block
     structure was last read at. prm is, by a block's body, its parameters'
     node (-1 where none). All six have cap entries. */
  struct {
    int *cls;
    unsigned char *nonobj;
    int *own;
    unsigned char *pending;
    unsigned char *rb;
    int *prm;
    int *ccls;   /* per block body: 0 none, 1 dynamic TY_CLASS, k+2 static Class/Module k */
    unsigned rb_ver;
    unsigned cls_ver;
    int rb_scan;
    int poly_else;   /* active emit_ie_poly fallback call_id + 1, or 0 */
    int cap;
  } ie_map;
  struct AnSceCaches *an_sce; /* per-Compiler caches in analyze_desugar_sce.c; NULL until used */
  struct AnIeCaches *an_ie;   /* per-Compiler caches in analyze_ie.c; NULL until used */
  /* cplan_block_value_ignored's answers (call_plan.c): their number, which
     moves with the node table, the types, the methods or their index
     (bvi_stamp); how many asks are open, how many methods deep one is, and
     the shallowest method still being asked that an answer rested on (0: a
     held one); the methods the open ask holds (held, nheld of held_cap),
     and whether a method of it, or of an ask opened inside it, was found to
     read a value (read), after which it holds none */
  struct {
    int epoch, calls, mdepth, low;
    int *held, nheld, held_cap, read;
    struct { unsigned long ty, edits; unsigned version, scope_gen; int nscopes; } stamp;
  } bvi;
  /* std_stream_io_frozen at emit: 0 before the first ask, 1 for no, 2 for yes */
  unsigned char io_frozen_emit;
  /* scope_is_shadowed memo (codegen_util.c): one backward pass over
     scopes[0..n-1], kept until scope count or index generation moves */
  struct {
    unsigned char *tab;
    int built, n, raw;
    unsigned gen;
  } shadow;
  /* Monotonic flag set once any top-level singleton scope (class_id<0 && is_cmethod && !is_proc_form) exists. */
  unsigned char has_main_sg;
  /* Set once parents, mixins, undefs, and aliases are registered (an_phase_class_structure). */
  unsigned char class_structure_done;
  /* Lazy per-scope cache of value-position return leaves (comp_method_leaves,
     analyze_pass.c). Invalidated O(1) via gen bump when AST/scope shape
     changes; each entry also verifies m->body matches. Freed in comp_free. */
  struct {
    const NodeTable *nt;
    unsigned version, scope_edit_gen, nscope_rewrites, scope_index_gen, gen;
    unsigned long edits;
    int cap;
    struct MethodLeavesEntry {
      int *leaves;
      int n, cap, body;
      unsigned gen;
      unsigned char has_nil, failed;
    } *entries;
  } method_leaves;
  /* Per-Compiler analysis pass state (yield-value recursion stack and
     pass-level mode flags). */
  struct {
    int final_bind_pass;       /* 1: settle what is an empty array; 2: widen what an untyped local reaches */
    int bam_open_recv_boxed;   /* converged: a Method's receiver no round typed is the boxed value codegen reads (desugar_builtin_method_obj) */
    /* Set for the one pass that decides, on the settled types, the container
       seeds a box reached while the fixpoint ran: a parameter's, a return's and
       an ivar's (LocalVar.rbs_box_held, Scope.ret_rbs_box_held,
       ClassInfo.ivar_box_held; an_settle_seed_boxes). */
    int seed_box_settled;
    int pbs_ran;
    unsigned pbs_nt_ver;
    unsigned long pbs_nt_edits;
    int infer_ignore_brk;
    int ret_no_new_poly;
    int nil_bignum_boxed;   /* a Bignum slot was boxed for a nil: a Bignum return over it boxes too */
    int ivn_entries_hold;
    int vsite_hold;
    int vsite_hold_ready;
    int random_draws_typed;   /* sample(random: g) waits for its receiver's type (desugar_random_draws_gate) */
    int pivs_hold;
    int ie_own_procs;   /* a split call's block is handed on as a Proc reading its self at run time (ie_own_split_blocks) */
    int pivs_hold_ready;
    int io_consts_mixed;   /* bit k: the program writes IO_NEW_CONSTS[k] into the class or a module it mixes in (io_const_mixed) */
    int inc_did_clone;
    /* which time a splatted bare printf is met (splat_printf_as_format): as the splats are first spread, with the
       parents and mixins known, or once the calls a subclass may answer are parted */
    enum { PRINTF_EARLY, PRINTF_SETTLED, PRINTF_REST } printf_wait;
    LocalVar *infer_self_write;
    int infer_getter_write_pending;
    int ie_rself_done;
    int ie_bind_lambda;   /* a define_method of a Proc value runs it as a lambda (__ie_bind) */
    int yield_ret_boxed;   /* the return of a lowered yielder whose sites' blocks differ was boxed after its callers read it typed: a block that calls it may answer a box now (analyze_pass) */
    int yvt_unify_all;
    int yvt_poly_join;   /* yield_value_type: a site on a boxed receiver joins its unknown block, as poly */
    int yvt_mi[32];
    int yvt_depth;
    int yvt_mi_init;
    int yvt_mi_init_mi;
  } an;
  void *new_call_idx;           /* lazy class-bucketed index of `new`/`super` init calls (analyze_pass.c) */
  int repr_sealed;              /* set by repr_seal() once analysis is final */
  struct Repr *node_repr;       /* lazily materialized plain Repr per node (repr_seal) */
  unsigned *node_repr_ver;      /* node_repr_epoch when node_repr[i] was computed (0 = empty) */
  unsigned node_repr_epoch;     /* bumped whenever (comp_ty_edits, nt->edits) changes */
  unsigned long node_repr_ty_edits;
  unsigned long node_repr_nt_edits;
  unsigned node_repr_ivs_gen;
  unsigned char node_repr_hook;
  int node_repr_cap;
  /* Refinements (refine.c). rf_on: the program calls `using` or `refine`
     somewhere, and its nodes carry the environment they stand in ("rf_env",
     an index into rf_envs plus one). rf_envs[0] is the empty environment. */
  int rf_on;
  RfEnv *rf_envs;
  int nrf_envs, crf_envs;
  unsigned char class_cmp_held;  /* class_compare_overridden's one result: 0 not asked, 1 no, 2 yes */
  /* codegen: the operators the program may give nil (program_gives_nil_compare), 0 until asked */
  unsigned nil_compare_given;
  struct PollPlanCaches *poll_plan;       /* lazy call-graph/pure/nc caches (poll_plan.c) */
  struct CgUtilCaches *cg_util;           /* lazy scope-node and block-owner indexes (codegen_util.c) */
  struct CgPolyPlanCaches *cg_poly_plan;  /* lazy struct-layout and poly-specials caches (codegen_poly_plan.c) */
} Compiler;

static inline int comp_ignore_visibility(const Compiler *c, int id) {
  return nt_ignore_visibility(c->nt, id) || (id >= 0 && id == c->dedit_open_node);
}
static inline int comp_safe_nav(const Compiler *c, int id) {
  return nt_safe_nav(c->nt, id) && !(id >= 0 && id == c->sn_hide_node);
}
static inline int comp_node_plain(const Compiler *c, int id) {
  return c->io_builtin_node != id && c->dedit_open_node != id && c->sn_hide_node != id;
}
/* analyze_pass.c: a loop of the fixpoint that reads the container walks' typed answers past their generation.
   begin and iter answer and take whether it does; exit answers 1 where the loop may end, 0 where what it read
   no longer holds and it runs an iteration afresh. */
extern int g_cmr_opt;
void psb_no_drop(void);          /* psb_may_be_symbol_kept's answers kept through such a loop: forgotten, */
int psb_no_hold(Compiler *c);    /* and whether each still holds */
void psb_no_carry(void);         /* those found to hold, handed to the next such loop */
void psb_no_begin(void);         /* which starts with them, or with none */
int cmr_opt_begin(Compiler *c);
void cmr_opt_iter(int opt);
void cmr_opt_turn(Compiler *c, int opt);
void cmr_opt_drop_typed(Compiler *c);
int cmr_opt_exit(Compiler *c, int *opt);
void cmr_opt_end(Compiler *c, int *opt);
/* A scope's shape moved: its name, its class, is_cmethod, its entry kind or the flags that say what copy it is and what it
   guards (mixin_guarded, guard_behind, mixin_unversioned, mixin_conditional, shadow, is_include_copy, is_extend_copy,
   is_prepend_copy, origin_module_ci). Kept apart from the type edits (comp_touch_scope alone), as the position memos
   (call_plan.c, pos_memos_sync) read these and not those. Every write to one of them on a scope that was made before the
   write calls it; a scope the writer has just made needs none, the memos' key counts the scopes made (posv_ns). */
void comp_scope_note_name(Compiler *c, int s);
/* (a rename is a shape write: the lookups' index of scopes by name enters
   the scope under its name, comp_scope_note_name) */
static inline void comp_touch_scope_shape(Compiler *c, int idx) {
  c->scope_edit_gen++;
  if (idx >= 0 && idx < c->nscopes) {
    const Scope *sc = &c->scopes[idx];
    if (sc->name && sc->name[0] == 'i' && (!strcmp(sc->name, "instance_eval") || !strcmp(sc->name, "instance_exec"))) c->scope_ie_gen++;
    if (sc->class_id < 0 && sc->is_cmethod && !sc->is_proc_form) c->has_main_sg = 1;
  }
  if (idx < c->scope_min_dirty) c->scope_min_dirty = idx; comp_touch_scope(idx); comp_scope_note_name(c, idx); }
/* Rename an existing scope (transferring ownership of `owned_name`; frees the
   previous name when `free_old` is non-zero), bumping scope_name_gen so
   ScopesByName rebuilds without paying a full rebuild on new scopes. */
static inline void comp_scope_set_name(Compiler *c, int idx, char *owned_name, int free_old) {
  if (free_old) free(c->scopes[idx].name);
  c->scopes[idx].name = owned_name;
  c->scope_name_gen++;
  comp_touch_scope_shape(c, idx);
}
enum { PRES_UNMARKED = 1, PRES_REMOVED = 2 };
enum { IE_RB_IN = 1, IE_RB_OWN = 2, IE_RB_ROOT = 4, IE_RB_FWD = 8 };

Compiler *comp_new(const NodeTable *nt);
void comp_free(Compiler *c);
/* Register an optional per-Compiler cleanup hook (e.g. codegen caches) run by comp_free. */
void comp_register_cleanup(void (*fn)(Compiler *));
/* the dynamic send's candidate memo and literal set (Compiler.dsn), dropped (analyze_desugar.c) */
void dsn_free(Compiler *c);
void ic_free(Compiler *c);   /* implicit_calls.c */
void yvt_free(Compiler *c);  /* analyze_util.c */
void poll_plan_free(Compiler *c);                  /* poll_plan.c */
void analyze_cls_caches_free(Compiler *c);         /* analyze_cls.c */
void analyze_util_caches_free(Compiler *c);        /* analyze_util.c */
void an_new_call_idx_free(Compiler *c);            /* analyze_pass.c */
/* Is `name` one of the n strings in `list`? (0 for a NULL name) */
int name_list_has(char **list, int n, const char *name);
void comp_def_asked_add(Compiler *c, const char *name);   /* a fold answered a definition query of name (def_asked) */

/* Resize per-node arrays (ntype/nscope) after the node table grew. */
void comp_grow_node_arrays(Compiler *c);
/* Grow per-node arrays and stamp nodes [base, c->nt->count) with scope/cbody. */
void comp_stamp_new_scope(Compiler *c, int base, int sc);
void comp_stamp_scope_from(Compiler *c, int base, int ref_id);
void comp_stamp_new_nodes(Compiler *c, int base, int sc, int cbody);
void comp_stamp_nodes_from(Compiler *c, int base, int ref_id);
void comp_node_pbases(Compiler *c);   /* the parsed program nodes' bases (comp_new) */
/* A call named CLS_SIDE_PFX "map" asks for the class method `map` alone (desugar_cls_value_blocks): the lookups of class
   methods read it as `map`, those of instance methods find none, and no builtin's emitter knows the name. */
#define CLS_SIDE_PFX "__cls#"
/* The class method's name such a call asks for, or NULL for any other name. */
static inline const char *cls_side_name(const char *name) {
  return name && name[0] == '_' && name[1] == '_' && !strncmp(name, CLS_SIDE_PFX, sizeof CLS_SIDE_PFX - 1)
           ? name + sizeof CLS_SIDE_PFX - 1 : NULL;
}
/* A call's name as the program knows it: such a call's method name, any other as it is. */
static inline const char *cls_side_plain(const char *name) {
  const char *side = cls_side_name(name);
  return side ? side : name;
}
const char *comp_node_tag(Compiler *c, int id);
void comp_node_tag_check(Compiler *c);   /* SPINEL_TAG_CHECK=1: no two nodes share a tag */
void comp_name_locals(Compiler *c, int from);
/* Why a def of an object's own tests at its head whether it has run (its "sg_guarded"): the class's method of the name
   takes other parameters, or, where the class has none, Kernel's answers */
enum { SG_GUARD_PARAMS = 1, SG_GUARD_KERNEL = 2, SG_GUARD_STRUCT = 4 };
#ifndef SP_CODEGEN_TU
int comp_import_subtree(Compiler *c, const NodeTable *src, int root);   /* nt_import_subtree, then the locals named */   /* the locals of nodes from `from` on, named by their scope (a slot) */
#endif
int comp_import_subtree_from(Compiler *c, const NodeTable *src, int root, int from, char how, int a);   /* ...the root given its origin first */

/* If `id` is a ternary `cond ? A : B` -- an IfNode whose then- and else-clauses
   are each a single value expression (the shape the ternary emitter lowers to a
   C `?:`) -- set *then_node and *else_node to A and B and return 1; else return
   0. Shared by the nullable-int recognition in analyze and codegen. */
int comp_ternary_arms(const NodeTable *nt, int id, int *then_node, int *else_node);

/* Is `v` a chain of plain local/ivar writes ending in a literal nil
   (`a = b = nil` seen from a's value)? Returns the terminal NilNode id or -1.
   Shared by analyze (write-type collection) and codegen (chain lowering). */
int comp_nil_chain_bottom(const NodeTable *nt, int v);
int comp_ivar_write_value(const NodeTable *nt, int id);
int comp_scalar_literal_chain_bottom(const NodeTable *nt, int v);

/* Scopes. */
Scope *comp_scope_new(Compiler *c, const char *name, int def_node);
/* the scopes of def node d (Compiler.def_oldest): the newest and each
   older one, or the oldest and each newer one; -1 past the end */
int comp_def_newest(const Compiler *c, int d);
int comp_def_older(const Compiler *c, int s);
int comp_def_oldest(const Compiler *c, int d);
int comp_def_newer(const Compiler *c, int s);
Scope *comp_scope_of(Compiler *c, int node_id);        /* owning scope */

/* Walk the local-variable writes that bind `name`, newest id first: plain
   writes, multiple-assignment/for/rescue/pattern targets, and ||= &&= op=
   writes, so a caller filters the kinds it wants. The
   alternative -- scanning the whole node table per query -- is what made
   resolving `k = Klass; k.new` quadratic on class-heavy programs. The index is
   keyed on name alone and revalidated against nt->version, so the scope of
   each write is still read fresh at every visit. */
int comp_is_local_write(NodeKind k);
/* the writes of `name` in the scope that carry a value */
int comp_lvw_first_valued(Compiler *c, int scope_idx, const char *name);
int comp_lvw_next_valued(Compiler *c, int w, int scope_idx, const char *name);
/* Can the subtree at id write ivar `iv` of class cls's object: a write of
   it, a self call whose method may, or anything else that runs code
   (order_plan.c) */
int subtree_may_write_ivar(Compiler *c, int id, const char *iv, int cls, int depth);
/* Every instance variable a node or subtree may write: each name
   the node (subtree) may write is handed to `add`, which answers nonzero to
   stop; 1 when it may write any or `add` stopped it, else 0 (or -1 for
   node_ivar_writes when the caller should inspect operands). */
typedef int (*IvarWriteFn)(void *ctx, const char *iv);
int node_ivar_writes(Compiler *c, int id, int cls, int depth, IvarWriteFn add, void *ctx);
int subtree_ivar_writes(Compiler *c, int id, int cls, int depth, IvarWriteFn add, void *ctx);
int comp_lvw_first(Compiler *c, const char *name);
int comp_mixes_in(Compiler *c, int m, int k, int prepends);   /* is module k m, or does m include it (prepends: or prepend it), through m's own mixins? */
int comp_class_singleton_has_module(Compiler *c, int ci, int mod);
int comp_class_singleton_has_comparable(Compiler *c, int ci);
int comp_class_singleton_has_enumerable(Compiler *c, int ci);
/* May `case k when M` (want: M's class, -1 for Comparable or -2 for Enumerable; label: the
   `when` label's node) be answered by the class-match test of a Class
   value? 1 only where some class has want on its singleton chain, and each
   such class got it from an extend that has run, for certain, by the
   label: a plain statement of the main file's top level, or of a named
   class or module body that is one, before it. 0 in a program that may
   change the test (an own extend, include, ===, method_missing, send,
   class_eval, ..., any prepend or :=== symbol, or a constant written
   twice or written and opened by a class or module header). */
int comp_class_val_module_known(Compiler *c, int want, int label);
int comp_class_extends_any(Compiler *c, int ci);
int comp_lvw_next(const Compiler *c, int w);
int comp_lvw_first_sc(Compiler *c, int scope_idx, const char *name);
int comp_lvw_next_sc(const Compiler *c, int w);
int comp_lvw_any_sc(Compiler *c, int scope_idx, const char *name);
int comp_scall_first(Compiler *c, int scope_idx);
int comp_scall_next(const Compiler *c, int u);
int comp_bcall_first(Compiler *c, int scope_idx);
/* the ReturnNodes of a scope, in node order (one index per node-table
   version) */
int comp_ret_first(Compiler *c, int scope_idx);
int comp_ret_next(const Compiler *c, int u);
int comp_yield_first(Compiler *c, int scope_idx);
int comp_yield_next(const Compiler *c, int u);
/* The class whose ivar table holds the ivar a read or write node names, by
   holder_ivar_side (an instance_eval block's receiver, a class method's or
   a class or module body's class, main's Toplevel), or -1. Its entry is
   the name's in that table: the two sides of one name share it. */
int comp_ivar_owner(Compiler *c, int node);
/* The PRES_* facts of an ivar name (Compiler.pres_names), and adding one */
int comp_pres_flags(const Compiler *c, const char *ivn);
void comp_pres_note(Compiler *c, const char *ivn, int flag);
/* Is an object's ivar set: 0 always, 1 when not nil, 2 cannot tell, 3 explicit flag (analyze_presence.c) */
int ivar_set_kind(Compiler *c, int cid, const char *ivn);
/* ...before a rank replaces the flag (ivar_set_kind answers 3 then) */
int ivs_kind(Compiler *c, int cid, const char *ivn);
/* The listing order of class cid's ivars (analyze_presence.c): the one answer every listing reads,
   decided once by the analysis. IVAR_ORD_NONE: nothing observes it, or the class has no two ivars;
   IVAR_ORD_PROVEN: initialize assigns them in one order on every path (ivar_order_proven gives it);
   IVAR_ORD_RANKS: the family keeps the rank of each ivar's first assignment in place of the flag and
   lists by it at run time; IVAR_ORD_REFUSED: observed, not proven, and a layout that cannot keep
   ranks (an exception subclass, a write no emitter marks), listed in layout order as before. */
enum { IVAR_ORD_NONE, IVAR_ORD_PROVEN, IVAR_ORD_RANKS, IVAR_ORD_REFUSED };
int ivar_order(Compiler *c, int cid);
/* The proven order of class cid (ord[0..its instance ivars), indexes into its ivars), 0 when none */
int ivar_order_proven(Compiler *c, int cid, int *ord);
/* Does a listing observe an order of class cid's family that is not proven? The analysis that
   picks value types asks it: a by-value class cannot keep ranks and takes the pointer layout.
   ivar_order_forget drops what such an ask derived before the layouts settled. */
int ivar_order_wants_ranks(Compiler *c, int cid);
void ivar_order_forget(Compiler *c);
/* Is an ivar_set_kind ask in flight (an answer derived then is provisional), and the generation
   that changes when the memo is dropped (repr.c keys its cache on both) */
int ivs_in_flight(const Compiler *c);
unsigned ivs_flush_gen(const Compiler *c);
void ivs_index_free(Compiler *c);
typedef enum { VS_READ, VS_WRITE, VS_MUT, VS_RECV, VS_STORE, VS_FILL, VS_NKINDS } VsKind;
/* May a call of this name store its arguments, or their elements, in its receiver (VS_FILL)? (analyze_pass.c) */
int container_fill_name(const char *name);
/* Variable-site chains (compiler.c, see vsite_build): the entries of one
   site kind of the variable named by read kind `kind`
   (NK_LocalVariableReadNode, NK_InstanceVariableReadNode,
   NK_GlobalVariableReadNode, NK_ClassVariableReadNode, NK_ConstantReadNode),
   `name` (a global's resolved) and `key` (a local's scope index, an ivar's
   owning class, -1 for a global, a class variable or a constant), in node
   order: for (e = comp_vsite_first(c, VS_READ, kind, name, key); e >= 0;
   e = comp_vsite_next(c, e)). An entry's site is comp_vsite_node; chains
   carry hash collisions, so check comp_vsite_var, the read or write naming
   the variable. */
int comp_vsite_first(Compiler *c, VsKind k, NodeKind kind, const char *name, int key);
int comp_vsite_next(const Compiler *c, int e);
/* The first entry of the variable that read or write `var` names, and whether nodes a and b name one variable. */
int comp_vsite_first_of(Compiler *c, VsKind k, int var);
int comp_same_variable(Compiler *c, int a, int b);
int comp_vsite_node(const Compiler *c, int e);
int comp_vsite_var(const Compiler *c, int e);
/* The call whose receiver node `n` is (through parentheses), or -1. */
int comp_recv_parent(Compiler *c, int n);
/* The local-variable writes whose value is node n, ascending: for (w =
   comp_lwrite_of_value(c, n); w >= 0; w = comp_lwrite_next(c, w)). */
int comp_lwrite_of_value(Compiler *c, int n);
int comp_lwrite_next(const Compiler *c, int w);
/* Is node n a statement the next statement follows (through parentheses),
   so its value is dropped? (analyze_util.c, on vp_climb) */
int comp_value_dropped(Compiler *c, int n);
int comp_value_tested(Compiler *c, int n);   /* read for its truth alone */
int comp_kind_first(Compiler *c, int kind);
int comp_kind_next(const Compiler *c, int id);
/* Does a bare-form gets or readline read ARGF's next line (compiler.c, bare_gets_scan)? kernel_self: the call's self
   is known to have Kernel (a send whose target is Kernel's function), which a BasicObject the program names cannot be. */
int comp_bare_gets_is_argf(Compiler *c, int id, int kernel_self);
int comp_gets_reads_last(Compiler *c);
/* A $_ read in the method (its blocks included) that holds node (analyze_desugar.c) */
int comp_frame_reads_lastline(Compiler *c, int node);
int comp_reads_lastline(Compiler *c);
int    comp_method_index(Compiler *c, const char *name); /* -1 if none */
int    comp_main_method(Compiler *c, const char *name);  /* main's singleton method (`def self.k` at the top level); -1 if none */
/* A receiverless call's target: the enclosing self's ancestry first, a
   top-level def (a private Object method, and so last in every ancestry) only
   as the fallback. See analyze_util.c. */
int    comp_self_call_mi(Compiler *c, int call_node, const char *name);
int    comp_class_self_inst_mi(Compiler *c, int call, int class_id, const char *name);
/* A definition the compiler keeps for its own lowering, which CRuby has no
   method for: a builtins/ file's own helper (is_builtin_helper_name, the
   enumerator's `__enumw_map`) or a desugar's per-call-site copy (marked
   `private_helper` where it is made, enumerable.rb's `__enum_count__0`).
   Only the lowering that names it calls it. comp_method_is_private_helper:
   the method an instance of class `cid` (-1: main) reaches by `m` is one;
   comp_name_is_private_helper: every scope of the name is one, for a list
   that knows no receiver. */
int    comp_scope_is_private_helper(Compiler *c, int si);
/* Is scope si a method the builtins/ prelude defines (its def stamped node_bi): the builtin's own
   implementation, which a call that reaches it answers as that builtin does. See analyze_util.c. */
int    comp_scope_is_prelude(Compiler *c, int si);
/* Is file fid a bundled package's, however the entry file was named? See analyze_util.c. */
int    an_file_in_package(const NodeTable *nt, int fid);
/* Is scope si a bundled method whose body the analysis parked, unreached (analyze.c); and the stop where one is needed after all */
int    an_reach_skips(const Compiler *c, int s);
void   an_reach_skip_stop(const Compiler *c, int s);
int    comp_method_is_private_helper(Compiler *c, int cid, const char *m);
int    comp_name_is_private_helper(Compiler *c, const char *m);
/* Does no Ruby method answer to `m`, though a scope has the name: a
   private helper or another synthesized method? Reflection and a computed
   send's dispatch leave it out. See analyze_util.c. */
int    name_is_synth_method(Compiler *c, const char *m);
const char *tpo_shown_name(const char *m);   /* a copy of a top-level def shows the def's name */
int    comp_cbody_call_mi(Compiler *c, int call_node, const char *name);
/* Does the receiver of a retargeted `recv.send(:name)` (send_blind), call
   `call`, answer name itself -- an instance's method or reader, a class
   constant's class method -- rather than through a top-level def? srt is
   recv's type. */
int    send_blind_recv_owns(Compiler *c, int call, int recv, TyKind srt, const char *name);
int    send_block_top_def(Compiler *c, int id);   /* the top-level def a send with a block reaches, or -1 (analyze_desugar.c) */
int    def_reads_own_self(const NodeTable *nt, int def);   /* (analyze_desugar.c) */
/* What a dispatch of `name` over cid's subtree answers: r (the base method
   base_mi's answer) unified with the return of every other implementation a
   class in the subtree runs -- its chain's, so a module a subclass includes
   counts -- class methods when cmeth. A yielding one answers call_id's
   block (method_call_ret) when call_id >= 0. Inference's object and
   implicit-self calls and codegen's dispatch switch share it. A call the
   plan pins to one method (cplan_pinned: a version entry's arm, its else
   arm's builtin) runs that one, whatever class self is: r alone. */
TyKind dispatch_ret_over(Compiler *c, int cid, const char *name, int cmeth, int base_mi, TyKind r,
                         int call_id);
/* 1 iff `node` is a constant path naming an `ffi_const` declaration, with its
   value in *out. Such a name is a VALUE, not a class, wherever the two are
   told apart. */
int    comp_ffi_const_at(Compiler *c, int node, int *out);
int    comp_included_method_index(Compiler *c, const char *name, int call_id);
/* The method of name that a module the top level includes holds (Object's include, not main's extend): one
   every object's chain reaches after Object's own methods, as the copy Object holds where it has one (which
   takes its self boxed, repr_self_boxed); -1 where none does */
int    comp_object_include_method(Compiler *c, const char *name);
int    class_is_blank_slate(Compiler *c, int ci);   /* explicit `< BasicObject` descent */
int    program_has_basic_object(Compiler *c);
int    program_has_blank_slate(Compiler *c);
int    gvar_is_oint(Compiler *c, const LocalVar *g);   /* analyze_scope.c */
int    civ_is_oint(Compiler *c, int cid, int iv);
int    cvar_is_oint(Compiler *c, int cid, int idx);
int    subtree_reads_match_globals(Compiler *c, int root);
int    comp_toplevel_mod_defines(Compiler *c, int id, const char *name, int extend);

/* Locals within a scope. */
LocalVar *scope_local(Scope *s, const char *name);
LocalVar *scope_local_sym(const NodeTable *nt, Scope *s, SpSymId sym);
static inline LocalVar *scope_local_node(const NodeTable *nt, Scope *s, int id) {
  SpSymId sym = nt_name_sym(nt, id);
  return (s && sym) ? scope_local_sym(nt, s, sym) : NULL;
}

/* The slot-widening idiom, recorded: unify `t` (the type of `node`'s value)
   into `lv`, answer whether it changed, and note the why when the slot
   degrades. slot_set is the same with the merged type already decided. */
int slot_take(Compiler *c, LocalVar *lv, TyKind t, int node);
int value_may_be_range(Compiler *c, int node);
int range_may_end_float(Compiler *c, int node);
/* ... or by its own sources, followed by form: a local written such a
   value, and an element read out of an Array that holds one (a literal
   with a Range beside other kinds, `[1..2, "s"][i]`, a local written one,
   or a rest whose calls pass one, which a splat spreads into the call).
   An index that may be a Range takes the slice. */
int array_may_yield_range(Compiler *c, int recv);
int index_may_be_range(Compiler *c, int node);
/* Whether a value of a kind other than Integer (or nil) can reach node by
   form: narrow_poly_int_locals keeps such a local boxed. */
int value_may_be_non_int(Compiler *c, int node);
int slot_set(Compiler *c, LocalVar *lv, TyKind merged, TyKind t, int node);
/* A rule sets the slot to `t` and says why in its own words, with `node`
   its subject (a default's expression, an argument) or -1. The why is
   recorded when the slot degrades by it and has no why yet; the words are
   a string literal, kept by pointer. */
void slot_rule(Compiler *c, LocalVar *lv, TyKind t, int node, const char *reason);
void why_reset(SlotWhy *w);
/* a value made the slot general: its node, the other value it met, the
   kind before and the kind the value has */
void why_value(SlotWhy *w, int node, int other, TyKind prev, TyKind then);
int ty_degraded(TyKind t);   /* poly, or a container of poly */
/* A send's arms whose classes that miss the name take its method_missing default (dsend_miss_defer): the names, one a
   line, and the test of the classes, per set of classes */
#define DSEND_MISS_MAX 4
extern const char *const dsend_miss_names_key[DSEND_MISS_MAX], *const dsend_miss_test_key[DSEND_MISS_MAX];
extern int g_infer_round;    /* the fixpoint round in progress, for SlotWhy.round */
LocalVar *scope_local_intern(Scope *s, const char *name);
/* The name the program wrote for the slot lv, a parameter's (scope_add_param), a long one whole (nt_name_written) */
static inline const char *lv_wname(const NodeTable *nt, const LocalVar *lv) {
  return nt_name_written(nt, lv->wname ? lv->wname : lv->name);
}
void lv_set_wname(LocalVar *lv, const char *wname);
const char *scope_local_wname(Compiler *c, int scope_idx, const LocalVar *lv);
void local_names_check(Compiler *c);   /* --plan-check: slot-named nodes carry their written name */
void scope_locals_appended(Scope *s);  /* scope_local's index, after an append */

/* Symbol intern table. comp_sym_intern returns the symbol's id. */
int comp_sym_intern(Compiler *c, const char *name);
int comp_sym_intern_n(Compiler *c, const char *name, size_t len);

/* Look up an ffi_callback type by (module, name); returns index or -1. */
int ffi_find_callback(Compiler *c, const char *mod, const char *name);

/* The IO::Buffer native class id, or -1 when the program does not load it. */
int ffi_iobuffer_class(Compiler *c);

/* Resolve Module.<method> against ffi_struct declarations: <Name>_new,
   <Name>_get_<field>, <Name>_set_<field>. Returns an FFI_SM_* op kind and,
   via out params, the struct and field indices (field -1 for _new). */
int ffi_struct_method(Compiler *c, const char *mod, const char *method, int *si, int *fi);

/* native-binding registry (Path B): find a native_func by (module, name),
   return its index in c->native_funcs or -1; map a spec to a TyKind. */
int comp_native_find(Compiler *c, const char *mod, const char *name);
int comp_scope_native_twin(Compiler *c, int mi);
int comp_scope_rest_param_is(const Scope *s, const char *name);
int comp_native_method_find(Compiler *c, int class_id, const char *name, int argc, int kind);
int comp_native_answer_class(Compiler *c, int cid, const char *name);
int comp_native_binding_class(Compiler *c, int k, const char *name);
int comp_native_method_find_typed(Compiler *c, int class_id, const char *name, int argc, int kind,
                                  const TyKind *argtys);
int comp_poly_arm_defines(Compiler *c, int k, const char *name);
int comp_poly_arm_defines_n(Compiler *c, int k, const char *name, int argc);
TyKind native_spec_to_ty(const char *spec);
TyKind comp_native_ret_ty(Compiler *c, int nmi, int k);
/* IO::Buffer type-symbol table (index-compatible with lib/sp_iobuffer.h) */
int comp_iob_sym_type(const char *name);
int comp_iob_ty_is_float(int t);
int comp_iob_ty_width(int t);
int comp_iob_ty_be(int t);
int comp_iob_ty_signed(int t);
int comp_iob_ty_reads_boxed(int t);

/* Global variables and top-level constants. *_intern finds or creates. */
#ifndef SP_CODEGEN_TU
LocalVar *comp_gvar(Compiler *c, const char *name);
#endif
LocalVar *comp_gvar_intern(Compiler *c, const char *name);
const char *comp_resolve_gvar(Compiler *c, const char *name); /* alias resolution */
void comp_add_gvar_alias(Compiler *c, const char *from, const char *to);
/* 1 for $VERBOSE and $DEBUG, the interpreter's flags: false before any write */
int comp_gvar_is_interp_flag(const char *name);
#ifndef SP_CODEGEN_TU
LocalVar *comp_const(Compiler *c, const char *name);
#endif
int comp_const_tail_cands(Compiler *c, const char *nm, int **out);
int comp_class_owned_const(Compiler *c, int k, const char *nm, const int *cands, int ncands);
const LocalVar *const_aside_slot(Compiler *c, const char *nm, const char *tail);   /* compiler.c: a constant held aside (vpw_aside) */
const char *comp_class_ruby_leaf(const Compiler *c, int k);
/* a class's enclosing class changed: the class path table is old */
void comp_class_path_moved(void);
void comp_class_path_moved_at(int ci);
unsigned comp_class_path_gen(void);   /* bumped by every move a class's path makes, whether the path table holds the class yet or not */
/* The program class whose Ruby path is PATH ("A::B", "::A::B", or a
   top-level "A"), whatever name the class table keys it by; -1 for none */
int comp_class_at_ruby_path(Compiler *c, const char *path);
int comp_class_for_ext_entry(Compiler *c, const char *cls);
int comp_const_write_valued(const LocalVar *cv);
LocalVar *comp_const_intern(Compiler *c, const char *name);
/* 1 when `pred` is a statically-false `defined?(Const)` if-guard (optionally
   the left arm of an `&&` chain) over a constant that resolves to nothing;
   the guarded branch is compile-time dead. */
int comp_defined_guard_false(Compiler *c, int pred);
/* Does constant (path) node v name nothing at compile time, so that
   `defined?(v)` is nil and a read of it raises NameError (a segment no
   program constant, class or builtin resolves)? */
int comp_const_undefined(Compiler *c, int v);
/* the dual: statically-true defined?(Const / Const::Path) guard, a read
   that raises nothing (an_const_read_may_raise) */
int comp_defined_guard_true(Compiler *c, int pred);
int comp_defined_early(Compiler *c, int pred, const char **early, int cap);
int comp_defined_reads(Compiler *c, int pred, int *reads, int cap);
/* Process::CLOCK_UPTIME_RAW or ::Process::RLIMIT_NOFILE (a name of
   process_clock_const or process_rlimit_const, or RLIM_SAVED_MAX /
   RLIM_SAVED_CUR) where the program defines no constant of that name in
   Process: defined? checks the platform's <time.h> or sys/resource.h at run
   time. Returns the kind, SP_PPATH_NONE for another path. */
enum { SP_PPATH_NONE, SP_PPATH_CLOCK, SP_PPATH_RLIMIT, SP_PPATH_RLIM_SAVED_MAX, SP_PPATH_RLIM_SAVED_CUR, SP_PPATH_SEEK };
int process_platform_path(Compiler *c, int v);
/* Is NM one of the constants (SEEK_DATA, SEEK_HOLE, Separator) of OWN, IO or File, that the program writes into OWN, or
   File's into IO, or a module it mixes in ahead of it writes too? A read of it by path is not the builtin's then. */
int io_const_mixed(const Compiler *c, const char *own, const char *nm);
int io_const_mixed_bit(const char *nm);
enum { IO_MIXED_FILE = 3 };   /* File's bits of io_consts_mixed stand above IO's */
/* Is constant path v `Socket::NAME` with socket required, NAME no constant
   the program defines there? Its constants are the system's: a read and
   defined? ask the run time's table (sp_sock_const). */
int socket_table_path(Compiler *c, int v);
/* a constant path whose leaf is no member of the class or module its parent
   names (analyze_util.c) */
int const_path_misses_member(Compiler *c, int id);
/* Is NAME sure to be no constant that program class or module k holds, nor
   one of those above it, with no write the analysis cannot place that may
   define it? What const_path_misses_member asks of each segment, for a
   scope reached another way (a constant that holds the module). */
int class_lacks_const(Compiler *c, int k, const char *nm);
/* the one include or prepend of program class k that may not run whose module holds constant nm, where k's
   sure ancestry holds none; -1 for none or several (analyze_util.c) */
int class_const_by_may_mixin(Compiler *c, int k, const char *nm);
/* ...where a superclass of k's holds nm for sure: the one include or prepend that may not run, of k's or of a class
   between k and that superclass, whose module holds nm ahead of it (its key in *mkey, that class in *fallback); -1 for none or
   several (analyze_util.c) */
int class_const_by_may_mixin_ahead(Compiler *c, int k, const char *nm, const char **mkey, int *fallback);
/* analyze_util.c: does class k or one above it reach the runtime's exception class nm (a module that includes
   Errno reaches Errno::ENOENT), its qualified name in out (when not NULL) */
int class_reaches_runtime_exc_named(Compiler *c, int k, const char *nm, char *out, size_t on);
int const_path_reaches_leaf_const(Compiler *c, int id);   /* the constant the leaf-keyed table holds */
int const_node_match_class(Compiler *c, int node);   /* the class a raise or rescue operand matches by (analyze_util.c) */
const char *const_node_match_class_name(Compiler *c, int node);   /* ...by name: a builtin class an alias holds too */
int const_node_match_class_or_named(Compiler *c, int node);
int env_value_recv(Compiler *c, int recv, TyKind t);
int env_answers_name(const char *n);   /* a name ENV answers (analyze_desugar.c) */   /* ENV's value as a receiver: the constant or a variable holding it */   /* ...else the class by that name or the name as written */
int class_lacks_own_const(Compiler *c, int k, const char *nm);   /* private_constant :nm in k is a NameError */
int const_visibility_call_is_builtin(Compiler *c, int call, int k);   /* ... when the call is Module's own */
/* Unified class identity (ClassRef):
   >= 0 : program class index (0..c->nclasses-1, including reopened builtins)
   <= -2: unreopened builtin CORE_k encoded as CLASS_REF_CORE(k) = -2 - k
   -1   : unresolved / not a single class */
#define CLASS_REF_NONE (-1)
#define CLASS_REF_CORE(core) (-2 - (core))
#define CLASS_REF_IS_PROG(r) ((r) >= 0)
#define CLASS_REF_IS_CORE(r) ((r) <= -2)
#define CLASS_REF_TO_CORE(r) (-(r) - 2)

int comp_class_ref_from_core(const Compiler *c, int core);
int comp_class_ref_core(const Compiler *c, int ref);
const char *comp_class_ref_name(const Compiler *c, int ref);
void comp_node_set_class(Compiler *c, int id, int ref);
static inline int comp_node_explicit_class(const Compiler *c, int id) {
  if (id < 0) return -1;
  if (id < c->node_cap && c->node_class_epoch[id] == UINT32_MAX) {
    int r = c->node_class[id];
    return (r >= 0 && r < c->nclasses) ? r : -1;
  }
  const NodeTable *nt = c->nt;
  if (nt && id < nt->count) {
    int src = nt_clone_source(nt, id);
    for (int d = 0; src >= 0 && d < 8; d++) {
      if (src < c->node_cap && c->node_class_epoch[src] == UINT32_MAX) {
        int r = c->node_class[src];
        return (r >= 0 && r < c->nclasses) ? r : -1;
      }
      src = nt_clone_source(nt, src);
    }
  }
  return -1;
}
void comp_node_class_invalidate(Compiler *c);
void comp_build_node_class_map(Compiler *c);
int const_node_class_ref(Compiler *c, int id);
int const_node_core_class(Compiler *c, int id);
int const_recv_core_class(Compiler *c, int recv);
int file_open_answer_block(Compiler *c, int call);
const char *const_node_builtin_name(Compiler *c, int id);
/* The builtin class value receiving a method inherited from Class or
   Module, including qualified exceptions and aliases to them. */
const char *const_reopen_builtin_name(Compiler *c, int recv);
const char *const_recv_builtin_name(Compiler *c, int recv);
int is_socket_option_const(const NodeTable *nt, int recv);
int const_alias_reads_as_class(Compiler *c, int id);
/* Can an instance of program class cid be no module or class: cid is no
   module, no reopened Object or BasicObject (whose methods every object,
   a class too, has), and neither Module nor Class is on its chain, as a
   class of it or as the superclass its root names? */
int an_instances_plain(Compiler *c, int cid);
int class_is_builtin_or_standin(Compiler *c, int ci);   /* a reopened builtin, or a stand-in class named as one (analyze_util.c) */
int const_node_class_index(Compiler *c, int id);
/* Does scope s call `super` in its body or its parameter defaults (analyze_reach.c).
   Analysis and codegen both ask it. */
int scope_calls_super(Compiler *c, int s);
void builtin_given_free(Compiler *c);
int const_path_class(Compiler *c, int id);
/* a segment naming a builtin class, module or constant (analyze_util.c) */
int const_seg_builtin(Compiler *c, int id);
int const_path_builtin_other(Compiler *c, int id, int k);

/* Classes. */
ClassInfo *comp_class_new(Compiler *c, const char *name, int def_node);
void comp_class_rename(Compiler *c, int i, const char *name);
void comp_class_relink(Compiler *c);
const char *elab_class_walk_name(const Compiler *c, int k);   /* the name the walk gives class k (analyze_elab.c) */
int elab_class_provisional(const Compiler *c, int k);         /* does class k walk under a provisional name */
void       comp_class_nested(Compiler *c, int k, int encl);   /* class k lies inside class encl: not the builtin its leaf names */
int        comp_class_in_namespace(const Compiler *c, int k);   /* does class k lie inside a class or module other than Object, whose body is the top level's? */
int comp_toplevel_class_make(Compiler *c);
int comp_main_extend_defines(Compiler *c, int call_id, const char *name);
const char *comp_class_sym(const ClassInfo *ci);   /* its name as a part of a C identifier: ClassInfo.name, or c_name where that is a path (`Errno::ENOENT`) */
int        comp_class_c_name_exists(Compiler *c, const char *name); /* 1 if any class uses class-table key `name` (ClassInfo.name) */
int        comp_class_c_name_lookup(const Compiler *c, const char *name); /* lowest class index with ClassInfo.name == name, or -1 */
int        comp_class_mangled_name_exists(Compiler *c, const char *mangled); /* 1 if any class uses mangled C identifier `mangled` (ClassInfo.c_name) */
/* The first-created class for a CORE_* slot, -1 if no class has been made
   or the slot is negative. */
int        comp_core_class(const Compiler *c, int k);   /* CORE_* or a negative slot; -1 if none */
const char *comp_queue_wrapper(const Compiler *c, int ci);   /* the builtin a class of builtins/queue.rb stands under; NULL for another class, one of the program's by that name too */
int        comp_queue_base(const Compiler *c, const char *builtin);   /* the class of builtins/queue.rb under Queue or SizedQueue; -1 if the file is not loaded */
/* Core slot of the class-object method this definition replaces, or -1. */
int        comp_replaced_class_core(Compiler *c, const Scope *s, const char *name);
int        comp_builtin_class_named(Compiler *c, const char *name);   /* by core slot, else by name */
/* The classes whose def_node is node, lowest index first: a builder write
   makes several. -1 if none (or node < 0). */
int        comp_class_of_def(const Compiler *c, int node);
int        comp_class_def_next(const Compiler *c, int k);   /* the next class of k's def_node, -1 */
void       comp_class_set_def(Compiler *c, int k, int node);   /* the one writer after comp_class_new */
int        comp_any_computed_ivar_set(Compiler *c);
int        comp_is_wellknown_const(const char *cn);
void       comp_freeze_top_level_names(Compiler *c);
void comp_thaw_top_level_names(void);
const char *comp_wellknown_const_at(int i);
int        const_name_resolves_top_level(Compiler *c, const char *cn);
/* Does constant segment node seg (a ConstantReadNode or a path's segment)
   resolve: by its name, as a builtin, or as a program class the path names? */
int        const_seg_resolves(Compiler *c, int seg);
void       const_path_written(const NodeTable *nt, int id, char *out, size_t cap);
/* The class Ruby sees for `ci`: a synthesized singleton subclass reports its
   parent (CRuby hides the singleton class), every other class reports itself. */
static inline int singleton_visible_ci(Compiler *c, int ci) {
  /* (a loop: a singleton class made for accessors hides behind a link of the chain, itself a singleton class) */
  while (ci >= 0 && ci < c->nclasses && c->classes[ci].is_singleton_of) ci = c->classes[ci].is_singleton_of - 1;
  return ci;
}
/* Is k the empty class below BasicObject that a BasicObject.new with methods of its own is made of
   (desugar_basic_object_defs)? As object_standin, it answers as the builtin wherever Ruby can see it. */
int        comp_basic_standin(const Compiler *c, int k);
int        comp_class_anonymous(Compiler *c, int ci);
int        comp_has_sclass_values(Compiler *c);
const char *comp_class_display_fn(Compiler *c);
const char *comp_class_reader_fn(Compiler *c, const char *name, int builtin);   /* the renderer of a class value's name, to_s or inspect (builtin: not through the program's own class method) */
int comp_class_kw_init(Compiler *c, int ci);   /* inspects with the keyword_init suffix: a keyword_init Struct class or a subclass of one */
const char *comp_class_inspect_suffix(Compiler *c, int ci, const char *name);   /* a keyword-init Struct class's inspect suffix, else "" */
const char *comp_class_base_display_fn(Compiler *c);
int cls_user_display_mi(Compiler *c, int site, int k, const char *nm);
int cls_names_itself(Compiler *c, int k);   /* a class method `name` of its own, which a NoMethodError text asks */
int cls_reopen_display_mi(Compiler *c, int cls, const char *nm);   /* a builtin class value's: the reopened Class's (cls) or Module's */
int prog_has_cls_user_display(Compiler *c, const char *nm);
/* Does the program make a handle of class Socket (Socket.new, .pair,
   .for_fd ...)? Only then can an accept meet a Socket server, whose
   accept answers [Socket, Addrinfo] where a TCPServer's answers the
   connection alone. */
int program_makes_socket_class(Compiler *c);
int        class_var_static_ci(Compiler *c, int node);  /* local holding one class const */
int        class_recv_static_ci(Compiler *c, int node); /* constant or local naming one class, or self in a class body */
int        class_ivar_static_ci(Compiler *c, int node); /* ivar read in an instance method holding one class const (analyze_util.c) */
int        class_body_self_ci(Compiler *c, int node);   /* the class a class body's self is (analyze_util.c) */
/* the class method call id runs on a class body's self, recv: that one class's, not each class's of the
   name; -1 for another receiver or none (analyze_util.c) */
int        class_body_self_cmethod(Compiler *c, int id, int recv, const char *name);
/* Does an instance of class cid, or of one below it, answer the call `x.class` at recv with a method `class` of the
   program's, or a reader? */
int        comp_own_class_method_below(Compiler *c, int recv, int cid);
/* the class X where recv is `self.class` in an instance method of X, a class of the program: it can hold X
   or a class below it; -1 for another receiver (compiler.c) */
int        comp_self_class_root(Compiler *c, int recv);
/* The Struct or Data class a class method call's receiver names at compile
   time: as class_recv_static_ci reads it, or `self` in a class method of
   the class (a version entry's else arm); -1 for none */
int        record_recv_class(Compiler *c, int node);
int        const_writes_may_hold_class(Compiler *c, int node); /* ...by its writes alone, no type read (the census ahead of the fixpoint) */
/* Does the program write constant `key` anywhere with a value it computes
   (`K = mk` beside `class K`), not a definition of a class of its own? */
int        const_writes_hold_value(Compiler *c, const char *key);
int        const_class_value_only(Compiler *c, int node); /* constant slot that may hold a class known only at run time */
int        class_recv_user_cmethod(Compiler *c, int call, int node, const char *name); /* call's user class method of the name on it */
int        class_self_user_cmethod(Compiler *c, int call, int node, const char *name); /* ...a class method's self, too */
/* May the class value `node` answer Class's superclass, ancestors, subclasses or included_modules by a class method of the
   program's own: the class it names has one, or some class does and the run decides which class it is? */
int        class_relatives_own(Compiler *c, int call, int node, const char *name);
/* the builtin reader's arity raise applies */
int        class_name_reader_argc_raises(Compiler *c, int id, const char *nm, int argc, const int *argv);
/* a Module/Class reopen or an Object class method answers name/to_s/inspect */
int        dynamic_new_may_reach(Compiler *c, int call_id, int cid);  /* k.new can build cid */
int        runtime_value_lacks_method(Compiler *c, const char *nm);  /* no runtime value answers nm: a call of it on one raises (analyze_pass.c) */
int        dynamic_new_may_reach_untyped(Compiler *c, int call_id, int cid);  /* may k.new build cid, asked before the types settle: unless cid's Class value is sealed */
/* Is receiver recv of a `new` one of a known set of values (constants naming a class, a builtin class's, nil, or a
   local every write of which is one) that leaves class cid out? (analyze_pass.c) */
int        new_recv_excludes_class(Compiler *c, int recv, int cid);
/* The initialize of class k whose parameters call_id, a `new` on a Class
   value, gives its arguments to (bind_dynamic_new_initializers): the one
   the call's arm for k runs, where the call can reach k and the initialize
   takes that many arguments. -1 where there is none. */
int        dynamic_new_initialize(Compiler *c, int call_id, int k);
/* Data's `new` hands its positional arguments to initialize as keywords
   named by the members in order, which desugar_data_positional_new writes
   out for a constant receiver. The Data class whose members name the `npos`
   positionals, and nothing else, of a `new` on a Class value for class k's
   own initialize imi, or -1: k is no Data class, imi is no def or takes
   `...`, it takes no keyword, where the keywords are one positional Hash,
   or it takes a positional parameter or a rest. */
int        data_new_kw_class(Compiler *c, int k, int imi, int npos);
/* The argument that is keyword `name` among the `argc` positionals the
   members of Data class d name so, or -1. */
int        data_member_arg(const ClassInfo *d, const char *name, int argc);
int        anon_struct_ci_for_value(Compiler *c, int val);  /* k = Struct.new(...) value node */
const char *struct_call_dup_member(Compiler *c, int callnode);  /* first duplicate member sym name, or NULL */
const char *sym_static_value(Compiler *c, int node);  /* SymbolNode or sole-symbol local */
/* The String in-place mutators, as one table with a per-site mask in
   builtin_ops.c. The demand analysis and the codegen
   re-routes used to keep four near-identical copies of this list; a mutator
   added to one and missed in another is exactly how #3307 / #3333 arrived. */
#define SP_MUT_LOCAL     BOP_MUT_LOCAL      /* seeds local-slot promotion: every mutator */
#define SP_MUT_CONTAINER BOP_MUT_CONTAINER  /* container-read mutation */
#define SP_MUT_IVAR      BOP_MUT_IVAR       /* ivar slot or a reader call (no rename) */
#define SP_MUT_NARROW    BOP_MUT_NARROW     /* guard-narrowed poly re-route: no append_as_bytes */
/* 1 iff `nm` is a String in-place mutator serviceable at every site in `want`. */
int sp_str_mutator(const char *nm, unsigned want);
/* 1 iff call node `id` is a String method whose value is its receiver. */
int str_self_call(const NodeTable *nt, int id);
/* The RegularExpressionNode a Regexp local read at `read` always holds, or -1 (analyze_util.c). */
int an_regex_local_lit(Compiler *c, int read);
int fiber_storage_recv(const Compiler *c, const NodeTable *nt, int recv);
int array_mutator_name(const char *nm);
/* 1 iff `nm` is a stage that keeps a lazy chain lazy -- the set
   emit_lazy_pipeline_expr can fuse, plus a re-lazy. The recognizer, the
   write-suppression walk and the pipeline walker must agree on it: #3318,
   #3323 and #3324 were each one list updated and another missed. */
int lazy_stage_name(const char *nm);
/* a builtin reader's name (size, first, max, ...) a boxed OpenStruct reads
   as its member beside the containers' arms (analyze_infer.c) */
int ostruct_member_name(const char *n);
/* a name an OpenStruct answers with its own (or Object's, Kernel's) method,
   not with a member (analyze_infer.c) */
int ostruct_keeps_method(const char *n);
/* boxed call `id`, on a receiver of type `rt`, may read an OpenStruct member:
   the analysis types it boxed and codegen serves it through the poly dispatch,
   which reads the member ahead of the other arms (analyze_infer_recv.c) */
int ostruct_member_read(Compiler *c, int id, TyKind rt);
/* OpenStruct#delete_field (1) or its block form's test (2) on a boxed
   value (rt, the receiver's type) an OpenStruct can reach (analyze_infer_recv.c).
   Given and not inferred: codegen asks under a receiver it holds boxed, and
   inferring the receiver there puts its own type back over the box */
int ostruct_boxed_delete_call(Compiler *c, int id, TyKind rt);
/* a member writer `o.k = v` on such a value (analyze_infer_recv.c) */
int ostruct_boxed_member_write(Compiler *c, int id, TyKind rt);
int chain_is_lazy_valued(Compiler *c, int node);      /* CallNode chain evaluating to a Lazy */
/* The first call directly on node, or -1. Follows the written stages of
   a lazy chain, without looking through parentheses. */
int an_lazy_next_call(const NodeTable *nt, int node);
int lazy_source_reaches(Compiler *c, int recv); /* may the boxed value at recv be one `lazy` answers for? */
int lazy_constant_written(Compiler *c, const char *name); /* does a write give constant name a lazy chain? */
int an_lazy_past_window(const NodeTable *nt, int call); /* an unfused stage follows this window */
int an_lazy_terminal_fuses(const NodeTable *nt, int id); /* a terminal the lazy emitters fuse a chain into */
int an_lazy_each_fuses(Compiler *c, int id);          /* an `each { }` the lazy emitters fuse a staged chain into */
int an_enum_walk_scope(Compiler *c, const Scope *s);   /* is s no method of a reopened Enumerable (a copy of one)? */
int an_lazy_sn_guard_src(Compiler *c, int id);      /* the node a `&.` lazy terminal's guard tests, or -1 */
int an_lazy_link_guarded_above(Compiler *c, int n); /* a lazy chain link whose terminal's guard tests the source */
int poly_str_iter_enum(Compiler *c, int id);        /* boxed String iterator answers an Enumerator (analyze_infer_recv.c) */
int string_line_args(Compiler *c, int argc, const int *argv);
int poly_io_arm_name(const char *name);   /* a boxed call of the name has an IO's arm, whose methods take no block (codegen_call_io.c) */
int poly_io_codepoint_enum(Compiler *c, int id);   /* boxed each_codepoint takes the IO arm (analyze_infer_recv.c) */
int lazy_alias_chain(Compiler *c, int var_read);
/* Is receiver recv a lazy chain, written there or held in a local? Boxed, it is still no other value: neither ENV, an
   OpenStruct nor an instance of the program's classes. */
int recv_is_lazy_chain(Compiler *c, int recv);
int lazy_method_chain(Compiler *c, int call);      /* parameterless method whose body is a lazy chain -> chain node, else -1 */
int lazy_resolve_chain(Compiler *c, int n);
int local_is_handle(Compiler *c, int a);
/* Array parameter safety & return-aliasing queries shared with codegen_fold.c (analyze_pass.c). */
int param_reads_safe(Compiler *c, int root, const char *name);
int param_answered(Compiler *c, Scope *m, const char *name, int provided);
/* Positional arity, class mixin/hierarchy, keyword-error, and builtin-subclass queries (analyze_util.c). */
void positional_arity(Compiler *c, Scope *m, int *required, int *total);
/* Does the class, an ancestor, or a module one of them includes include
   module mod? class_mixin_set's modules: the load record's includes along the
   parent chain, and the prepends; the user modules a class includes or
   prepends are followed through the table, since a bare `include Enumerable`
   inside a module is recorded on the module alone. */
int class_mixes_in(Compiler *c, int cid, int mod, int depth);
int class_mixin_set(Compiler *c, int cid, int **out, int *cap);
int mixin_set_has(const int *v, int n, int x);
int class_isa_user(Compiler *c, int k, int cid);
int seeded_array_kind_mismatch(TyKind slot, TyKind vt);
const char *conv_wrong_cls_name(TyKind t);
const char *conv_wrong_str_cls_name(TyKind t);
const char *conv_cls_name_of(Compiler *c, TyKind t);
unsigned char program_bsub_flags(Compiler *c);
int program_has_strsub(Compiler *c);
int program_has_timesub(Compiler *c);
int program_has_rangesub(Compiler *c);
void kw_error_message(char *out, size_t n, const char *kind, int count, const char *names);
void kw_names_add(char *list, size_t n, int *count, const char *inspected);
void kw_key_inspect(const char *kn, int is_sym, char *out, size_t n);
void kw_key_inspect_n(const char *kn, size_t len, int is_sym, char *out, size_t n);
/* Bound-method, exception-parent, and define_method queries (call_plan.c). */
const char *bam_builtin_sym(Compiler *c, int mi, const char *dflt);
const char *exc_builtin_parent(Compiler *c, int ci);
const char *define_method_param_body_refusal(Compiler *c, int id);
int        hash_new_direct_default_arg(Compiler *c, int recv); /* direct Hash.new(d) only: d node or -1 */
int        hash_new_default_arg(Compiler *c, int recv); /* type evidence, also through a local */
TyKind     recv_hash_default_value_ty(Compiler *c, int recv); /* the value type the defaults of a local or ivar READ node add */
TyKind     hash_default_value_ty(Compiler *c, int dn);      /* the value type a Hash.new(d) default contributes */
int        hash_new_blockless(Compiler *c, int recv);  /* blockless Hash.new / {} literal */
/* The receiver of a const_get family call, as a class id: >= 0 a class of the
   program, CG_OBJECT Object when no class reopens it (the same number as
   comp_core_class's none), CG_NONE no receiver, CG_UNTABLED a named receiver
   the class table lacks (a builtin module, an unknown name). A builtin class
   or module the table lacks is CG_UNTABLED - 1 - its builtin_class_at row
   (cg_is_untabled), so a lookup can follow that builtin's ancestors. */
enum { CG_OBJECT = -1, CG_NONE = -2, CG_UNTABLED = -3 };
int        cg_is_untabled(int rk);                 /* CG_UNTABLED, or a builtin's below it */
const char *cg_recv_builtin_name(int rk);          /* the builtin a CG_OBJECT or builtin's untabled rk names, or NULL */
int        const_owned_by_class(Compiler *c, int rk, const char *constname);
int        const_get_recv_class(Compiler *c, int call, int recv);
int        const_get_recv_class_for(Compiler *c, int call, int recv, const char *name);   /* ...for a read of leaf name: self in a class method a descendant overrides the leaf in is dynamic (CG_NONE) */
enum { CS_NONE, CS_SLOT, CS_AMBIG };            /* const_set_slot's answers */
int        const_set_slot(Compiler *c, int call, const char *n, const char **key);
int        const_set_owner_to_check(Compiler *c, int call, const char *n, const char *key);
int        const_get_recv_below_object(Compiler *c, int rk);
const char *const_get_builtin_name(Compiler *c, int rk, const char *path, int inherit);
const char *const_get_resolve(Compiler *c, int rk, const char *cgn, int *cls);
int const_root_class(Compiler *c);
int cg_flat_seen(Compiler *c, int rk, const char *cgn);
void       const_get_leaves_begin(Compiler *c);  /* index the class leaves while the class table holds still */
void       const_get_leaves_end(void);
int        const_get_leaves_open(Compiler *c);   /* begin unless it is up: 1 where the asker ends it */
int        const_defined_known(Compiler *c, int rk, const char *cgn);
int        const_defined_top_level(Compiler *c, const char *n);   /* every class sees N: top-level, well-known or builtin */
int        const_defined_basic_object_misses(Compiler *c, int recv, const char *cgn);   /* BasicObject.const_defined?(builtin name): false */
int        is_builtin_toplevel_const(const char *n);   /* Struct, StandardError, Thread, Errno: CRuby defines it at boot */
int        const_defined_from(Compiler *c, int rk, const char *cgn);   /* ... and seen from R: R, its ancestors, their modules, or top level (#9876) */
int        const_defined_own(Compiler *c, int rk, const char *cgn);
int        class_below_object(Compiler *c, int k);   /* below BasicObject, or BasicObject itself: its constants reach no Object */    /* R.const_defined?(N, false): R's own, Object's builtin names too */
int        const_seen_by_class(Compiler *c, int k, const char *cgn);
#define CG_TAIL_UNASKED (-2)
int        const_seen_by_class_tail(Compiler *c, int k, const char *cgn, int tail[2]);
LocalVar  *const_defined_slot(Compiler *c, int rk, const char *cgn);
typedef struct {
  const LocalVar **lvs;
  int nlvs, clvs;
  int *cls;
  int ncls, ccls;
  int always;
} ConstDefinedPresence;
ConstDefinedPresence const_defined_presence(Compiler *c, int rk, const char *cgn, int own);
/* A qualified leaf is present on a match, or on a fallback unless shadowed. */
typedef struct {
  ConstDefinedPresence match, shadow, fallback;
} ConstDefinedLeaf;
ConstDefinedLeaf const_defined_qualified_leaf(Compiler *c, int k, const char *leaf, int own);
int const_defined_seg_candidates(Compiler *c, int cur, const char *seg, int own, int first_seg, int *out, int cap);
void const_defined_presence_free(ConstDefinedPresence *p);
int        const_defined_any_class(Compiler *c, const char *cgn);
const char *const_key_leaf(const char *key);
int        const_lookup_order(Compiler *c, int k, int *out, int cap);
const char *const_get_resolve_at(Compiler *c, int id, int rk, const char *cgn, int *cls);
LocalVar  *const_get_literal_const(Compiler *c, int id, int *cls);
int        const_get_library_choice(Compiler *c, int rk, const char *name, int inherit);
int        const_get_value_guard(Compiler *c, int recv, int rk, const char *cgn, const char *key, int inherit);
int        const_path_value_const(Compiler *c, int k, const char *nm, const int *cands, int ncands); /* what `m::NM` reads for m = class K: K's chain, not Object's (-1: NameError) */
const LocalVar *const_value_path_top(Compiler *c, const char *nm); /* the top-level NM `Object::NM` reads through a value, or NULL */
int        const_path_value_class(Compiler *c, int k, const char *nm); /* the class nested as NM in K's chain, -1 for none */
int        const_value_chain(Compiler *c, int k, const char *nm, int *out, int cap); /* the value constants a read tries in turn */
int        const_path_value_or_class(Compiler *c, int k, const char *nm, const int *cands, int ncands, int *cls); /* the first of either in K's chain */
int        const_written_through_value(Compiler *c, const char *nm); /* `m::NM = v` / const_set with m a value: no chain can be read for NM */
const char *time_strict_parser_call(Compiler *c, int id);
/* Class index of a `class_eval`/`module_eval { defs }` reopen, else -1.
   enclosing_class resolves bare/`self.` receivers (the class whose body we are
   directly in); ignored for constant receivers. */
int        class_eval_reopen_class(Compiler *c, int id, int enclosing_class);
int        class_reopen_cmethod(Compiler *c, int call, int recv, const char *name); /* a method the program adds to Class (or to Module), run by `call` (-1: no call) */
int        module_reopen_class(Compiler *c);
int        class_value_reopened(Compiler *c, const char *name);
int        reopen_copy_cmethod(Compiler *c, int call, int k, const char *name, int own);   /* a reopening's copy of a Class or Module instance method, not its `def self.x` */   /* the `class Module` reopening, or -1 */
int        class_reopen_own_cmethod(Compiler *c, int si);   /* scope si is either reopening's own copy of its method */
int        module_const_class_cmethod(Compiler *c, int call, int ci, const char *name);   /* `Module.x`: Class's copy where both reopenings give x */
#ifndef SP_CODEGEN_TU
int        comp_attr_ivar_index(ClassInfo *ci, const char *base);
int        comp_ivar_index(ClassInfo *ci, const char *name);  /* -1 if none */
#endif
/* The objects an ivar of a class can be held by (ClassInfo.ivar_side) */
enum { IVS_INST = 1, IVS_CLASS = 2 };
int        comp_ivar_intern(ClassInfo *ci, const char *name, int side); /* find or add, on side (IVS_*); returns index */
int        comp_ivar_on(const ClassInfo *ci, int iv, int side);   /* is ivar iv held on side (IVS_*)? */
#ifndef SP_CODEGEN_TU
int        comp_inst_ivar_index(ClassInfo *ci, const char *name); /* an instance's field for name, -1 if none */
int        comp_class_ivar_index(ClassInfo *ci, const char *name); /* the class object's own ivar, -1 if none */
#endif
int        comp_inst_ivar_count(const ClassInfo *ci);             /* how many ivars an instance lays out */
int        comp_member_intern(ClassInfo *ci, const char *name);
int        comp_member_index(ClassInfo *ci, const char *name);
#ifndef SP_CODEGEN_TU
int        comp_cvar_index(ClassInfo *ci, const char *name);  /* class var; -1 if none */
#endif
int        comp_cvar_intern(ClassInfo *ci, const char *name); /* find or add; returns index */
int        comp_cvar_owner(const Compiler *c, int cid, const char *name); /* the class whose slot holds @@name */
int        comp_includes_module(const Compiler *c, int cid, int m); /* does cid include module m, or a module that includes it? */
int        cvar_name_ok(const char *n);   /* `@@` and an identifier: a reflection call's literal name that is not one raises NameError */
int        const_initial_ok(const char *n);   /* an ASCII capital or a non-ASCII capital letter first, as a constant's name begins */
int        ivar_name_ok(const char *n);   /* `@` and an identifier: a reflection call's literal name that is not one raises NameError */
/* An ivar of the compiler's own namespace, `@__sp_...`, which a class builtins/ defines keeps its state in: no
   reflection of the program's sees it, as CRuby's builtin keeps that state out of any ivar. Before any pass reads
   them, every ivar node of such a name is renamed to `@<mark>__sp_...` (an_private_ivar_names), a name no Symbol of
   the program's spells as an ivar's (ivar_name_ok refuses it), so instance_variable_get/set/defined? never find it;
   the lists (instance_variables, the default inspect, Marshal) leave it out by this test. */
#define SP_IVAR_PRIVATE_MARK 0x7f
int        ivar_compiler_private(const char *n);
/* Find the instance-method scope index for class_id + method name, or -1. */
int        comp_method_in_class(Compiler *c, int class_id, const char *name);
int        comp_method_overridden(Compiler *c, int cid, const char *name, int cmeth);
/* The instance_exec emission runs a method's block as an instance method of
   the receiver's class by moving the method's scope there (class_id and
   is_cmethod) for the length of the block. begin records the scope's own
   class before a move and end drops the latest record; the method lookups
   and scope_is_shadowed's table key a moved scope by its own class (see
   comp_scope_own_class in compiler.c). */
void       comp_scope_move_begin(Compiler *c, int s);
void       comp_scope_move_end(void);
/* the number of moves in effect, and putting back every move made since a
   depth: for the recoveries a refusal longjmps to */
int        comp_scope_move_depth(void);
void       comp_scope_move_unwind(int depth);
int        comp_scope_own_class(const Compiler *c, int s, int *is_cmethod);
/* Freeze/unfreeze the (class_id,name,is_cmethod)->scope lookup index. Frozen
   only while scope shape is fixed (the inference fixpoint); see compiler.c. */
void       comp_scope_index_set_frozen(int frozen);
/* Whether the scope-index is currently frozen (scope shape fixed). */
int        comp_scope_index_is_frozen(void);
/* Generation counter, bumped on every freeze/unfreeze transition. */
unsigned   comp_scope_index_gen(void);
/* An alias or a class's parent changed: drops what the chain lookups memoized. */
void       comp_class_shape_changed(void);
/* ... and how many times it has: a memo over the chain's answers stamps it. */
unsigned   comp_class_shape_gen(void);
/* What a method lookup's answer rests on, as the lookup memo checks it: 0 while no answer can be kept */
#define COMP_LOOKUP_STAMP 11
int        comp_lookup_stamp(const Compiler *c, unsigned out[COMP_LOOKUP_STAMP]);
unsigned   comp_locals_gen(void);
unsigned   comp_ivar_gen(void);
int        comp_scope_moving(void);   /* a scope is moved for an instance_exec block right now */
/* Find the class (singleton) method scope for class_id + name, or -1 (no chain). */
int        comp_cmethod_in_class(Compiler *c, int class_id, const char *name);
/* Find the class (singleton) method scope, walking the superclass chain. */
int        comp_cmethod_in_chain(Compiler *c, int class_id, const char *name, int *def_class);
int        allocate_super_reaches_class(Compiler *c, int id);   /* a super in an own allocate that reaches Class#allocate */
int        class_any_cmethod_eqq(Compiler *c, int host, int op, int ci);
int        eqq_takes_one(Compiler *c, int mi);
int        eqq_takes_one_packed(Compiler *c, int mi);
LocalVar  *cmethod_eqq_value_local(Compiler *c, int mi);
int        class_own_cmethod_eqq(Compiler *c, int host, int op, int ci);
int        class_eqq_answers_value(Compiler *c);
/* The IO family: File, IO and the socket classes share the IO handle type.
   io_family_class: class k is a top-level reopening of one of them. */
int        io_family_name(const char *n);
int        io_family_class(Compiler *c, int k);
/* The reopened IO-family class whose method `name` a typed IO calls, or -1. */
int        io_reopen_class(Compiler *c, int id, const char *name);
const int *io_family_classes(Compiler *c, int *n); /* borrowed, class order */
int        io_family_descends(Compiler *c, int k, int owner);
const char *io_super_name(const char *k);
/* Like comp_method_in_class but walks the superclass chain. On success,
   *def_class (if non-NULL) is set to the class that defines the method. */
int        comp_method_in_chain(Compiler *c, int class_id, const char *name, int *def_class);
/* Unified instance-side method + attribute chain lookup (for call_plan.c's
   ct_member): resolves the name's memo slot once, ranks an attribute reader
   (writer_base == NULL) or writer (writer_base != NULL) against an explicit
   method (more-derived wins, same-class tie goes to the method), sets
   *is_attr = 1 (if non-NULL) and returns -1 when the attribute wins, else
   returns the method scope index (or -1). */
int        comp_member_in_chain(Compiler *c, int class_id, const char *name, const char *writer_base, int *def_class, int *is_attr);
/* ...the method a receiverless call in an instance of class_id reaches:
   as comp_method_in_chain, with a module's module functions among its
   instance methods (each is the module's private instance method, and the
   later of it and an instance def of the name answers) */
int        comp_self_method_in_chain(Compiler *c, int class_id, const char *name, int *def_class);
/* The method version recorded at def node def_node: the scope of that def
   named name on class_id's superclass chain (class side when is_cm; a
   top-level method when class_id < 0), the nearest class's when copies
   share the node, under another name when an alias that captured the def
   renamed its scope; *def_class (when asked) the class that holds it. -1
   when no scope there has that def node. */
int        comp_method_version(Compiler *c, int class_id, const char *name, int is_cm, int def_node, int *def_class);
/* the entries' build asks its calls (Compiler.ver_asking) from on to off */
void       comp_ver_asking(Compiler *c, int on);
/* ...the class's own body at def node def_node that a later prepend's copy
   shadows (`__prep <n> m`, SHADOW_PREP), which comp_method_version leaves
   out (a call of the name reaches it through the copy), on class_id's
   superclass chain; -1 for none */
int        comp_shadowed_body(Compiler *c, int class_id, int is_cm, int def_node, int *def_class);
/* The classes whose chain answers (name, is_cm) -- comp_method_in_chain's
   or comp_cmethod_in_chain's -- ascending, two ints per class (the class,
   the scope its chain finds), *n their count. NULL with *n -1 while the
   chain memo cannot be trusted (the index unfrozen, a scope moved): the
   caller then asks class by class. A pass asking whether any class's
   method of a name answers so-and-so walked every class and hashed the
   name for each; at every boxed comparison site, every round, that was a
   third of a Rails program's re-narrow round (1,299 classes). */
const int *comp_name_responders(Compiler *c, const char *name, int is_cm, int *n);
const int *comp_name_responders_nodep(Compiler *c, const char *name, int is_cm, int *n);
/* The scopes class cls owns (the top-level ones for -1), in scope order, malloc'd, *n of them. The walks that asked
   every scope of the program for each class read the class's own list while the scope index is frozen. */
int *comp_class_scopes(Compiler *c, int cls, int *n);
void name_owners_free(Compiler *c);
/* Whether some class's chain answers `name` with a reader
   (comp_reader_in_chain), kept per name while the reader and alias tables
   and the class shape stand still. A retargeted send on a boxed receiver
   asked it class by class at every resolution of its plan. */
int        comp_name_reader_any(Compiler *c, const char *name);
/* The classes whose own chain hop defines a reader of `name` (the ones
   comp_reader_in_chain answers with def_class the class itself), ascending,
   *n of them; kept as comp_name_reader_any's answers are. The class walk
   asks it for every argument-less call on a receiver that can be anything,
   at every solve. */
const int *comp_name_reader_owners(Compiler *c, const char *name, int *n);
/* Does some class answer `name` with argc arguments as an arm of a poly
   dispatch: a def or a native binding (comp_poly_arm_defines_n), or, of a
   class that is not native, a reader? The one scan the poly arm gates
   (inference's and the emitters') ask. */
int        comp_poly_arm_reader_any(Compiler *c, const char *name, int argc);
/* Does any class's chain answer `name` (on the class side when is_cm)?
   comp_name_responders' count, asked where the list cannot be built too: the
   candidate owner of "is the name defined by a class of the program". */
int        comp_name_answered(Compiler *c, const char *name, int is_cm);
/* Does any class or module of the program answer `name` on either side: an
   instance method or a singleton one (a def self.x, class << self,
   module_function, define_singleton_method, extend), an attribute (a
   singleton one too: class << self; attr_reader), or a native class's binding? */
int        comp_name_answered_any_side(Compiler *c, const char *name);
/* The scope class cls's chain finds for `name` as one of the name's
   responders, or -1 where it is not one: its class side with CT_CMETHOD, its
   own table only with CT_OWN (an override), the top-level functions for
   cls < 0. No record is asked: a candidate, not what one call runs. */
int        comp_name_responder(Compiler *c, int cls, const char *name, unsigned side);
/* Does any class's chain answer an attribute writer of base? */
int        comp_name_writer_any(Compiler *c, const char *base);
int        send_def_just_supers(Compiler *c, int mi);          /* analyze_desugar.c */
int        reduce_sym_split_by_owner(Compiler *c, int id, const char *nm);   /* analyze_desugar.c */
int        send_family_defined_anywhere(Compiler *c, const char *name);   /* analyze_desugar.c */
/* Array subclasses (#7449, ClassInfo.ary_root): the root of class cid's
   Array chain or -1; the same for an object type (-1 for any other type);
   the kind of the Array the chain's instances embed, TY_POLY_ARRAY once the
   inference is past its optimistic stage with no element seen. */
int        comp_ary_root(Compiler *c, int cid);
int        comp_ary_is_array_proper(Compiler *c, int cid);
int        comp_ty_ary_root(Compiler *c, TyKind t);
int        comp_ty_arysub_array(Compiler *c, TyKind t);
/* Which of a method's visibilities make a String subclass answer it as its own: an
   explicit call reaches the public ones, an implicit conversion (to_ary) any */
typedef enum { STROWN_PUBLIC, STROWN_ANY } StrOwnVis;
const int *comp_strsub_own_classes(Compiler *c, const char *name, StrOwnVis vis, int *n);
const int *comp_bsub_own_classes(Compiler *c, const char *name, int *n);   /* the Array, Hash or String subclasses whose instances answer name with their own method or reader */
TyKind     comp_ary_kind(Compiler *c, int cid);
/* Whether Array answers a call named n on an instance of Array subclass
   cid: no method, reader or writer of the class chain takes the name, it
   asks nothing about the object itself, and Array has it. */
int        comp_arysub_name_is_array(Compiler *c, int id, int cid, const char *n);
/* Call `id` on rt (an Array subclass instance) is Array's, answered as the
   embedded Array's kind *kind; what Array answers, as the builtin-op rows
   say (bop_answers_self: BOPF_SELF, BOPF_SELF_OR_NIL, BOPF_SELF_EXACT...);
   whether that answer is the receiver itself (BOPF_SELF, or
   BOPF_SELF_OR_NIL where it can be nil); and whether the call reads an
   Array argument as an Array (BOPF_ARGS_BUILTIN). */
int        comp_arysub_call(Compiler *c, int id, TyKind rt, TyKind *kind);
int        comp_arysub_answer(Compiler *c, int id, int hash);
int        comp_arysub_self_result(Compiler *c, int id, int hash);
int        comp_arysub_args_viewed(Compiler *c, int id, TyKind rt, const char *n);
int        comp_arysub_kernel_array(Compiler *c, int id);
int        comp_array_method_name(const char *n);
/* the class chain of cid embeds a Hash, not an Array */
int        comp_ary_is_hash(Compiler *c, int cid);
int        comp_strsub_encode_builtin(Compiler *c);
int        comp_ary_is_str(Compiler *c, int cid);
int        comp_ary_is_time(Compiler *c, int cid);
int        comp_ary_is_range(Compiler *c, int cid);
int        comp_ty_is_rangesub(Compiler *c, TyKind t);
int        comp_rangesub_args_viewed(Compiler *c, int id, TyKind rt);
int        comp_ty_is_timesub(Compiler *c, TyKind t);
int        comp_timesub_copy_name(Compiler *c, const char *n);
int        comp_arysub_emb(Compiler *c, int cid);
int        comp_arysub_builtin(Compiler *c, int cid);
/* a name the builtin cid's chain embeds answers (comp_array_method_name, or Hash's) */
int        comp_arysub_builtin_name(Compiler *c, int id, int cid, const char *n);
int        comp_arysub_reopen(Compiler *c, int cid);
int        comp_builtin_kind_reopen_mi(Compiler *c, int id, TyKind t, const char *name);
int        comp_number_op_reopened(Compiler *c, int id, TyKind t, const char *op);
int        comp_yield_chain_reopened(Compiler *c, int call);
/* Record method `name`'s visibility on a class (overwrite-or-append). */
void       comp_method_vis_set(ClassInfo *ci, const char *name, int kind);
/* Record class method `name`'s visibility on a class (overwrite-or-append). */
void       comp_cmethod_vis_set(ClassInfo *ci, const char *name, int kind);
/* The same for a class method an `extend` copies in; a later extend overwrites. */
void       comp_cmethod_extend_vis_set(ClassInfo *ci, const char *name, int kind);
/* Visibility of class method `name` up class_id's superclass chain; the
   declaring class goes to *at. SP_VIS_PUBLIC when none records it. */
int        comp_cmethod_vis_declared(Compiler *c, int class_id, const char *name, int *at);
/* Visibility of `name` declared directly on this class (SP_VIS_PUBLIC if none). */
int        comp_method_vis(ClassInfo *ci, const char *name);
/* The visibility of the instance method module_function leaves in module mod: private, or what a word after it gives
   (`module_function :f; public :f`) */
int comp_modfn_inst_vis(ClassInfo *mod, const char *name);
/* Visibility of `name` as resolved up class_id's ancestor chain: the first
   class with an explicit entry wins (a subclass may re-`public` an inherited
   private method), defaulting to SP_VIS_PUBLIC when none records it. */
int        comp_method_vis_in_chain(Compiler *c, int class_id, const char *name);
/* --ext-class (analyze_util.c): whether class_id is one the list names
   (or the list is `all`) and has instances a host can hold, and whether
   scope si is a public instance method its chain answers that a host can
   call by name through the exported method table (fixed positional
   parameters whose types and whose result cross the boundary). */
int        ext_class_exported(Compiler *c, int class_id);
int        ext_class_of_program(Compiler *c, int class_id);   /* a class the program itself opens, listed or not */
/* The classes ext_class_exported can export that one name of the list,
   item, names: their count, with the first two in *a and *b (-1 for none) */
int        ext_item_classes(Compiler *c, const char *item, int *a, int *b);
int        ext_method_exported(Compiler *c, int class_id, int si, int typed);
int        ext_scope_host_callable(Compiler *c, int si);
int        ext_class_def_wanted(Compiler *c, const char *key);
int        ext_mixin_def_wanted(Compiler *c, int def);
int        ext_def_in_builtins(const NodeTable *nt, int d);
const char *ext_fwd_orig(const char *name, int *nfixed, int *rest, int *block);
int ext_fwd_kw(const char *name);
int        ext_fwd_callee(Compiler *c, int class_id, int si, int *is_new);
LocalVar  *ext_fwd_param_of(Compiler *c, int class_id, int si, int p);
LocalVar  *ext_fwd_param_slot(Compiler *c, int class_id, int si, int p);
int        ext_param_ty_checked(TyKind t);
int        ext_ivar_read_unset(Compiler *c, int ci, int i);
int ivar_never_set_in(Compiler *c, const char *name, int cls);   /* every read of the ivar in cls's methods is nil */
void       ext_unset_ivar_note(Compiler *c, int cls, const char *nm);
int        comp_method_vis_declared(Compiler *c, int class_id, const char *name, int *at);
/* Is method mi (the one the plan answered for a call, -1 for none) an
   instance_eval/exec trampoline (def m(args,&b); instance_eval/exec(args,&b); end)?
   Returns 1 (eval) / 2 (exec) / 0. */
int        comp_trampoline_kind(Compiler *c, int mi);
/* Return the constant-ref receiver node of a bare, blockless singleton-reader
   call (`Const.reader`), or -1 if `call_id` does not have that shape. */
static inline int comp_sg_reader_call_recv(const NodeTable *nt, int call_id) {
  if (call_id < 0 || nt_kind(nt, call_id) != NK_CallNode) return -1;
  if (nt_ref(nt, call_id, "block") >= 0 || nt_ref(nt, call_id, "arguments") >= 0) return -1;
  int recv = nt_ref(nt, call_id, "receiver");
  return (recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv))) ? recv : -1;
}
/* The distinct constant classes written to a singleton reader, in source
   order. Zero if the set is unknown or empty. The caller frees *out. */
int        comp_sg_reader_candidates(Compiler *c, int call_id, int **out);
int        comp_is_nested_int_array_literal(Compiler *c, int node); /* `[[ints],...]` literal */
/* One class that may answer a poly-dispatched `name`: a user class with the
   method (`mi`) or a reader (`rdcls`, the class holding the attr), or a native
   class (`native`, arity checked by the consumer). See comp_poly_candidates. */
/* The classes node's value can hold, or NULL for every class (a node the
   pass did not see, a value it cannot bound). A class the set leaves out
   is one no instance of which reaches the node (analyze_cls.c, #8530). */
const ClsSet *cls_fact_node(Compiler *c, int node);
/* Class facts for a 3-argument forwarded `(pos, *rest, **kw)` call whose
   receiver resolves to a finite set of named program classes, or NULL. */
const ClsSet *forwarded_record_new_classes(Compiler *c, int recv, const int *argv, int argc, int *rest_out);
/* 1 when `rc` positively identifies named Struct/Data class `ci` at call `id`. */
int cls_fact_names_record_class(Compiler *c, const ClsSet *rc, int id, int ci);
/* May the value of node be the Enumerator Class object: a set that names
   it (ec), one of any builtin class's Class object, or no bound at all */
int cls_fact_may_be_enum_class(Compiler *c, int node);
/* ...or any builtin's Class object */
int cls_fact_may_be_builtin_class(Compiler *c, int node);
/* May the value at `node` be an instance of builtin class `core` (CORE_*; -1
   for a class the core table does not list) or of a builtin class below it?
   1 when the facts cannot say: no fact (a node made after the pass), every
   class, a NilClass (nil is the nil fact's), or a builtin part holding a
   class the tables give no ancestry for. A program class below it is the
   class set's (cls_set_has), not this. */
int cls_fact_may_hold_builtin(Compiler *c, int node, int core);
/* May the value at `node` be an instance of any builtin class, so that a
   builtin's method may answer a call on it: a container or a Proc (bv), an
   OpenStruct, a builtin's Class object (bc: `Hash.new(a)` keeps `a`), any
   class of the builtin part, or a class of the program that stands for a
   builtin (a reopened one). 1 when the facts cannot say, as
   cls_fact_may_hold_builtin. A Class object of the program's is not one:
   its builtin `new` hands the arguments to the program's initialize. */
int cls_fact_may_hold_any_builtin(Compiler *c, int node);
void cplan_send_owners_free(Compiler *c);   /* call_plan.c: the memo of the builtin classes that answer a send's name */
void cplan_root_ahead_free(Compiler *c);   /* call_plan.c: the memo of the classes a builtin answers a name for ahead of Object's */
void attr_call_index_free(Compiler *c);   /* analyze_pass.c: the index of the writer calls by receiver class */
void ivar_walk_memo_free(Compiler *c);   /* analyze_pass.c: the source walk's answers per class ivar */
void container_memo_free(Compiler *c);   /* analyze_pass.c: container_literals' kept answers */
void an_psb_idx_free(Compiler *c);       /* analyze.c: psb_collect's cached indexes */
void slot_write_index_free(Compiler *c);   /* analyze_pass.c: each named slot's writes */
void cplan_memo_free(Compiler *c);   /* call_plan.c: the plans kept per node and the storage the plans handed out point into */
/* Is class k one the fact bounds: a class the program defines, whose
   instances the pass follows from their construction? A reopened builtin's,
   a native class's and a module's are not. */
int cls_fact_bounded(Compiler *c, int k);
/* Does the fact rule class k out as the class of recv's value: the set is
   known, k is bounded, and k is not in it? A call on recv then never
   reaches k's method, so the binding and the dispatch may leave it out. */
int cls_fact_excludes(Compiler *c, int recv, int k);
/* ...and for a test that binds no method: a value only builtins reach
   (`Encoding::UTF_8`), or none does, is ruled out too, where
   cls_fact_excludes keeps every class for the call's binding */
int cls_fact_never_holds(Compiler *c, int node, int k);
/* ...or, for a native class (a package's native_struct, whose instances the
   pass follows from their native_new and their bindings' answers), the set
   is known and does not name it. Its native_methods hand an instance back
   only as their receiver (`:self`) or through the runtime's holder (`:any`),
   both with its class, so a builtin's answer, however wide, holds none. (A
   native_func's answer is read as a builtin whatever its spec, a package's
   own `:any` one too; none hands back a native class's instance.) */
int cls_fact_excludes_instance(Compiler *c, int recv, int k);
/* ...and as a Class object: may recv's value not be class k itself (a
   `new` on it then builds no k)? */
int cls_fact_excludes_class_value(Compiler *c, int recv, int k);
/* May the receiver recv of call hold class k of the program's, and has k a class method, or an accessor of
   `class << self`, of the name? */
int send_class_owns(Compiler *c, int call, int recv, int k, const char *name);
/* ...for every class of the program's recv may hold: 0 none has, 1 some, 2 all */
int send_classes_own(Compiler *c, int call, int recv, const char *name);
/* (analyze_pass.c) Does call `id`'s receiver -- not self, not a constant --
   have a class fact that holds no Class object of a class or module that
   answers class method `nm` (comp_cmethod_candidates_at is empty)? Its call
   then reaches an instance's method of the name, never a class's. */
int cr_recv_holds_no_answering_class(Compiler *c, int id, const char *nm);
/* (analyze_pass.c) Is call `id` no sign that its receiver holds a class? One
   typed as an instance of a class of the program's (`c.column` where
   `c.is_a?(Order)`) holds none. Of one the class facts saw and learned
   nothing of (cls_fact_unbounded: the parameter of a block the program
   stores and calls later) the call lists every method of its name, a
   class's too, which says nothing. A receiver a pass copied after the facts
   is asked of as the one it is a copy of. */
int cr_recv_unknown(Compiler *c, int id);
/* Does a call of argc positional arguments (-1: not known) raise ArgumentError before the body of mi runs? */
int cr_miscalls(Compiler *c, int mi, int argc);
/* May node's value be an OpenStruct (an OpenStruct.new reaches it, or the
   walk has no answer for it), in a program that requires "ostruct"? */
int cls_fact_may_ostruct(Compiler *c, int node);
/* the fact's own index for recv's set, which names the set uniquely: 0 or -1
   for every class (nothing to filter by) */
int cls_fact_idx(Compiler *c, int node);
/* node, made after the pass, holds the value node `as` holds (a desugar's
   read of a temporary it stored as into): it takes as's fact */
void cls_fact_same(Compiler *c, int node, int as);
/* Does node's fact say nothing of its classes: every class, or the closed
   world's value from anywhere (every class, Class object and builtin)? */
int cls_fact_unbounded(Compiler *c, int node);
/* The class a slot holding objects of classes a and b is typed: the nearest
   class both descend from, as a declaration `# @rbs @x: Base` would type
   it; -1 (the slot stays boxed) when there is none, when a class on either
   chain is not a plain object class, or when an object of a class below
   the join may run what a held base's call does not (a runtime protocol
   it defines, a case/in pattern's deconstruct among them; a method of
   that class answered at the join only by Object, Kernel, BasicObject or
   a builtin module the join's chain mixes in; a def overriding the
   chain's attr form with other parameters; an undef, a mixin), or the
   program reaches objects by reflection */
int cls_fact_join(Compiler *c, int a, int b);
/* ...of the objects put into one Array, whose reads the facts do not follow:
   no node's fact need hold both classes. Each node typed as the join is
   checked once inference has settled (cls_fact_join_verify), as a joined
   value's is, and a use the join does not hold leaves the Array boxed. */
int cls_fact_join_elems(Compiler *c, int a, int b);
/* The parent classes a and b were joined at so, still standing; -1 for none. */
int cls_fact_joined_elems(const Compiler *c, int a, int b);
/* The nearest class at or above every class of cls[0..n): two or more
   classes of the program, each a plain object class on a plain chain (no
   module, Struct, Data, native or value class, reopened builtin or
   exception class on it). -1 when there is none or a class is not such a
   class. A declared union of them (`# @rbs @x: A | B`) leaves the slot to
   inference, which joins it there when its uses allow (cls_fact_join). */
int cls_family_base(Compiler *c, const int *cls, int n);
/* Once inference has settled: each node typed as a class a join allowed,
   whose class fact does not show it (an element read back out of an Array,
   what a block takes from one: the facts hold the classes beside the
   builtins'), is checked as cls_fact_join's walk checks a joined value;
   a use the join does not hold denies it. 1 when a join was denied (the
   fixpoint then runs again, the slots it typed widening to a box). A write
   whose value or container is still typed as a box there is held, as the
   re-narrow may settle it. */
int cls_fact_join_verify(Compiler *c);
/* After the re-narrow: the writes cls_fact_join_verify held, asked on the
   settled types. 1 when a join was denied (the fixpoint runs again). */
int cls_fact_join_settle(Compiler *c);

typedef struct { int cls; int mi; int rdcls; int native; } PolyCand;
const PolyCand *comp_poly_candidates(Compiler *c, const char *name, int *n);
/* the same for the call `id`, less the classes its receiver never holds
   (cls_fact_excludes, #8530): what its arms are counted, typed and emitted from */
const PolyCand *comp_poly_candidates_at(Compiler *c, int id, const char *name, int *n);
void comp_poly_candidates_reset(void);
/* The classes answering class method `name` through their chain, ascending,
   each with the scope comp_cmethod_in_chain gives (`cls`, `mi`; the other
   fields unused). Memoized under the same stamps as comp_poly_candidates. */
const PolyCand *comp_cmethod_candidates(Compiler *c, const char *name, int *n);
/* True if any class or module defines class method `name`. */
static inline int comp_cmethod_defined(Compiler *c, const char *name) {
  int n = 0;
  comp_cmethod_candidates(c, name, &n);
  return n > 0;
}
/* The same for the call `id`, less the classes/modules its receiver never
   holds as a class value (cls_fact_excludes_class_value). */
const PolyCand *comp_cmethod_candidates_at(Compiler *c, int id, const char *name, int *n);
/* Has the program a method or an attribute of call id's name, but none that an object or a class the receiver may hold
   has (comp_poly_candidates_at, comp_cmethod_candidates_at)? No where closed(c, id, name) says the builtin of the
   name may not be the answer all the same. */
int comp_facts_leave_name(Compiler *c, int id, int (*row)(const char *), int (*closed)(Compiler *, int, const char *));
/* Can class `k`'s class object be a value: held by a variable, a box or a
   container, so that a call on a receiver of no fixed class may reach its
   class methods? Not when the program only ever names it to call it, define
   it or test against it (see compiler.c). */
int comp_class_may_be_value(Compiler *c, int k);
/* Every proper descendant of class `cid`, ascending; fixed once classes are
   collected. See comp_descendants. */
const int *comp_descendants(Compiler *c, int cid, int *n);
void comp_descendants_reset(void);
/* Can no class inherit from class `cid`: no descendant, and not a reopened
   builtin class, whose subclasses the parent links do not show. */
int comp_class_is_leaf(Compiler *c, int cid);
int cv_reopen_builtin_id(Compiler *c, int k);   /* the builtin id of reopened builtin k's values' class, 0 for none */
int comp_reopens_cv_builtin(Compiler *c);   /* some reopened builtin's class value is named by its index */
int cv_builtin_class_index(Compiler *c, const char *name);   /* the class index naming builtin `name`'s class value, -1 for none */
int cv_builtin_class_id(Compiler *c, const char *name);   /* the id builtin `name`'s class value carries */
int comp_cv_arm_class(Compiler *c, int k);   /* does a class-value switch give class k an arm */
int comp_class_builds_by_aref(Compiler *c, int k);   /* does `K[..]` build an instance of k */
/* Walk the chain for an attr reader/writer; returns 1 and the owning class. */
int        comp_reader_in_chain(Compiler *c, int class_id, const char *name, int *def_class);
int        comp_writer_in_chain(Compiler *c, int class_id, const char *name, int *def_class);
/* A strict subclass answers `name` (a method or a reader in its chain). */
int        comp_subclass_answers(Compiler *c, int class_id, const char *name);
int        comp_chain_builtin_answers(Compiler *c, int cid, const char *name);   /* a builtin answers name with a receiver on cid's chain (its builtin root and above, Kernel's public methods, a builtin module); not a private one; an unknown root answers */
/* ...one that may have instances (ctor_reachable): a class the dispatch on a receiver's class gives an arm */
int        comp_built_subclass_answers(Compiler *c, int class_id, const char *name);
void       comp_add_reader(ClassInfo *ci, const char *name);
void       comp_add_writer(ClassInfo *ci, const char *name);
int        comp_is_reader(ClassInfo *ci, const char *name);
void       comp_add_own_reader(ClassInfo *ci, const char *name);
int        comp_is_own_reader(ClassInfo *ci, const char *name);
/* Whether a call named `name` on an instance of class cid, which has an
   #each, is Enumerable's: no method or reader of the program's comes before
   Enumerable in Ruby's lookup order. 0 when the program's answers first. */
/* id: the call whose name is asked of cid (-1: none) */
/* A call's mark enum_ver_arm: behind a test of the versions of its name (cplan_enum_version_guard), the call the
   program's method answers, or Enumerable's, on an object of the one class the test was made for (a receiver typed
   anew asks again) */
enum { EVA_OWN = 1, EVA_ENUM };
#define EVA_MARK(arm, cls) ((arm) + 3 * ((cls) + 1))
int         comp_enum_ver_arm(const NodeTable *nt, int id, int cls);   /* the EVA_* of call id for class cls, else 0 */
int        comp_enum_answers_first(Compiler *c, int id, int cid, const char *name);
int        comp_comparable_answers_first(Compiler *c, int id, int cid, const char *name);
/* Does call id of `name`, a method an instance of class cid has from Enumerable or Comparable, raise by the word that
   makes it private or protected there? */
int        comp_mixin_call_refused(Compiler *c, int id, int cid, const char *name);
/* Does call id, of any name, run before the class includes the Enumerable or Comparable that would give an instance of
   class cid its `name`, and nothing else gives it one there? */
int        comp_mixin_call_missing(Compiler *c, int id, int cid, const char *name);
/* ...asked at node id, of any kind (a splat, which calls to_a) */
int        comp_mixin_name_missing(Compiler *c, int id, int cid, const char *name);
/* Is `name` one of Comparable's methods that class cid's lookup finds in Comparable ahead of the program's method
   (`Kid < Base`, Kid includes Comparable, Base defines `<`)? By the include order alone, with no question of
   call_target, which asks it. 0 where a method of the class or of a module it includes later comes first, where the
   includes do not tell (cmp_unplaced), where every class has Comparable (Object includes it), where the class closes
   the name itself (`private :clamp`), and for a receiverless call, whose Comparable method (`clamp(a, b)` in the
   class's own method) no route of the compiler answers. */
int        comp_comparable_precedes(Compiler *c, int id, int cid, const char *name);
/* Does class cid, or one between it and the class that brings Comparable, close Comparable's method `name`? 0: no, or
   by a word that a call may run ahead of (a reopening's); else 1 + the visibility its word gives it,
   1 + SP_VIS_PUBLIC for an undef */
int        comp_comparable_closed(Compiler *c, int cid, const char *name);
int        comp_comparable_reaches(Compiler *c, int cid);
int        comp_enum_reaches(Compiler *c, int cid);   /* Enumerable among its ancestors */
int        struct_walks_own_each(Compiler *c, int k);   /* do Enumerable's methods on an object of class k walk an #each the program writes, k a Struct? */
int        struct_each_hand_written(Compiler *c, int ci);   /* is Struct class ci's #each one the program writes, that does not yield the members? */
int        comp_enum_prepended(Compiler *c, int cid);   /* Enumerable prepended by it or a superclass */
int        comp_cycle_asks_size(Compiler *c, int id, int typed);   /* a blockless cycle that may ask an object's own size */
int        comp_product_asks_size(Compiler *c, int id, int typed);   /* a product over an object that may have a size */
int        comp_cycle_object(Compiler *c, int recv);   /* the program object a cycle's receiver walks, or -1 */
/* The one write of constant `name` in the program (a ConstantWriteNode), or -1 where it is written
   never or more than once: an alias (`Impl = ::Hash`, `Impl = Base`) is followed through it. */
int        const_single_write(Compiler *c, const char *name);   /* analyze_scope.c */
int        is_builtin_reopen(const char *name);
int        class_is_builtin_reopen(Compiler *c, int ci);
int        class_is_exc_subclass(Compiler *c, int ci);
const char *class_ruby_name(Compiler *c, int ci);
int        class_chain_root(Compiler *c, int cid);
int        class_builtin_superclass(Compiler *c, int i);
const char *class_builtin_superclass_name(Compiler *c, int i);
int        class_builtin_parent(Compiler *c, int cid);
int        class_is_comparable(Compiler *c, int cid);
int        class_struct_kind(Compiler *c, int cid);
/* By class id, whether an exception of the class runs a method_missing of the program's for a name it lacks, and in
   *other that of an exception none of the program's classes is above; *yields where such a hook yields. NULL where none
   does. The caller frees it. (analyze_desugar.c) */
unsigned char *exc_hooked_classes(Compiler *c, int *other, int *yields);
#define EXC_HOOKED_CALL "__sp_exc_hooked?"   /* the call a desugar writes to ask it of a value */
int        comp_plain_class(Compiler *c, int cid);    /* only Object's and Kernel's builtin methods behind the class: no core class or core module among its ancestors */
int        comp_chain_includes_core(Compiler *c, int cid, const char *mod);   /* builtin module mod is among the class's ancestors */
int        comp_const_path_on_math(Compiler *c, int par_id);   /* a path's parent is Math or a program class that includes it */
TyKind     builtin_scoped_const_type(Compiler *c, int par_id, const char *par_nm, const char *nm);   /* analyze_infer.c: Float::INFINITY, Process::WNOHANG; TY_UNKNOWN for none */
const char *bca_binds(const NodeTable *nt, int id);   /* analyze_const.c: the constant a node binds, or NULL */
int bca_hides_binding(const NodeTable *nt, int id);   /* ...and may a call bind one the text does not show? */
const char *builtin_const_owner_at(int i);   /* analyze_infer.c: the builtins builtin_owners_of_const asks; NULL past the last */
int        builtin_owner_named(const char *n);   /* is n one of builtin_const_owner_at's */
int        builtin_io_const_own_name(Compiler *c, const char *rn, const char *nm);   /* builtin_io_const_own by the receiver's name */
/* Does path ID read the builtin's IO::SEEK_DATA, SEEK_HOLE or File::Separator, whatever constant of the name an included
   module or the top level has? */
int        io_const_path_kept(Compiler *c, int id);
int const_path_on_builtin_own(Compiler *c, int id);   /* is the path a builtin's own constant (Float::DIG), ahead of its modules' */
TyKind const_class_builtin_type(Compiler *c, int k, const char *nm);   /* the type of the constant NM class K's builtin owns, TY_UNKNOWN for none */
const char *const_get_io_const(Compiler *c, int recv, const int *argv, int argc, const char *nm);   /* the class whose own constant it reads */
int        builtin_owners_of_const(Compiler *c, const char *nm, const char **owners, TyKind *tys, int max, TyKind *rt);   /* analyze_infer.c: the builtins whose own constant nm a Class value reads */
const char *local_static_builtin(Compiler *c, int node);   /* analyze_util.c: the builtin every write of a local assigns (`x = Float`), or NULL */
const char *builtin_scoped_const_name_at(int i);   /* the i-th name builtin_scoped_const_type knows, of any builtin; NULL past the last */
TyKind     const_path_maybe_builtin_type(Compiler *c, int par, const char *nm);   /* analyze_infer.c: the builtin constant's where the parent may be the builtin of its name */
int        builtin_io_par(Compiler *c, int par_id);   /* analyze_infer.c: the IO or File a constant reference has as its name is the builtin, -1 for the name alone */
int        const_get_own_arg(Compiler *c, int recv, const int *argv, int argc, const char *nm, int rk);   /* analyze_infer.c: const_get(name, false), and nil for a program class, IO and File */
int        builtin_io_const_own(Compiler *c, int recv, const char *nm);   /* analyze_infer.c: IO's SEEK_* and event masks, File's separators */
int        comp_chain_core_answers(Compiler *c, int cid, const char *name);   /* a builtin module the class or a superclass includes has the name ahead of Object */
int        comp_enum_behind(Compiler *c, int cid);    /* Enumerable's methods behind the class: Enumerable, or an Array, Struct or native ancestor */
int        core_method_vis(const char *cls, const char *m, int inherit, const char **owner);   /* builtin_names.c */
void       core_own_methods_each(const char *cls, size_t cl, void (*f)(void *, const char *, int), void *ud);   /* builtin_names.c */
void       core_own_methods_each_undef(const char *cls, size_t cl, void (*f)(void *, const char *, int), void *ud);   /* builtin_names.c */
const char *core_class_ancestors(const char *cls);   /* builtin_names.c */
const char *core_ancestor_step(const char *p, size_t *len);   /* builtin_names.c */
int        core_ancestry_contains(const char *ancestors, const char *name);   /* builtin_names.c */
int        core_vis_of_bit(int bit);   /* builtin_names.c: SP_VIS_* of a core_method_vis bit */
int        core_bit_of_vis(int vis);   /* ...and the bit of an SP_VIS_* */
int        core_enum_sub_own_vis(int i, const char *m);   /* builtin_names.c: the bit CRuby's own table of Enumerator's subclass i (ArithmeticSequence, Chain, Product) gives m, whatever the program reopens; 0 none, -1 undefined there */
int        core_method_undefined(const char *cls, const char *m);   /* builtin_names.c: does core class cls undefine an ancestor's m itself (Complex#round)? */
void       core_enum_subs_hide(int on);   /* builtin_names.c: hide the Enumerator subclasses' rows (a program that changes their methods) */
int        comp_is_writer(ClassInfo *ci, const char *name);
int        comp_any_class_accessor(Compiler *c, const char *name);   /* any class declares a reader or writer of the name */
int        name_is_plain_setter(const char *name);
int        call_is_setter_assign(const NodeTable *nt, int id);
int        proc_parameters_lambda_mode(const NodeTable *nt, int argc, const int *argv);
int        self_is_main(Compiler *c, int node);
int        self_is_main_raw(Compiler *c, int node);
int        self_class_body(Compiler *c, int node);
int        sclass_self_target(Compiler *c, int node);
int        attr_decl_call(Compiler *c, int id);
const char *dm_decl_call(Compiler *c, int id);
enum { VIS_DECL_NIL = 1, VIS_DECL_SYM, VIS_DECL_STR, VIS_DECL_ARRAY, VIS_DECL_SELF };
int        vis_decl_call(Compiler *c, int id);
int        vis_decl_class(Compiler *c, int id);   /* the class such a word acts on (a class body's, or a method body's word's), -1 for none */
const char *name_keep(const char *s, size_t len);   /* one kept copy of each spelling, any length */
const char *setter_base(const char *name);          /* "x=" -> "x", kept; NULL for no plain setter */
const char *ivar_name_of(const char *name);         /* "x" -> "@x", kept */
char      *name_dup(const char *name);
char      *setter_name_of(const char *attr);
/* NULL for a non-setter. Free the result if it differs from scratch. */
char      *setter_base_of(const char *name, char *scratch, size_t cap);
void       comp_add_undef(ClassInfo *ci, const char *name);
void       comp_add_module_undef(ClassInfo *ci, const char *name);
int        comp_module_undef_hides(Compiler *c, int cls, const char *name, int mi);
void       comp_add_remove(Compiler *c, ClassInfo *ci, const char *name);
int        comp_is_undeffed_in_chain(Compiler *c, int class_id, const char *name);
void       comp_add_sg_reader(ClassInfo *ci, const char *name);
void       comp_add_sg_writer(ClassInfo *ci, const char *name);
int        comp_is_sg_reader(ClassInfo *ci, const char *name);
int        comp_is_sg_writer(ClassInfo *ci, const char *name);
/* Does a call of a `class << self` accessor give a splat, whose count of arguments only the run tells
   (`self.class.items(*rest)`)? A writer's takes a lone one */
int        comp_sg_counts_at_run(const NodeTable *nt, const char *name, int argc, const int *argv);
void       comp_add_alias(ClassInfo *ci, const char *new_name, const char *old_name);
void       comp_add_alias_from(ClassInfo *ci, const char *new_name, const char *old_name, int from_cls);
void       comp_add_sg_civ(ClassInfo *ci, const char *name);
int        comp_is_sg_civ(ClassInfo *ci, const char *name);
void       comp_add_sg_inh(ClassInfo *ci, const char *name);
void       comp_add_sg_decl(ClassInfo *ci, const char *base, int writer, int node);
/* Prepend-chain helpers. */
void        comp_prep_chain_add(ClassInfo *ci, const char *from, const char *to);
const char *comp_prep_chain_target(Compiler *c, int class_id, const char *name);
/* The shadow a `super` in scope s reaches through the prep chain, or NULL. A
   class method's chain is keyed `self.<name>`, apart from the instance
   method of the same name. */
const char *comp_super_shadow(Compiler *c, const Scope *s);
void comp_cprep_chain_add(ClassInfo *ci, const char *from, const char *to);
/* The hidden copies (Scope.shadow): the name a new `__prep <n> <name>` copy of
   class ci's gets, set on the scope where the copy is made, carried by the
   clones, and read back as the name the program wrote. */
void comp_shadow_name(Compiler *c, int ci, const char *name, char *out, size_t size);
void comp_scope_set_shadow(Compiler *c, int si, int kind, const char *user);
/* Is a send, __send__ or public_send the method behind a guard's copies (Scope.super_behind) anywhere in the
   program? */
int comp_has_send_behind(const Compiler *c);
void comp_scope_copy_shadow(Compiler *c, int dst, int src, const char *suffix);
const char *comp_scope_user_name(const Scope *s);
const char *comp_scope_super_user_name(Compiler *c, const Scope *s);
/* Does guarded copy s stand under the name the program wrote until the
   entries are made (Scope.mixin_guarded)? Not a hidden include copy behind
   the class's own def, which only that def's super reaches */
static inline int comp_guard_named(const Scope *s) { return s->mixin_guarded && s->shadow != SHADOW_INC; }
/* Scope s now carries a name it may not have carried (a rename, a shadow
   user name): the unfrozen lookups' index of scopes by name enters it
   under it (smx, compiler.c). Every write of a scope's name calls it. */
void comp_scope_note_name(Compiler *c, int s);
/* Does method (or block) scope `m` say `**nil` (no keywords accepted)? */
int scope_refuses_keywords(Compiler *c, const Scope *m);
/* 1: refusals are collected per unit (always). */
int collect_mode(void);
/* The scopes whose user name (comp_scope_user_name) is name, ascending, *n of them in a list the caller frees
   (NULL for none): read from the scopes entered by name (smx), for a pass that asked every scope of the program
   its name per call. */
int *comp_scopes_user_named(Compiler *c, const char *name, int *n);
/* ...the same of the scopes whose own name (Scope.name) is name */
int *comp_scopes_named(Compiler *c, const char *name, int *n);
/* Does a scope (other than the program's scope 0) whose own name is name answer answers(c, s)? Read from the
   scopes entered by name (smx), for an asker that walked every scope of the program on each call. */
int comp_any_scope_named(Compiler *c, const char *name, int (*answers)(const Compiler *, int));
/* Has scope mi's method another body a call bound to it can reach: a scope other than mi (and the program's
   scope 0) of its name and side on its class, or on a class that descends from it (is_descendant)? Read from
   the scopes filed by name (smx), and by name and class where no class inherits from mi's. */
int comp_scope_has_other_body(Compiler *c, int mi);
/* The classes whose chain may answer `name` on side is_cm (0 the instance side, 1 the class side, 2 a receiverless
   call's: comp_method_in_chain, comp_cmethod_in_chain, comp_self_method_in_chain), ascending, *n of them in *out,
   which the caller frees: every class the lookup answers for is among them. 0, and no list, where the method
   memo cannot tell (the scope index is not frozen, or a class aliases the name): every class may. A pass that
   asks every class of the program about a name asks these alone. */
int comp_chain_classes(Compiler *c, const char *name, int is_cm, int **out, int *n);
/* The classes that may own or inherit a method, reader, or alias named `name`,
   ascending (caller frees *out). Returns 1 when NameOwners answered (*n may be
   0 with *out == NULL), 0 when the index is unavailable (caller scans all
   classes). Flags: NO_ALWAYS adds native classes and their subclasses, NO_DESC
   adds descendants of owners, NO_ANC adds ancestors of owners. */
enum { NO_ALWAYS = 1, NO_DESC = 2, NO_ANC = 4 };
int comp_name_owner_classes(Compiler *c, const char *name, unsigned flags, int **out, int *n);
/* 1 when some class owns a scope, attr_reader, or alias named `name` (or
   NameOwners is unavailable); 0 when no class owns `name`. */
int comp_name_has_any_owner(Compiler *c, const char *name);
int scope_is_initialize(const Scope *s);   /* is s compiled as a void initialize (codegen.c) */
int comp_scope_copied_away(Compiler *c, int s);
int comp_scope_may_run(Compiler *c, int s);
int comp_scope_only_miscalled(const Compiler *c, int s);
int comp_scope_only_sent(const Compiler *c, int s);
int comp_name_is_shadow_copy(Compiler *c, const char *name, int kind);
const char *comp_super_name(Compiler *c, int parent, const Scope *s);
const char *comp_def_ruby_name(const Compiler *c, int def_node);
const char *comp_scope_def_name(Compiler *c, const Scope *s);
/* The defining scope of a versioned capture, shared by a method and
   its copies. Zero for an ordinary capture. */
static inline int comp_capture_def_scope(const Compiler *c, int mi) {
  int dn = c->has_capture_definitions && mi >= 0 ? c->scopes[mi].def_node : -1;
  if (dn < 0) return 0;
  if (c->scopes[mi].shadow == SHADOW_INC) {
    int inc = nt_int(c->nt, dn, "capture_inc_scope", 0);
    if (inc) return inc;
  }
  return nt_int(c->nt, dn, "capture_def_scope", 0);
}
int comp_scope_pf_clone(Compiler *c, const Scope *s);   /* the proc-form clone s runs, or -1 */
void scope_param_shape(Compiler *c, Scope *m);
int opt_before_required(Compiler *c, Scope *m);
int arg_slot_for_param(Compiler *c, Scope *m, int idx, int argc);
int callee_has_kwarg(Compiler *c, Scope *m, const char *name);
int callee_param_is_declared_kwarg(Compiler *c, Scope *m, const char *name);
int rest_packable_arm(Compiler *c, Scope *s);
int cls_switch_rest_arm(Compiler *c, Scope *s);
int callee_declares_kwargs(Compiler *c, Scope *m);
int scope_proc_form_of(Compiler *c, int s);
int scope_uses_ivars(Compiler *c, int mi);
int an_dead_init_node(int id);     /* the value of a constant nothing reads, which is not built (analyze_reach.c) */
int an_dead_const_write(int id);   /* the write of one */
int cg_program_has_const_reflection(Compiler *c);   /* constants found by name or enumeration (analyze_util.c) */
int cg_expr_is_pure(Compiler *c, int id);   /* a value that is made and does nothing else (analyze_util.c) */
int cg_scope_unemitted(Compiler *c, int id);   /* node lies in a def scope that codegen does not emit (analyze_util.c) */
int cg_static_class_path_pure(Compiler *c, int p);   /* static, already-defined class/module path (analyze_util.c) */
const char *sp_re_literal_error(const char *src, int len, int flags);   /* re_lit_check.c */
/* Compile-time builtin/module class-match & ENV.delete block queries (analyze_util.c) */
int ty_matches_class(Compiler *c, TyKind t, const char *cn, int mod, int exact);
int ty_matches_class_plain(Compiler *c, TyKind t, const char *cn, int mod, int exact);
int builtin_reopen_includes_module(Compiler *c, int mod);
int module_on_class_object_path(Compiler *c, int mod, int object_own, int module_recv);
int class_is_builtin_module_reopen(Compiler *c, int cid);
int class_is_builtin_class_reopen(Compiler *c, int cid);
int env_delete_block_value(Compiler *c, int v);
int scope_written(Compiler *c, const Scope *s);   /* the C writes s out: reached, or a live proc-form clone (call_plan.c) */
int scope_entry_unwritten(Compiler *c, const Scope *s);   /* s is a version entry the C does not write (call_plan.c) */
int comp_super_is_class_new(Compiler *c, int id);
int comp_proc_call_redefined(Compiler *c);
int comp_proc_call_runs_itself(Compiler *c, int id, const char *name);
int comp_proc_method_redefined(Compiler *c, const char *name);   /* `call`, `[]` or `===` of Proc */
int comp_super_class_new_boxed(Compiler *c, int id);
int comp_new_receiver(Compiler *c, int k);
int comp_new_receivers(Compiler *c, int own);
int method_answers_receiver(Compiler *c, int mi);
int comp_super_parent(Compiler *c, int class_id, int is_cmethod); /* super in `self.new` is Class#new */
const char *comp_super_builtin_root(Compiler *c, int cid, int *self);   /* the builtin at the top of class cid's chain ("Array", "Struct", "Object"); *self: cid is that reopening */
const char *comp_builtin_owner(Compiler *c, int cid, const char *name);   /* the builtin class or module that method name of cid comes from below the program's own, or NULL */
const char *comp_super_bowner(Compiler *c, const Scope *s, const char *uname);   /* the builtin a super in instance method scope s reaches when no program method answers: the call plan's bowner */
const Scope *comp_super_site(Compiler *c, const Scope *s);   /* the method scope a super in s resolves as: its class starts the parent chain, its def names the method asked for; a copy of an alias (Scope.super_of) is the owner's, a version entry its farthest version's */
enum { SUPER_OBJ_SAME = 1, SUPER_OBJ_FALSE, SUPER_OBJ_FROZEN, SUPER_OBJ_SELF, SUPER_OBJ_ROW, SUPER_OBJ_HASH, SUPER_OBJ_DUP };
/* a super (node id) no program ancestor answers that reaches BasicObject's
   or Kernel's ==, equal?, eql?, !, nil?, frozen?, itself or
   respond_to_missing?: SUPER_OBJ_*,
   else 0 */
int comp_super_rest_respond_to_missing(Compiler *c, const Scope *s, const char *uname, int id);
int comp_super_object_builtin(Compiler *c, const Scope *s, const char *uname, int id);
/* A bare super's plain operands: the parameters of s's def it passes on, the
   requireds then the optionals, as parameter nodes into out (up to cap; out
   may be NULL), and their count; -1 where the def has a post, keyword or rest
   parameter (a block parameter is passed as the block, not counted); the one
   place comp_super_plain_argc and codegen read. */
int comp_zsuper_plain_params(Compiler *c, const Scope *s, int *out, int cap);
/* The plain argument count super id in s passes, or -1 for a splat, a keyword or a forwarded list (a bare super's:
   comp_zsuper_plain_params) */
int comp_super_plain_argc(Compiler *c, int id, const Scope *s);
/* The expression of super id's block argument (`super(o, &side)`) whose
   evaluation has an effect, or -1: none, or a read or literal, which has
   none. Where the method reached takes no block it runs for that effect. */
int comp_super_blockarg_effect(const NodeTable *nt, int id);
/* Kernel's builtin row (a non-internal BOP_KERNEL row, matched by the count of
   super id's plain operands) that owns uname: the answer of a super that
   reaches Kernel's method of that name (SUPER_OBJ_ROW). NULL for none. */
const BuiltinOp *comp_super_kernel_row(Compiler *c, const Scope *s, const char *uname, int id);
/* Resolve `name` through the class's (chain-aware) alias table to the
   underlying method/attr name. Returns `name` unchanged if not aliased. */
const char *comp_resolve_alias(Compiler *c, int class_id, const char *name);
const char *comp_resolve_cm_alias_at(Compiler *c, int class_id, const char *name, int *start_cls);
int comp_sg_writer_reached(Compiler *c, int k, const char *name, const char **base);
/* Does class d declare the `class << self` accessor `name` (`x`, or `x=`)
   itself, rather than inherit it? */
int comp_sg_accessor_own(Compiler *c, int d, const char *name);
/* The node of class d's own latest declaration of that accessor, or -1 */
int comp_sg_accessor_decl_node(Compiler *c, int d, const char *name);
void rewrite_builtin_cm_alias_call(Compiler *c, int id);   /* analyze.c */
const char *comp_resolve_cm_alias_ex(Compiler *c, int class_id, const char *name, int *builtin);
int comp_name_is_sg_alias_only(Compiler *c, int class_id, const char *name);
const char *comp_resolve_alias_ex(Compiler *c, int class_id, const char *name, int *start_cls, int *builtin);

/* Set by codegen while a block is spliced: answers the type the block being
   inlined RIGHT HERE gives a yield, which the node cache cannot hold (one
   YieldNode, one entry, many call sites -- #3784). Returns 0 when the node is
   not a yield in a spliced context. */
extern int (*sp_yield_site_type_hook)(const Compiler *c, int id, TyKind *out);
extern int g_scopes_settled;   /* analysis done: scope/class query caches may stay frozen */
extern const char *g_ext_init_name;   /* --ext-init: emit library init instead of main */
extern int g_debug;

/* Read-only backend emission context installed once when C codegen starts
   (prepare_program_emission). When the frontend runs standalone or under a
   non-C backend, every field is NULL and the sp_be_*() accessors return their
   safe inactive defaults, severing frontend link edges into codegen. */
typedef struct {
  const int *ie_class_id;
  const int *ie_nil_ivars;
  const int *ie_rself_on;
  const int *emitting_class_id;
  const int *class_body_id;
  const int *sn_skip;
  const int *cls_tag_skip;
  const int *yield_block_id;
  const char *const *yield_block_param_name;
  const char *const *yield_proc_ref;
  const TyKind *fn_ret_type;
  const int *tmp_counter;
  const int *gen_obj_struct_values;
  const int *gen_cls_answers;
  int (*view_slot_for)(int node);
  int (*view_type_top)(int node, TyKind *kind);
  int (*inline_splice_depth)(void);
  int (*dedit_site_reads_self)(Compiler *c, int id);
  int (*str_const_path_is_slot)(Compiler *c, int recv);
} SpBackendCtx;
extern SpBackendCtx g_backend;

static inline int sp_be_ie_class_id(void) { return g_backend.ie_class_id ? *g_backend.ie_class_id : -1; }
static inline int sp_be_ie_nil_ivars(void) { return g_backend.ie_nil_ivars ? *g_backend.ie_nil_ivars : 0; }
static inline int sp_be_ie_rself_on(void) { return g_backend.ie_rself_on ? *g_backend.ie_rself_on : 0; }
static inline int sp_be_emitting_class_id(void) { return g_backend.emitting_class_id ? *g_backend.emitting_class_id : -1; }
static inline int sp_be_class_body_id(void) { return g_backend.class_body_id ? *g_backend.class_body_id : -1; }
static inline int sp_be_sn_skip(void) { return g_backend.sn_skip ? *g_backend.sn_skip : -1; }
static inline int sp_be_cls_tag_skip(void) { return g_backend.cls_tag_skip ? *g_backend.cls_tag_skip : -1; }
static inline int sp_be_yield_block_id(void) { return g_backend.yield_block_id ? *g_backend.yield_block_id : -1; }
static inline const char *sp_be_yield_block_param_name(void) { return g_backend.yield_block_param_name ? *g_backend.yield_block_param_name : NULL; }
static inline const char *sp_be_yield_proc_ref(void) { return g_backend.yield_proc_ref ? *g_backend.yield_proc_ref : NULL; }
static inline TyKind sp_be_fn_ret_type(void) { return g_backend.fn_ret_type ? *g_backend.fn_ret_type : TY_UNKNOWN; }
static inline int sp_be_tmp(void) { return g_backend.tmp_counter ? *g_backend.tmp_counter : 0; }
static inline int sp_be_gen_obj_struct_values(void) { return g_backend.gen_obj_struct_values ? *g_backend.gen_obj_struct_values : 0; }
static inline int sp_be_gen_cls_answers(void) { return g_backend.gen_cls_answers ? *g_backend.gen_cls_answers : 0; }
static inline int sp_be_view_slot_for(int node) { return g_backend.view_slot_for ? g_backend.view_slot_for(node) : -1; }
static inline int sp_be_view_type_top(int node, TyKind *kind) { return g_backend.view_type_top && g_backend.view_type_top(node, kind); }
static inline int sp_be_inline_splice_depth(void) { return g_backend.inline_splice_depth ? g_backend.inline_splice_depth() : 0; }
static inline int sp_be_dedit_site_reads_self(Compiler *c, int id) { return g_backend.dedit_site_reads_self ? g_backend.dedit_site_reads_self(c, id) : 0; }

/* A node's type: see comp_ty_edits. The node's slots belong to its scope. */
static inline void comp_touch_node(Compiler *c, int id) {
  comp_touch_scope(id >= 0 && id < c->node_cap && c->nscope ? c->nscope[id] : -1);
}
/* Constructors and setter for TyRef: an ivar's or class variable's class,
   a local's scope, or the program (-1) for a global, constant, or ARGV. */
static inline TyRef ty_ref_lv(LocalVar *lv) { return (TyRef){ &lv->type, lv->owner }; }
static inline TyRef ty_ref_ivar(ClassInfo *ci, int iv) { return (TyRef){ &ci->ivar_types[iv], -(ci->idx + 2) }; }
static inline TyRef ty_ref_cvar(ClassInfo *ci, int cv) { return (TyRef){ &ci->cvar_types[cv], -(ci->idx + 2) }; }
static inline TyRef ty_ref_argv(Compiler *c) { return (TyRef){ &c->argv_type, -1 }; }
static inline TyKind ty_ref_set(TyRef r, TyKind t) {
  if (*r.ptr != t) { *(TyKind *)r.ptr = t; if (r.owner != COMP_REF_NONE) comp_touch_key(r.owner); }
  return t;
}
#ifdef SP_EMIT_TRACE
/* The trace build's analysis markers (src/emit_trace.c): a node's fact is
   about to be computed ('t' its type, 'n' its nil fact, 'k' its class set),
   one changed, and a class walk has left its sets. */
void emit_trace_ask(Compiler *c, int id, int kind, int round, const char *walk);
void emit_trace_fact(Compiler *c, int id, int kind, int was, int now);
void emit_trace_sets(Compiler *c, const char *walk);
#endif
/* node_cap bounds every per-node array. nt->count runs ahead of it between
   a node's append and comp_grow_node_arrays: a node there has no entry yet
   and reads as unset. */
static inline int comp_node_in(const Compiler *c, int id) { return id >= 0 && id < c->node_cap; }

/* The readers of the node facts. Each answers for any id (-1, one past the
   arrays) and for a Compiler with no arrays yet (node_cap 0) with the
   fact's unset value, so no caller tests the range or the allocation.

   A node's type has two readers, by meaning. comp_ntype (below) is the
   type HERE: at this site of a yield, with the String refinement, noted
   as a dependency of the inference that asks. comp_ntype_settled is the
   type the analysis settled for the node: the table's entry, one answer
   over every site of a yield. While the type fixpoint runs it is the
   answer so far, and while a type view is open over the node it is the
   view's. It is the one to read
    - for a decision the analysis takes and emission asks again, where the
      two must agree;
    - beside comp_ntype, to see whether the two differ;
    - in the yield-site hook and the String refinement, which compute
      comp_ntype from it;
    - for the table kept as a whole (saved and put back, recorded,
      digested);
    - for a stamp that tells when the type moved;
    - for a report of what the analysis concluded. */
#if !defined(SP_CODEGEN_TU) || defined(SP_CODEGEN_ALLOW_SETTLED)
static inline TyKind comp_ntype_settled(const Compiler *c, int id) {
  if (!comp_node_in(c, id)) return TY_UNKNOWN;
  return c->ntype_view[id].active ? c->ntype_view[id].type : c->ntype[id];
}
/* Whole-program settled type ignoring any active codegen view_push override. */
static inline TyKind comp_ntype_unviewed(const Compiler *c, int id) {
  return comp_node_in(c, id) ? c->ntype[id] : TY_UNKNOWN;
}
#endif
int view_nilnarrow_override(const Compiler *c, int id, TyKind *out);
static inline TyKind comp_nilnarrow_stored(const Compiler *c, int id) { return comp_node_in(c, id) ? c->nilnarrow[id] : TY_UNKNOWN; }
static inline TyKind comp_nilnarrow_of(const Compiler *c, int id) {
  TyKind ov;
  return view_nilnarrow_override(c, id, &ov) ? ov : comp_nilnarrow_stored(c, id);
}

/* The settled types kept and compared as a whole, for the analysis's
   convergence check. A node past the arrays (n may run to the table's
   count) reads and compares as unset. */
static inline void comp_ntype_snapshot(const Compiler *c, TyKind *out, int n) {
  int m = n < c->node_cap ? n : c->node_cap;
  if (m > 0) memcpy(out, c->ntype, sizeof(TyKind) * (size_t)m);
  for (int i = m > 0 ? m : 0; i < n; i++) out[i] = TY_UNKNOWN;
}
static inline int comp_ntype_snapshot_equal(const Compiler *c, const TyKind *old, int n) {
  int m = n < c->node_cap ? n : c->node_cap;
  if (m > 0 && memcmp(old, c->ntype, sizeof(TyKind) * (size_t)m)) return 0;
  for (int i = m > 0 ? m : 0; i < n; i++) if (old[i] != TY_UNKNOWN) return 0;
  return 1;
}

/* The node-mark portion of the analysis state digest. Keep the old byte
   order, element widths and absent-array checks; mix is analysis's hash. */
static inline uint64_t comp_node_marks_digest(const Compiler *c, uint64_t h, int n,
                                             uint64_t (*mix)(uint64_t, const void *, size_t)) {
  if (c->norigin) h = mix(h, c->norigin, (size_t)n * sizeof *c->norigin);
  if (c->ffi_str_raw) h = mix(h, c->ffi_str_raw, (size_t)n * sizeof *c->ffi_str_raw);
  if (c->nilnarrow) h = mix(h, c->nilnarrow, (size_t)n * sizeof *c->nilnarrow);
  if (c->empty_arr_recv) h = mix(h, c->empty_arr_recv, (size_t)n * sizeof *c->empty_arr_recv);
  if (c->empty_hash_recv) h = mix(h, c->empty_hash_recv, (size_t)n * sizeof *c->empty_hash_recv);
  if (c->empty_hash_arg) h = mix(h, c->empty_hash_arg, (size_t)n * sizeof *c->empty_hash_arg);
  if (c->pow_signed) h = mix(h, c->pow_signed, (size_t)n * sizeof *c->pow_signed);
  if (c->store_misfit_arg) h = mix(h, c->store_misfit_arg, (size_t)n * sizeof *c->store_misfit_arg);
  if (c->ivar_widen_src) h = mix(h, c->ivar_widen_src, (size_t)n * sizeof *c->ivar_widen_src);
  if (c->box_lift_arr) h = mix(h, c->box_lift_arr, (size_t)n * sizeof *c->box_lift_arr);
  if (c->hash_want) h = mix(h, c->hash_want, (size_t)n * sizeof *c->hash_want);
  if (c->arr_want) h = mix(h, c->arr_want, (size_t)n * sizeof *c->arr_want);
  if (c->lw_joined) h = mix(h, c->lw_joined, (size_t)n * sizeof *c->lw_joined);
  if (c->poly_builtin_ty) h = mix(h, c->poly_builtin_ty, (size_t)n * sizeof *c->poly_builtin_ty);
  if (c->nonnil_str_ty) h = mix(h, c->nonnil_str_ty, (size_t)n * sizeof *c->nonnil_str_ty);
  if (c->bop_inf) h = mix(h, c->bop_inf, (size_t)n * sizeof *c->bop_inf);
  return h;
}

#ifndef SP_CODEGEN_TU
static inline TyKind comp_set_ntype(Compiler *c, int id, TyKind t) {
  /* An independent arm check can replay inference inside an outer
     binding. Its snapshot and restore address the same visible slot. */
  TyKind *slot = c->ntype_view[id].active ? &c->ntype_view[id].type : &((TyKind *)c->ntype)[id];
#ifdef SP_EMIT_TRACE
  if (*slot != t) emit_trace_fact(c, id, 't', (int)*slot, (int)t);
#endif
  if (*slot != t) { *slot = t; comp_touch_node(c, id); }
  return t;
}
#endif
static inline char comp_set_empty_arr_recv(Compiler *c, int id, char v) {
  if (c->empty_arr_recv[id] != v) { ((char *)c->empty_arr_recv)[id] = v; comp_touch_node(c, id); }
  return v;
}
static inline char comp_set_empty_hash_recv(Compiler *c, int id, char v) {
  if (c->empty_hash_recv[id] != v) { ((char *)c->empty_hash_recv)[id] = v; comp_touch_node(c, id); }
  return v;
}
static inline char comp_set_empty_hash_arg(Compiler *c, int id, char v) {
  if (c->empty_hash_arg[id] != v) { ((char *)c->empty_hash_arg)[id] = v; comp_touch_node(c, id); }
  return v;
}
static inline char comp_set_pow_signed(Compiler *c, int id, char v) {
  if (c->pow_signed[id] != v) { ((char *)c->pow_signed)[id] = v; comp_touch_node(c, id); }
  return v;
}
static inline int comp_pow_signed(const Compiler *c, int id) { return comp_node_in(c, id) && c->pow_signed[id]; }
static inline TyKind comp_set_hash_want(Compiler *c, int id, TyKind v) {
  if (c->hash_want[id] != v) { ((TyKind *)c->hash_want)[id] = v; comp_touch_node(c, id); }
  return v;
}
static inline TyKind comp_set_arr_want(Compiler *c, int id, TyKind v) {
  if (c->arr_want[id] != v) {
    ((TyKind *)c->arr_want)[id] = v;
    if (ty_is_ptr_array(v)) {
      SP_VEC_ENSURE(c->arr_want_ptr_ids, c->arr_want_ptr_cap, c->arr_want_ptr_n + 1, 32);
      c->arr_want_ptr_ids[c->arr_want_ptr_n++] = id;
    }
    comp_touch_node(c, id);
  }
  return v;
}
static inline TyKind comp_set_poly_builtin_ty(Compiler *c, int id, TyKind v) {
  if (c->poly_builtin_ty[id] != v) { ((TyKind *)c->poly_builtin_ty)[id] = v; comp_touch_node(c, id); }
  return v;
}
static inline TyKind comp_set_nonnil_str_ty(Compiler *c, int id, TyKind v) {
  if (c->nonnil_str_ty[id] != v) { ((TyKind *)c->nonnil_str_ty)[id] = v; comp_touch_node(c, id); }
  return v;
}
static inline TyKind comp_set_nilnarrow(Compiler *c, int id, TyKind t) {
  if (c->nilnarrow[id] != t) { ((TyKind *)c->nilnarrow)[id] = t; comp_touch_node(c, id); }
  return t;
}

/* repr.c: the representation decisions the inline readers below defer to */
int repr_value_obj(const Compiler *c, TyKind t);

#ifndef SP_CODEGEN_TU
/* A node's type here (the other reader is comp_ntype_settled, above).
   Hidden in codegen TUs (cg_comp_ntype == 0); emitters use repr_of(). */
static inline TyKind comp_ntype(const Compiler *c, int id) {
  if (id < 0 || id >= c->nt->count) return TY_UNKNOWN;
  /* (the node's type is its scope's slot: noted for infer_type's memo) */
  if (imemo_dep_on) imemo_dep_scope(comp_node_in(c, id) ? c->nscope[id] : -1);
  if (sp_yield_site_type_hook) {
    TyKind yt;
    if (sp_yield_site_type_hook(c, id, &yt)) return yt;
  }
  return comp_ntype_settled(c, id);
}
#endif

/* 1 iff t is a user-object type whose class is represented by value (sp_X,
   not a heap pointer). See detect_value_types / reference_legacy_value_type_logic. */
static inline int comp_ty_value_obj(const Compiler *c, TyKind t) {
  return repr_value_obj(c, t);   /* repr.c */
}

/* The sp_poly_enum_proc op for a block-carrying Enumerable name, or NULL.
   One list, two readers: codegen emits the poly dispatch's builtin arm for
   these names, and analyze keeps a block passed to such a call poly-typed
   because that arm can take it (#3409). */
/* 1 for a call that hands out one ELEMENT of a container (see compiler.c). */
int container_elem_read_p(const NodeTable *nt, int id);
const char *poly_enum_op_for(const char *name);
int enum_proc_blockless_enum(const char *name);
int poly_blk_prearm_name(const char *name);
/* 1 for an Array iterator outside the poly surface that a poly dispatch's
   default arm serves by re-entering the builtin call with the block, given
   argc arguments (any form for a negative argc; see compiler.c) */
int poly_ary_blk_default_name(const char *name, int argc);
int poly_container_read_p(const char *name);
/* 1 for a numeric read a builtin receiver answers differently (see compiler.c). */
int poly_numeric_read_p(const char *name);
int poly_string_read_p(const char *name);

/* 1 for a Class-valued receiver whose class is only known at run time (a
   variable, or a call returning a class); 0 for a constant or accessor
   receiver, which resolve statically (#3415). */
int class_recv_is_dynamic(Compiler *c, int recv);
/* ...the same on the receiver's shape alone, a constant judged by its
   writes: no type read (the census ahead of the type fixpoint) */
int class_recv_may_be_dynamic(Compiler *c, int recv);
int ie_class_eval_target(Compiler *c, int body);
int self_class_static_ci(Compiler *c, int recv);  /* self.class naming one class */
int self_class_of_instance_ci(Compiler *c, int recv);  /* ...but not in a class method, where it is Class */
int self_class_base_ci(Compiler *c, int recv);    /* self.class: the instance method's own class */
int allocate_on_own_class(Compiler *c, int id);    /* allocate on the method's own class */

/* An ivar whose type came from an --rbs seed (class_pin_ivar). Codegen reads
   it to decide where a seed assertion belongs (#3412). */
int class_ivar_pinned(ClassInfo *ci, const char *name);
int class_ivar_pin_nilable(ClassInfo *ci, const char *name);
void class_pin_ivar_nilable(ClassInfo *ci, const char *name);

void analyze_caches_free(Compiler *c);              /* analyze.c */
void an_rat_rw_free(Compiler *c);                   /* analyze_infer.c */
void analyze_infer_caches_free(Compiler *c);        /* analyze_infer.c */
void analyze_scope_caches_free(Compiler *c);        /* analyze_scope.c */
void analyze_desugar_caches_free(Compiler *c);      /* analyze_desugar.c */
void analyze_pass_caches_free(Compiler *c);         /* analyze_pass.c */

/* Core Compiler/Scope/Class queries (compiler.c) */
int is_descendant(Compiler *c, int k, int anc);
/* Is class k equal to anc or a subclass of anc via parent links (including unreached classes)? */
int comp_class_at_or_below(const Compiler *c, int k, int anc);
/* The classes whose parent link names cls, by parent link alone (more
   than is_descendant answers for a class no code names, never fewer):
   for (k = comp_class_first_kid(c, cls); k >= 0; k = comp_class_next_kid(c, k)).
   Cached per class count and shape. */
int comp_class_first_kid(Compiler *c, int cls);
int comp_class_next_kid(Compiler *c, int kid);
int class_has_subclass(Compiler *c, int ocid);
int ivar_name_sub_reach(Compiler *c, int k, int base);
int is_exc_name(const char *n);
int class_has_exc_name(Compiler *c, int ci);
int class_is_exc_reopen(Compiler *c, int ci);
int any_exc_reopen(Compiler *c);
const int *comp_exc_reopenings(Compiler *c, int *n);
int comp_class_is_module(Compiler *c, const ClassInfo *ci);
int comp_class_root(Compiler *c, int cid);
int scope_is_initialize(const Scope *s);

#if defined(SP_TY_GUARD) && !defined(SP_NODE_FACT_OWNER)
#undef ntype
#undef ntype_view
#undef nilnarrow
#endif

#endif
